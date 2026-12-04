#include "vres13_zephyr_display_owner.h"
#include "vres13_active_scheduler.h"
#if defined(M6_VRES13_WEB2)
#include "vres13_zephyr_liveness.h"
#endif
#if defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE_HW1_DIAG)
#include "vres13_zephyr_dynamic_face_owner.h"
#endif

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "vres13_console_tx.h"
#define printk(...) VRES13_PRINTK(__VA_ARGS__)

#define DISPLAY_STACK_SIZE 1536
#define DISPLAY_PRIORITY 5
#define REPORT_STACK_SIZE 1536
#define REPORT_PRIORITY 10
#define DISPLAY_PERIOD_US 1000U
#define DISPLAY_STALE_US 20000U
#define DISPLAY_DEADLINE_US 2000U

static struct vres13_active_scheduler scheduler;
K_SEM_DEFINE(active_start, 0, 1);
K_SEM_DEFINE(report_start, 0, 1);

static uint64_t monotonic_us(void)
{
	return k_ticks_to_us_floor64(k_uptime_ticks());
}

static void io_lock(void *context)
{
	ARG_UNUSED(context); vres13_zephyr_display_owner_io_lock();
}

static void io_unlock(void *context)
{
	ARG_UNUSED(context); vres13_zephyr_display_owner_io_unlock();
}

static int io_write(void *context, const uint8_t frame[5])
{
	ARG_UNUSED(context); return vres13_zephyr_display_owner_write_locked(frame);
}

static void display_thread(void *a, void *b, void *c)
{
	const int64_t period_ticks = k_us_to_ticks_near64(DISPLAY_PERIOD_US);
	int64_t next;
	ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(c);
	k_sem_take(&active_start, K_FOREVER); next = k_uptime_ticks();
	for (;;) {
		int64_t actual_ticks;
		uint64_t actual_us, start_us;
		next += period_ticks;
		k_sleep(K_TIMEOUT_ABS_TICKS(next));
		actual_ticks = k_uptime_ticks(); actual_us = monotonic_us();
		vres13_active_scheduler_note_wakeup(&scheduler,
			k_ticks_to_us_floor64(next), actual_us, DISPLAY_PERIOD_US);
		if (actual_ticks > next)
			next += ((actual_ticks - next) / period_ticks) * period_ticks;
		start_us = actual_us;
		#if defined(M6_VRES13_WEB2)
		vres13_zephyr_liveness_note(VRES13_LIVE_ACTIVE_TICK);
		#endif
		if (vres13_active_scheduler_tick(&scheduler, actual_us)) {
			#if defined(M6_VRES13_WEB2)
			vres13_zephyr_liveness_note(VRES13_LIVE_ACTIVE_UPDATE);
			#endif
		}
		vres13_active_scheduler_note_display_time(&scheduler,
			monotonic_us() - start_us);
	}
}

K_THREAD_DEFINE(vres13_display_thread_id, DISPLAY_STACK_SIZE, display_thread,
	NULL, NULL, NULL, DISPLAY_PRIORITY, 0, 0);

static void report_thread(void *a, void *b, void *c)
{
	struct vres13_active_diagnostics previous = { 0 };
	ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(c);
	k_sem_take(&report_start, K_FOREVER);
	for (;;) {
		struct vres13_active_diagnostics d;
		k_sleep(K_SECONDS(1));
		vres13_active_scheduler_get_diagnostics(&scheduler, &d);
#if defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE_HW1_DIAG)
		vres13_zephyr_dynamic_face_owner_diag_report();
#endif
		if (!vres13_active_diagnostics_changed(&previous, &d)) continue;
		printk("# PUB_H3C_P5_ACTIVE epoch=%u phase=%u direction=%d "
		       "updates=%u nz_ok=%u active_zero_ok=%u zero_ok=%u "
		       "begin=%u begin_not_ready=%u begin_faults=%u driver=%u "
		       "completion=%u misses=%u skipped=%u display_us=%u/%u "
		       "sensor_age_us=%u/%u stale=%u faults=%u recovery=%u "
		       "stops=%u restarts=%u accepted=%u rejected=%u wrong_direction=%u "
		       "accepted_gap_us=%u/%u delivery_age_us=%u/%u "
		       "stale_after_wrong_direction=%u\n", d.active_epoch, d.phase_q16,
		       d.direction, d.updates, d.nonzero_write_successes,
		       d.zero_active_write_successes, d.zero_write_successes,
		       d.begin_failures, d.begin_not_ready, d.begin_faults,
		       d.driver_failures,
		       d.completion_failures, d.deadline_misses, d.skipped_ticks,
		       d.last_display_time_us, d.max_display_time_us,
		       d.last_sensor_age_us, d.max_sensor_age_us, d.stale_disables,
		       d.faults, d.recoveries, d.stops, d.restarts,
		       d.accepted_observations, d.rejected_observations,
		       d.wrong_direction_rejections, d.last_accepted_gap_us,
		       d.max_accepted_gap_us, d.last_delivery_age_us,
		       d.max_delivery_age_us, d.stale_after_wrong_direction);
		previous = d;
	}
}

K_THREAD_DEFINE(vres13_report_thread_id, REPORT_STACK_SIZE, report_thread,
	NULL, NULL, NULL, REPORT_PRIORITY, 0, 0);

bool vres13_zephyr_display_owner_active_start(
	struct vres13_publication_state *publication)
{
	const struct vres13_active_io io = {
		.context = NULL, .lock = io_lock, .unlock = io_unlock, .write = io_write,
	};
	if (!vres13_active_scheduler_init(&scheduler, publication, &io,
		DISPLAY_STALE_US, DISPLAY_DEADLINE_US)) return false;
	k_sem_give(&active_start); k_sem_give(&report_start); return true;
}

void vres13_zephyr_display_owner_motion_observe(
	const struct vres13_qeb_observation *observation, uint64_t delivered_us)
{
	vres13_active_scheduler_observe(&scheduler, observation, delivered_us,
		vres13_publication_last_qeb_reason(scheduler.publication));
}

bool vres13_zephyr_display_owner_safety_zero(void)
{
	return vres13_active_scheduler_safety_zero(&scheduler);
}
