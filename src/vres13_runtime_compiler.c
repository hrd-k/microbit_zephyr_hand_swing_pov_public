#include "vres13_runtime_compiler.h"

#include <limits.h>
#include <string.h>

#ifndef VRES13_BOOT_GAIN_Q30
#define VRES13_BOOT_GAIN_Q30 28811516
#endif

const uint32_t vres13_runtime_boot_gain_q30 = (uint32_t)VRES13_BOOT_GAIN_Q30;

static bool identity_valid(const struct vres13_identity *identity)
{
	if (identity == NULL || identity->width != VRES13_WIDTH ||
	    identity->height != VRES13_HEIGHT) {
		return false;
	}
	for (size_t x = 0U; x < VRES13_WIDTH; ++x) {
		if ((identity->bitmap[x] & (uint16_t)~VRES13_VALID_MASK) != 0U) {
			return false;
		}
	}
	return true;
}

struct vres13_identity vres13_runtime_boot_identity(void)
{
#if defined(VRES13_BOOT_BITMAP_ROBOT_FACE)
	static const uint16_t boot_bitmap[VRES13_WIDTH] = {
		0x07fcU, 0x0ffeU, 0x1c07U, 0x1803U,
		0x1b9bU, 0x1bdbU, 0x1adbU, 0x1bc3U,
		0x1bc3U, 0x1adbU, 0x1bdbU, 0x1b9bU,
		0x1803U, 0x1c07U, 0x0ffeU, 0x07fcU
	};
#elif defined(VRES13_BOOT_BITMAP_ASYM_SPARSE)
	static const uint16_t boot_bitmap[VRES13_WIDTH] = {
		0x1003U, 0x0001U, 0x0004U, 0x0400U,
		0x0808U, 0x0001U, 0x0010U, 0x0040U,
		0x0202U, 0x0020U, 0x1100U, 0x0004U,
		0x0080U, 0x0800U, 0x0018U, 0x1400U
	};
#else
	static const uint16_t boot_bitmap[VRES13_WIDTH] = {
		0x1fffU, 0x1001U, 0x1001U, 0x1001U,
		0x1001U, 0x1001U, 0x1001U, 0x1001U,
		0x1001U, 0x1001U, 0x1001U, 0x1001U,
		0x1001U, 0x1001U, 0x1001U, 0x1fffU
	};
#endif
	struct vres13_identity identity;

	memset(&identity, 0, sizeof(identity));
	identity.width = VRES13_WIDTH;
	identity.height = VRES13_HEIGHT;
	memcpy(identity.bitmap, boot_bitmap, sizeof(boot_bitmap));
	identity.content_id = 1U;
	identity.content_generation = 1U;
	identity.frame_generation = 1U;
	identity.geometry_id = 1U;
	identity.geometry = vres13_default_geometry;
	identity.geometry.pitch_q30 = UINT32_C(1408) << 15;
	identity.geometry.origin_q30 =
		(UINT32_C(1) << 30) / 2U - 8U * identity.geometry.pitch_q30;
	identity.geometry.gain_q30 =
		*(const volatile uint32_t *)&vres13_runtime_boot_gain_q30;
	identity.geometry_generation = 1U;
	identity.request_generation = 1U;
	identity.sync_epoch = 1U;
	return identity;
}

static bool equal_except_epoch(const struct vres13_identity *a,
			       const struct vres13_identity *b)
{
	struct vres13_identity ac = *a;
	struct vres13_identity bc = *b;

	ac.sync_epoch = 0U;
	bc.sync_epoch = 0U;
	return vres13_identity_equal(&ac, &bc);
}

static bool monotonic_after(const struct vres13_identity *next,
			    const struct vres13_identity *current)
{
	if (next->request_generation < current->request_generation ||
	    next->sync_epoch < current->sync_epoch) {
		return false;
	}
	if (next->request_generation == current->request_generation) {
		if (next->sync_epoch == current->sync_epoch) {
			return vres13_identity_equal(next, current);
		}
		return equal_except_epoch(next, current);
	}
	return true;
}

static vres13_lock_key_t lock_control(struct vres13_runtime_compiler *runtime)
{
	return runtime->control_lock.lock(runtime->control_lock.context);
}

static void unlock_control(struct vres13_runtime_compiler *runtime,
			   vres13_lock_key_t key)
{
	runtime->control_lock.unlock(runtime->control_lock.context, key);
}

static void run_test_hook(struct vres13_runtime_compiler *runtime,
			  enum vres13_runtime_hook_point point)
{
	vres13_runtime_test_hook_t hook;
	void *context;
	vres13_lock_key_t key = lock_control(runtime);

	hook = runtime->test_hook;
	context = runtime->test_hook_context;
	unlock_control(runtime, key);
	if (hook != NULL) {
		hook(runtime, point, context);
	}
}

void vres13_runtime_init(struct vres13_runtime_compiler *runtime,
			 const struct vres13_lock_ops *lock_ops)
{
	if (runtime == NULL) {
		return;
	}
	memset(runtime, 0, sizeof(*runtime));
	if (lock_ops != NULL) {
		runtime->control_lock = *lock_ops;
	}
	vres13_ownership_init(&runtime->ownership);
}

enum vres13_runtime_status vres13_runtime_submit_locked(
	struct vres13_runtime_compiler *runtime,
	const struct vres13_identity *identity)
{
	if (runtime == NULL || !identity_valid(identity)) {
		return VRES13_RUNTIME_REJECTED;
	}
	if (runtime->failed_closed || identity->request_generation == UINT32_MAX ||
	    identity->sync_epoch == UINT32_MAX) {
		runtime->failed_closed = true;
		++runtime->diagnostics.exhausted;
		return VRES13_RUNTIME_EXHAUSTED;
	}
	if (runtime->mailbox_valid && !monotonic_after(identity, &runtime->mailbox)) {
		++runtime->diagnostics.rejected;
		return VRES13_RUNTIME_REJECTED;
	}
	if (runtime->request_pending &&
	    !vres13_identity_equal(identity, &runtime->mailbox)) {
		++runtime->diagnostics.coalesced;
	}
	runtime->mailbox = *identity;
	runtime->mailbox_valid = true;
	runtime->request_pending = true;
	++runtime->diagnostics.requests;
	return VRES13_RUNTIME_OK;
}

enum vres13_runtime_status vres13_runtime_submit(
	struct vres13_runtime_compiler *runtime,
	const struct vres13_identity *identity)
{
	vres13_lock_key_t key;
	enum vres13_runtime_status status;

	if (runtime == NULL || runtime->control_lock.lock == NULL ||
	    runtime->control_lock.unlock == NULL)
		return VRES13_RUNTIME_REJECTED;
	key = lock_control(runtime);
	status = vres13_runtime_submit_locked(runtime, identity);
	unlock_control(runtime, key);
	return status;
}

enum vres13_runtime_status vres13_runtime_submit_replay_locked(
	struct vres13_runtime_compiler *runtime,
	const struct vres13_identity *identity)
{
	enum vres13_ownership_status ownership_status;

	if (runtime == NULL || !identity_valid(identity) ||
	    !runtime->mailbox_valid || runtime->failed_closed ||
	    identity->request_generation <= runtime->mailbox.request_generation ||
	    identity->sync_epoch <= runtime->mailbox.sync_epoch) {
		return VRES13_RUNTIME_REJECTED;
	}
	if (identity->request_generation == UINT32_MAX ||
	    identity->sync_epoch == UINT32_MAX ||
	    runtime->diagnostics.requests == UINT32_MAX ||
	    (runtime->request_pending &&
	     !vres13_identity_equal(identity, &runtime->mailbox) &&
	     runtime->diagnostics.coalesced == UINT32_MAX)) {
		runtime->failed_closed = true;
		if (runtime->diagnostics.exhausted != UINT32_MAX)
			++runtime->diagnostics.exhausted;
		return VRES13_RUNTIME_EXHAUSTED;
	}
	/* A higher request and epoch make ownership_set_desired nonfailing except
	 * for an already exhausted/corrupt ownership object, checked by caller. */
	ownership_status = vres13_ownership_set_desired(&runtime->ownership,
		identity);
	if (ownership_status != VRES13_OWNERSHIP_OK) {
		runtime->failed_closed = true;
		if (runtime->diagnostics.exhausted != UINT32_MAX)
			++runtime->diagnostics.exhausted;
		return ownership_status == VRES13_OWNERSHIP_ERR_EXHAUSTED ?
			VRES13_RUNTIME_EXHAUSTED : VRES13_RUNTIME_REJECTED;
	}
	if (runtime->request_pending &&
	    !vres13_identity_equal(identity, &runtime->mailbox))
		++runtime->diagnostics.coalesced;
	runtime->mailbox = *identity;
	runtime->mailbox_valid = true;
	runtime->request_pending = true;
	++runtime->diagnostics.requests;
	return VRES13_RUNTIME_OK;
}

enum vres13_runtime_status vres13_runtime_compile_one(
	struct vres13_runtime_compiler *runtime)
{
	struct vres13_identity requested;
	struct vres13_reservation_token token;
	struct vres13_plan_validation validation;
	enum vres13_ownership_status status;
	vres13_lock_key_t key;
	bool slot_reserved = false;

	if (runtime == NULL || runtime->control_lock.lock == NULL ||
	    runtime->control_lock.unlock == NULL) {
		return VRES13_RUNTIME_REJECTED;
	}
	key = lock_control(runtime);
	if (runtime->failed_closed) {
		unlock_control(runtime, key);
		return VRES13_RUNTIME_EXHAUSTED;
	}
	if (!runtime->request_pending) {
		unlock_control(runtime, key);
		return VRES13_RUNTIME_IDLE;
	}
	requested = runtime->mailbox;
	runtime->request_pending = false;
	unlock_control(runtime, key);

	/* Deterministic Host hook: replacement can win before reservation. */
	run_test_hook(runtime, VRES13_RUNTIME_HOOK_BEFORE_RESERVE);
	key = lock_control(runtime);
	if (runtime->failed_closed) {
		unlock_control(runtime, key);
		return VRES13_RUNTIME_EXHAUSTED;
	}
	if (runtime->request_pending || !runtime->mailbox_valid ||
	    !vres13_identity_equal(&requested, &runtime->mailbox)) {
		++runtime->diagnostics.stale_retired;
		unlock_control(runtime, key);
		return VRES13_RUNTIME_STALE;
	}
	status = vres13_ownership_reserve_token_locked(&runtime->ownership,
		&requested, &token);
	unlock_control(runtime, key);
	if (status != VRES13_OWNERSHIP_OK) {
		goto rejected;
	}
	slot_reserved = true;

	/* Only token identity and compiler-private workspace are read here. */
	run_test_hook(runtime, VRES13_RUNTIME_HOOK_DURING_COMPILE);
	status = vres13_ownership_compile_private(&runtime->ownership.workspace,
		&token);
	if (status != VRES13_OWNERSHIP_OK) {
		goto rejected;
	}

	/* Pre-copy is a locked cancellation point, never the final freshness test. */
	key = lock_control(runtime);
	status = vres13_ownership_token_preflight_locked(&runtime->ownership,
		&token);
	if (runtime->failed_closed) {
		(void)vres13_ownership_cancel_token_locked(&runtime->ownership, &token);
		unlock_control(runtime, key);
		return VRES13_RUNTIME_EXHAUSTED;
	}
	if (status == VRES13_OWNERSHIP_OK &&
	    (runtime->request_pending || !runtime->mailbox_valid ||
	     !vres13_identity_equal(&requested, &runtime->mailbox))) {
		status = VRES13_OWNERSHIP_ERR_STALE;
	}
	if (status != VRES13_OWNERSHIP_OK) {
		(void)vres13_ownership_cancel_token_locked(&runtime->ownership, &token);
		++runtime->diagnostics.stale_retired;
		unlock_control(runtime, key);
		return VRES13_RUNTIME_STALE;
	}
	unlock_control(runtime, key);

	status = vres13_ownership_copy_complete_private(
		&runtime->ownership.slots[token.slot_index].plan,
		&runtime->ownership.workspace, &token);
	if (status != VRES13_OWNERSHIP_OK) {
		goto rejected;
	}
	/* End-of-copy interleave: the slot is still exclusively COMPILING. */
	run_test_hook(runtime, VRES13_RUNTIME_HOOK_DURING_COPY);
	vres13_ownership_validate_complete_private(
		&runtime->ownership.slots[token.slot_index].plan, &token, &validation);
	run_test_hook(runtime, VRES13_RUNTIME_HOOK_BEFORE_STAGE);

	/* Final token, identity, epoch, state, freshness and exhaustion transaction. */
	key = lock_control(runtime);
	if (runtime->failed_closed) {
		(void)vres13_ownership_cancel_token_locked(&runtime->ownership, &token);
		unlock_control(runtime, key);
		return VRES13_RUNTIME_EXHAUSTED;
	}
	if (runtime->request_pending || !runtime->mailbox_valid ||
	    !vres13_identity_equal(&requested, &runtime->mailbox)) {
		(void)vres13_ownership_cancel_token_locked(&runtime->ownership, &token);
		++runtime->diagnostics.stale_retired;
		unlock_control(runtime, key);
		return VRES13_RUNTIME_STALE;
	}
	status = vres13_ownership_stage_token_locked(&runtime->ownership, &token,
		&validation);
	if (status == VRES13_OWNERSHIP_OK) {
		++runtime->diagnostics.compiled;
		++runtime->diagnostics.staged;
		unlock_control(runtime, key);
		return VRES13_RUNTIME_OK;
	}
	(void)vres13_ownership_cancel_token_locked(&runtime->ownership, &token);
	slot_reserved = false;
	unlock_control(runtime, key);

rejected:
	/* Cleanup and diagnostics are one locked transaction; ACTIVE is untouched. */
	key = lock_control(runtime);
	if (slot_reserved) {
		(void)vres13_ownership_cancel_token_locked(&runtime->ownership, &token);
	}
	++runtime->diagnostics.rejected;
	if (status == VRES13_OWNERSHIP_ERR_EXHAUSTED) {
		runtime->failed_closed = true;
		++runtime->diagnostics.exhausted;
		unlock_control(runtime, key);
		return VRES13_RUNTIME_EXHAUSTED;
	}
	unlock_control(runtime, key);
	return VRES13_RUNTIME_REJECTED;
}

void vres13_runtime_get_diagnostics(
	struct vres13_runtime_compiler *runtime,
	struct vres13_compiler_diagnostics *diagnostics)
{
	vres13_lock_key_t key;

	if (runtime == NULL || diagnostics == NULL ||
	    runtime->control_lock.lock == NULL || runtime->control_lock.unlock == NULL) {
		return;
	}
	key = lock_control(runtime);
	*diagnostics = runtime->diagnostics;
	unlock_control(runtime, key);
}

void vres13_runtime_set_test_hook(struct vres13_runtime_compiler *runtime,
				  vres13_runtime_test_hook_t hook,
				  void *context)
{
	vres13_lock_key_t key;

	if (runtime == NULL || runtime->control_lock.lock == NULL ||
	    runtime->control_lock.unlock == NULL) {
		return;
	}
	key = lock_control(runtime);
	runtime->test_hook = hook;
	runtime->test_hook_context = context;
	unlock_control(runtime, key);
}
