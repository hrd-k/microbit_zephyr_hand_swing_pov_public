#ifndef VRES13_OWNERSHIP_H
#define VRES13_OWNERSHIP_H

#include "vres13_bitmap.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define VRES13_PLAN_SLOT_COUNT 2U

enum vres13_slot_state {
	VRES13_SLOT_FREE = 0,
	VRES13_SLOT_COMPILING,
	VRES13_SLOT_STAGED_PENDING,
	VRES13_SLOT_ACTIVE
};

struct vres13_identity {
	uint16_t width;
	uint16_t height;
	uint16_t bitmap[VRES13_WIDTH];
	uint32_t content_id;
	uint32_t content_generation;
	uint32_t frame_or_step;
	uint32_t frame_generation;
	uint32_t geometry_id;
	struct vres13_geometry geometry;
	uint32_t geometry_generation;
	uint32_t request_generation;
	uint32_t sync_epoch;
};

struct vres13_plan_slot {
	enum vres13_slot_state state;
	struct vres13_plan plan;
	struct vres13_identity identity;
	/* Set only after complete lock-free Plan validation. */
	bool validation_certified;
};

/* This workspace belongs to the one logical compiler owner. */
struct vres13_owner_workspace {
	struct vres13_compile_workspace compiler;
	struct vres13_plan candidate;
	struct vres13_identity identity;
	size_t copied_bytes;
	uint32_t reservation_sequence;
	uint8_t slot_index;
	bool candidate_ready;
};

/* Issued only while the runtime control lock is held.  The identity copy is
 * immutable compiler input and also prevents slot-index ABA mistakes. */
struct vres13_reservation_token {
	struct vres13_identity identity;
	uint32_t reservation_sequence;
	uint8_t slot_index;
};

struct vres13_plan_validation {
	struct vres13_reservation_token token;
	bool complete;
};

struct vres13_ownership {
	struct vres13_plan_slot slots[VRES13_PLAN_SLOT_COUNT];
	struct vres13_owner_workspace workspace;
	struct vres13_identity desired;
	/* Control-lock metadata.  Zero means no token reservation is active. */
	uint32_t reservation_sequence;
	uint32_t active_reservation_sequence;
	bool desired_valid;
	bool counter_exhausted;
	bool compiler_owned;
};

enum vres13_ownership_status {
	VRES13_OWNERSHIP_OK = 0,
	VRES13_OWNERSHIP_ERR_ARGUMENT,
	VRES13_OWNERSHIP_ERR_STATE,
	VRES13_OWNERSHIP_ERR_BUSY,
	VRES13_OWNERSHIP_ERR_STALE,
	VRES13_OWNERSHIP_ERR_COMPILE,
	VRES13_OWNERSHIP_ERR_PLAN,
	VRES13_OWNERSHIP_ERR_EXHAUSTED
};

void vres13_ownership_init(struct vres13_ownership *ownership);
bool vres13_identity_equal(const struct vres13_identity *a,
			   const struct vres13_identity *b);
bool vres13_ownership_invariants(const struct vres13_ownership *ownership);
/* Fixed-size metadata-only check: never calls vres13_plan_valid(). */
bool vres13_ownership_metadata_invariants(
	const struct vres13_ownership *ownership);
enum vres13_ownership_status vres13_ownership_set_desired(
	struct vres13_ownership *ownership, const struct vres13_identity *identity);
enum vres13_ownership_status vres13_ownership_reserve(
	struct vres13_ownership *ownership, uint8_t *slot_index);
enum vres13_ownership_status vres13_ownership_compile(
	struct vres13_ownership *ownership, uint8_t slot_index);
enum vres13_ownership_status vres13_ownership_copy(
	struct vres13_ownership *ownership, uint8_t slot_index, size_t byte_count);
enum vres13_ownership_status vres13_ownership_stage(
	struct vres13_ownership *ownership, uint8_t slot_index);
enum vres13_ownership_status vres13_ownership_cancel(
	struct vres13_ownership *ownership, uint8_t slot_index);

/* Runtime token protocol.  The caller holds its one control lock for every
 * function whose name ends in _locked.  Private compile, whole-Plan copy and
 * complete validation are deliberately lock-free long operations. */
enum vres13_ownership_status vres13_ownership_reserve_token_locked(
	struct vres13_ownership *ownership,
	const struct vres13_identity *identity,
	struct vres13_reservation_token *token);
enum vres13_ownership_status vres13_ownership_token_preflight_locked(
	const struct vres13_ownership *ownership,
	const struct vres13_reservation_token *token);
enum vres13_ownership_status vres13_ownership_compile_private(
	struct vres13_owner_workspace *workspace,
	const struct vres13_reservation_token *token);
enum vres13_ownership_status vres13_ownership_copy_complete_private(
	struct vres13_plan *reserved_plan,
	const struct vres13_owner_workspace *workspace,
	const struct vres13_reservation_token *token);
void vres13_ownership_validate_complete_private(
	const struct vres13_plan *reserved_plan,
	const struct vres13_reservation_token *token,
	struct vres13_plan_validation *validation);
enum vres13_ownership_status vres13_ownership_stage_token_locked(
	struct vres13_ownership *ownership,
	const struct vres13_reservation_token *token,
	const struct vres13_plan_validation *validation);
enum vres13_ownership_status vres13_ownership_cancel_token_locked(
	struct vres13_ownership *ownership,
	const struct vres13_reservation_token *token);

/* Host-test transition only. This is not runtime publication acceptance. */
enum vres13_ownership_status vres13_ownership_simulate_activation(
	struct vres13_ownership *ownership, uint8_t slot_index);

bool vres13_generation_advance(uint32_t *value);
enum vres13_ownership_status vres13_ownership_advance_request(
	struct vres13_ownership *ownership);
enum vres13_ownership_status vres13_ownership_advance_epoch(
	struct vres13_ownership *ownership);

#endif
