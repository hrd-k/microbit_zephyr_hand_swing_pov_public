#ifndef VRES13_ACTIVE_SCHEDULER_H
#define VRES13_ACTIVE_SCHEDULER_H

#include "vres13_publication_state.h"

struct vres13_active_io {
	void *context;
	void (*lock)(void *context);
	void (*unlock)(void *context);
	int (*write)(void *context, const uint8_t frame[VRES13_DISPLAY_FRAME_BYTES]);
};

struct vres13_active_diagnostics {
	uint32_t updates;
	uint32_t nonzero_write_successes;
	uint32_t zero_active_write_successes;
	uint32_t zero_write_successes;
	uint32_t driver_failures;
	uint32_t begin_failures;
	uint32_t begin_not_ready;
	uint32_t begin_faults;
	uint32_t completion_failures;
	uint32_t safety_zero_operations;
	uint32_t deadline_misses;
	uint32_t skipped_ticks;
	uint32_t stale_disables;
	uint32_t stale_after_wrong_direction;
	uint32_t accepted_observations;
	uint32_t rejected_observations;
	uint32_t wrong_direction_rejections;
	uint32_t last_accepted_gap_us;
	uint32_t max_accepted_gap_us;
	uint32_t last_delivery_age_us;
	uint32_t max_delivery_age_us;
	uint32_t faults;
	uint32_t recoveries;
	uint32_t stops;
	uint32_t restarts;
	uint32_t last_sensor_age_us;
	uint32_t max_sensor_age_us;
	uint32_t last_display_time_us;
	uint32_t max_display_time_us;
	uint32_t active_epoch;
	uint16_t phase_q16;
	enum vres13_qeb_event direction;
};

struct vres13_active_scheduler {
	struct vres13_publication_state *publication;
	struct vres13_active_io io;
	struct vres13_active_diagnostics diagnostics;
	uint64_t last_observation_us;
	uint64_t anchor_us;
	uint64_t last_tick_us;
	uint32_t period_us;
	uint32_t motion_epoch;
	uint32_t stale_timeout_us;
	uint32_t deadline_us;
	uint16_t anchor_phase_q16;
	bool motion_valid;
	bool output_enabled;
	bool zero_required;
	bool last_delivery_wrong_direction;
};

bool vres13_active_scheduler_init(struct vres13_active_scheduler *scheduler,
	struct vres13_publication_state *publication,
	const struct vres13_active_io *io, uint32_t stale_timeout_us,
	uint32_t deadline_us);
void vres13_active_scheduler_observe(struct vres13_active_scheduler *scheduler,
	const struct vres13_qeb_observation *observation, uint64_t delivered_us,
	enum vres13_qeb_reason acceptance);
bool vres13_active_scheduler_tick(struct vres13_active_scheduler *scheduler,
	uint64_t now_us);
void vres13_active_scheduler_note_wakeup(
	struct vres13_active_scheduler *scheduler, uint64_t scheduled_us,
	uint64_t actual_us, uint32_t period_us);
void vres13_active_scheduler_note_display_time(
	struct vres13_active_scheduler *scheduler, uint64_t elapsed_us);
bool vres13_active_scheduler_safety_zero(struct vres13_active_scheduler *scheduler);
void vres13_active_scheduler_get_diagnostics(
	struct vres13_active_scheduler *scheduler,
	struct vres13_active_diagnostics *diagnostics);
bool vres13_active_diagnostics_changed(
	const struct vres13_active_diagnostics *previous,
	const struct vres13_active_diagnostics *current);

#endif
