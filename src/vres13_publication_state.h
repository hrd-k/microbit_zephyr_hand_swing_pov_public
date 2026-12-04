#ifndef VRES13_PUBLICATION_STATE_H
#define VRES13_PUBLICATION_STATE_H

#include "vres13_display_output_protocol.h"
#include "vres13_qualified_event_boundary.h"
#include "vres13_runtime_compiler.h"

enum vres13_publication_reason {
	VRES13_PUBLICATION_NONE = 0,
	VRES13_PUBLICATION_NOT_BOUNDARY,
	VRES13_PUBLICATION_RUNTIME,
	VRES13_PUBLICATION_FAILED_CLOSED,
	VRES13_PUBLICATION_BOUNDARY,
	VRES13_PUBLICATION_BLANK,
	VRES13_PUBLICATION_IDENTITY,
	VRES13_PUBLICATION_STAGED,
	VRES13_PUBLICATION_ACTIVE,
	VRES13_PUBLICATION_COUNTER,
	VRES13_PUBLICATION_HARD_GATE,
	VRES13_PUBLICATION_REASON_COUNT
};

struct vres13_publication_audit {
	uint64_t runtime_instance_id;
	struct vres13_identity identity;
	uint32_t boundary_sequence;
	uint32_t blank_operation_sequence;
	uint32_t qualifier_policy_id;
	uint32_t sync_epoch;
	uint32_t publication_sequence;
};

struct vres13_publication_diagnostics {
	uint32_t successes;
	uint32_t blank_authorizations_consumed;
	uint32_t rejected[VRES13_PUBLICATION_REASON_COUNT];
	bool exhausted;
	uint32_t active_operations_begun;
	uint32_t active_operations_completed;
};

struct vres13_publication_snapshot {
	enum vres13_publication_reason result;
	uint32_t successes;
	uint32_t rejected_total;
	uint32_t sync_epoch;
	uint32_t consumed_blank_operation_sequence;
	struct vres13_identity active_identity;
	bool active_valid;
	bool exhausted;
};

struct vres13_publication_boundary_receipt {
	uint64_t runtime_instance_id;
	uint32_t boundary_sequence;
	uint32_t sync_epoch;
	uint32_t qualifier_policy_id;
	bool qualified;
};

struct vres13_publication_controller_snapshot {
	struct vres13_publication_boundary_receipt boundary;
	struct vres13_publication_audit active;
	struct vres13_identity mailbox;
	bool boundary_valid;
	bool active_valid;
	bool mailbox_valid;
	bool running;
	bool synchronized;
	bool sync_ok;
	uint32_t accepted_sync_epoch;
	uint32_t stop_sequence;
	bool staged_candidate_valid;
	struct vres13_identity staged_candidate;
	bool blank_candidate_valid;
	struct vres13_identity blank_candidate;
	bool failed_closed;
};

struct vres13_publication_health_snapshot {
	uint32_t accepted_sync_epoch;
	uint32_t mailbox_request;
	uint32_t staged_request;
	uint32_t active_request;
	bool failed_closed;
};

enum vres13_publication_bootstrap_status {
	VRES13_PUBLICATION_BOOTSTRAP_OK = 0,
	VRES13_PUBLICATION_BOOTSTRAP_SYNC_CHANGED,
	VRES13_PUBLICATION_BOOTSTRAP_REJECTED,
	VRES13_PUBLICATION_BOOTSTRAP_EXHAUSTED
};

struct vres13_publication_state {
	struct vres13_runtime_compiler runtime;
	struct vres13_qeb qualifier;
	struct vres13_display_output_protocol display;
	struct vres13_qeb_policy policy;
	struct vres13_qeb_policy blank_policy;
	struct vres13_qeb_policy blank_begin_policy;
	struct vres13_dop_operation_token blank_begin_token;
	struct vres13_publication_audit active_audit;
	struct vres13_qeb_policy active_policy;
	struct vres13_publication_diagnostics diagnostics;
	uint64_t runtime_instance_id;
	uint32_t policy_change_sequence;
	uint32_t blank_begin_policy_change_sequence;
	uint32_t stop_sequence;
	uint8_t active_index;
	bool policy_valid;
	bool blank_policy_valid;
	bool blank_begin_valid;
	bool active_valid;
	bool active_policy_valid;
	bool running;
	bool synchronized;
	bool reset_only_fault;
	bool publication_mutation_enabled;
	bool sync_recovery_pending;
	bool blank_output_inhibited;
	enum vres13_qeb_reason last_qeb_reason;
	struct vres13_publication_boundary_receipt last_boundary_receipt;
	bool last_boundary_receipt_valid;
};

/* Portable Host publication remains enabled by init.  Production Target
 * composition must explicitly close this gate before accepting observations.
 */
void vres13_publication_set_mutation_enabled_locked(
	struct vres13_publication_state *state, bool enabled);
enum vres13_runtime_status vres13_publication_reacquire_sync(
	struct vres13_publication_state *state, uint32_t sync_epoch);
/* Replays only the certified logical ACTIVE identity. request_generation and
 * sync_epoch are the sole caller-selected fields and must both advance. */
enum vres13_runtime_status vres13_publication_resume_active(
	struct vres13_publication_state *state,
	const struct vres13_identity *expected_active,
	uint32_t request_generation, uint32_t sync_epoch,
	struct vres13_identity *replay_out);
/* Atomically coordinates the ordinary runtime mailbox, ownership desired and
 * display Candidate desired under the existing control lock. */
enum vres13_runtime_status vres13_publication_submit_candidate(
	struct vres13_publication_state *state,
	const struct vres13_identity *candidate);
/* Derives the physical request from every monotonic owner and verifies the
 * caller-observed accepted epoch in one control-lock transaction. */
enum vres13_publication_bootstrap_status
vres13_publication_bootstrap_candidate(
	struct vres13_publication_state *state,
	const struct vres13_identity *logical_frame,
	uint64_t runtime_instance_id,
	uint32_t accepted_sync_epoch,
	struct vres13_identity *candidate_out);
/* First external bitmap transaction. Unlike the canonical FRAME bootstrap,
 * this accepts any otherwise-valid logical 13x16 identity, but only before a
 * runtime mailbox or ACTIVE publication exists. It derives request generation
 * atomically across runtime, ownership, and display owners. */
enum vres13_publication_bootstrap_status
vres13_publication_bootstrap_web2_candidate(
	struct vres13_publication_state *state,
	const struct vres13_identity *logical_frame,
	uint32_t accepted_sync_epoch,
	struct vres13_identity *candidate_out);
/* Reset-only publication fault. Revokes all output and Candidate authority;
 * Target integration's existing sole display owner observes stopped/faulted
 * state and remains responsible for the physical safety-zero write. */
void vres13_publication_fail_closed(
	struct vres13_publication_state *state);
void vres13_publication_get_controller_snapshot(
	struct vres13_publication_state *state,
	struct vres13_publication_controller_snapshot *snapshot);
void vres13_publication_get_health_snapshot(
	struct vres13_publication_state *state,
	struct vres13_publication_health_snapshot *snapshot);

bool vres13_publication_init(struct vres13_publication_state *state,
	uint64_t runtime_instance_id, uint32_t initial_sync_epoch,
	const struct vres13_qeb_policy *policy,
	const struct vres13_lock_ops *control_lock);
enum vres13_dop_status vres13_publication_blank_begin_locked(
	struct vres13_publication_state *state,
	const uint8_t frame[VRES13_DISPLAY_FRAME_BYTES],
	struct vres13_dop_operation_token *token_out);
enum vres13_dop_status vres13_publication_blank_complete_locked(
	struct vres13_publication_state *state,
	const struct vres13_dop_operation_token *token, int32_t driver_result);
enum vres13_dop_status vres13_publication_active_begin_locked(
	struct vres13_publication_state *state, uint16_t phase_q16,
	uint16_t phase_offset_q16, struct vres13_dop_operation_token *token_out);
enum vres13_dop_status vres13_publication_active_complete_locked(
	struct vres13_publication_state *state,
	const struct vres13_dop_operation_token *token, int32_t driver_result);
void vres13_publication_set_policy_locked(struct vres13_publication_state *state,
	const struct vres13_qeb_policy *policy);
enum vres13_publication_reason vres13_publication_observe(
	struct vres13_publication_state *state,
	const struct vres13_qeb_observation *observation,
	uint64_t now_monotonic_us);
enum vres13_qeb_reason vres13_publication_last_qeb_reason(
	struct vres13_publication_state *state);
bool vres13_publication_sync_recovery_needed(
	struct vres13_publication_state *state);
void vres13_publication_get_snapshot(struct vres13_publication_state *state,
	enum vres13_publication_reason result,
	struct vres13_publication_snapshot *snapshot);

#endif
