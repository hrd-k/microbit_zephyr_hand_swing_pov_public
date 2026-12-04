#ifndef VRES13_RUNTIME_COMPILER_H
#define VRES13_RUNTIME_COMPILER_H

#include "vres13_ownership.h"

#include <stdbool.h>
#include <stdint.h>

struct vres13_runtime_compiler;

typedef uintptr_t vres13_lock_key_t;

struct vres13_lock_ops {
	void *context;
	vres13_lock_key_t (*lock)(void *context);
	void (*unlock)(void *context, vres13_lock_key_t key);
};

struct vres13_compiler_diagnostics {
	uint32_t requests;
	uint32_t coalesced;
	uint32_t compiled;
	uint32_t staged;
	uint32_t stale_retired;
	uint32_t rejected;
	uint32_t exhausted;
};

enum vres13_runtime_hook_point {
	VRES13_RUNTIME_HOOK_BEFORE_RESERVE = 0,
	VRES13_RUNTIME_HOOK_DURING_COMPILE,
	VRES13_RUNTIME_HOOK_DURING_COPY,
	VRES13_RUNTIME_HOOK_BEFORE_STAGE
};

typedef void (*vres13_runtime_test_hook_t)(
	struct vres13_runtime_compiler *runtime,
	enum vres13_runtime_hook_point point, void *context);

struct vres13_runtime_compiler {
	/* All mailbox, diagnostics, and ownership metadata use this control lock. */
	struct vres13_identity mailbox;
	struct vres13_lock_ops control_lock;
	struct vres13_compiler_diagnostics diagnostics;
	bool mailbox_valid;
	bool request_pending;
	bool failed_closed;

	/* Private to the one logical compiler owner after initialization. */
	struct vres13_ownership ownership;

	/* Host tests only; production initialization leaves these null. */
	vres13_runtime_test_hook_t test_hook;
	void *test_hook_context;
};

enum vres13_runtime_status {
	VRES13_RUNTIME_OK = 0,
	VRES13_RUNTIME_IDLE,
	VRES13_RUNTIME_STALE,
	VRES13_RUNTIME_REJECTED,
	VRES13_RUNTIME_EXHAUSTED
};

struct vres13_identity vres13_runtime_boot_identity(void);
void vres13_runtime_init(struct vres13_runtime_compiler *runtime,
			 const struct vres13_lock_ops *lock_ops);
enum vres13_runtime_status vres13_runtime_submit(
	struct vres13_runtime_compiler *runtime,
	const struct vres13_identity *identity);
/* Ordinary submit with control_lock already held.  This retains the exact
 * validation and monotonic rules of vres13_runtime_submit(). */
enum vres13_runtime_status vres13_runtime_submit_locked(
	struct vres13_runtime_compiler *runtime,
	const struct vres13_identity *identity);
/* Dedicated recovery primitive. The caller holds control_lock and must have
 * proved that identity is an exact certified-ACTIVE replay. This does not
 * relax vres13_runtime_submit()'s ordinary monotonic identity rules. */
enum vres13_runtime_status vres13_runtime_submit_replay_locked(
	struct vres13_runtime_compiler *runtime,
	const struct vres13_identity *identity);
enum vres13_runtime_status vres13_runtime_compile_one(
	struct vres13_runtime_compiler *runtime);
void vres13_runtime_get_diagnostics(
	struct vres13_runtime_compiler *runtime,
	struct vres13_compiler_diagnostics *diagnostics);
void vres13_runtime_set_test_hook(struct vres13_runtime_compiler *runtime,
				  vres13_runtime_test_hook_t hook,
				  void *context);

#endif
