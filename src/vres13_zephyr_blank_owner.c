#include "vres13_zephyr_display_owner.h"

#include <errno.h>

static const uint8_t zero_frame[5] = { 0U, 0U, 0U, 0U, 0U };

static int write_token_zero(const struct vres13_dop_operation_token *token)
{
	return vres13_zephyr_display_owner_write_locked(token->frame);
}

static struct vres13_display_blank_bridge_result run_blank(
	struct vres13_publication_state *publication, bool require_ineligible)
{
	struct vres13_display_blank_bridge_result result = {
		.begin_status = VRES13_DOP_ERR_ARGUMENT, .driver_result = -EINVAL,
		.complete_status = VRES13_DOP_ERR_STATE,
	};
	struct vres13_dop_operation_token token;
	struct vres13_lock_ops *lock;
	vres13_lock_key_t key;

	if (publication == NULL) return result;
	vres13_zephyr_display_owner_io_lock();
	lock = &publication->runtime.control_lock;
	key = lock->lock(lock->context);
	result.begin_status = vres13_publication_blank_begin_locked(
		publication, zero_frame, &token);
	if (result.begin_status != VRES13_DOP_OK) {
		result.blank_record_valid = publication->display.blank_record_valid;
		result.blank_policy_valid = publication->blank_policy_valid;
		lock->unlock(lock->context, key);
		vres13_zephyr_display_owner_io_unlock();
		return result;
	}
	result.authorization_eligible_at_begin =
		token.authorization_eligible_at_begin;
	lock->unlock(lock->context, key);

	if (require_ineligible && result.authorization_eligible_at_begin)
		result.driver_result = -EPERM;
	else {
		result.driver_attempted = true;
		result.driver_result = write_token_zero(&token); /* exactly one */
	}

	key = lock->lock(lock->context);
	result.complete_status = vres13_publication_blank_complete_locked(
		publication, &token, result.driver_result);
	result.blank_record_valid = publication->display.blank_record_valid;
	result.blank_policy_valid = publication->blank_policy_valid;
	lock->unlock(lock->context, key);
	vres13_zephyr_display_owner_io_unlock();
	return result;
}

struct vres13_display_blank_bridge_result
vres13_zephyr_display_owner_blank_ineligible(
	struct vres13_publication_state *publication)
{
	return run_blank(publication, true);
}

struct vres13_display_blank_bridge_result
vres13_zephyr_display_owner_blank_qualified(
	struct vres13_publication_state *publication)
{
	return run_blank(publication, false);
}
