#include "vres13_qualified_event_boundary.h"

#include <limits.h>
#include <stddef.h>
#include <string.h>

static bool policy_valid(const struct vres13_qeb_policy *p)
{
	return p != NULL && p->qualifier_policy_id != 0U;
}

static bool policy_equal(const struct vres13_qeb_policy *a,
			 const struct vres13_qeb_policy *b)
{
	return a->qualifier_policy_id == b->qualifier_policy_id &&
		a->observation_age_enabled == b->observation_age_enabled &&
		a->max_observation_age_us == b->max_observation_age_us &&
		a->boundary_age_enabled == b->boundary_age_enabled &&
		a->max_boundary_age_us == b->max_boundary_age_us;
}

static void clear_authorization(struct vres13_qeb *q)
{
	q->partial_count = 0U;
	if (q->record_present) {
		q->record_present = false;
		q->last_record_consumed = false;
		if (q->diagnostics.records_invalidated != UINT32_MAX) {
			q->diagnostics.records_invalidated++;
		} else {
			q->diagnostics.exhausted = true;
		}
	}
}

static enum vres13_qeb_reason note(struct vres13_qeb *q,
				   enum vres13_qeb_reason reason)
{
	if (reason <= VRES13_QEB_REASON_NONE || reason >= VRES13_QEB_REASON_COUNT) {
		reason = VRES13_QEB_REASON_BAD_ARGUMENT;
	}
	if (q->diagnostics.reason[reason] == UINT32_MAX) {
		q->diagnostics.exhausted = true;
		clear_authorization(q);
		return VRES13_QEB_REASON_DIAGNOSTIC_EXHAUSTED;
	}
	q->diagnostics.reason[reason]++;
	return reason;
}

static enum vres13_qeb_reason invalidate(struct vres13_qeb *q,
					 enum vres13_qeb_reason reason)
{
	clear_authorization(q);
	return note(q, reason);
}

static bool increment(uint32_t *value, struct vres13_qeb *q)
{
	if (*value == UINT32_MAX) {
		q->diagnostics.exhausted = true;
		clear_authorization(q);
		return false;
	}
	(*value)++;
	return true;
}

static bool event_fact_equal(const struct vres13_qeb_event_fact *a,
			     const struct vres13_qeb_event_fact *b)
{
	return a->sample_sequence == b->sample_sequence &&
		a->event_sequence == b->event_sequence &&
		a->sample_t_us == b->sample_t_us && a->direction == b->direction &&
		a->interval_status == b->interval_status;
}

static bool record_equal(const struct vres13_qeb_record *a,
			 const struct vres13_qeb_record *b)
{
	size_t i;

	if (a->runtime_instance_id != b->runtime_instance_id ||
	    a->boundary_sequence != b->boundary_sequence ||
	    a->sync_epoch != b->sync_epoch ||
	    a->endpoint_direction != b->endpoint_direction ||
	    a->closing_full_period_us != b->closing_full_period_us ||
	    a->closing_period_quality != b->closing_period_quality ||
	    a->created_at_monotonic_us != b->created_at_monotonic_us ||
	    !policy_equal(&a->policy, &b->policy)) {
		return false;
	}
	for (i = 0U; i < 3U; i++) {
		if (!event_fact_equal(&a->e[i], &b->e[i])) {
			return false;
		}
	}
	return true;
}

static bool enum_values_valid(const struct vres13_qeb_observation *o)
{
	return (o->event == VRES13_QEB_EVENT_NONE ||
		o->event == VRES13_QEB_EVENT_POS_TO_NEG ||
		o->event == VRES13_QEB_EVENT_NEG_TO_POS) &&
		(o->interval_status >= VRES13_QEB_INTERVAL_TOO_LONG &&
		 o->interval_status <= VRES13_QEB_INTERVAL_VALID) &&
		(o->period_quality == VRES13_QEB_PERIOD_NONE ||
		 o->period_quality == VRES13_QEB_PERIOD_CLEAN ||
		 o->period_quality == VRES13_QEB_PERIOD_MULTI_SPAN) &&
		(o->sync_state == VRES13_QEB_SYNC_LOST ||
		 o->sync_state == VRES13_QEB_SYNC_OK) &&
		(o->sync_transition == VRES13_QEB_SYNC_NONE ||
		 o->sync_transition == VRES13_QEB_SYNC_TO_OK ||
		 o->sync_transition == VRES13_QEB_SYNC_TO_LOST);
}

static enum vres13_qeb_reason structural_reason(
		const struct vres13_qeb_observation *o)
{
	if (!enum_values_valid(o)) {
		return VRES13_QEB_REASON_MALFORMED_ENUM;
	}
	if (o->event == VRES13_QEB_EVENT_NONE) {
		if (o->interval_status != VRES13_QEB_INTERVAL_NONE ||
		    o->event_sequence != 0U) {
			return VRES13_QEB_REASON_MALFORMED_PAIR;
		}
		if (o->full_period_us != 0U ||
		    o->period_quality != VRES13_QEB_PERIOD_NONE) {
			return VRES13_QEB_REASON_MALFORMED_PERIOD;
		}
		return VRES13_QEB_REASON_NONE;
	}
	if (o->event_sequence == 0U ||
	    o->interval_status == VRES13_QEB_INTERVAL_NONE) {
		return VRES13_QEB_REASON_MALFORMED_PAIR;
	}
	if (o->interval_status != VRES13_QEB_INTERVAL_VALID) {
		if (o->full_period_us != 0U ||
		    o->period_quality != VRES13_QEB_PERIOD_NONE) {
			return VRES13_QEB_REASON_MALFORMED_PERIOD;
		}
	} else if (o->period_quality == VRES13_QEB_PERIOD_CLEAN ||
		   o->period_quality == VRES13_QEB_PERIOD_MULTI_SPAN) {
		if (o->full_period_us == 0U) {
			return VRES13_QEB_REASON_MALFORMED_PERIOD;
		}
	} else if (o->full_period_us != 0U) {
		return VRES13_QEB_REASON_MALFORMED_PERIOD;
	}
	return VRES13_QEB_REASON_NONE;
}

bool vres13_qeb_init(struct vres13_qeb *q, uint64_t instance, uint32_t epoch)
{
	if (q == NULL) {
		return false;
	}
	memset(q, 0, sizeof(*q));
	if (instance == 0U || epoch == 0U) {
		return false;
	}
	q->runtime_instance_id = instance;
	q->current_epoch = epoch;
	return true;
}

static enum vres13_qeb_reason apply_policy(struct vres13_qeb *q,
					   const struct vres13_qeb_policy *p)
{
	if (!policy_valid(p)) {
		return invalidate(q, VRES13_QEB_REASON_POLICY_INVALID);
	}
	if (!q->policy_established) {
		q->policy = *p;
		q->policy_established = true;
		return VRES13_QEB_REASON_NONE;
	}
	if (!policy_equal(&q->policy, p)) {
		clear_authorization(q);
		q->policy = *p;
		return note(q, VRES13_QEB_REASON_POLICY_CHANGED);
	}
	return VRES13_QEB_REASON_NONE;
}

static enum vres13_qeb_reason check_sync(struct vres13_qeb *q,
				 const struct vres13_qeb_observation *o)
{
	if (o->sync_transition == VRES13_QEB_SYNC_TO_LOST) {
		if (!q->sync_ok || o->sync_state != VRES13_QEB_SYNC_LOST) {
			return invalidate(q, VRES13_QEB_REASON_SYNC_TRANSITION);
		}
		if (q->current_epoch == UINT32_MAX) {
			q->epoch_exhausted = true;
			return invalidate(q, VRES13_QEB_REASON_EPOCH_EXHAUSTED);
		}
		if (o->sync_epoch != q->current_epoch + 1U) {
			return invalidate(q, VRES13_QEB_REASON_EPOCH_SEQUENCE);
		}
		q->current_epoch = o->sync_epoch; /* Caller issued; never increment here. */
		q->sync_ok = false;
		if (!increment(&q->diagnostics.sync_losses, q)) {
			return note(q, VRES13_QEB_REASON_DIAGNOSTIC_EXHAUSTED);
		}
		return invalidate(q, VRES13_QEB_REASON_SYNC_LOSS);
	}
	if (o->sync_epoch != q->current_epoch) {
		return invalidate(q, VRES13_QEB_REASON_EPOCH_MISMATCH);
	}
	if (o->sync_transition == VRES13_QEB_SYNC_TO_OK) {
		if (q->sync_ok || o->sync_state != VRES13_QEB_SYNC_OK) {
			return invalidate(q, VRES13_QEB_REASON_SYNC_TRANSITION);
		}
		q->sync_ok = true;
		if (!increment(&q->diagnostics.sync_reacquisitions, q)) {
			return note(q, VRES13_QEB_REASON_DIAGNOSTIC_EXHAUSTED);
		}
		clear_authorization(q);
		return VRES13_QEB_REASON_ACQUISITION_EVENT;
	}
	if ((o->sync_state == VRES13_QEB_SYNC_OK) != q->sync_ok) {
		return invalidate(q, VRES13_QEB_REASON_SYNC_TRANSITION);
	}
	if (!q->sync_ok) {
		return invalidate(q, VRES13_QEB_REASON_SYNC_NOT_OK);
	}
	return VRES13_QEB_REASON_NONE;
}

enum vres13_qeb_reason vres13_qeb_observe(struct vres13_qeb *q,
		const struct vres13_qeb_observation *o,
		const struct vres13_qeb_policy *p, uint64_t now)
{
	enum vres13_qeb_reason reason;
	struct vres13_qeb_event_fact fact;
	uint64_t period;

	if (q == NULL || o == NULL || p == NULL) {
		return VRES13_QEB_REASON_BAD_ARGUMENT;
	}
	if (q->diagnostics.exhausted) {
		clear_authorization(q);
		return VRES13_QEB_REASON_DIAGNOSTIC_EXHAUSTED;
	}
	reason = apply_policy(q, p);
	if (reason != VRES13_QEB_REASON_NONE &&
	    reason != VRES13_QEB_REASON_POLICY_CHANGED) {
		return reason;
	}
	if (o->runtime_instance_id == 0U) {
		return invalidate(q, VRES13_QEB_REASON_INSTANCE_ZERO);
	}
	if (o->runtime_instance_id != q->runtime_instance_id) {
		return invalidate(q, VRES13_QEB_REASON_INSTANCE_MISMATCH);
	}
	if (o->sync_epoch == 0U) {
		return invalidate(q, VRES13_QEB_REASON_EPOCH_ZERO);
	}
	if (o->sync_transition != VRES13_QEB_SYNC_TO_LOST &&
	    o->sync_epoch != q->current_epoch) {
		return invalidate(q, VRES13_QEB_REASON_EPOCH_MISMATCH);
	}
	if (o->sample_sequence == 0U) {
		return invalidate(q, VRES13_QEB_REASON_SAMPLE_ZERO);
	}
	if (q->sample_exhausted ||
	    (q->sample_established && q->last_sample_sequence == UINT32_MAX)) {
		q->sample_exhausted = true;
		return invalidate(q, VRES13_QEB_REASON_SAMPLE_EXHAUSTED);
	}
	if ((!q->sample_established && o->sample_sequence != 1U) ||
	    (q->sample_established &&
	     o->sample_sequence != q->last_sample_sequence + 1U)) {
		return invalidate(q, VRES13_QEB_REASON_SAMPLE_SEQUENCE);
	}
	if (o->sample_t_us == 0U) {
		return invalidate(q, VRES13_QEB_REASON_TIMESTAMP_ZERO);
	}
	if (q->sample_established && o->sample_t_us <= q->last_sample_t_us) {
		return invalidate(q, VRES13_QEB_REASON_TIMESTAMP_ORDER);
	}
	if (now < o->sample_t_us) {
		return invalidate(q, VRES13_QEB_REASON_FUTURE_OBSERVATION);
	}
	if (p->observation_age_enabled &&
	    now - o->sample_t_us > p->max_observation_age_us) {
		reason = structural_reason(o);
		if (reason != VRES13_QEB_REASON_NONE)
			return invalidate(q, reason);
		if (o->event != VRES13_QEB_EVENT_NONE &&
		    ((!q->event_established && o->event_sequence != 1U) ||
		     (q->event_established &&
		      (q->last_event_sequence == UINT32_MAX ||
		       o->event_sequence != q->last_event_sequence + 1U))))
			return invalidate(q, q->last_event_sequence == UINT32_MAX ?
				VRES13_QEB_REASON_EVENT_EXHAUSTED :
				VRES13_QEB_REASON_EVENT_SEQUENCE);
		/* Consume the sequence of a well-ordered but late sample.  It remains
		 * unauthorizing, while the next genuine acquisition sample can recover
		 * instead of being rejected forever as a sequence gap. */
		q->last_sample_sequence = o->sample_sequence;
		q->last_sample_t_us = o->sample_t_us;
		q->sample_established = true;
		if (!increment(&q->diagnostics.samples_accepted, q)) {
			return note(q, VRES13_QEB_REASON_DIAGNOSTIC_EXHAUSTED);
		}
		if (o->event != VRES13_QEB_EVENT_NONE) {
			q->last_event_sequence = o->event_sequence;
			q->event_established = true;
			if (!increment(&q->diagnostics.events_accepted, q))
				return note(q, VRES13_QEB_REASON_DIAGNOSTIC_EXHAUSTED);
		}
		/* Lifecycle facts must not be dropped merely because delivery was
		 * late.  In particular the sensor adapter has already issued the new
		 * epoch before TO_LOST is delivered.  Apply only the checked sync
		 * transition, then invalidate below: expired evidence can never open
		 * or complete a boundary.  A late TO_OK similarly repairs QEB's sync
		 * mirror, but publication still requires a later fresh observation.
		 */
		if (!o->stop && !o->timeout && !o->sensor_failure &&
		    o->sync_transition != VRES13_QEB_SYNC_NONE) {
			reason = check_sync(q, o);
			if (reason != VRES13_QEB_REASON_NONE &&
			    reason != VRES13_QEB_REASON_SYNC_LOSS &&
			    reason != VRES13_QEB_REASON_ACQUISITION_EVENT)
				return reason;
		}
		return invalidate(q, VRES13_QEB_REASON_OBSERVATION_EXPIRED);
	}
	/* A well-ordered immutable sample is consumed even when its event tuple is
	 * malformed.  This prevents a rejected sample number from being replayed.
	 */
	q->last_sample_sequence = o->sample_sequence;
	q->last_sample_t_us = o->sample_t_us;
	q->sample_established = true;
	if (!increment(&q->diagnostics.samples_accepted, q)) {
		return note(q, VRES13_QEB_REASON_DIAGNOSTIC_EXHAUSTED);
	}
	reason = structural_reason(o);
	if (reason != VRES13_QEB_REASON_NONE) {
		return invalidate(q, reason);
	}
	if (o->event != VRES13_QEB_EVENT_NONE) {
		if (q->event_exhausted ||
		    (q->event_established && q->last_event_sequence == UINT32_MAX)) {
			q->event_exhausted = true;
			return invalidate(q, VRES13_QEB_REASON_EVENT_EXHAUSTED);
		}
		if ((!q->event_established && o->event_sequence != 1U) ||
		    (q->event_established &&
		     o->event_sequence != q->last_event_sequence + 1U)) {
			return invalidate(q, VRES13_QEB_REASON_EVENT_SEQUENCE);
		}
	}
	if (o->event != VRES13_QEB_EVENT_NONE) {
		q->last_event_sequence = o->event_sequence;
		q->event_established = true;
		if (!increment(&q->diagnostics.events_accepted, q)) {
			return note(q, VRES13_QEB_REASON_DIAGNOSTIC_EXHAUSTED);
		}
	}
	if (o->stop) {
		return invalidate(q, VRES13_QEB_REASON_STOP);
	}
	if (o->timeout) {
		return invalidate(q, VRES13_QEB_REASON_TIMEOUT);
	}
	if (o->sensor_failure) {
		return invalidate(q, VRES13_QEB_REASON_SENSOR_FAILURE);
	}
	reason = check_sync(q, o);
	if (reason != VRES13_QEB_REASON_NONE) {
		if (reason == VRES13_QEB_REASON_SYNC_LOSS &&
		    o->interval_status == VRES13_QEB_INTERVAL_TOO_LONG) {
			return note(q, VRES13_QEB_REASON_INTERVAL_TOO_LONG);
		}
		return reason;
	}
	if (o->event == VRES13_QEB_EVENT_NONE) {
		return VRES13_QEB_REASON_NONE;
	}
	if (o->interval_status == VRES13_QEB_INTERVAL_FIRST) {
		return invalidate(q, VRES13_QEB_REASON_INTERVAL_FIRST);
	}
	if (o->interval_status == VRES13_QEB_INTERVAL_TOO_SHORT) {
		return invalidate(q, VRES13_QEB_REASON_INTERVAL_TOO_SHORT);
	}
	if (o->interval_status == VRES13_QEB_INTERVAL_TOO_LONG) {
		/* TOO_LONG is lifecycle loss and must arrive with the caller-issued
		 * checked epoch transition handled above.
		 */
		return invalidate(q, VRES13_QEB_REASON_SYNC_TRANSITION);
	}
	if (o->period_quality == VRES13_QEB_PERIOD_MULTI_SPAN) {
		return invalidate(q, VRES13_QEB_REASON_PERIOD_MULTI_SPAN);
	}
	fact.sample_sequence = o->sample_sequence;
	fact.event_sequence = o->event_sequence;
	fact.sample_t_us = o->sample_t_us;
	fact.direction = o->event;
	fact.interval_status = o->interval_status;
	if (q->partial_count == 0U) {
		if (o->event != VRES13_QEB_EVENT_POS_TO_NEG) {
			return invalidate(q, VRES13_QEB_REASON_WRONG_DIRECTION);
		}
		q->partial[0] = fact;
		q->partial_count = 1U;
		if (!increment(&q->diagnostics.spans_opened, q)) {
			return note(q, VRES13_QEB_REASON_DIAGNOSTIC_EXHAUSTED);
		}
		return VRES13_QEB_REASON_NONE;
	}
	if (q->partial_count == 1U) {
		if (o->event != VRES13_QEB_EVENT_NEG_TO_POS) {
			return invalidate(q, VRES13_QEB_REASON_WRONG_DIRECTION);
		}
		q->partial[1] = fact;
		q->partial_count = 2U;
		return VRES13_QEB_REASON_NONE;
	}
	if (o->event != VRES13_QEB_EVENT_POS_TO_NEG) {
		return invalidate(q, VRES13_QEB_REASON_WRONG_DIRECTION);
	}
	if (o->full_period_us == 0U || o->period_quality != VRES13_QEB_PERIOD_CLEAN) {
		return invalidate(q, VRES13_QEB_REASON_PERIOD_ZERO);
	}
	if (o->sample_t_us <= q->partial[0].sample_t_us) {
		return invalidate(q, VRES13_QEB_REASON_TIMESTAMP_ORDER);
	}
	period = o->sample_t_us - q->partial[0].sample_t_us;
	if (period > UINT32_MAX) {
		return invalidate(q, VRES13_QEB_REASON_PERIOD_RANGE);
	}
	if ((uint32_t)period != o->full_period_us) {
		return invalidate(q, VRES13_QEB_REASON_PERIOD_MISMATCH);
	}
	if (q->boundary_exhausted || q->last_boundary_sequence == UINT32_MAX) {
		q->boundary_exhausted = true;
		return invalidate(q, VRES13_QEB_REASON_BOUNDARY_EXHAUSTED);
	}
	if (q->record_present) {
		if (!increment(&q->diagnostics.boundaries_superseded, q)) {
			return note(q, VRES13_QEB_REASON_DIAGNOSTIC_EXHAUSTED);
		}
	}
	q->partial[2] = fact;
	q->last_boundary_sequence++;
	memset(&q->record, 0, sizeof(q->record));
	q->record.runtime_instance_id = q->runtime_instance_id;
	q->record.boundary_sequence = q->last_boundary_sequence;
	q->record.sync_epoch = q->current_epoch;
	q->record.endpoint_direction = VRES13_QEB_EVENT_POS_TO_NEG;
	memcpy(q->record.e, q->partial, sizeof(q->partial));
	q->record.closing_full_period_us = o->full_period_us;
	q->record.closing_period_quality = VRES13_QEB_PERIOD_CLEAN;
	q->record.created_at_monotonic_us = now;
	q->record.policy = *p;
	q->record_present = true;
	q->last_record_consumed = false;
	q->partial_count = 0U;
	if (!increment(&q->diagnostics.spans_completed, q) ||
	    !increment(&q->diagnostics.boundaries_created, q)) {
		return note(q, VRES13_QEB_REASON_DIAGNOSTIC_EXHAUSTED);
	}
	return VRES13_QEB_REASON_NONE;
}

static enum vres13_qeb_reason validate_record(struct vres13_qeb *q,
		const struct vres13_qeb_policy *p, uint64_t now)
{
	enum vres13_qeb_reason reason = apply_policy(q, p);

	if (reason != VRES13_QEB_REASON_NONE) {
		return reason;
	}
	if (!q->record_present) {
		return note(q, q->last_record_consumed ?
			VRES13_QEB_REASON_ALREADY_CONSUMED : VRES13_QEB_REASON_NO_RECORD);
	}
	if (now < q->record.created_at_monotonic_us) {
		return invalidate(q, VRES13_QEB_REASON_TOKEN_STALE);
	}
	if (p->boundary_age_enabled &&
	    now - q->record.created_at_monotonic_us > p->max_boundary_age_us) {
		return invalidate(q, VRES13_QEB_REASON_RECORD_EXPIRED);
	}
	if (!q->sync_ok || q->record.sync_epoch != q->current_epoch) {
		return invalidate(q, VRES13_QEB_REASON_TOKEN_EPOCH);
	}
	return VRES13_QEB_REASON_NONE;
}

enum vres13_qeb_reason vres13_qeb_snapshot(struct vres13_qeb *q,
		const struct vres13_qeb_policy *p, uint64_t now,
		struct vres13_qeb_record *out)
{
	enum vres13_qeb_reason reason;

	if (q == NULL || p == NULL || out == NULL) {
		return VRES13_QEB_REASON_BAD_ARGUMENT;
	}
	reason = validate_record(q, p, now);
	if (reason == VRES13_QEB_REASON_NONE) {
		*out = q->record;
	}
	return reason;
}

enum vres13_qeb_reason vres13_qeb_consume(struct vres13_qeb *q,
		const struct vres13_qeb_record *token,
		const struct vres13_qeb_policy *p, uint64_t now)
{
	enum vres13_qeb_reason reason;

	if (q == NULL || token == NULL || p == NULL) {
		return VRES13_QEB_REASON_BAD_ARGUMENT;
	}
	if (token->runtime_instance_id != q->runtime_instance_id) {
		return note(q, VRES13_QEB_REASON_TOKEN_INSTANCE);
	}
	if (token->sync_epoch != q->current_epoch) {
		return note(q, VRES13_QEB_REASON_TOKEN_EPOCH);
	}
	reason = validate_record(q, p, now);
	if (reason != VRES13_QEB_REASON_NONE) {
		return reason;
	}
	if (token->boundary_sequence != q->record.boundary_sequence) {
		return note(q, VRES13_QEB_REASON_TOKEN_STALE);
	}
	if (!record_equal(token, &q->record)) {
		return note(q, VRES13_QEB_REASON_TOKEN_MUTATED);
	}
	q->record_present = false;
	q->last_record_consumed = true;
	if (!increment(&q->diagnostics.boundaries_consumed, q)) {
		return note(q, VRES13_QEB_REASON_DIAGNOSTIC_EXHAUSTED);
	}
	return VRES13_QEB_REASON_NONE;
}

enum vres13_qeb_reason vres13_qeb_invalidate(struct vres13_qeb *q,
		enum vres13_qeb_reason reason)
{
	if (q == NULL) {
		return VRES13_QEB_REASON_BAD_ARGUMENT;
	}
	if (reason == VRES13_QEB_REASON_NONE) {
		reason = VRES13_QEB_REASON_EXPLICIT_INVALIDATION;
	}
	return invalidate(q, reason);
}

bool vres13_qeb_has_record(const struct vres13_qeb *q)
{
	return q != NULL && q->record_present;
}

bool vres13_qeb_record_preflight_locked(const struct vres13_qeb *q,
	const struct vres13_qeb_record *r, const struct vres13_qeb_policy *p,
	uint64_t now)
{
	if (q == NULL || r == NULL || p == NULL || !q->record_present ||
	    q->last_record_consumed || !q->sync_ok || q->diagnostics.exhausted ||
	    !policy_equal(&q->policy, p) || !policy_equal(&r->policy, p) ||
	    !record_equal(&q->record, r) || now < r->created_at_monotonic_us ||
	    (p->boundary_age_enabled &&
	     now - r->created_at_monotonic_us > p->max_boundary_age_us) ||
	    r->runtime_instance_id != q->runtime_instance_id ||
	    r->sync_epoch == 0U || r->sync_epoch != q->current_epoch ||
	    q->diagnostics.boundaries_consumed == UINT32_MAX) {
		return false;
	}
	return true;
}

void vres13_qeb_record_commit_consume_locked(struct vres13_qeb *q)
{
	q->record_present = false;
	q->last_record_consumed = true;
	++q->diagnostics.boundaries_consumed;
}

const char *vres13_qeb_reason_string(enum vres13_qeb_reason reason)
{
	static const char *const names[VRES13_QEB_REASON_COUNT] = {
		"none", "bad_argument", "policy_invalid", "policy_changed",
		"instance_zero", "instance_mismatch", "epoch_zero", "epoch_mismatch",
		"epoch_sequence", "epoch_exhausted", "sample_zero", "sample_sequence",
		"sample_exhausted", "event_sequence", "event_exhausted", "timestamp_zero",
		"timestamp_order", "future_observation", "observation_expired",
		"malformed_enum", "malformed_pair", "malformed_period", "sync_transition",
		"sync_not_ok", "acquisition_event", "sync_loss", "stop", "timeout",
		"sensor_failure", "interval_first", "interval_too_short",
		"interval_too_long", "period_multi_span", "wrong_direction", "period_zero",
		"period_mismatch", "period_range", "boundary_exhausted", "no_record",
		"record_expired", "token_instance", "token_epoch", "token_stale",
		"token_mutated", "already_consumed", "diagnostic_exhausted",
		"explicit_invalidation"
	};

	if (reason < VRES13_QEB_REASON_NONE || reason >= VRES13_QEB_REASON_COUNT) {
		return "unknown";
	}
	return names[reason];
}
