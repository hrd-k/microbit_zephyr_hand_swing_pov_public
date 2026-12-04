#include "vres13_zephyr_display_owner.h"

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/display.h>
#if defined(M6_VRES13_PUB_H3C_P5_STATIC_ACTIVE) || \
	defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE) || defined(M6_VRES13_WEB2)
#include <zephyr/kernel.h>
#endif

#include <errno.h>
#include <stdint.h>

#define VRES13_DISPLAY_NODE DT_CHOSEN(zephyr_display)

/*
 * Zephyr 3.5.99 nRF LED matrix consumes MONO01 pixels horizontally, LSB
 * first, and copies them synchronously into its private 25-byte framebuffer.
 * Keep the input alive anyway: this owner can only ever submit these 25 zero
 * pixels (five bytes), and exposes no arbitrary-frame API.
 */
static const uint8_t zero_frame[5] = { 0U, 0U, 0U, 0U, 0U };
static const struct display_buffer_descriptor zero_descriptor = {
	.buf_size = sizeof(zero_frame),
	.width = 5U,
	.height = 5U,
	.pitch = 8U,
};
static const struct device *const display = DEVICE_DT_GET(VRES13_DISPLAY_NODE);
#if defined(M6_VRES13_PUB_H3C_P5_STATIC_ACTIVE) || \
	defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE) || defined(M6_VRES13_WEB2)
K_MUTEX_DEFINE(display_io_mutex);

void vres13_zephyr_display_owner_io_lock(void)
{
	k_mutex_lock(&display_io_mutex, K_FOREVER);
}

void vres13_zephyr_display_owner_io_unlock(void)
{
	k_mutex_unlock(&display_io_mutex);
}
#else
void vres13_zephyr_display_owner_io_lock(void) { }
void vres13_zephyr_display_owner_io_unlock(void) { }
#endif

int vres13_zephyr_display_owner_write_locked(const uint8_t frame[5])
{
	return display_write(display, 0U, 0U, &zero_descriptor, frame);
}

static int write_zero(void)
{
	return vres13_zephyr_display_owner_write_locked(zero_frame);
}

static struct vres13_display_zero_result blocked(
	enum vres13_display_zero_status status, int error)
{
	struct vres13_display_zero_result result = { status, error };

	/* Best effort only: later output remains impossible in this T1 image. */
	(void)display_blanking_on(display);
	return result;
}

struct vres13_display_zero_result
vres13_zephyr_display_owner_start_zero_only(void)
{
	struct vres13_display_zero_result result = {
		VRES13_DISPLAY_ZERO_DRIVER_OK, 0
	};
	int error;

	if (!device_is_ready(display)) {
		result.status = VRES13_DISPLAY_ZERO_NOT_READY;
		result.driver_error = -ENODEV;
		return result;
	}
	vres13_zephyr_display_owner_io_lock();

	error = display_blanking_on(display);
	if (error != 0) {
		result = blocked(VRES13_DISPLAY_ZERO_INHIBIT_FAILED, error);
		goto out;
	}
	error = write_zero();
	if (error != 0) {
		result = blocked(VRES13_DISPLAY_ZERO_PRE_ENABLE_CLEAR_FAILED, error);
		goto out;
	}
	error = display_blanking_off(display);
	if (error != 0) {
		result = blocked(VRES13_DISPLAY_ZERO_ENABLE_FAILED, error);
		goto out;
	}
	/* Reassert zeros after enabling; do not rely on stale-state assumptions. */
	error = write_zero();
	if (error != 0) {
		result = blocked(VRES13_DISPLAY_ZERO_POST_ENABLE_CLEAR_FAILED, error);
		goto out;
	}

out:
	vres13_zephyr_display_owner_io_unlock();
	return result;
}
