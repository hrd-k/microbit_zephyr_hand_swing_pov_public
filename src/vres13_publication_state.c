#include "vres13_publication_state.h"

#include <limits.h>
#include <string.h>

static bool policy_equal(const struct vres13_qeb_policy *a,
			 const struct vres13_qeb_policy *b)
{
	return a->qualifier_policy_id == b->qualifier_policy_id &&
		a->observation_age_enabled == b->observation_age_enabled &&
		a->max_observation_age_us == b->max_observation_age_us &&
		a->boundary_age_enabled == b->boundary_age_enabled &&
		a->max_boundary_age_us == b->max_boundary_age_us;
}

static bool operation_token_equal(const struct vres13_dop_operation_token *a,
				  const struct vres13_dop_operation_token *b)
{
	return a->runtime_instance_id == b->runtime_instance_id &&
		vres13_identity_equal(&a->desired, &b->desired) &&
		a->request_generation == b->request_generation &&
		a->sync_epoch == b->sync_epoch &&
		a->operation_sequence == b->operation_sequence &&
		a->operation_class == b->operation_class &&
		a->authorization_eligible_at_begin ==
			b->authorization_eligible_at_begin &&
		memcmp(a->frame, b->frame, VRES13_DISPLAY_FRAME_BYTES) == 0;
}

static bool led_policy_ok(const struct vres13_identity *id);
static bool plan_metadata_matches(const struct vres13_plan_slot *slot);

static void active_output_fail_closed(struct vres13_publication_state *s)
{
	s->display.blank_record_valid = false;
	s->display.blank_record_consumed = false;
	s->display.in_flight_valid = false;
	s->display.failed_closed = true;
	s->blank_begin_valid = false;
	s->blank_policy_valid = false;
	s->reset_only_fault = true;
}

static bool active_output_eligible(const struct vres13_publication_state *s,
				   uint8_t *active_out)
{
	const struct vres13_ownership *o = &s->runtime.ownership;
	uint8_t active = VRES13_PLAN_SLOT_COUNT;
	unsigned int count = 0U;

	if (!s->running || !s->synchronized || s->reset_only_fault ||
	    !s->policy_valid || s->runtime_instance_id == 0U ||
	    s->runtime.failed_closed || s->display.failed_closed ||
	    s->display.sequence_exhausted || o->counter_exhausted ||
	    !s->active_valid || !s->display.desired_valid ||
	    !s->active_policy_valid || !policy_equal(&s->active_policy, &s->policy) ||
	    !s->display.sync_valid || s->display.stopped ||
	    s->display.in_flight_valid || s->display.blank_record_valid ||
	    s->blank_output_inhibited ||
	    s->qualifier.current_epoch == 0U ||
	    !vres13_ownership_metadata_invariants(o)) return false;
	for (uint8_t i = 0U; i < VRES13_PLAN_SLOT_COUNT; ++i) {
		if (o->slots[i].state == VRES13_SLOT_ACTIVE) {
			active = i;
			++count;
		}
	}
	if (count != 1U || active != s->active_index ||
	    !o->slots[active].validation_certified ||
	    !plan_metadata_matches(&o->slots[active]) ||
	    !led_policy_ok(&o->slots[active].identity) ||
	    s->active_audit.runtime_instance_id != s->runtime_instance_id ||
	    s->active_audit.qualifier_policy_id != s->policy.qualifier_policy_id ||
	    s->active_audit.sync_epoch != s->qualifier.current_epoch ||
	    s->active_audit.publication_sequence == 0U ||
	    s->active_audit.boundary_sequence == 0U ||
	    s->active_audit.blank_operation_sequence == 0U ||
	    s->active_audit.publication_sequence != s->diagnostics.successes ||
	    !vres13_identity_equal(&s->active_audit.identity,
		&o->slots[active].identity) ||
	    !vres13_identity_equal(&s->active_audit.identity,
		&s->display.desired) ||
	    s->active_audit.identity.sync_epoch != s->qualifier.current_epoch ||
	    s->display.runtime_instance_id != s->runtime_instance_id)
		return false;
	*active_out = active;
	return true;
}

enum vres13_dop_status vres13_publication_active_begin_locked(
	struct vres13_publication_state *s, uint16_t phase, uint16_t offset,
	struct vres13_dop_operation_token *out)
{
	struct vres13_dop_operation_token token;
	uint16_t channels;
	uint8_t active;

	if (s == NULL || out == NULL) return VRES13_DOP_ERR_ARGUMENT;
	if (!active_output_eligible(s, &active))
		return (s->reset_only_fault || s->runtime.failed_closed ||
			s->display.failed_closed || s->runtime.ownership.counter_exhausted) ?
			VRES13_DOP_ERR_FAULT : VRES13_DOP_ERR_STATE;
	if (s->display.last_operation_sequence == UINT32_MAX ||
	    s->diagnostics.active_operations_begun == UINT32_MAX) {
		s->diagnostics.exhausted = true;
		active_output_fail_closed(s);
		return VRES13_DOP_ERR_EXHAUSTED;
	}
	if (!vres13_lookup_q16_verified(
		&s->runtime.ownership.slots[active].plan, phase, offset, &channels)) {
		active_output_fail_closed(s);
		return VRES13_DOP_ERR_FAULT;
	}
	memset(&token, 0, sizeof(token));
	token.runtime_instance_id = s->runtime_instance_id;
	token.desired = s->active_audit.identity;
	token.request_generation = token.desired.request_generation;
	token.sync_epoch = token.desired.sync_epoch;
	token.operation_sequence = s->display.last_operation_sequence + 1U;
	token.operation_class = VRES13_DOP_OPERATION_ACTIVE;
	token.authorization_eligible_at_begin = true;
	vres13_channels_to_frame(channels, token.frame);
	vres13_dop_blank_invalidate_locked(&s->display);
	s->blank_policy_valid = false;
	s->display.last_operation_sequence = token.operation_sequence;
	s->display.in_flight = token;
	s->display.in_flight_valid = true;
	++s->diagnostics.active_operations_begun;
	*out = token;
	return VRES13_DOP_OK;
}

enum vres13_dop_status vres13_publication_active_complete_locked(
	struct vres13_publication_state *s,
	const struct vres13_dop_operation_token *token, int32_t result)
{
	enum vres13_dop_status status;
	uint8_t active;
	if (s == NULL || token == NULL) return VRES13_DOP_ERR_ARGUMENT;
	if (token->operation_class != VRES13_DOP_OPERATION_ACTIVE) {
		active_output_fail_closed(s);
		return VRES13_DOP_ERR_MISMATCH;
	}
	status = vres13_dop_complete_locked(&s->display, token, result);
	if (status != VRES13_DOP_OK) {
		active_output_fail_closed(s);
		return status;
	}
	if (!active_output_eligible(s, &active) || active != s->active_index ||
	    !vres13_identity_equal(&token->desired, &s->active_audit.identity) ||
	    s->diagnostics.active_operations_completed == UINT32_MAX) {
		active_output_fail_closed(s);
		return VRES13_DOP_ERR_STALE;
	}
	++s->diagnostics.active_operations_completed;
	return VRES13_DOP_OK;
}

static bool led_policy_ok(const struct vres13_identity *id)
{
	for (size_t i = 0U; i < VRES13_HEIGHT; ++i) {
		const struct vres13_led *a = &id->geometry.leds[i];
		const struct vres13_led *b = &vres13_default_geometry.leds[i];
		if (a->virtual_row != b->virtual_row ||
		    a->physical_row != b->physical_row ||
		    a->physical_column != b->physical_column ||
		    a->x_class != b->x_class) return false;
	}
	return true;
}

static bool plan_metadata_matches(const struct vres13_plan_slot *slot)
{
	return slot->validation_certified &&
		slot->plan.content_generation == slot->identity.content_generation &&
		slot->plan.geometry_generation == slot->identity.geometry_generation;
}

bool vres13_publication_init(struct vres13_publication_state *s,
	uint64_t instance, uint32_t epoch, const struct vres13_qeb_policy *policy,
	const struct vres13_lock_ops *lock)
{
	if (s == NULL || instance == 0U || epoch == 0U || policy == NULL ||
	    policy->qualifier_policy_id == 0U || lock == NULL ||
	    lock->lock == NULL || lock->unlock == NULL) return false;
	memset(s, 0, sizeof(*s));
	s->runtime_instance_id = instance;
	s->policy = *policy;
	s->policy_valid = true;
	s->policy_change_sequence = 1U;
	s->running = true;
	s->publication_mutation_enabled = true;
	vres13_runtime_init(&s->runtime, lock);
	if (!vres13_qeb_init(&s->qualifier, instance, epoch) ||
	    !vres13_dop_init(&s->display, instance)) return false;
	return true;
}

void vres13_publication_set_mutation_enabled_locked(
	struct vres13_publication_state *s, bool enabled)
{
	if (s != NULL) s->publication_mutation_enabled = enabled;
}

enum vres13_runtime_status vres13_publication_reacquire_sync(
	struct vres13_publication_state *s, uint32_t epoch)
{
	struct vres13_identity desired;
	enum vres13_runtime_status runtime_status;
	enum vres13_dop_status dop_status;
	vres13_lock_key_t key;
	bool identity_already_current;

	if (s == NULL || epoch == 0U || s->runtime.control_lock.lock == NULL)
		return VRES13_RUNTIME_REJECTED;
	key = s->runtime.control_lock.lock(s->runtime.control_lock.context);
	if (s->reset_only_fault || !s->running || !s->synchronized ||
	    s->qualifier.current_epoch != epoch || !s->runtime.mailbox_valid) {
		s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);
		return VRES13_RUNTIME_REJECTED;
	}
	/* The mailbox may name an unpublished Candidate.  Rebinding that identity
	 * would resume content that never became ACTIVE.  Rebinding active_audit
	 * instead can decrease request_generation and is therefore forbidden by
	 * runtime_submit()'s monotonic contract.  Reject this ambiguous case until
	 * a reviewed API can preserve both contracts without generation rollback.
	 */
	if (s->active_valid && !vres13_identity_equal(&s->runtime.mailbox,
		&s->active_audit.identity)) {
		s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);
		return VRES13_RUNTIME_REJECTED;
	}
	desired = s->runtime.mailbox;
	desired.sync_epoch = epoch;
	identity_already_current = vres13_identity_equal(&desired,
		&s->runtime.mailbox);
	s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);

	key = s->runtime.control_lock.lock(s->runtime.control_lock.context);
	dop_status = vres13_dop_set_desired_locked(&s->display, &desired);
	if (dop_status == VRES13_DOP_OK)
		dop_status = vres13_dop_set_sync_locked(&s->display, epoch);
	if (dop_status != VRES13_DOP_OK) {
		s->reset_only_fault = true;
		s->running = false;
		s->synchronized = false;
		vres13_dop_stop_locked(&s->display);
	}
	s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);
	if (dop_status != VRES13_DOP_OK) return VRES13_RUNTIME_REJECTED;
	runtime_status = identity_already_current ? VRES13_RUNTIME_OK :
		vres13_runtime_submit(&s->runtime, &desired);
	if (runtime_status != VRES13_RUNTIME_OK) {
		key = s->runtime.control_lock.lock(s->runtime.control_lock.context);
		s->reset_only_fault = true;
		s->running = false;
		s->synchronized = false;
		vres13_dop_stop_locked(&s->display);
		s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);
	}
	return runtime_status;
}

static bool certified_active_for_resume(const struct vres13_publication_state *s,
	const struct vres13_identity *expected)
{
	const struct vres13_ownership *o = &s->runtime.ownership;
	unsigned int active_count = 0U;
	uint8_t active = VRES13_PLAN_SLOT_COUNT;

	if (!s->active_valid || expected == NULL ||
	    !vres13_ownership_metadata_invariants(o)) return false;
	for (uint8_t i = 0U; i < VRES13_PLAN_SLOT_COUNT; ++i) {
		if (o->slots[i].state == VRES13_SLOT_ACTIVE) {
			active = i;
			++active_count;
		}
	}
	return active_count == 1U && active == s->active_index &&
		o->slots[active].validation_certified &&
		plan_metadata_matches(&o->slots[active]) &&
		led_policy_ok(&o->slots[active].identity) &&
		s->active_audit.runtime_instance_id == s->runtime_instance_id &&
		s->active_audit.qualifier_policy_id == s->policy.qualifier_policy_id &&
		s->active_audit.sync_epoch == s->active_audit.identity.sync_epoch &&
		s->active_audit.publication_sequence != 0U &&
		s->active_audit.publication_sequence == s->diagnostics.successes &&
		s->active_audit.boundary_sequence != 0U &&
		s->active_audit.blank_operation_sequence != 0U &&
		vres13_identity_equal(expected, &s->active_audit.identity) &&
		vres13_identity_equal(expected, &o->slots[active].identity);
}

static void inhibit_recovery_locked(struct vres13_publication_state *s)
{
	s->blank_output_inhibited = true;
	s->blank_begin_valid = false;
	s->blank_policy_valid = false;
	vres13_dop_blank_invalidate_locked(&s->display);
	(void)vres13_qeb_invalidate(&s->qualifier, VRES13_QEB_REASON_SYNC_LOSS);
}

static bool recovery_counter_capacity(const struct vres13_publication_state *s)
{
	return s->runtime.diagnostics.requests != UINT32_MAX &&
		s->runtime.diagnostics.coalesced != UINT32_MAX &&
		s->runtime.ownership.reservation_sequence != UINT32_MAX &&
		s->display.last_operation_sequence != UINT32_MAX &&
		s->diagnostics.successes != UINT32_MAX &&
		s->diagnostics.blank_authorizations_consumed != UINT32_MAX &&
		s->qualifier.last_boundary_sequence != UINT32_MAX &&
		s->qualifier.diagnostics.boundaries_consumed != UINT32_MAX &&
		s->policy_change_sequence != UINT32_MAX &&
		!s->diagnostics.exhausted && !s->qualifier.diagnostics.exhausted &&
		!s->qualifier.boundary_exhausted;
}

enum vres13_runtime_status vres13_publication_resume_active(
	struct vres13_publication_state *s,
	const struct vres13_identity *expected, uint32_t request_generation,
	uint32_t epoch, struct vres13_identity *out)
{
	struct vres13_identity replay;
	struct vres13_ownership *o;
	enum vres13_runtime_status status = VRES13_RUNTIME_REJECTED;
	enum vres13_dop_status dop_status;
	vres13_lock_key_t key;

	if (s == NULL || expected == NULL ||
	    s->runtime.control_lock.lock == NULL ||
	    s->runtime.control_lock.unlock == NULL) return VRES13_RUNTIME_REJECTED;
	key = s->runtime.control_lock.lock(s->runtime.control_lock.context);
	o = &s->runtime.ownership;
	/* Any attempted recovery remains physically inhibited, including a
	 * rejected one. No stale Blank or boundary survives the attempt. */
	inhibit_recovery_locked(s);
	if (s->reset_only_fault || !s->running || !s->synchronized ||
	    !s->qualifier.sync_ok || s->qualifier.current_epoch != epoch ||
	    !s->policy_valid || !s->active_policy_valid ||
	    !policy_equal(&s->active_policy, &s->policy) ||
	    s->runtime_instance_id == 0U || s->runtime.failed_closed ||
	    s->display.failed_closed || s->display.sequence_exhausted ||
	    o->counter_exhausted || !s->runtime.mailbox_valid ||
	    !s->display.candidate_desired_valid ||
	    !certified_active_for_resume(s, expected) ||
	    epoch <= expected->sync_epoch ||
	    epoch <= s->runtime.mailbox.sync_epoch ||
	    request_generation <= s->runtime.mailbox.request_generation ||
	    request_generation <= expected->request_generation) goto done;
	if (epoch == UINT32_MAX || request_generation == UINT32_MAX ||
	    !recovery_counter_capacity(s)) {
		s->runtime.failed_closed = true;
		s->reset_only_fault = true;
		s->running = false;
		s->synchronized = false;
		vres13_dop_stop_locked(&s->display);
		status = VRES13_RUNTIME_EXHAUSTED;
		goto done;
	}
	replay = s->active_audit.identity;
	replay.request_generation = request_generation;
	replay.sync_epoch = epoch;
	/* These prechecks make the following mutations a single nonfailing
	 * transaction. A compiling token is intentionally not released here: its
	 * immutable identity becomes stale and existing locked checks cancel it. */
	if (s->display.in_flight_valid &&
	    s->display.in_flight.operation_class == VRES13_DOP_OPERATION_ACTIVE)
		goto done;
	status = vres13_runtime_submit_replay_locked(&s->runtime, &replay);
	if (status != VRES13_RUNTIME_OK) {
		s->reset_only_fault = true;
		s->running = false;
		s->synchronized = false;
		vres13_dop_stop_locked(&s->display);
		goto done;
	}
	dop_status = vres13_dop_set_candidate_desired_locked(&s->display, &replay);
	if (dop_status == VRES13_DOP_OK)
		dop_status = vres13_dop_set_sync_locked(&s->display, epoch);
	if (dop_status != VRES13_DOP_OK) {
		/* Prevalidation should make this unreachable; never leave a partially
		 * authorized recovery if state corruption is detected. */
		s->runtime.failed_closed = true;
		s->reset_only_fault = true;
		s->running = false;
		s->synchronized = false;
		vres13_dop_stop_locked(&s->display);
		status = VRES13_RUNTIME_REJECTED;
		goto done;
	}
	if (out != NULL) *out = replay;
done:
	s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);
	return status;
}

enum vres13_runtime_status vres13_publication_submit_candidate(
	struct vres13_publication_state *s, const struct vres13_identity *candidate)
{
	enum vres13_runtime_status status;
	enum vres13_ownership_status ownership_status;
	enum vres13_dop_status dop_status;
	vres13_lock_key_t key;

	if (s == NULL || candidate == NULL ||
	    s->runtime.control_lock.lock == NULL ||
	    s->runtime.control_lock.unlock == NULL)
		return VRES13_RUNTIME_REJECTED;
	key = s->runtime.control_lock.lock(s->runtime.control_lock.context);
	if (s->reset_only_fault || !s->running || !s->synchronized ||
	    !s->qualifier.sync_ok || !s->policy_valid ||
	    candidate->sync_epoch != s->qualifier.current_epoch ||
	    s->runtime.failed_closed || s->display.failed_closed) {
		status = VRES13_RUNTIME_REJECTED;
		goto done;
	}
	/* Preflight every independently monotonic owner before the first mutation. */
	if ((s->runtime.mailbox_valid &&
	     candidate->request_generation <= s->runtime.mailbox.request_generation) ||
	    (s->runtime.ownership.desired_valid &&
	     candidate->request_generation <=
		s->runtime.ownership.desired.request_generation) ||
	    (s->display.candidate_desired_valid &&
	     candidate->request_generation <=
		s->display.candidate_desired.request_generation)) {
		status = VRES13_RUNTIME_REJECTED;
		goto done;
	}
	ownership_status = vres13_ownership_set_desired(&s->runtime.ownership,
		candidate);
	if (ownership_status != VRES13_OWNERSHIP_OK) {
		status = ownership_status == VRES13_OWNERSHIP_ERR_EXHAUSTED ?
			VRES13_RUNTIME_EXHAUSTED : VRES13_RUNTIME_REJECTED;
		goto fail_closed;
	}
	status = vres13_runtime_submit_locked(&s->runtime, candidate);
	if (status != VRES13_RUNTIME_OK)
		goto fail_closed;
	dop_status = vres13_dop_set_candidate_desired_locked(&s->display, candidate);
	if (dop_status == VRES13_DOP_OK)
		dop_status = vres13_dop_set_sync_locked(&s->display,
			candidate->sync_epoch);
	if (dop_status != VRES13_DOP_OK) {
		status = VRES13_RUNTIME_REJECTED;
		goto fail_closed;
	}
	goto done;
fail_closed:
	s->runtime.failed_closed = true;
	s->reset_only_fault = true;
	s->running = false;
	s->synchronized = false;
	vres13_dop_stop_locked(&s->display);
done:
	s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);
	return status;
}

static void bootstrap_fail_closed_locked(struct vres13_publication_state *s)
{
	s->runtime.failed_closed = true;
	s->reset_only_fault = true;
	s->running = false;
	s->synchronized = false;
	s->publication_mutation_enabled = false;
	vres13_dop_stop_locked(&s->display);
}

enum vres13_publication_bootstrap_status
vres13_publication_bootstrap_candidate(
	struct vres13_publication_state *s,
	const struct vres13_identity *logical, uint64_t runtime_instance_id,
	uint32_t accepted_epoch,
	struct vres13_identity *out)
{
	struct vres13_identity candidate;
	struct vres13_identity canonical;
	struct vres13_ownership *o;
	enum vres13_ownership_status ownership_status;
	enum vres13_runtime_status runtime_status;
	enum vres13_dop_status dop_status;
	enum vres13_publication_bootstrap_status result;
	vres13_lock_key_t key;
	uint32_t maximum = 0U;

	if (s == NULL || logical == NULL || out == NULL || accepted_epoch == 0U ||
	    s->runtime.control_lock.lock == NULL ||
	    s->runtime.control_lock.unlock == NULL)
		return VRES13_PUBLICATION_BOOTSTRAP_REJECTED;
	key = s->runtime.control_lock.lock(s->runtime.control_lock.context);
	o = &s->runtime.ownership;
	canonical = vres13_runtime_boot_identity();
	canonical.frame_or_step = 0U;
	canonical.frame_generation = 1U;
	canonical.request_generation = 0U;
	canonical.sync_epoch = 0U;
	if (s->reset_only_fault || s->runtime.failed_closed ||
	    s->display.failed_closed || s->display.sequence_exhausted ||
	    o->counter_exhausted || s->diagnostics.exhausted ||
	    !s->policy_valid || !s->publication_mutation_enabled ||
	    s->runtime_instance_id == 0U ||
	    runtime_instance_id != s->runtime_instance_id ||
	    !vres13_ownership_metadata_invariants(o) || s->active_valid ||
	    s->diagnostics.successes != 0U ||
	    !vres13_identity_equal(logical, &canonical)) {
		result = VRES13_PUBLICATION_BOOTSTRAP_REJECTED;
		goto done;
	}
	if (!s->running || !s->synchronized || !s->qualifier.sync_ok ||
	    s->qualifier.current_epoch != accepted_epoch) {
		result = VRES13_PUBLICATION_BOOTSTRAP_SYNC_CHANGED;
		goto done;
	}
	if (s->runtime.mailbox_valid)
		maximum = s->runtime.mailbox.request_generation;
	if (o->desired_valid && o->desired.request_generation > maximum)
		maximum = o->desired.request_generation;
	if (s->display.candidate_desired_valid &&
	    s->display.candidate_desired.request_generation > maximum)
		maximum = s->display.candidate_desired.request_generation;
	if (maximum >= UINT32_MAX - 1U || accepted_epoch == UINT32_MAX ||
	    s->runtime.diagnostics.requests == UINT32_MAX ||
	    (s->runtime.request_pending &&
	     s->runtime.diagnostics.coalesced == UINT32_MAX)) {
		bootstrap_fail_closed_locked(s);
		result = VRES13_PUBLICATION_BOOTSTRAP_EXHAUSTED;
		goto done;
	}
	candidate = *logical;
	candidate.request_generation = maximum + 1U;
	candidate.sync_epoch = accepted_epoch;
	ownership_status = vres13_ownership_set_desired(o, &candidate);
	if (ownership_status != VRES13_OWNERSHIP_OK) {
		bootstrap_fail_closed_locked(s);
		result = ownership_status == VRES13_OWNERSHIP_ERR_EXHAUSTED ?
			VRES13_PUBLICATION_BOOTSTRAP_EXHAUSTED :
			VRES13_PUBLICATION_BOOTSTRAP_REJECTED;
		goto done;
	}
	runtime_status = vres13_runtime_submit_locked(&s->runtime, &candidate);
	if (runtime_status != VRES13_RUNTIME_OK) {
		bootstrap_fail_closed_locked(s);
		result = runtime_status == VRES13_RUNTIME_EXHAUSTED ?
			VRES13_PUBLICATION_BOOTSTRAP_EXHAUSTED :
			VRES13_PUBLICATION_BOOTSTRAP_REJECTED;
		goto done;
	}
	dop_status = vres13_dop_set_candidate_desired_locked(&s->display,
		&candidate);
	if (dop_status == VRES13_DOP_OK)
		dop_status = vres13_dop_set_sync_locked(&s->display, accepted_epoch);
	if (dop_status != VRES13_DOP_OK) {
		bootstrap_fail_closed_locked(s);
		result = VRES13_PUBLICATION_BOOTSTRAP_REJECTED;
		goto done;
	}
	*out = candidate;
	result = VRES13_PUBLICATION_BOOTSTRAP_OK;
done:
	s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);
	return result;
}

enum vres13_publication_bootstrap_status
vres13_publication_bootstrap_web2_candidate(
	struct vres13_publication_state *s,
	const struct vres13_identity *logical, uint32_t accepted_epoch,
	struct vres13_identity *out)
{
	struct vres13_identity candidate;
	struct vres13_ownership *o;
	enum vres13_ownership_status ownership_status;
	enum vres13_runtime_status runtime_status;
	enum vres13_dop_status dop_status;
	enum vres13_publication_bootstrap_status result;
	vres13_lock_key_t key;
	uint32_t maximum = 0U;

	if (s == NULL || logical == NULL || out == NULL || accepted_epoch == 0U ||
	    s->runtime.control_lock.lock == NULL ||
	    s->runtime.control_lock.unlock == NULL)
		return VRES13_PUBLICATION_BOOTSTRAP_REJECTED;
	key = s->runtime.control_lock.lock(s->runtime.control_lock.context);
	o = &s->runtime.ownership;
	/* Logical input cannot smuggle caller-selected physical authority. */
	if (logical->request_generation != 0U || logical->sync_epoch != 0U ||
	    s->reset_only_fault || s->runtime.failed_closed ||
	    s->display.failed_closed || s->display.sequence_exhausted ||
	    o->counter_exhausted || s->diagnostics.exhausted ||
	    !s->policy_valid || !s->publication_mutation_enabled ||
	    s->runtime_instance_id == 0U ||
	    !vres13_ownership_metadata_invariants(o) || s->runtime.mailbox_valid ||
	    s->active_valid || s->diagnostics.successes != 0U) {
		result = VRES13_PUBLICATION_BOOTSTRAP_REJECTED;
		goto done;
	}
	if (!s->running || !s->synchronized || !s->qualifier.sync_ok ||
	    s->qualifier.current_epoch != accepted_epoch) {
		result = VRES13_PUBLICATION_BOOTSTRAP_SYNC_CHANGED;
		goto done;
	}
	if (o->desired_valid)
		maximum = o->desired.request_generation;
	if (s->display.candidate_desired_valid &&
	    s->display.candidate_desired.request_generation > maximum)
		maximum = s->display.candidate_desired.request_generation;
	if (maximum >= UINT32_MAX - 1U || accepted_epoch == UINT32_MAX ||
	    s->runtime.diagnostics.requests == UINT32_MAX ||
	    (s->runtime.request_pending &&
	     s->runtime.diagnostics.coalesced == UINT32_MAX)) {
		bootstrap_fail_closed_locked(s);
		result = VRES13_PUBLICATION_BOOTSTRAP_EXHAUSTED;
		goto done;
	}
	candidate = *logical;
	candidate.request_generation = maximum + 1U;
	candidate.sync_epoch = accepted_epoch;
	ownership_status = vres13_ownership_set_desired(o, &candidate);
	if (ownership_status != VRES13_OWNERSHIP_OK) {
		bootstrap_fail_closed_locked(s);
		result = ownership_status == VRES13_OWNERSHIP_ERR_EXHAUSTED ?
			VRES13_PUBLICATION_BOOTSTRAP_EXHAUSTED :
			VRES13_PUBLICATION_BOOTSTRAP_REJECTED;
		goto done;
	}
	runtime_status = vres13_runtime_submit_locked(&s->runtime, &candidate);
	if (runtime_status != VRES13_RUNTIME_OK) {
		bootstrap_fail_closed_locked(s);
		result = runtime_status == VRES13_RUNTIME_EXHAUSTED ?
			VRES13_PUBLICATION_BOOTSTRAP_EXHAUSTED :
			VRES13_PUBLICATION_BOOTSTRAP_REJECTED;
		goto done;
	}
	dop_status = vres13_dop_set_candidate_desired_locked(&s->display,
		&candidate);
	if (dop_status == VRES13_DOP_OK)
		dop_status = vres13_dop_set_sync_locked(&s->display, accepted_epoch);
	if (dop_status != VRES13_DOP_OK) {
		bootstrap_fail_closed_locked(s);
		result = VRES13_PUBLICATION_BOOTSTRAP_REJECTED;
		goto done;
	}
	*out = candidate;
	result = VRES13_PUBLICATION_BOOTSTRAP_OK;
done:
	s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);
	return result;
}

void vres13_publication_fail_closed(struct vres13_publication_state *s)
{
	struct vres13_ownership *o;
	vres13_lock_key_t key;

	if (s == NULL || s->runtime.control_lock.lock == NULL ||
	    s->runtime.control_lock.unlock == NULL) return;
	key = s->runtime.control_lock.lock(s->runtime.control_lock.context);
	o = &s->runtime.ownership;
	/* Preserve the immutable ACTIVE bytes for audit, but revoke every path that
	 * could authorize output or publish the other slot. A COMPILING token is
	 * left structurally owned and made stale by desired_valid=false. */
	for (uint8_t i = 0U; i < VRES13_PLAN_SLOT_COUNT; ++i) {
		if (o->slots[i].state == VRES13_SLOT_STAGED_PENDING)
			o->slots[i].state = VRES13_SLOT_FREE;
	}
	o->desired_valid = false;
	s->runtime.mailbox_valid = false;
	s->runtime.request_pending = false;
	s->runtime.failed_closed = true;
	s->display.candidate_desired_valid = false;
	s->display.desired_valid = false;
	s->display.failed_closed = true;
	s->publication_mutation_enabled = false;
	s->reset_only_fault = true;
	s->running = false;
	s->synchronized = false;
	s->sync_recovery_pending = false;
	s->blank_output_inhibited = true;
	s->blank_begin_valid = false;
	s->blank_policy_valid = false;
	s->last_boundary_receipt_valid = false;
	vres13_dop_blank_invalidate_locked(&s->display);
	vres13_dop_stop_locked(&s->display);
	(void)vres13_qeb_invalidate(&s->qualifier,
		VRES13_QEB_REASON_SENSOR_FAILURE);
	s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);
}

void vres13_publication_get_controller_snapshot(
	struct vres13_publication_state *s,
	struct vres13_publication_controller_snapshot *out)
{
	vres13_lock_key_t key;

	if (out == NULL) return;
	memset(out, 0, sizeof(*out));
	if (s == NULL || s->runtime.control_lock.lock == NULL) return;
	key = s->runtime.control_lock.lock(s->runtime.control_lock.context);
	out->boundary = s->last_boundary_receipt;
	out->active = s->active_audit;
	out->mailbox = s->runtime.mailbox;
	out->boundary_valid = s->last_boundary_receipt_valid;
	out->active_valid = s->active_valid;
	out->mailbox_valid = s->runtime.mailbox_valid;
	out->running = s->running;
	out->synchronized = s->synchronized;
	out->sync_ok = s->qualifier.sync_ok;
	out->accepted_sync_epoch = s->qualifier.current_epoch;
	out->stop_sequence = s->stop_sequence;
	for (uint8_t i = 0U; i < VRES13_PLAN_SLOT_COUNT; ++i) {
		if (s->runtime.ownership.slots[i].state == VRES13_SLOT_STAGED_PENDING) {
			out->staged_candidate_valid = true;
			out->staged_candidate = s->runtime.ownership.slots[i].identity;
		}
	}
	if (s->display.blank_record_valid && s->blank_policy_valid) {
		out->blank_candidate_valid = true;
		out->blank_candidate = s->display.blank_record.operation.desired;
	}
	out->failed_closed = s->reset_only_fault || s->runtime.failed_closed ||
		s->display.failed_closed || s->diagnostics.exhausted;
	s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);
}

void vres13_publication_get_health_snapshot(
	struct vres13_publication_state *s,
	struct vres13_publication_health_snapshot *out)
{
	vres13_lock_key_t key;

	if (out == NULL) return;
	memset(out, 0, sizeof(*out));
	if (s == NULL || s->runtime.control_lock.lock == NULL) return;
	key = s->runtime.control_lock.lock(s->runtime.control_lock.context);
	out->accepted_sync_epoch = s->qualifier.current_epoch;
	if (s->runtime.mailbox_valid)
		out->mailbox_request = s->runtime.mailbox.request_generation;
	for (uint8_t i = 0U; i < VRES13_PLAN_SLOT_COUNT; ++i) {
		if (s->runtime.ownership.slots[i].state == VRES13_SLOT_STAGED_PENDING)
			out->staged_request =
				s->runtime.ownership.slots[i].identity.request_generation;
	}
	if (s->active_valid)
		out->active_request = s->active_audit.identity.request_generation;
	out->failed_closed = s->reset_only_fault || s->runtime.failed_closed ||
		s->display.failed_closed || s->diagnostics.exhausted;
	s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);
}

enum vres13_dop_status vres13_publication_blank_begin_locked(
	struct vres13_publication_state *s,
	const uint8_t frame[VRES13_DISPLAY_FRAME_BYTES],
	struct vres13_dop_operation_token *token_out)
{
	enum vres13_dop_status status;

	if (s == NULL || frame == NULL || token_out == NULL)
		return VRES13_DOP_ERR_ARGUMENT;
	if (!s->policy_valid || s->reset_only_fault)
		return VRES13_DOP_ERR_FAULT;
	status = vres13_dop_begin_locked(&s->display, frame, token_out);
	if (status != VRES13_DOP_OK)
		return status;
	s->blank_begin_token = *token_out;
	s->blank_begin_policy = s->policy;
	s->blank_begin_policy_change_sequence = s->policy_change_sequence;
	s->blank_begin_valid = true;
	return VRES13_DOP_OK;
}

enum vres13_dop_status vres13_publication_blank_complete_locked(
	struct vres13_publication_state *s,
	const struct vres13_dop_operation_token *token, int32_t result)
{
	enum vres13_dop_status status;
	bool begin_current;
	if (s == NULL) return VRES13_DOP_ERR_ARGUMENT;
	begin_current = token != NULL && s->blank_begin_valid &&
		operation_token_equal(&s->blank_begin_token, token) &&
		s->blank_begin_policy_change_sequence == s->policy_change_sequence &&
		policy_equal(&s->blank_begin_policy, &s->policy);
	status = vres13_dop_complete_locked(&s->display, token, result);
	s->blank_begin_valid = false;
	if (status == VRES13_DOP_OK && s->display.blank_record_valid &&
	    begin_current) {
		s->blank_policy = s->blank_begin_policy;
		s->blank_policy_valid = true;
		s->blank_output_inhibited = true;
	} else if (status == VRES13_DOP_OK && s->display.blank_record_valid) {
		vres13_dop_blank_invalidate_locked(&s->display);
		s->blank_policy_valid = false;
	} else if (!s->display.blank_record_valid) {
		s->blank_policy_valid = false;
	}
	return status;
}

void vres13_publication_set_policy_locked(struct vres13_publication_state *s,
	const struct vres13_qeb_policy *policy)
{
	if (s == NULL || policy == NULL) return;
	if (!s->policy_valid || !policy_equal(&s->policy, policy)) {
		vres13_dop_blank_invalidate_locked(&s->display);
		s->blank_policy_valid = false;
		s->active_policy_valid = false;
		(void)vres13_qeb_invalidate(&s->qualifier,
			VRES13_QEB_REASON_POLICY_CHANGED);
		if (s->policy_change_sequence == UINT32_MAX) {
			s->reset_only_fault = true;
			s->policy_valid = false;
			s->blank_begin_valid = false;
			return;
		}
		++s->policy_change_sequence;
	}
	s->policy = *policy;
	s->policy_valid = policy->qualifier_policy_id != 0U;
}

static enum vres13_publication_reason preflight(
	struct vres13_publication_state *s, const struct vres13_qeb_record *boundary,
	const struct vres13_dop_blank_record *blank, uint64_t now,
	uint8_t *staged_out, uint8_t *old_active_out)
{
	struct vres13_ownership *o = &s->runtime.ownership;
	uint8_t staged = VRES13_PLAN_SLOT_COUNT;
	uint8_t active = VRES13_PLAN_SLOT_COUNT;
	unsigned int staged_count = 0U, active_count = 0U;

	if (!vres13_ownership_metadata_invariants(o))
		return VRES13_PUBLICATION_RUNTIME;
	if (!s->running || !s->synchronized || s->reset_only_fault ||
	    s->runtime_instance_id == 0U || s->qualifier.current_epoch == 0U)
		return VRES13_PUBLICATION_RUNTIME;
	if (s->runtime.failed_closed || s->display.failed_closed ||
	    o->counter_exhausted) return VRES13_PUBLICATION_FAILED_CLOSED;
	if (!vres13_qeb_record_preflight_locked(&s->qualifier, boundary,
		&s->policy, now)) return VRES13_PUBLICATION_BOUNDARY;
	if (!s->blank_policy_valid || !policy_equal(&s->blank_policy, &s->policy) ||
	    !vres13_dop_blank_preflight_locked(&s->display, blank))
		return VRES13_PUBLICATION_BLANK;
	if (!s->runtime.mailbox_valid || !o->desired_valid ||
	    !vres13_identity_equal(&s->runtime.mailbox, &o->desired) ||
	    !vres13_identity_equal(&s->display.candidate_desired, &o->desired) ||
	    boundary->runtime_instance_id != s->runtime_instance_id ||
	    blank->operation.runtime_instance_id != s->runtime_instance_id ||
	    boundary->sync_epoch != o->desired.sync_epoch ||
	    s->display.candidate_desired.sync_epoch != s->qualifier.current_epoch)
		return VRES13_PUBLICATION_IDENTITY;
	for (uint8_t i = 0U; i < VRES13_PLAN_SLOT_COUNT; ++i) {
		if (o->slots[i].state == VRES13_SLOT_STAGED_PENDING) {
			staged = i; ++staged_count;
		} else if (o->slots[i].state == VRES13_SLOT_ACTIVE) {
			active = i; ++active_count;
		}
	}
	if (staged_count != 1U || staged == active || !o->compiler_owned ||
	    o->active_reservation_sequence != 0U ||
	    !vres13_identity_equal(&o->slots[staged].identity, &o->desired) ||
	    !vres13_identity_equal(&blank->operation.desired, &o->desired) ||
	    !plan_metadata_matches(&o->slots[staged]) ||
	    !led_policy_ok(&o->slots[staged].identity))
		return VRES13_PUBLICATION_STAGED;
	if ((active_count == 1U && (!s->active_valid || s->active_index != active ||
	     !plan_metadata_matches(&o->slots[active]) ||
	     !vres13_identity_equal(&s->active_audit.identity,
		&o->slots[active].identity) ||
	     s->active_audit.runtime_instance_id != s->runtime_instance_id)) ||
	    (active_count == 0U && s->active_valid))
		return VRES13_PUBLICATION_ACTIVE;
	if (active_count > 1U || s->diagnostics.successes == UINT32_MAX ||
	    s->diagnostics.blank_authorizations_consumed == UINT32_MAX ||
	    s->qualifier.diagnostics.boundaries_consumed == UINT32_MAX)
		return VRES13_PUBLICATION_COUNTER;
	*staged_out = staged;
	*old_active_out = active;
	return VRES13_PUBLICATION_NONE;
}

static void reject_opportunity(struct vres13_publication_state *s,
	enum vres13_publication_reason reason)
{
	s->qualifier.record_present = false;
	s->qualifier.last_record_consumed = true;
	vres13_dop_blank_invalidate_locked(&s->display);
	s->blank_policy_valid = false;
	if (reason >= VRES13_PUBLICATION_REASON_COUNT ||
	    s->diagnostics.rejected[reason] == UINT32_MAX) {
		s->diagnostics.exhausted = true;
		s->reset_only_fault = true;
		return;
	}
	++s->diagnostics.rejected[reason];
}

enum vres13_publication_reason vres13_publication_observe(
	struct vres13_publication_state *s,
	const struct vres13_qeb_observation *observation, uint64_t now)
{
	vres13_lock_key_t key;
	uint32_t before;
	enum vres13_qeb_reason qr;
	enum vres13_publication_reason reason;
	struct vres13_qeb_record boundary;
	struct vres13_dop_blank_record blank;
	uint8_t staged, old_active;

	if (s == NULL || observation == NULL || s->runtime.control_lock.lock == NULL)
		return VRES13_PUBLICATION_RUNTIME;
	key = s->runtime.control_lock.lock(s->runtime.control_lock.context);
	before = s->qualifier.last_boundary_sequence;
	qr = vres13_qeb_observe(&s->qualifier, observation, &s->policy, now);
	s->last_qeb_reason = qr;
	/* Explicit safety notifications revoke integrated authorization even when
	 * QEB rejects another part of the observation first.  QEB remains the sole
	 * authority for accepting acquisition and caller-issued epochs.
	 */
	if (observation->sensor_failure) {
		s->sync_recovery_pending = false;
		s->reset_only_fault = true;
		s->running = false;
		s->synchronized = false;
		vres13_dop_stop_locked(&s->display);
		s->display.failed_closed = true;
		s->blank_begin_valid = false;
		s->blank_policy_valid = false;
	} else if (observation->stop) {
		if (s->stop_sequence == UINT32_MAX) {
			s->reset_only_fault = true;
			s->display.failed_closed = true;
		} else {
			++s->stop_sequence;
		}
		s->sync_recovery_pending = false;
		s->running = false;
		s->synchronized = false;
		vres13_dop_stop_locked(&s->display);
		s->blank_begin_valid = false;
		s->blank_policy_valid = false;
	} else if (observation->timeout ||
		   observation->sync_transition == VRES13_QEB_SYNC_TO_LOST) {
		if (s->stop_sequence == UINT32_MAX) {
			s->reset_only_fault = true;
			s->display.failed_closed = true;
		} else {
			++s->stop_sequence;
		}
		s->sync_recovery_pending = false;
		s->running = false;
		s->synchronized = false;
		vres13_dop_sync_loss_locked(&s->display);
		s->blank_begin_valid = false;
		s->blank_policy_valid = false;
	} else if (qr == VRES13_QEB_REASON_OBSERVATION_EXPIRED &&
		   observation->sync_transition == VRES13_QEB_SYNC_TO_OK &&
		   s->qualifier.sync_ok) {
		s->sync_recovery_pending = true;
	} else if ((qr == VRES13_QEB_REASON_ACQUISITION_EVENT ||
		    (qr == VRES13_QEB_REASON_NONE && s->qualifier.sync_ok &&
		     s->sync_recovery_pending)) &&
		   !s->reset_only_fault) {
		/* A late TO_OK updates only QEB lifecycle state.  The first later
		 * fresh, accepted sample is the recovery point for publication. */
		s->running = true;
		s->synchronized = true;
		s->sync_recovery_pending = false;
	}
	if (qr != VRES13_QEB_REASON_NONE || !s->qualifier.record_present ||
	    s->qualifier.last_boundary_sequence == before) {
		s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);
		return VRES13_PUBLICATION_NOT_BOUNDARY;
	}
	boundary = s->qualifier.record;
	/* Receipt is publication-owned and created only from a fresh QEB record.
	 * It precedes publication preflight so HOLD never infers qualification from
	 * a publication result.  The publication boundary is identified exactly. */
	s->last_boundary_receipt.runtime_instance_id = boundary.runtime_instance_id;
	s->last_boundary_receipt.boundary_sequence = boundary.boundary_sequence;
	s->last_boundary_receipt.sync_epoch = boundary.sync_epoch;
	s->last_boundary_receipt.qualifier_policy_id =
		boundary.policy.qualifier_policy_id;
	s->last_boundary_receipt.qualified = true;
	s->last_boundary_receipt_valid = true;
	blank = s->display.blank_record;
	reason = preflight(s, &boundary, &blank, now, &staged, &old_active);
	if (reason != VRES13_PUBLICATION_NONE) {
		reject_opportunity(s, reason);
		s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);
		return reason;
	}
	/* Production composition closes this gate.  It is deliberately checked
	 * after full preflight so the dangerous fully-valid opportunity is tested,
	 * but before either authorization is consumed or any slot becomes ACTIVE.
	 */
	if (!s->publication_mutation_enabled) {
		reject_opportunity(s, VRES13_PUBLICATION_HARD_GATE);
		s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);
		return VRES13_PUBLICATION_HARD_GATE;
	}
	/* From here to unlock every operation is a nonfailing scalar mutation. */
	vres13_qeb_record_commit_consume_locked(&s->qualifier);
	vres13_dop_blank_commit_consume_locked(&s->display);
	s->blank_policy_valid = false;
	if (old_active < VRES13_PLAN_SLOT_COUNT)
		s->runtime.ownership.slots[old_active].state = VRES13_SLOT_FREE;
	s->runtime.ownership.slots[staged].state = VRES13_SLOT_ACTIVE;
	s->runtime.ownership.compiler_owned = false;
	vres13_dop_commit_candidate_active_locked(&s->display);
	s->blank_output_inhibited = false;
	s->active_index = staged;
	s->active_valid = true;
	s->active_policy = s->policy;
	s->active_policy_valid = true;
	++s->diagnostics.successes;
	++s->diagnostics.blank_authorizations_consumed;
	memset(&s->active_audit, 0, sizeof(s->active_audit));
	s->active_audit.runtime_instance_id = s->runtime_instance_id;
	s->active_audit.identity = s->runtime.ownership.slots[staged].identity;
	s->active_audit.boundary_sequence = boundary.boundary_sequence;
	s->active_audit.blank_operation_sequence = blank.operation.operation_sequence;
	s->active_audit.qualifier_policy_id = s->policy.qualifier_policy_id;
	s->active_audit.sync_epoch = boundary.sync_epoch;
	s->active_audit.publication_sequence = s->diagnostics.successes;
	s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);
	return VRES13_PUBLICATION_NONE;
}

enum vres13_qeb_reason vres13_publication_last_qeb_reason(
	struct vres13_publication_state *s)
{
	vres13_lock_key_t key;
	enum vres13_qeb_reason reason = VRES13_QEB_REASON_BAD_ARGUMENT;

	if (s == NULL || s->runtime.control_lock.lock == NULL)
		return reason;
	key = s->runtime.control_lock.lock(s->runtime.control_lock.context);
	reason = s->last_qeb_reason;
	s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);
	return reason;
}

bool vres13_publication_sync_recovery_needed(struct vres13_publication_state *s)
{
	vres13_lock_key_t key; bool needed;
	if (s == NULL || s->runtime.control_lock.lock == NULL) return false;
	key = s->runtime.control_lock.lock(s->runtime.control_lock.context);
	needed = s->running && s->synchronized && s->qualifier.sync_ok &&
		!s->reset_only_fault && (!s->display.sync_valid ||
		s->display.desired.sync_epoch != s->qualifier.current_epoch);
	s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);
	return needed;
}

void vres13_publication_get_snapshot(struct vres13_publication_state *s,
	enum vres13_publication_reason result,
	struct vres13_publication_snapshot *out)
{
	vres13_lock_key_t key;

	if (out == NULL) return;
	memset(out, 0, sizeof(*out));
	out->result = result;
	if (s == NULL || s->runtime.control_lock.lock == NULL) return;
	key = s->runtime.control_lock.lock(s->runtime.control_lock.context);
	out->successes = s->diagnostics.successes;
	out->sync_epoch = s->qualifier.current_epoch;
	out->active_valid = s->active_valid;
	out->exhausted = s->diagnostics.exhausted ||
		s->qualifier.diagnostics.exhausted ||
		s->runtime.ownership.counter_exhausted;
	if (s->active_valid) {
		out->active_identity = s->active_audit.identity;
		out->consumed_blank_operation_sequence =
			s->active_audit.blank_operation_sequence;
	}
	for (size_t i = 0U; i < VRES13_PUBLICATION_REASON_COUNT; ++i) {
		if (UINT32_MAX - out->rejected_total < s->diagnostics.rejected[i]) {
			out->rejected_total = UINT32_MAX;
			out->exhausted = true;
			break;
		}
		out->rejected_total += s->diagnostics.rejected[i];
	}
	s->runtime.control_lock.unlock(s->runtime.control_lock.context, key);
}
