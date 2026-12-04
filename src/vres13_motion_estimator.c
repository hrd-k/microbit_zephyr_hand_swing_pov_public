#include "vres13_motion_estimator.h"

#include <string.h>

#define HYSTERESIS_THRESHOLD_UM_S2 INT64_C(1961330)
#define MIN_EVENT_INTERVAL_US UINT32_C(60000)
#define MAX_EVENT_INTERVAL_US UINT32_C(450000)
#define SYNC_INACTIVITY_TIMEOUT_US UINT32_C(450000)

enum { MOTION_NEGATIVE = -1, MOTION_UNKNOWN = 0, MOTION_POSITIVE = 1 };

static int8_t update_state(int8_t state, int64_t filtered)
{
	if (state == MOTION_UNKNOWN) {
		if (filtered >= HYSTERESIS_THRESHOLD_UM_S2) return MOTION_POSITIVE;
		if (filtered <= -HYSTERESIS_THRESHOLD_UM_S2) return MOTION_NEGATIVE;
	} else if (state == MOTION_POSITIVE) {
		if (filtered <= -HYSTERESIS_THRESHOLD_UM_S2) return MOTION_NEGATIVE;
	} else if (filtered >= HYSTERESIS_THRESHOLD_UM_S2) {
		return MOTION_POSITIVE;
	}
	return state;
}

static enum vres13_qeb_event crossing(int8_t previous, int8_t current)
{
	if (previous == MOTION_POSITIVE && current == MOTION_NEGATIVE)
		return VRES13_QEB_EVENT_POS_TO_NEG;
	if (previous == MOTION_NEGATIVE && current == MOTION_POSITIVE)
		return VRES13_QEB_EVENT_NEG_TO_POS;
	return VRES13_QEB_EVENT_NONE;
}

void vres13_motion_estimator_init(struct vres13_motion_estimator *e)
{
	memset(e, 0, sizeof(*e));
	e->motion_state = MOTION_UNKNOWN;
	e->sync_state = VRES13_QEB_SYNC_LOST;
}

void vres13_motion_estimator_process(struct vres13_motion_estimator *e,
	uint64_t t, int64_t ax, int64_t ay, struct vres13_motion_result *r)
{
	int64_t projected = ((ax - ay) * INT64_C(23170)) / INT64_C(32768);
	int64_t motion;
	int8_t previous = e->motion_state;
	size_t direction;

	memset(r, 0, sizeof(*r));
	r->sync_state = e->sync_state;
	if (!e->projected_dc_seeded) {
		e->projected_dc = projected;
		e->projected_dc_seeded = true;
		motion = 0;
	} else {
		e->projected_dc += (projected - e->projected_dc) / 128;
		motion = projected - e->projected_dc;
	}
	if (!e->filter_seeded) {
		e->filtered_accel = motion;
		e->filter_seeded = true;
	} else {
		e->filtered_accel += (motion - e->filtered_accel) / 4;
	}
	e->motion_state = update_state(e->motion_state, e->filtered_accel);
	r->event = crossing(previous, e->motion_state);
	if (r->event == VRES13_QEB_EVENT_NONE) {
		r->interval_status = VRES13_QEB_INTERVAL_NONE;
	} else if (!e->interval_reference_established) {
		e->interval_reference_established = true;
		e->reference_event_t_us = t;
		r->interval_status = VRES13_QEB_INTERVAL_FIRST;
	} else {
		uint64_t elapsed = t - e->reference_event_t_us;
		if (elapsed < MIN_EVENT_INTERVAL_US) {
			r->interval_status = VRES13_QEB_INTERVAL_TOO_SHORT;
		} else {
			e->reference_event_t_us = t;
			r->interval_status = elapsed > MAX_EVENT_INTERVAL_US ?
				VRES13_QEB_INTERVAL_TOO_LONG : VRES13_QEB_INTERVAL_VALID;
		}
	}
	if (r->event != VRES13_QEB_EVENT_NONE) {
		direction = r->event == VRES13_QEB_EVENT_POS_TO_NEG ? 0U : 1U;
		if (r->interval_status == VRES13_QEB_INTERVAL_TOO_LONG) {
			e->same_direction_established[0] = false;
			e->same_direction_established[1] = false;
		}
		if (r->interval_status == VRES13_QEB_INTERVAL_VALID &&
		    e->same_direction_established[direction])
			r->full_period_us = (uint32_t)(t - e->same_direction_event_t_us[direction]);
		if (r->interval_status != VRES13_QEB_INTERVAL_NONE &&
		    r->interval_status != VRES13_QEB_INTERVAL_TOO_SHORT) {
			e->reference_event_direction = r->event;
			e->same_direction_established[direction] = true;
			e->same_direction_event_t_us[direction] = t;
		}
		if (r->interval_status == VRES13_QEB_INTERVAL_FIRST ||
		    r->interval_status == VRES13_QEB_INTERVAL_TOO_LONG) {
			e->direction_dirty[0] = false;
			e->direction_dirty[1] = false;
			e->smoother_seeded = false;
			e->smoothed_period_us = 0U;
		} else if (r->interval_status == VRES13_QEB_INTERVAL_TOO_SHORT) {
			e->direction_dirty[direction] = true;
		} else if (r->interval_status == VRES13_QEB_INTERVAL_VALID &&
			   r->full_period_us != 0U) {
			if (e->direction_dirty[direction]) {
				r->period_quality = VRES13_QEB_PERIOD_MULTI_SPAN;
			} else {
				r->period_quality = VRES13_QEB_PERIOD_CLEAN;
				if (!e->smoother_seeded) {
					e->smoothed_period_us = r->full_period_us;
					e->smoother_seeded = true;
				} else {
					e->smoothed_period_us +=
						((int64_t)r->full_period_us - e->smoothed_period_us) / 2;
				}
			}
		}
		if (r->interval_status == VRES13_QEB_INTERVAL_VALID)
			e->direction_dirty[direction] = false;
	}
	if (r->interval_status == VRES13_QEB_INTERVAL_FIRST ||
	    r->interval_status == VRES13_QEB_INTERVAL_VALID ||
	    r->interval_status == VRES13_QEB_INTERVAL_TOO_LONG) {
		e->accepted_event_established = true;
		e->last_accepted_event_t_us = t;
	}
	if (r->interval_status == VRES13_QEB_INTERVAL_TOO_LONG &&
	    e->sync_state == VRES13_QEB_SYNC_OK) {
		e->sync_state = VRES13_QEB_SYNC_LOST;
		r->sync_transition = VRES13_QEB_SYNC_TO_LOST;
	}
	if (e->sync_state == VRES13_QEB_SYNC_OK && e->accepted_event_established &&
	    t - e->last_accepted_event_t_us > SYNC_INACTIVITY_TIMEOUT_US) {
		e->sync_state = VRES13_QEB_SYNC_LOST;
		r->sync_transition = VRES13_QEB_SYNC_TO_LOST;
		e->smoother_seeded = false;
		e->smoothed_period_us = 0U;
	}
	if (e->sync_state == VRES13_QEB_SYNC_LOST &&
	    r->period_quality == VRES13_QEB_PERIOD_CLEAN && e->smoothed_period_us != 0U) {
		e->sync_state = VRES13_QEB_SYNC_OK;
		r->sync_transition = VRES13_QEB_SYNC_TO_OK;
	}
	r->sync_state = e->sync_state;
}
