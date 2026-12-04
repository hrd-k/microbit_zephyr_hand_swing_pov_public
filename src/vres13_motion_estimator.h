#ifndef VRES13_MOTION_ESTIMATOR_H
#define VRES13_MOTION_ESTIMATOR_H

#include "vres13_qualified_event_boundary.h"

#include <stdbool.h>
#include <stdint.h>

struct vres13_motion_result {
	enum vres13_qeb_event event;
	enum vres13_qeb_interval_status interval_status;
	uint32_t full_period_us;
	enum vres13_qeb_period_quality period_quality;
	enum vres13_qeb_sync_state sync_state;
	enum vres13_qeb_sync_transition sync_transition;
};

struct vres13_motion_estimator {
	int64_t projected_dc;
	int64_t filtered_accel;
	int8_t motion_state;
	bool projected_dc_seeded;
	bool filter_seeded;
	bool interval_reference_established;
	uint64_t reference_event_t_us;
	enum vres13_qeb_event reference_event_direction;
	bool same_direction_established[2];
	uint64_t same_direction_event_t_us[2];
	bool direction_dirty[2];
	bool smoother_seeded;
	uint32_t smoothed_period_us;
	enum vres13_qeb_sync_state sync_state;
	bool accepted_event_established;
	uint64_t last_accepted_event_t_us;
};

void vres13_motion_estimator_init(struct vres13_motion_estimator *estimator);
void vres13_motion_estimator_process(struct vres13_motion_estimator *estimator,
	uint64_t sample_t_us, int64_t raw_ax, int64_t raw_ay,
	struct vres13_motion_result *result);

#endif
