#ifndef VRES13_DISPLAY_OUTPUT_PROTOCOL_H
#define VRES13_DISPLAY_OUTPUT_PROTOCOL_H

#include "vres13_ownership.h"

#include <stdbool.h>
#include <stdint.h>

#define VRES13_DISPLAY_FRAME_BYTES 5U

enum vres13_dop_status {
	VRES13_DOP_OK = 0,
	VRES13_DOP_ERR_ARGUMENT,
	VRES13_DOP_ERR_STATE,
	VRES13_DOP_ERR_BUSY,
	VRES13_DOP_ERR_STALE,
	VRES13_DOP_ERR_MISMATCH,
	VRES13_DOP_ERR_DRIVER,
	VRES13_DOP_ERR_FAULT,
	VRES13_DOP_ERR_EXHAUSTED
};

enum vres13_dop_completion_provenance {
	VRES13_DOP_COMPLETION_NONE = 0,
	VRES13_DOP_COMPLETION_SYNCHRONOUS_DRIVER_SUCCESS
};

enum vres13_dop_operation_class {
	VRES13_DOP_OPERATION_SAFETY_BLANK = 0,
	VRES13_DOP_OPERATION_ACTIVE
};

struct vres13_dop_operation_token {
	uint64_t runtime_instance_id;
	struct vres13_identity desired;
	uint32_t request_generation;
	uint32_t sync_epoch;
	uint32_t operation_sequence;
	enum vres13_dop_operation_class operation_class;
	bool authorization_eligible_at_begin;
	uint8_t frame[VRES13_DISPLAY_FRAME_BYTES];
};

struct vres13_dop_blank_record {
	struct vres13_dop_operation_token operation;
	enum vres13_dop_completion_provenance completion_provenance;
	int32_t driver_result;
};

/* Public layout permits static allocation. Treat fields as private.
 *
 * Every function ending in _locked requires the application's existing
 * control lock to be held. begin_locked() only reserves an operation and
 * copies its token. The caller then releases that lock, makes exactly one
 * synchronous driver call with token.frame, reacquires the same lock, and
 * passes the unchanged token and actual driver result to complete_locked().
 * No driver call may be made while the control lock is held.
 *
 * The legacy begin_locked() entry point accepts only exact five-zero
 * safety/blank writes; sync_valid by itself never makes nonzero output
 * eligible. Normal output is reserved only by the publication aggregate's
 * integrated ACTIVE lookup/begin gate.
 */
struct vres13_display_output_protocol {
	uint64_t runtime_instance_id;
	/* ACTIVE display identity retained for source-compatible static use. */
	struct vres13_identity desired;
	/* Candidate identity used only by qualified Blank and publication. */
	struct vres13_identity candidate_desired;
	struct vres13_dop_operation_token in_flight;
	struct vres13_dop_blank_record blank_record;
	uint32_t last_operation_sequence;
	bool desired_valid;
	bool candidate_desired_valid;
	bool sync_valid;
	bool stopped;
	bool in_flight_valid;
	bool blank_record_valid;
	bool blank_record_consumed;
	bool failed_closed;
	bool sequence_exhausted;
	bool new_epoch_required;
	uint32_t inhibited_sync_epoch;
};

bool vres13_dop_init(struct vres13_display_output_protocol *protocol,
		     uint64_t runtime_instance_id);
enum vres13_dop_status vres13_dop_set_desired_locked(
	struct vres13_display_output_protocol *protocol,
	const struct vres13_identity *desired);
enum vres13_dop_status vres13_dop_set_candidate_desired_locked(
	struct vres13_display_output_protocol *protocol,
	const struct vres13_identity *desired);
void vres13_dop_commit_candidate_active_locked(
	struct vres13_display_output_protocol *protocol);
enum vres13_dop_status vres13_dop_set_sync_locked(
	struct vres13_display_output_protocol *protocol, uint32_t sync_epoch);
void vres13_dop_sync_loss_locked(
	struct vres13_display_output_protocol *protocol);
void vres13_dop_stop_locked(struct vres13_display_output_protocol *protocol);
enum vres13_dop_status vres13_dop_begin_locked(
	struct vres13_display_output_protocol *protocol,
	const uint8_t frame[VRES13_DISPLAY_FRAME_BYTES],
	struct vres13_dop_operation_token *token_out);
enum vres13_dop_status vres13_dop_complete_locked(
	struct vres13_display_output_protocol *protocol,
	const struct vres13_dop_operation_token *token, int32_t driver_result);
enum vres13_dop_status vres13_dop_blank_snapshot_locked(
	const struct vres13_display_output_protocol *protocol,
	struct vres13_dop_blank_record *record_out);
enum vres13_dop_status vres13_dop_blank_consume_locked(
	struct vres13_display_output_protocol *protocol,
	const struct vres13_dop_blank_record *record);
bool vres13_dop_failed_closed_locked(
	const struct vres13_display_output_protocol *protocol);
bool vres13_dop_blank_preflight_locked(
	const struct vres13_display_output_protocol *protocol,
	const struct vres13_dop_blank_record *record);
void vres13_dop_blank_commit_consume_locked(
	struct vres13_display_output_protocol *protocol);
void vres13_dop_blank_invalidate_locked(
	struct vres13_display_output_protocol *protocol);

#endif
