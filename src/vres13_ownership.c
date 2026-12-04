#include "vres13_ownership.h"

#include <limits.h>
#include <string.h>

static bool identity_basic_valid(const struct vres13_identity *identity)
{
	if (identity == NULL || identity->width != VRES13_WIDTH ||
	    identity->height != VRES13_HEIGHT) {
		return false;
	}
	for (size_t i = 0U; i < VRES13_WIDTH; ++i) {
		if ((identity->bitmap[i] & (uint16_t)~VRES13_VALID_MASK) != 0U) {
			return false;
		}
	}
	return true;
}

static bool led_equal(const struct vres13_led *a, const struct vres13_led *b)
{
	return a->virtual_row == b->virtual_row &&
		a->physical_row == b->physical_row &&
		a->physical_column == b->physical_column &&
		a->x_class == b->x_class;
}

bool vres13_identity_equal(const struct vres13_identity *a,
			   const struct vres13_identity *b)
{
	if (a == NULL || b == NULL || a->width != b->width ||
	    a->height != b->height || a->content_id != b->content_id ||
	    a->content_generation != b->content_generation ||
	    a->frame_or_step != b->frame_or_step ||
	    a->frame_generation != b->frame_generation ||
	    a->geometry_id != b->geometry_id ||
	    a->geometry.pitch_q30 != b->geometry.pitch_q30 ||
	    a->geometry.origin_q30 != b->geometry.origin_q30 ||
	    a->geometry.gain_q30 != b->geometry.gain_q30 ||
	    a->geometry_generation != b->geometry_generation ||
	    a->request_generation != b->request_generation ||
	    a->sync_epoch != b->sync_epoch) {
		return false;
	}
	for (size_t i = 0U; i < VRES13_WIDTH; ++i) {
		if (a->bitmap[i] != b->bitmap[i]) {
			return false;
		}
	}
	for (size_t i = 0U; i < VRES13_HEIGHT; ++i) {
		if (!led_equal(&a->geometry.leds[i], &b->geometry.leds[i])) {
			return false;
		}
	}
	return true;
}

static bool identity_equal_except_epoch(const struct vres13_identity *a,
					const struct vres13_identity *b)
{
	struct vres13_identity a_without_epoch = *a;
	struct vres13_identity b_without_epoch = *b;

	a_without_epoch.sync_epoch = 0U;
	b_without_epoch.sync_epoch = 0U;
	return vres13_identity_equal(&a_without_epoch, &b_without_epoch);
}

void vres13_ownership_init(struct vres13_ownership *ownership)
{
	if (ownership != NULL) {
		memset(ownership, 0, sizeof(*ownership));
	}
}

bool vres13_ownership_invariants(const struct vres13_ownership *ownership)
{
	size_t active = 0U;
	size_t pending = 0U;

	if (ownership == NULL) {
		return false;
	}
	for (size_t i = 0U; i < VRES13_PLAN_SLOT_COUNT; ++i) {
		switch (ownership->slots[i].state) {
		case VRES13_SLOT_FREE:
			break;
		case VRES13_SLOT_COMPILING:
			++pending;
			break;
		case VRES13_SLOT_STAGED_PENDING:
			++pending;
			if (!ownership->slots[i].validation_certified ||
			    !vres13_plan_valid(&ownership->slots[i].plan)) {
				return false;
			}
			break;
		case VRES13_SLOT_ACTIVE:
			++active;
			if (!ownership->slots[i].validation_certified ||
			    !vres13_plan_valid(&ownership->slots[i].plan)) {
				return false;
			}
			break;
		default:
			return false;
		}
	}
	return active <= 1U && pending <= 1U &&
		(ownership->compiler_owned == (pending != 0U));
}

bool vres13_ownership_metadata_invariants(const struct vres13_ownership *o)
{
	size_t active = 0U;
	size_t pending = 0U;
	size_t compiling = 0U;

	if (o == NULL) {
		return false;
	}
	for (size_t i = 0U; i < VRES13_PLAN_SLOT_COUNT; ++i) {
		switch (o->slots[i].state) {
		case VRES13_SLOT_FREE:
			break;
		case VRES13_SLOT_COMPILING:
			++pending;
			++compiling;
			break;
		case VRES13_SLOT_STAGED_PENDING:
			++pending;
			if (!o->slots[i].validation_certified) return false;
			break;
		case VRES13_SLOT_ACTIVE:
			++active;
			if (!o->slots[i].validation_certified) return false;
			break;
		default:
			return false;
		}
	}
	return active <= 1U && pending <= 1U &&
		(o->compiler_owned == (pending != 0U)) &&
		(compiling == 0U || o->active_reservation_sequence != 0U);
}

static void release_compiler(struct vres13_ownership *ownership, uint8_t slot_index)
{
	ownership->slots[slot_index].state = VRES13_SLOT_FREE;
	ownership->slots[slot_index].validation_certified = false;
	ownership->workspace.candidate_ready = false;
	ownership->workspace.copied_bytes = 0U;
	ownership->active_reservation_sequence = 0U;
	ownership->compiler_owned = false;
}

static void retire_stale_staged(struct vres13_ownership *ownership)
{
	for (uint8_t i = 0U; i < VRES13_PLAN_SLOT_COUNT; ++i) {
		if (ownership->slots[i].state == VRES13_SLOT_STAGED_PENDING &&
		    !vres13_identity_equal(&ownership->slots[i].identity,
			&ownership->desired)) {
			release_compiler(ownership, i);
		}
	}
}

static bool current_candidate(const struct vres13_ownership *ownership,
			      uint8_t slot_index)
{
	return slot_index < VRES13_PLAN_SLOT_COUNT && ownership->desired_valid &&
		!ownership->counter_exhausted && ownership->compiler_owned &&
		ownership->workspace.slot_index == slot_index &&
		ownership->slots[slot_index].state == VRES13_SLOT_COMPILING &&
		vres13_identity_equal(&ownership->workspace.identity,
			&ownership->desired);
}

static bool plan_matches_identity(const struct vres13_plan *plan,
				  const struct vres13_identity *identity)
{
	return vres13_plan_valid(plan) &&
		plan->content_generation == identity->content_generation &&
		plan->geometry_generation == identity->geometry_generation;
}

enum vres13_ownership_status vres13_ownership_set_desired(
	struct vres13_ownership *ownership, const struct vres13_identity *identity)
{
	if (ownership == NULL || !identity_basic_valid(identity)) {
		return VRES13_OWNERSHIP_ERR_ARGUMENT;
	}
	if (ownership->counter_exhausted) {
		return VRES13_OWNERSHIP_ERR_EXHAUSTED;
	}
	if (ownership->desired_valid) {
		if (identity->request_generation <
			ownership->desired.request_generation ||
		    identity->sync_epoch < ownership->desired.sync_epoch) {
			return VRES13_OWNERSHIP_ERR_STALE;
		}
		if (identity->request_generation ==
			ownership->desired.request_generation) {
			if (identity->sync_epoch == ownership->desired.sync_epoch &&
			    !vres13_identity_equal(identity, &ownership->desired)) {
				return VRES13_OWNERSHIP_ERR_STALE;
			}
			if (identity->sync_epoch > ownership->desired.sync_epoch &&
			    !identity_equal_except_epoch(identity,
				&ownership->desired)) {
				return VRES13_OWNERSHIP_ERR_STALE;
			}
		}
	}
	ownership->desired = *identity;
	ownership->desired_valid = true;
	retire_stale_staged(ownership);
	return VRES13_OWNERSHIP_OK;
}

enum vres13_ownership_status vres13_ownership_reserve(
	struct vres13_ownership *ownership, uint8_t *slot_index)
{
	if (ownership == NULL || slot_index == NULL) {
		return VRES13_OWNERSHIP_ERR_ARGUMENT;
	}
	if (ownership->counter_exhausted) {
		return VRES13_OWNERSHIP_ERR_EXHAUSTED;
	}
	if (!ownership->desired_valid) {
		return VRES13_OWNERSHIP_ERR_STATE;
	}
	if (ownership->compiler_owned) {
		return VRES13_OWNERSHIP_ERR_BUSY;
	}
	for (uint8_t i = 0U; i < VRES13_PLAN_SLOT_COUNT; ++i) {
		if (ownership->slots[i].state == VRES13_SLOT_FREE) {
			ownership->slots[i].state = VRES13_SLOT_COMPILING;
			ownership->workspace.identity = ownership->desired;
			ownership->workspace.slot_index = i;
			ownership->workspace.copied_bytes = 0U;
			ownership->workspace.candidate_ready = false;
			ownership->compiler_owned = true;
			*slot_index = i;
			return VRES13_OWNERSHIP_OK;
		}
	}
	return VRES13_OWNERSHIP_ERR_BUSY;
}

enum vres13_ownership_status vres13_ownership_compile(
	struct vres13_ownership *ownership, uint8_t slot_index)
{
	struct vres13_bitmap bitmap;
	enum vres13_status status;

	if (ownership == NULL || slot_index >= VRES13_PLAN_SLOT_COUNT) {
		return VRES13_OWNERSHIP_ERR_ARGUMENT;
	}
	if (!current_candidate(ownership, slot_index)) {
		if (ownership->compiler_owned && ownership->workspace.slot_index == slot_index &&
		    ownership->slots[slot_index].state == VRES13_SLOT_COMPILING) {
			release_compiler(ownership, slot_index);
		}
		return VRES13_OWNERSHIP_ERR_STALE;
	}
	bitmap.width = ownership->workspace.identity.width;
	bitmap.height = ownership->workspace.identity.height;
	bitmap.columns = ownership->workspace.identity.bitmap;
	status = vres13_compile(&bitmap, &ownership->workspace.identity.geometry,
		ownership->workspace.identity.content_generation,
		ownership->workspace.identity.geometry_generation,
		&ownership->workspace.compiler, &ownership->workspace.candidate);
	if (status != VRES13_OK) {
		release_compiler(ownership, slot_index);
		return VRES13_OWNERSHIP_ERR_COMPILE;
	}
	ownership->workspace.candidate_ready = true;
	return VRES13_OWNERSHIP_OK;
}

enum vres13_ownership_status vres13_ownership_copy(
	struct vres13_ownership *ownership, uint8_t slot_index, size_t byte_count)
{
	size_t remaining;
	unsigned char *destination;
	const unsigned char *source;

	if (ownership == NULL || slot_index >= VRES13_PLAN_SLOT_COUNT || byte_count == 0U) {
		return VRES13_OWNERSHIP_ERR_ARGUMENT;
	}
	if (!current_candidate(ownership, slot_index)) {
		if (ownership->compiler_owned && ownership->workspace.slot_index == slot_index &&
		    ownership->slots[slot_index].state == VRES13_SLOT_COMPILING) {
			release_compiler(ownership, slot_index);
		}
		return VRES13_OWNERSHIP_ERR_STALE;
	}
	if (!ownership->workspace.candidate_ready ||
	    !plan_matches_identity(&ownership->workspace.candidate,
		&ownership->workspace.identity)) {
		release_compiler(ownership, slot_index);
		return VRES13_OWNERSHIP_ERR_PLAN;
	}
	remaining = sizeof(struct vres13_plan) - ownership->workspace.copied_bytes;
	if (byte_count > remaining) {
		return VRES13_OWNERSHIP_ERR_ARGUMENT;
	}
	destination = (unsigned char *)&ownership->slots[slot_index].plan;
	source = (const unsigned char *)&ownership->workspace.candidate;
	memcpy(destination + ownership->workspace.copied_bytes,
	       source + ownership->workspace.copied_bytes, byte_count);
	ownership->workspace.copied_bytes += byte_count;
	return VRES13_OWNERSHIP_OK;
}

enum vres13_ownership_status vres13_ownership_stage(
	struct vres13_ownership *ownership, uint8_t slot_index)
{
	if (ownership == NULL || slot_index >= VRES13_PLAN_SLOT_COUNT) {
		return VRES13_OWNERSHIP_ERR_ARGUMENT;
	}
	if (!current_candidate(ownership, slot_index)) {
		if (ownership->compiler_owned && ownership->workspace.slot_index == slot_index &&
		    ownership->slots[slot_index].state == VRES13_SLOT_COMPILING) {
			release_compiler(ownership, slot_index);
		}
		return VRES13_OWNERSHIP_ERR_STALE;
	}
	if (!ownership->workspace.candidate_ready ||
	    ownership->workspace.copied_bytes != sizeof(struct vres13_plan) ||
	    !plan_matches_identity(&ownership->slots[slot_index].plan,
		&ownership->workspace.identity)) {
		return VRES13_OWNERSHIP_ERR_PLAN;
	}
	ownership->slots[slot_index].identity = ownership->workspace.identity;
	ownership->slots[slot_index].validation_certified = true;
	ownership->slots[slot_index].state = VRES13_SLOT_STAGED_PENDING;
	ownership->workspace.candidate_ready = false;
	ownership->workspace.copied_bytes = 0U;
	ownership->compiler_owned = true;
	return VRES13_OWNERSHIP_OK;
}

enum vres13_ownership_status vres13_ownership_cancel(
	struct vres13_ownership *ownership, uint8_t slot_index)
{
	if (ownership == NULL || slot_index >= VRES13_PLAN_SLOT_COUNT) {
		return VRES13_OWNERSHIP_ERR_ARGUMENT;
	}
	if (ownership->slots[slot_index].state != VRES13_SLOT_COMPILING &&
	    ownership->slots[slot_index].state != VRES13_SLOT_STAGED_PENDING) {
		return VRES13_OWNERSHIP_ERR_STATE;
	}
	release_compiler(ownership, slot_index);
	return VRES13_OWNERSHIP_OK;
}

static bool token_matches_reservation(const struct vres13_ownership *ownership,
				      const struct vres13_reservation_token *token)
{
	return ownership != NULL && token != NULL &&
		token->slot_index < VRES13_PLAN_SLOT_COUNT &&
		token->reservation_sequence != 0U &&
		ownership->compiler_owned &&
		ownership->active_reservation_sequence ==
			token->reservation_sequence &&
		ownership->slots[token->slot_index].state == VRES13_SLOT_COMPILING &&
		vres13_identity_equal(&ownership->slots[token->slot_index].identity,
			&token->identity);
}

enum vres13_ownership_status vres13_ownership_reserve_token_locked(
	struct vres13_ownership *ownership,
	const struct vres13_identity *identity,
	struct vres13_reservation_token *token)
{
	enum vres13_ownership_status status;

	if (ownership == NULL || token == NULL) {
		return VRES13_OWNERSHIP_ERR_ARGUMENT;
	}
	status = vres13_ownership_set_desired(ownership, identity);
	if (status != VRES13_OWNERSHIP_OK) {
		return status;
	}
	if (ownership->compiler_owned) {
		return VRES13_OWNERSHIP_ERR_BUSY;
	}
	if (ownership->reservation_sequence == UINT32_MAX) {
		ownership->counter_exhausted = true;
		ownership->desired_valid = false;
		return VRES13_OWNERSHIP_ERR_EXHAUSTED;
	}
	for (uint8_t slot = 0U; slot < VRES13_PLAN_SLOT_COUNT; ++slot) {
		if (ownership->slots[slot].state != VRES13_SLOT_FREE) {
			continue;
		}
		++ownership->reservation_sequence;
		ownership->active_reservation_sequence =
			ownership->reservation_sequence;
		ownership->slots[slot].identity = *identity;
		ownership->slots[slot].state = VRES13_SLOT_COMPILING;
		ownership->compiler_owned = true;
		token->slot_index = slot;
		token->reservation_sequence = ownership->reservation_sequence;
		token->identity = *identity;
		return VRES13_OWNERSHIP_OK;
	}
	return VRES13_OWNERSHIP_ERR_BUSY;
}

enum vres13_ownership_status vres13_ownership_token_preflight_locked(
	const struct vres13_ownership *ownership,
	const struct vres13_reservation_token *token)
{
	if (ownership == NULL || token == NULL ||
	    token->slot_index >= VRES13_PLAN_SLOT_COUNT) {
		return VRES13_OWNERSHIP_ERR_ARGUMENT;
	}
	if (!token_matches_reservation(ownership, token) ||
	    !ownership->desired_valid || ownership->counter_exhausted ||
	    !vres13_identity_equal(&ownership->desired, &token->identity) ||
	    ownership->desired.sync_epoch != token->identity.sync_epoch) {
		return VRES13_OWNERSHIP_ERR_STALE;
	}
	return VRES13_OWNERSHIP_OK;
}

enum vres13_ownership_status vres13_ownership_compile_private(
	struct vres13_owner_workspace *workspace,
	const struct vres13_reservation_token *token)
{
	struct vres13_bitmap bitmap;
	enum vres13_status status;

	if (workspace == NULL || token == NULL ||
	    token->slot_index >= VRES13_PLAN_SLOT_COUNT) {
		return VRES13_OWNERSHIP_ERR_ARGUMENT;
	}
	/* Do not consult desired, slot state, or exhaustion here. */
	workspace->identity = token->identity;
	workspace->slot_index = token->slot_index;
	workspace->reservation_sequence = token->reservation_sequence;
	workspace->copied_bytes = 0U;
	workspace->candidate_ready = false;
	bitmap.width = token->identity.width;
	bitmap.height = token->identity.height;
	bitmap.columns = token->identity.bitmap;
	status = vres13_compile(&bitmap, &token->identity.geometry,
		token->identity.content_generation,
		token->identity.geometry_generation,
		&workspace->compiler, &workspace->candidate);
	if (status != VRES13_OK) {
		return VRES13_OWNERSHIP_ERR_COMPILE;
	}
	workspace->candidate_ready = true;
	return VRES13_OWNERSHIP_OK;
}

enum vres13_ownership_status vres13_ownership_copy_complete_private(
	struct vres13_plan *reserved_plan,
	const struct vres13_owner_workspace *workspace,
	const struct vres13_reservation_token *token)
{
	if (reserved_plan == NULL || workspace == NULL || token == NULL ||
	    !workspace->candidate_ready ||
	    workspace->slot_index != token->slot_index ||
	    workspace->reservation_sequence != token->reservation_sequence ||
	    !vres13_identity_equal(&workspace->identity, &token->identity) ||
	    !plan_matches_identity(&workspace->candidate, &token->identity)) {
		return VRES13_OWNERSHIP_ERR_PLAN;
	}
	memcpy(reserved_plan, &workspace->candidate, sizeof(*reserved_plan));
	return VRES13_OWNERSHIP_OK;
}

void vres13_ownership_validate_complete_private(
	const struct vres13_plan *reserved_plan,
	const struct vres13_reservation_token *token,
	struct vres13_plan_validation *validation)
{
	if (validation == NULL) {
		return;
	}
	memset(validation, 0, sizeof(*validation));
	if (token != NULL) {
		validation->token = *token;
	}
	validation->complete = reserved_plan != NULL && token != NULL &&
		plan_matches_identity(reserved_plan, &token->identity);
}

enum vres13_ownership_status vres13_ownership_stage_token_locked(
	struct vres13_ownership *ownership,
	const struct vres13_reservation_token *token,
	const struct vres13_plan_validation *validation)
{
	enum vres13_ownership_status status =
		vres13_ownership_token_preflight_locked(ownership, token);

	if (status != VRES13_OWNERSHIP_OK) {
		return status;
	}
	if (validation == NULL || !validation->complete ||
	    validation->token.slot_index != token->slot_index ||
	    validation->token.reservation_sequence != token->reservation_sequence ||
	    !vres13_identity_equal(&validation->token.identity, &token->identity)) {
		return VRES13_OWNERSHIP_ERR_PLAN;
	}
	ownership->slots[token->slot_index].identity = token->identity;
	ownership->slots[token->slot_index].validation_certified = true;
	ownership->slots[token->slot_index].state = VRES13_SLOT_STAGED_PENDING;
	ownership->active_reservation_sequence = 0U;
	ownership->workspace.candidate_ready = false;
	ownership->workspace.copied_bytes = 0U;
	return VRES13_OWNERSHIP_OK;
}

enum vres13_ownership_status vres13_ownership_cancel_token_locked(
	struct vres13_ownership *ownership,
	const struct vres13_reservation_token *token)
{
	if (ownership == NULL || token == NULL ||
	    token->slot_index >= VRES13_PLAN_SLOT_COUNT) {
		return VRES13_OWNERSHIP_ERR_ARGUMENT;
	}
	if (!token_matches_reservation(ownership, token)) {
		return VRES13_OWNERSHIP_ERR_STALE;
	}
	release_compiler(ownership, token->slot_index);
	return VRES13_OWNERSHIP_OK;
}

enum vres13_ownership_status vres13_ownership_simulate_activation(
	struct vres13_ownership *ownership, uint8_t slot_index)
{
	if (ownership == NULL || slot_index >= VRES13_PLAN_SLOT_COUNT) {
		return VRES13_OWNERSHIP_ERR_ARGUMENT;
	}
	if (ownership->slots[slot_index].state != VRES13_SLOT_STAGED_PENDING ||
	    !ownership->desired_valid || ownership->counter_exhausted ||
	    !vres13_identity_equal(&ownership->slots[slot_index].identity,
		&ownership->desired)) {
		return VRES13_OWNERSHIP_ERR_STATE;
	}
	for (size_t i = 0U; i < VRES13_PLAN_SLOT_COUNT; ++i) {
		if (ownership->slots[i].state == VRES13_SLOT_ACTIVE) {
			ownership->slots[i].state = VRES13_SLOT_FREE;
		}
	}
	ownership->slots[slot_index].state = VRES13_SLOT_ACTIVE;
	ownership->compiler_owned = false;
	return VRES13_OWNERSHIP_OK;
}

bool vres13_generation_advance(uint32_t *value)
{
	if (value == NULL || *value == UINT32_MAX) {
		return false;
	}
	++*value;
	return true;
}

static enum vres13_ownership_status advance_owned_counter(
	struct vres13_ownership *ownership, uint32_t *value)
{
	if (ownership == NULL || value == NULL) {
		return VRES13_OWNERSHIP_ERR_ARGUMENT;
	}
	if (ownership->counter_exhausted || !vres13_generation_advance(value)) {
		ownership->counter_exhausted = true;
		ownership->desired_valid = false;
		return VRES13_OWNERSHIP_ERR_EXHAUSTED;
	}
	retire_stale_staged(ownership);
	return VRES13_OWNERSHIP_OK;
}

enum vres13_ownership_status vres13_ownership_advance_request(
	struct vres13_ownership *ownership)
{
	if (ownership == NULL) {
		return VRES13_OWNERSHIP_ERR_ARGUMENT;
	}
	return advance_owned_counter(ownership,
		&ownership->desired.request_generation);
}

enum vres13_ownership_status vres13_ownership_advance_epoch(
	struct vres13_ownership *ownership)
{
	if (ownership == NULL) {
		return VRES13_OWNERSHIP_ERR_ARGUMENT;
	}
	return advance_owned_counter(ownership, &ownership->desired.sync_epoch);
}
