#include "vres13_display_output_protocol.h"

#include <limits.h>
#include <string.h>

static void invalidate_blank(struct vres13_display_output_protocol *protocol)
{
	protocol->blank_record_valid = false;
	protocol->blank_record_consumed = false;
}

static void fail_closed(struct vres13_display_output_protocol *protocol)
{
	invalidate_blank(protocol);
	protocol->in_flight_valid = false;
	protocol->failed_closed = true;
}

static bool frame_is_blank(const uint8_t frame[VRES13_DISPLAY_FRAME_BYTES])
{
	size_t i;

	for (i = 0U; i < VRES13_DISPLAY_FRAME_BYTES; ++i) {
		if (frame[i] != 0U) {
			return false;
		}
	}
	return true;
}

static bool token_equal(const struct vres13_dop_operation_token *a,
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

static bool record_equal(const struct vres13_dop_blank_record *a,
			 const struct vres13_dop_blank_record *b)
{
	return token_equal(&a->operation, &b->operation) &&
		a->completion_provenance == b->completion_provenance &&
		a->driver_result == b->driver_result;
}

static bool identity_equal_except_epoch(const struct vres13_identity *a,
					const struct vres13_identity *b)
{
	struct vres13_identity ac = *a;
	struct vres13_identity bc = *b;

	ac.sync_epoch = 0U;
	bc.sync_epoch = 0U;
	return vres13_identity_equal(&ac, &bc);
}

bool vres13_dop_init(struct vres13_display_output_protocol *protocol,
		     uint64_t runtime_instance_id)
{
	if (protocol == NULL || runtime_instance_id == 0U) {
		return false;
	}
	memset(protocol, 0, sizeof(*protocol));
	protocol->runtime_instance_id = runtime_instance_id;
	return true;
}

enum vres13_dop_status vres13_dop_set_candidate_desired_locked(
	struct vres13_display_output_protocol *protocol,
	const struct vres13_identity *desired)
{
	if (protocol == NULL || desired == NULL ||
	    desired->request_generation == 0U || desired->sync_epoch == 0U) {
		return VRES13_DOP_ERR_ARGUMENT;
	}
	if (protocol->failed_closed) {
		return VRES13_DOP_ERR_FAULT;
	}
	if (protocol->candidate_desired_valid) {
		if (desired->request_generation <
		    protocol->candidate_desired.request_generation ||
		    desired->sync_epoch < protocol->candidate_desired.sync_epoch) {
			return VRES13_DOP_ERR_STALE;
		}
		if (desired->request_generation ==
		    protocol->candidate_desired.request_generation) {
			if (desired->sync_epoch == protocol->candidate_desired.sync_epoch &&
			    !vres13_identity_equal(desired, &protocol->candidate_desired)) {
				return VRES13_DOP_ERR_STALE;
			}
			if (desired->sync_epoch > protocol->candidate_desired.sync_epoch &&
			    !identity_equal_except_epoch(desired,
						&protocol->candidate_desired)) {
				return VRES13_DOP_ERR_STALE;
			}
		}
	}
	if (!protocol->candidate_desired_valid ||
	    !vres13_identity_equal(&protocol->candidate_desired, desired)) {
		invalidate_blank(protocol);
	}
	if (protocol->candidate_desired_valid &&
	    protocol->candidate_desired.sync_epoch != desired->sync_epoch) {
		protocol->sync_valid = false;
	}
	protocol->candidate_desired = *desired;
	protocol->candidate_desired_valid = true;
	return VRES13_DOP_OK;
}

enum vres13_dop_status vres13_dop_set_desired_locked(
	struct vres13_display_output_protocol *protocol,
	const struct vres13_identity *desired)
{
	enum vres13_dop_status status =
		vres13_dop_set_candidate_desired_locked(protocol, desired);

	if (status == VRES13_DOP_OK) {
		protocol->desired = *desired;
		protocol->desired_valid = true;
	}
	return status;
}

void vres13_dop_commit_candidate_active_locked(
	struct vres13_display_output_protocol *protocol)
{
	if (protocol != NULL && protocol->candidate_desired_valid) {
		protocol->desired = protocol->candidate_desired;
		protocol->desired_valid = true;
	}
}

enum vres13_dop_status vres13_dop_set_sync_locked(
	struct vres13_display_output_protocol *protocol, uint32_t sync_epoch)
{
	if (protocol == NULL || sync_epoch == 0U) {
		return VRES13_DOP_ERR_ARGUMENT;
	}
	if (protocol->failed_closed) {
		return VRES13_DOP_ERR_FAULT;
	}
	if (!protocol->candidate_desired_valid ||
	    protocol->candidate_desired.sync_epoch != sync_epoch) {
		return VRES13_DOP_ERR_MISMATCH;
	}
	if (protocol->new_epoch_required &&
	    sync_epoch <= protocol->inhibited_sync_epoch) {
		return VRES13_DOP_ERR_STALE;
	}
	if (!protocol->sync_valid) {
		invalidate_blank(protocol);
	}
	protocol->sync_valid = true;
	protocol->stopped = false;
	protocol->new_epoch_required = false;
	return VRES13_DOP_OK;
}

void vres13_dop_sync_loss_locked(struct vres13_display_output_protocol *protocol)
{
	if (protocol == NULL) {
		return;
	}
	protocol->sync_valid = false;
	if (protocol->candidate_desired_valid) {
		protocol->new_epoch_required = true;
		protocol->inhibited_sync_epoch = protocol->candidate_desired.sync_epoch;
	}
	invalidate_blank(protocol);
}

void vres13_dop_stop_locked(struct vres13_display_output_protocol *protocol)
{
	if (protocol == NULL) {
		return;
	}
	protocol->stopped = true;
	protocol->sync_valid = false;
	if (protocol->candidate_desired_valid) {
		protocol->new_epoch_required = true;
		protocol->inhibited_sync_epoch = protocol->candidate_desired.sync_epoch;
	}
	invalidate_blank(protocol);
}

enum vres13_dop_status vres13_dop_begin_locked(
	struct vres13_display_output_protocol *protocol,
	const uint8_t frame[VRES13_DISPLAY_FRAME_BYTES],
	struct vres13_dop_operation_token *token_out)
{
	struct vres13_dop_operation_token token;

	if (protocol == NULL || frame == NULL || token_out == NULL) {
		return VRES13_DOP_ERR_ARGUMENT;
	}
	if (protocol->failed_closed) {
		return VRES13_DOP_ERR_FAULT;
	}
	if (protocol->in_flight_valid) {
		return VRES13_DOP_ERR_BUSY;
	}
	if (!protocol->candidate_desired_valid ||
	    protocol->candidate_desired.sync_epoch == 0U ||
	    protocol->candidate_desired.request_generation == 0U) {
		return VRES13_DOP_ERR_STATE;
	}
	/* PUB-H2b must supply the integrated ACTIVE-plan gate. Until then this
	 * Host-only protocol can issue safety-clearing zero writes only.
	 */
	if (!frame_is_blank(frame)) {
		return VRES13_DOP_ERR_STATE;
	}
	if (protocol->last_operation_sequence == UINT32_MAX) {
		protocol->sequence_exhausted = true;
		fail_closed(protocol);
		return VRES13_DOP_ERR_EXHAUSTED;
	}
	invalidate_blank(protocol);
	memset(&token, 0, sizeof(token));
	token.runtime_instance_id = protocol->runtime_instance_id;
	token.desired = protocol->candidate_desired;
	token.request_generation = protocol->candidate_desired.request_generation;
	token.sync_epoch = protocol->candidate_desired.sync_epoch;
	token.operation_sequence = protocol->last_operation_sequence + 1U;
	token.operation_class = VRES13_DOP_OPERATION_SAFETY_BLANK;
	token.authorization_eligible_at_begin =
		protocol->sync_valid && !protocol->stopped;
	memcpy(token.frame, frame, VRES13_DISPLAY_FRAME_BYTES);
	protocol->last_operation_sequence = token.operation_sequence;
	protocol->in_flight = token;
	protocol->in_flight_valid = true;
	*token_out = token;
	return VRES13_DOP_OK;
}

enum vres13_dop_status vres13_dop_complete_locked(
	struct vres13_display_output_protocol *protocol,
	const struct vres13_dop_operation_token *token, int32_t driver_result)
{
	bool current;
	bool current_identity;

	if (protocol == NULL || token == NULL) {
		return VRES13_DOP_ERR_ARGUMENT;
	}
	if (protocol->failed_closed) {
		return VRES13_DOP_ERR_FAULT;
	}
	if (!protocol->in_flight_valid) {
		fail_closed(protocol);
		return VRES13_DOP_ERR_STALE;
	}
	if (!token_equal(&protocol->in_flight, token)) {
		fail_closed(protocol);
		return VRES13_DOP_ERR_MISMATCH;
	}
	protocol->in_flight_valid = false;
	if (driver_result != 0) {
		fail_closed(protocol);
		return VRES13_DOP_ERR_DRIVER;
	}
	/* Blank is candidate-authorized and therefore remains strictly bound to
	 * candidate desired.  ACTIVE is authorized by publication_state against
	 * the immutable ACTIVE audit/slot at both Begin and Complete; making it
	 * depend on candidate desired here would mix the two authorities.
	 */
	current_identity = token->operation_class == VRES13_DOP_OPERATION_ACTIVE ?
		(protocol->desired_valid &&
		 vres13_identity_equal(&token->desired, &protocol->desired) &&
		 token->request_generation == protocol->desired.request_generation) :
		(protocol->candidate_desired_valid &&
		 vres13_identity_equal(&token->desired, &protocol->candidate_desired) &&
		 token->request_generation ==
			protocol->candidate_desired.request_generation);
	current_identity = current_identity &&
		token->runtime_instance_id == protocol->runtime_instance_id &&
		token->sync_epoch == (token->operation_class ==
			VRES13_DOP_OPERATION_ACTIVE ? protocol->desired.sync_epoch :
			protocol->candidate_desired.sync_epoch);
	if (!current_identity) {
		invalidate_blank(protocol);
		return VRES13_DOP_ERR_STALE;
	}
	if (!token->authorization_eligible_at_begin) {
		invalidate_blank(protocol);
		return VRES13_DOP_OK;
	}
	current = protocol->sync_valid && !protocol->stopped;
	if (!current) {
		/* A successful exact-zero safety clear is useful physical output, but
		 * stopped/unsynchronized state can never create authorization.
		 */
		invalidate_blank(protocol);
		return token->authorization_eligible_at_begin ?
			VRES13_DOP_ERR_STALE : VRES13_DOP_OK;
	}
	if (token->operation_class == VRES13_DOP_OPERATION_SAFETY_BLANK &&
	    frame_is_blank(token->frame)) {
		protocol->blank_record.operation = *token;
		protocol->blank_record.completion_provenance =
			VRES13_DOP_COMPLETION_SYNCHRONOUS_DRIVER_SUCCESS;
		protocol->blank_record.driver_result = driver_result;
		protocol->blank_record_valid = true;
		protocol->blank_record_consumed = false;
	}
	return VRES13_DOP_OK;
}

enum vres13_dop_status vres13_dop_blank_snapshot_locked(
	const struct vres13_display_output_protocol *protocol,
	struct vres13_dop_blank_record *record_out)
{
	if (protocol == NULL || record_out == NULL) {
		return VRES13_DOP_ERR_ARGUMENT;
	}
	if (protocol->failed_closed) {
		return VRES13_DOP_ERR_FAULT;
	}
	if (!protocol->blank_record_valid || protocol->blank_record_consumed) {
		return VRES13_DOP_ERR_STATE;
	}
	if (protocol->in_flight_valid ||
	    protocol->blank_record.operation.operation_sequence !=
		protocol->last_operation_sequence) {
		return VRES13_DOP_ERR_STATE;
	}
	*record_out = protocol->blank_record;
	return VRES13_DOP_OK;
}

enum vres13_dop_status vres13_dop_blank_consume_locked(
	struct vres13_display_output_protocol *protocol,
	const struct vres13_dop_blank_record *record)
{
	if (protocol == NULL || record == NULL) {
		return VRES13_DOP_ERR_ARGUMENT;
	}
	if (protocol->failed_closed) {
		return VRES13_DOP_ERR_FAULT;
	}
	if (!protocol->blank_record_valid || protocol->blank_record_consumed) {
		return VRES13_DOP_ERR_STALE;
	}
	if (protocol->in_flight_valid ||
	    protocol->blank_record.operation.operation_sequence !=
		protocol->last_operation_sequence) {
		return VRES13_DOP_ERR_STALE;
	}
	if (!record_equal(&protocol->blank_record, record)) {
		return VRES13_DOP_ERR_MISMATCH;
	}
	if (!protocol->candidate_desired_valid || !protocol->sync_valid ||
	    protocol->stopped || !vres13_identity_equal(&record->operation.desired,
		&protocol->candidate_desired) ||
	    record->operation.runtime_instance_id != protocol->runtime_instance_id ||
	    record->operation.request_generation !=
		protocol->candidate_desired.request_generation ||
	    record->operation.sync_epoch != protocol->candidate_desired.sync_epoch) {
		invalidate_blank(protocol);
		return VRES13_DOP_ERR_STALE;
	}
	protocol->blank_record_consumed = true;
	return VRES13_DOP_OK;
}

bool vres13_dop_failed_closed_locked(
	const struct vres13_display_output_protocol *protocol)
{
	return protocol != NULL && protocol->failed_closed;
}

bool vres13_dop_blank_preflight_locked(
	const struct vres13_display_output_protocol *p,
	const struct vres13_dop_blank_record *r)
{
	return p != NULL && r != NULL && !p->failed_closed &&
		p->candidate_desired_valid && p->sync_valid && !p->stopped &&
		!p->in_flight_valid && p->blank_record_valid &&
		!p->blank_record_consumed &&
		p->blank_record.operation.operation_sequence ==
			p->last_operation_sequence &&
		record_equal(&p->blank_record, r) &&
		r->completion_provenance ==
			VRES13_DOP_COMPLETION_SYNCHRONOUS_DRIVER_SUCCESS &&
		r->driver_result == 0 && frame_is_blank(r->operation.frame) &&
		r->operation.operation_class == VRES13_DOP_OPERATION_SAFETY_BLANK &&
		r->operation.authorization_eligible_at_begin &&
		r->operation.runtime_instance_id == p->runtime_instance_id &&
		vres13_identity_equal(&r->operation.desired,
			&p->candidate_desired) &&
		r->operation.request_generation ==
			p->candidate_desired.request_generation &&
		r->operation.sync_epoch == p->candidate_desired.sync_epoch;
}

void vres13_dop_blank_commit_consume_locked(
	struct vres13_display_output_protocol *p)
{
	p->blank_record_consumed = true;
	p->blank_record_valid = false;
}

void vres13_dop_blank_invalidate_locked(struct vres13_display_output_protocol *p)
{
	if (p != NULL) invalidate_blank(p);
}
