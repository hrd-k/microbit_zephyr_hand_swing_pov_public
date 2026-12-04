#ifndef VRES13_ZEPHYR_DISPLAY_OWNER_H
#define VRES13_ZEPHYR_DISPLAY_OWNER_H

#include "vres13_publication_state.h"

enum vres13_display_zero_status {
	VRES13_DISPLAY_ZERO_DRIVER_OK = 0,
	VRES13_DISPLAY_ZERO_NOT_READY,
	VRES13_DISPLAY_ZERO_INHIBIT_FAILED,
	VRES13_DISPLAY_ZERO_PRE_ENABLE_CLEAR_FAILED,
	VRES13_DISPLAY_ZERO_ENABLE_FAILED,
	VRES13_DISPLAY_ZERO_POST_ENABLE_CLEAR_FAILED,
};

struct vres13_display_zero_result {
	enum vres13_display_zero_status status;
	int driver_error;
};

/* Starts the display in zero-only mode.  No caller-supplied frame is accepted. */
struct vres13_display_zero_result
vres13_zephyr_display_owner_start_zero_only(void);

void vres13_zephyr_display_owner_io_lock(void);
void vres13_zephyr_display_owner_io_unlock(void);
int vres13_zephyr_display_owner_write_locked(
	const uint8_t frame[VRES13_DISPLAY_FRAME_BYTES]);

struct vres13_display_blank_bridge_result {
	enum vres13_dop_status begin_status;
	bool authorization_eligible_at_begin;
	bool driver_attempted;
	int driver_result;
	enum vres13_dop_status complete_status;
	bool blank_record_valid;
	bool blank_policy_valid;
};

/* Performs only an aggregate-backed exact-zero operation. */
struct vres13_display_blank_bridge_result
vres13_zephyr_display_owner_blank_ineligible(
	struct vres13_publication_state *publication);

/* Performs one aggregate-authorized synchronous five-zero write. */
struct vres13_display_blank_bridge_result
vres13_zephyr_display_owner_blank_qualified(
	struct vres13_publication_state *publication);

#if defined(M6_VRES13_PUB_H3C_P5_STATIC_ACTIVE) || \
	defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE) || defined(M6_VRES13_WEB2) || \
	defined(M6_VRES13_WEB3)
bool vres13_zephyr_display_owner_active_start(
	struct vres13_publication_state *publication);
void vres13_zephyr_display_owner_motion_observe(
	const struct vres13_qeb_observation *observation, uint64_t delivered_us);
bool vres13_zephyr_display_owner_safety_zero(void);
#endif

#endif
