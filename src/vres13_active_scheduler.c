#include "vres13_active_scheduler.h"

#include <limits.h>
#include <string.h>

#define ACTIVE_OBSERVATION_MAX_AGE_US UINT64_C(10000)
#define ACTIVE_DISPLAY_PHASE_OFFSET_Q16 UINT16_C(57344)

static void inc(uint32_t *v) { if (*v != UINT32_MAX) ++*v; }
static void add(uint32_t *v, uint64_t n)
{
	if (n > UINT32_MAX - *v) *v = UINT32_MAX;
	else *v += (uint32_t)n;
}

static uint32_t bounded_u32(uint64_t v)
{
	return v > UINT32_MAX ? UINT32_MAX : (uint32_t)v;
}

static uint16_t predict_phase_q16(uint64_t at, uint64_t anchor,
	uint16_t anchor_phase, uint32_t period)
{
	uint64_t elapsed = (at - anchor) % period;

	return (uint16_t)(anchor_phase +
		(uint16_t)((elapsed * UINT64_C(65536)) / period));
}

bool vres13_active_scheduler_init(struct vres13_active_scheduler *s,
	struct vres13_publication_state *p, const struct vres13_active_io *io,
	uint32_t stale_timeout_us, uint32_t deadline_us)
{
	if (s == NULL || p == NULL || io == NULL || io->lock == NULL ||
	    io->unlock == NULL || io->write == NULL || stale_timeout_us == 0U ||
	    deadline_us == 0U) return false;
	memset(s, 0, sizeof(*s)); s->publication = p; s->io = *io;
	s->stale_timeout_us = stale_timeout_us; s->deadline_us = deadline_us;
	return true;
}

void vres13_active_scheduler_observe(struct vres13_active_scheduler *s,
	const struct vres13_qeb_observation *o, uint64_t delivered,
	enum vres13_qeb_reason acceptance)
{
	struct vres13_lock_ops *l; vres13_lock_key_t key;
	uint64_t age, gap = 0U;
	bool accepted = false;
	if (s == NULL || o == NULL || delivered < o->sample_t_us) return;
	age = delivered - o->sample_t_us;
	l = &s->publication->runtime.control_lock; key = l->lock(l->context);
	if (acceptance == VRES13_QEB_REASON_NONE &&
	    o->runtime_instance_id == s->publication->runtime_instance_id &&
	    o->sync_epoch == s->publication->qualifier.current_epoch &&
	    o->sync_state == VRES13_QEB_SYNC_OK && !o->stop && !o->timeout &&
	    !o->sensor_failure &&
	    age <= ACTIVE_OBSERVATION_MAX_AGE_US) {
		accepted = true;
		if (s->last_observation_us != 0U &&
		    o->sample_t_us > s->last_observation_us)
			gap = o->sample_t_us - s->last_observation_us;
		s->last_observation_us = o->sample_t_us;
		if (o->event != VRES13_QEB_EVENT_NONE &&
		    o->interval_status == VRES13_QEB_INTERVAL_VALID &&
		    o->period_quality == VRES13_QEB_PERIOD_CLEAN &&
		    o->full_period_us != 0U) {
			uint16_t phase = o->event == VRES13_QEB_EVENT_POS_TO_NEG ?
				0U : UINT16_C(32768);

			if (s->motion_valid && s->motion_epoch == o->sync_epoch &&
			    s->period_us != 0U && o->sample_t_us >= s->anchor_us)
				phase = predict_phase_q16(o->sample_t_us, s->anchor_us,
					s->anchor_phase_q16, s->period_us);
			s->anchor_us = o->sample_t_us; s->period_us = o->full_period_us;
			s->motion_epoch = o->sync_epoch;
			s->anchor_phase_q16 = phase;
			s->motion_valid = true;
		}
	} else if (o->stop || o->timeout || o->sensor_failure ||
		   o->sync_transition == VRES13_QEB_SYNC_TO_LOST) {
		s->motion_valid = false;
	}
	s->last_delivery_wrong_direction =
		acceptance == VRES13_QEB_REASON_WRONG_DIRECTION;
	l->unlock(l->context, key);
	s->io.lock(s->io.context);
	s->diagnostics.last_delivery_age_us = bounded_u32(age);
	if (s->diagnostics.last_delivery_age_us >
	    s->diagnostics.max_delivery_age_us)
		s->diagnostics.max_delivery_age_us =
			s->diagnostics.last_delivery_age_us;
	if (accepted) {
		inc(&s->diagnostics.accepted_observations);
		s->diagnostics.last_accepted_gap_us = bounded_u32(gap);
		if (s->diagnostics.last_accepted_gap_us >
		    s->diagnostics.max_accepted_gap_us)
			s->diagnostics.max_accepted_gap_us =
				s->diagnostics.last_accepted_gap_us;
	} else {
		inc(&s->diagnostics.rejected_observations);
		if (acceptance == VRES13_QEB_REASON_WRONG_DIRECTION)
			inc(&s->diagnostics.wrong_direction_rejections);
	}
	s->io.unlock(s->io.context);
}

void vres13_active_scheduler_note_wakeup(struct vres13_active_scheduler *s,
	uint64_t scheduled, uint64_t actual, uint32_t period)
{
	uint64_t late;
	if (s == NULL || period == 0U || actual <= scheduled) return;
	late = actual - scheduled;
	s->io.lock(s->io.context);
	if (late > s->deadline_us) inc(&s->diagnostics.deadline_misses);
	add(&s->diagnostics.skipped_ticks, late / period);
	s->io.unlock(s->io.context);
}

void vres13_active_scheduler_note_display_time(struct vres13_active_scheduler *s,
	uint64_t elapsed)
{
	uint32_t value;
	if (s == NULL) return;
	value = bounded_u32(elapsed);
	s->io.lock(s->io.context);
	s->diagnostics.last_display_time_us = value;
	if (value > s->diagnostics.max_display_time_us)
		s->diagnostics.max_display_time_us = value;
	s->io.unlock(s->io.context);
}

static bool zero_locked(struct vres13_active_scheduler *s, bool stop)
{
	static const uint8_t zero[VRES13_DISPLAY_FRAME_BYTES] = { 0 };
	int result = s->io.write(s->io.context, zero);
	if (result != 0) {
		inc(&s->diagnostics.driver_failures);
		inc(&s->diagnostics.faults);
		s->zero_required = true;
	} else {
		inc(&s->diagnostics.safety_zero_operations);
		inc(&s->diagnostics.zero_write_successes);
		s->zero_required = false;
	}
	if (stop && s->output_enabled) inc(&s->diagnostics.stops);
	s->output_enabled = false;
	return result == 0;
}

bool vres13_active_scheduler_safety_zero(struct vres13_active_scheduler *s)
{
	struct vres13_lock_ops *l; vres13_lock_key_t key; bool result = true;
	if (s == NULL) return false;
	s->io.lock(s->io.context);
	l = &s->publication->runtime.control_lock; key = l->lock(l->context);
	s->motion_valid = false;
	l->unlock(l->context, key);
	if (s->output_enabled || s->zero_required) result = zero_locked(s, true);
	s->io.unlock(s->io.context);
	return result;
}

bool vres13_active_scheduler_tick(struct vres13_active_scheduler *s, uint64_t now)
{
	struct vres13_dop_operation_token token; struct vres13_lock_ops *l;
	vres13_lock_key_t key; enum vres13_dop_status begin, complete;
	uint64_t elapsed, last_observation, anchor; uint32_t period, motion_epoch;
	uint16_t anchor_phase, phase; int result; bool stale = false;
	bool stale_after_wrong = false;
	if (s == NULL) return false;
	s->last_tick_us = now;
	l = &s->publication->runtime.control_lock; key = l->lock(l->context);
	if (!s->motion_valid || now < s->last_observation_us ||
	    now - s->last_observation_us > s->stale_timeout_us ||
	    now < s->anchor_us || s->period_us == 0U) {
		if (s->motion_valid && now >= s->last_observation_us &&
		    now - s->last_observation_us > s->stale_timeout_us) {
			s->motion_valid = false; stale = true;
			stale_after_wrong = s->last_delivery_wrong_direction;
		}
		l->unlock(l->context, key);
		s->io.lock(s->io.context);
		if (stale) inc(&s->diagnostics.stale_disables);
		if (stale_after_wrong)
			inc(&s->diagnostics.stale_after_wrong_direction);
		result =
			(s->output_enabled || s->zero_required) ? 1 : 0;
		s->io.unlock(s->io.context);
		if (result != 0) return vres13_active_scheduler_safety_zero(s);
		return false;
	}
	last_observation = s->last_observation_us;
	anchor = s->anchor_us;
	period = s->period_us;
	motion_epoch = s->motion_epoch;
	anchor_phase = s->anchor_phase_q16;
	l->unlock(l->context, key);
	elapsed = (now - anchor) % period;
	phase = (uint16_t)(anchor_phase +
		(uint16_t)((elapsed * UINT64_C(65536)) / period));
	s->io.lock(s->io.context);
	s->diagnostics.last_sensor_age_us = bounded_u32(now - last_observation);
	if (s->diagnostics.last_sensor_age_us > s->diagnostics.max_sensor_age_us)
		s->diagnostics.max_sensor_age_us = s->diagnostics.last_sensor_age_us;
	key = l->lock(l->context);
	if (motion_epoch != s->publication->qualifier.current_epoch) {
		s->motion_valid = false;
		l->unlock(l->context, key); s->zero_required = true;
		(void)zero_locked(s, true);
		s->io.unlock(s->io.context); return false;
	}
	begin = vres13_publication_active_begin_locked(s->publication, phase,
		ACTIVE_DISPLAY_PHASE_OFFSET_Q16, &token);
	l->unlock(l->context, key);
	if (begin != VRES13_DOP_OK) {
		inc(&s->diagnostics.begin_failures);
		if (begin == VRES13_DOP_ERR_STATE)
			inc(&s->diagnostics.begin_not_ready);
		else {
			inc(&s->diagnostics.begin_faults);
			inc(&s->diagnostics.faults);
		}
		if (s->output_enabled || s->zero_required) {
			s->zero_required = true; (void)zero_locked(s, true);
		}
		s->io.unlock(s->io.context); return false;
	}
	s->zero_required = true;
	result = s->io.write(s->io.context, token.frame);
	key = l->lock(l->context);
	complete = vres13_publication_active_complete_locked(s->publication, &token, result);
	l->unlock(l->context, key);
	if (result != 0) inc(&s->diagnostics.driver_failures);
	if (complete != VRES13_DOP_OK) inc(&s->diagnostics.completion_failures);
	if (result != 0 || complete != VRES13_DOP_OK) {
		inc(&s->diagnostics.faults); (void)zero_locked(s, false);
		key = l->lock(l->context); s->motion_valid = false;
		l->unlock(l->context, key); s->output_enabled = false;
		s->io.unlock(s->io.context); return false;
	}
	{
		bool nonzero = false;
		for (size_t i = 0U; i < VRES13_DISPLAY_FRAME_BYTES; ++i)
			nonzero = nonzero || token.frame[i] != 0U;
		if (nonzero) inc(&s->diagnostics.nonzero_write_successes);
		else inc(&s->diagnostics.zero_active_write_successes);
	}
	s->zero_required = true;
	if (!s->output_enabled) {
		inc(&s->diagnostics.restarts); inc(&s->diagnostics.recoveries);
	}
	s->output_enabled = true; inc(&s->diagnostics.updates);
	s->diagnostics.active_epoch = token.sync_epoch;
	s->diagnostics.phase_q16 = phase;
	s->diagnostics.direction = phase < UINT16_C(32768) ?
		VRES13_QEB_EVENT_POS_TO_NEG : VRES13_QEB_EVENT_NEG_TO_POS;
	s->io.unlock(s->io.context); return true;
}

void vres13_active_scheduler_get_diagnostics(struct vres13_active_scheduler *s,
	struct vres13_active_diagnostics *out)
{
	if (s == NULL || out == NULL) return;
	s->io.lock(s->io.context); *out = s->diagnostics;
	s->io.unlock(s->io.context);
}

bool vres13_active_diagnostics_changed(
	const struct vres13_active_diagnostics *previous,
	const struct vres13_active_diagnostics *current)
{
	if (previous == NULL || current == NULL) return false;
	/* Phase, sensor age and timing extrema are payload, not report triggers.
	 * This prevents an inactive display from producing periodic reports merely
	 * because a 1 ms timing sample changed. */
	return previous->updates != current->updates ||
		previous->nonzero_write_successes != current->nonzero_write_successes ||
		previous->zero_active_write_successes != current->zero_active_write_successes ||
		previous->zero_write_successes != current->zero_write_successes ||
		previous->driver_failures != current->driver_failures ||
		previous->begin_failures != current->begin_failures ||
		previous->begin_not_ready != current->begin_not_ready ||
		previous->begin_faults != current->begin_faults ||
		previous->completion_failures != current->completion_failures ||
		previous->deadline_misses != current->deadline_misses ||
		previous->skipped_ticks != current->skipped_ticks ||
		previous->stale_disables != current->stale_disables ||
		previous->stale_after_wrong_direction != current->stale_after_wrong_direction ||
		previous->accepted_observations != current->accepted_observations ||
		previous->rejected_observations != current->rejected_observations ||
		previous->wrong_direction_rejections != current->wrong_direction_rejections ||
		previous->faults != current->faults ||
		previous->recoveries != current->recoveries ||
		previous->stops != current->stops ||
		previous->restarts != current->restarts ||
		previous->active_epoch != current->active_epoch;
}
