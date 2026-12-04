#include "vres13_publication_state.h"
#include "vres13_zephyr_rng64.h"
#include "vres13_zephyr_display_owner.h"
#include "vres13_zephyr_sensor_adapter.h"
#if defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE)
#include "vres13_zephyr_dynamic_face_owner.h"
#endif
#if defined(M6_VRES13_WEB2)
#include "vres13_zephyr_web2_owner.h"
#if defined(M6_VRES13_WEB2_HEALTH_DIAG)
#include "vres13_liveness_record.h"
#endif
#include "vres13_zephyr_liveness.h"
#endif
#if defined(M6_VRES13_WEB3)
#include "vres13_zephyr_web3_owner.h"
#endif

#include <zephyr/kernel.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/sys/printk.h>

#include "vres13_console_tx.h"
#define printk(...) VRES13_PRINTK(__VA_ARGS__)

#include <string.h>

#define VRES13_COMPILER_STACK_SIZE 3072
#define VRES13_COMPILER_PRIORITY 7

BUILD_ASSERT(VRES13_PLAN_SLOT_COUNT == 2U, "PROD-b3 requires exactly two slots");
BUILD_ASSERT(VRES13_WIDTH == 16U && VRES13_HEIGHT == 13U,
	     "PROD-b3 requires the exact 13x16 format");
BUILD_ASSERT(sizeof(struct vres13_plan) <= 720U, "plan size ceiling exceeded");
BUILD_ASSERT(sizeof(struct vres13_compile_workspace) <= 1536U,
		     "compiler workspace ceiling exceeded");
BUILD_ASSERT(sizeof(struct vres13_owner_workspace) <= 2304U,
		     "compiler owner workspace ceiling exceeded");

#define VRES13_H3A_INITIAL_SYNC_EPOCH UINT32_C(1)
#define VRES13_H3A_TEST_POLICY_ID UINT32_C(1)
#define VRES13_P4_MAX_FRESHNESS_US UINT64_C(10000)

static struct vres13_publication_state publication;
static struct k_spinlock mailbox_spinlock;
K_SEM_DEFINE(compiler_wakeup, 0, 1);

#if defined(M6_VRES13_WEB2_HEALTH_DIAG)
#define VRES13_HEALTH_STACK_SIZE 1536
#define VRES13_HEALTH_PRIORITY 11
#define VRES13_HEALTH_PERIOD_SECONDS 5
static uint32_t boot_reset_cause;
static char health_line[VRES13_LIVENESS_LINE_CAPACITY];
K_SEM_DEFINE(health_start, 0, 1);

static void health_thread(void *a, void *b, void *c)
{
	ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(c);
	k_sem_take(&health_start, K_FOREVER);
	for (;;) {
		struct vres13_publication_health_snapshot s;
		struct vres13_console_tx_diagnostics tx;
		struct vres13_liveness_record r = { 0 };
		k_sleep(K_SECONDS(VRES13_HEALTH_PERIOD_SECONDS));
		vres13_publication_get_health_snapshot(&publication, &s);
		vres13_console_tx_get_diagnostics(&tx);
		r.boot_id = publication.runtime_instance_id;
		r.uptime_ms = (uint64_t)k_uptime_get();
		r.reset_cause = boot_reset_cause;
		r.sensor_samples = vres13_zephyr_liveness_get(VRES13_LIVE_SENSOR_SAMPLE);
		r.sensor_events = vres13_zephyr_liveness_get(VRES13_LIVE_SENSOR_EVENT);
		r.compiler_wakes = vres13_zephyr_liveness_get(VRES13_LIVE_COMPILER_WAKE);
		r.compiler_passes = vres13_zephyr_liveness_get(VRES13_LIVE_COMPILER_PASS);
		r.web2_wakes = vres13_zephyr_liveness_get(VRES13_LIVE_WEB2_WAKE);
		r.web2_loops = vres13_zephyr_liveness_get(VRES13_LIVE_WEB2_LOOP);
		r.active_ticks = vres13_zephyr_liveness_get(VRES13_LIVE_ACTIVE_TICK);
		r.active_updates = vres13_zephyr_liveness_get(VRES13_LIVE_ACTIVE_UPDATE);
		r.web2_ack_complete = vres13_zephyr_liveness_get(VRES13_LIVE_WEB2_ACK_COMPLETE);
		r.web2_snapshot_complete = vres13_zephyr_liveness_get(VRES13_LIVE_WEB2_SNAPSHOT_COMPLETE);
		r.web2_decision_complete = vres13_zephyr_liveness_get(VRES13_LIVE_WEB2_DECISION_COMPLETE);
		r.web2_diag_attempt = vres13_zephyr_liveness_get(VRES13_LIVE_WEB2_DIAG_ATTEMPT);
		r.web2_diag_complete = vres13_zephyr_liveness_get(VRES13_LIVE_WEB2_DIAG_COMPLETE);
		r.web2_rx_stats_complete = vres13_zephyr_liveness_get(VRES13_LIVE_WEB2_RX_STATS_COMPLETE);
		r.accepted_epoch = s.accepted_sync_epoch;
		r.mailbox_request = s.mailbox_request;
		r.staged_request = s.staged_request;
		r.active_request = s.active_request;
		r.console_attempts = tx.attempts;
		r.console_completions = tx.completions;
		r.console_active = tx.active;
		r.failed_closed = s.failed_closed ? 1U : 0U;
		if (vres13_liveness_format(health_line, sizeof(health_line), &r) > 0)
			(void)vres13_console_tx_try_line(health_line);
	}
}

K_THREAD_DEFINE(vres13_health_thread_id, VRES13_HEALTH_STACK_SIZE,
	health_thread, NULL, NULL, NULL, VRES13_HEALTH_PRIORITY, 0, 0);
#endif

#if defined(CONFIG_INIT_STACKS) && defined(CONFIG_THREAD_STACK_INFO)
K_SEM_DEFINE(resource_measure_wakeup, 0, 1);
#endif

static vres13_lock_key_t zephyr_lock(void *context)
{
	k_spinlock_key_t key = k_spin_lock(context);
	vres13_lock_key_t stored = 0U;

	BUILD_ASSERT(sizeof(key) <= sizeof(stored), "spinlock key does not fit");
	memcpy(&stored, &key, sizeof(key));
	return stored;
}

static void zephyr_unlock(void *context, vres13_lock_key_t value)
{
	k_spinlock_key_t key;

	memcpy(&key, &value, sizeof(key));
	k_spin_unlock(context, key);
}

static void compiler_thread(void *a, void *b, void *c)
{
	ARG_UNUSED(a);
	ARG_UNUSED(b);
	ARG_UNUSED(c);

	for (;;) {
		enum vres13_runtime_status status;

		k_sem_take(&compiler_wakeup, K_FOREVER);
		#if defined(M6_VRES13_WEB2)
		vres13_zephyr_liveness_note(VRES13_LIVE_COMPILER_WAKE);
		#endif
		do {
			status = vres13_runtime_compile_one(&publication.runtime);
			#if defined(M6_VRES13_WEB2)
			vres13_zephyr_liveness_note(VRES13_LIVE_COMPILER_PASS);
			#endif
		} while (status == VRES13_RUNTIME_STALE ||
			 status == VRES13_RUNTIME_OK);
#if defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE)
		vres13_zephyr_dynamic_face_owner_notify();
#endif
#if defined(M6_VRES13_WEB2)
		vres13_zephyr_web2_owner_notify();
#endif
#if defined(M6_VRES13_WEB3)
		vres13_zephyr_web3_owner_notify();
#endif
		if (status == VRES13_RUNTIME_IDLE) {
			struct vres13_compiler_diagnostics diagnostics;

			vres13_runtime_get_diagnostics(&publication.runtime, &diagnostics);
			printk("# PUB_H3A_RESULT=STAGED req=%u compiled=%u "
			       "staged=%u stale=%u rejected=%u exhausted=%u "
#if defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE) || defined(M6_VRES13_WEB2) || defined(M6_VRES13_WEB3)
			       "publication=dynamic nonzero_output=active_owner "
#else
			       "publication=disabled nonzero_output=disabled "
#endif
			       "instance=RNG64_ACCEPTED\n",
			       diagnostics.requests, diagnostics.compiled,
			       diagnostics.staged, diagnostics.stale_retired,
			       diagnostics.rejected, diagnostics.exhausted);
#if defined(CONFIG_INIT_STACKS) && defined(CONFIG_THREAD_STACK_INFO)
			k_sem_give(&resource_measure_wakeup);
#endif
		} else {
#if defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE) || defined(M6_VRES13_WEB2) || defined(M6_VRES13_WEB3)
			vres13_publication_fail_closed(&publication);
#if defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE)
			vres13_zephyr_dynamic_face_owner_notify();
#endif
#if defined(M6_VRES13_WEB2)
			vres13_zephyr_web2_owner_notify();
#endif
#if defined(M6_VRES13_WEB3)
			vres13_zephyr_web3_owner_notify();
#endif
#endif
			printk("# PUB_H3A_RESULT=BLOCKED status=%d "
			       "publication=disabled nonzero_output=disabled "
			       "instance=RNG64_ACCEPTED\n", status);
		}
	}
}

K_THREAD_DEFINE(vres13_compiler_thread_id, VRES13_COMPILER_STACK_SIZE,
		compiler_thread, NULL, NULL, NULL, VRES13_COMPILER_PRIORITY, 0, 0);

#if defined(CONFIG_INIT_STACKS) && defined(CONFIG_THREAD_STACK_INFO)
#define VRES13_RESOURCE_MEASURE_STACK_SIZE 1024
#define VRES13_RESOURCE_MEASURE_PRIORITY 8

static void resource_measure_thread(void *a, void *b, void *c)
{
	size_t unused = 0U;
	size_t total;
	int error;

	ARG_UNUSED(a);
	ARG_UNUSED(b);
	ARG_UNUSED(c);

	k_sem_take(&resource_measure_wakeup, K_FOREVER);
	/* The compiler has completed Boot compilation and blocked for new work. */
	total = vres13_compiler_thread_id->stack_info.size;
	error = k_thread_stack_space_get(vres13_compiler_thread_id, &unused);
	if (error != 0) {
		printk("# PROD_B3_COMPILER_STACK status=API_ERROR error=%d\n", error);
	} else if (unused > total) {
		printk("# PROD_B3_COMPILER_STACK status=INVALID total=%zu "
		       "unused=%zu error=unused_exceeds_total\n",
		       total, unused);
	} else {
		printk("# PROD_B3_COMPILER_STACK status=OK total=%zu used=%zu "
		       "unused=%zu\n",
		       total, total - unused, unused);
	}
}

K_THREAD_DEFINE(vres13_resource_measure_thread_id,
		VRES13_RESOURCE_MEASURE_STACK_SIZE, resource_measure_thread,
		NULL, NULL, NULL, VRES13_RESOURCE_MEASURE_PRIORITY, 0, 0);
#endif

int main(void)
{
	static const struct vres13_qeb_policy h3a_test_policy = {
		.qualifier_policy_id = VRES13_H3A_TEST_POLICY_ID,
		.observation_age_enabled = true,
		.max_observation_age_us = VRES13_P4_MAX_FRESHNESS_US,
		.boundary_age_enabled = true,
		.max_boundary_age_us = VRES13_P4_MAX_FRESHNESS_US,
	};
	const struct vres13_lock_ops locks = {
		.context = &mailbox_spinlock,
		.lock = zephyr_lock,
		.unlock = zephyr_unlock,
	};
	struct vres13_identity initial = vres13_runtime_boot_identity();
	struct vres13_display_zero_result display_result;
	struct vres13_display_blank_bridge_result bridge_result;
	struct vres13_instance_provider_result instance_result;
	vres13_lock_key_t key;
	enum vres13_dop_status desired_status;

	#if defined(M6_VRES13_WEB2_HEALTH_DIAG)
	if (hwinfo_get_reset_cause(&boot_reset_cause) != 0) boot_reset_cause = 0U;
	#endif

	printk("# PUB_H3B_T1_MODE=ZERO_ONLY publication=disabled "
	       "nonzero_output=disabled instance=PENDING_RNG64\n");
	display_result = vres13_zephyr_display_owner_start_zero_only();
	if (display_result.status != VRES13_DISPLAY_ZERO_DRIVER_OK) {
		printk("# PUB_H3B_T1_CLEAR=BLOCKED stage=%d error=%d "
		       "publication=disabled nonzero_output=disabled "
		       "instance=PENDING_RNG64\n",
		       display_result.status, display_result.driver_error);
		return 0;
	}
	printk("# PUB_H3B_T1_CLEAR=DRIVER_OK publication=disabled "
	       "nonzero_output=disabled instance=PENDING_RNG64 "
	       "physical_dark=NOT_CLAIMED qualified_blank=NOT_CLAIMED\n");
	instance_result = vres13_zephyr_rng64_request();
	if (instance_result.status != VRES13_INSTANCE_PROVIDER_OK) {
		printk("# PUB_H3C_P1A_PROVIDER=BLOCKED status=%d api_result=%d "
		       "requests=1 bytes=8 fallback=none publication=disabled "
		       "nonzero_output=disabled qualified_blank=NOT_CLAIMED\n",
		       instance_result.status, instance_result.api_result);
		return 0;
	}
	printk("# PUB_H3C_P1A_PROVIDER=OK requests=1 bytes=8 byte_order=BIG_ENDIAN "
	       "instance=0x%016llx uniqueness=probabilistic_only "
	       "publication=disabled nonzero_output=disabled "
	       "qualified_blank=NOT_CLAIMED\n",
	       (unsigned long long)instance_result.instance_id);
	printk("# PUB_H3A_MODE=BOOT_ONLY publication=disabled "
	       "nonzero_output=disabled instance=RNG64_ACCEPTED\n");
	if (!vres13_publication_init(&publication,
		instance_result.instance_id, VRES13_H3A_INITIAL_SYNC_EPOCH,
		&h3a_test_policy, &locks)) {
		printk("# PUB_H3A_RESULT=BLOCKED status=INIT "
		       "publication=disabled nonzero_output=disabled "
		       "instance=RNG64_ACCEPTED\n");
		return 0;
	}
	key = locks.lock(locks.context);
	#if defined(M6_VRES13_PUB_H3C_P4_STATE_ONLY) || defined(M6_VRES13_PUB_H3C_P5_STATIC_ACTIVE) || defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE) || defined(M6_VRES13_WEB2) || defined(M6_VRES13_WEB3)
	vres13_publication_set_mutation_enabled_locked(&publication, true);
#else
	vres13_publication_set_mutation_enabled_locked(&publication, false);
#endif
	desired_status = vres13_dop_set_desired_locked(&publication.display,
		&initial);
	locks.unlock(locks.context, key);
	if (desired_status != VRES13_DOP_OK) {
		printk("# PUB_H3B_T4A_MODE=INELIGIBLE_ZERO_BRIDGE "
		       "publication=disabled nonzero_output=disabled "
		       "instance=RNG64_ACCEPTED qualified_blank=NOT_CLAIMED\n");
		printk("# PUB_H3B_T4A_BEGIN=BLOCKED status=%d "
		       "publication=disabled nonzero_output=disabled "
		       "instance=RNG64_ACCEPTED qualified_blank=NOT_CLAIMED\n",
		       desired_status);
		return 0;
	}
	printk("# PUB_H3B_T4A_MODE=INELIGIBLE_ZERO_BRIDGE "
	       "publication=disabled nonzero_output=disabled "
	       "instance=RNG64_ACCEPTED qualified_blank=NOT_CLAIMED\n");
	bridge_result = vres13_zephyr_display_owner_blank_ineligible(&publication);
	if (bridge_result.begin_status != VRES13_DOP_OK) {
		printk("# PUB_H3B_T4A_BEGIN=BLOCKED status=%d "
		       "publication=disabled nonzero_output=disabled "
		       "instance=RNG64_ACCEPTED qualified_blank=NOT_CLAIMED\n",
		       bridge_result.begin_status);
		return 0;
	}
	printk("# PUB_H3B_T4A_BEGIN=OK publication=disabled "
	       "nonzero_output=disabled instance=RNG64_ACCEPTED "
	       "qualified_blank=NOT_CLAIMED\n");
	if (bridge_result.authorization_eligible_at_begin) {
		printk("# PUB_H3B_T4A_ELIGIBLE=BLOCKED actual=1 "
		       "publication=disabled nonzero_output=disabled "
		       "instance=RNG64_ACCEPTED qualified_blank=NOT_CLAIMED\n");
	} else {
		printk("# PUB_H3B_T4A_ELIGIBLE=0 publication=disabled "
		       "nonzero_output=disabled instance=RNG64_ACCEPTED "
		       "qualified_blank=NOT_CLAIMED\n");
	}
	if (bridge_result.authorization_eligible_at_begin) {
		printk("# PUB_H3B_T4A_WRITE=BLOCKED error=%d io=NOT_RUN "
		       "publication=disabled nonzero_output=disabled "
		       "instance=RNG64_ACCEPTED qualified_blank=NOT_CLAIMED\n",
		       bridge_result.driver_result);
	} else if (bridge_result.driver_result != 0) {
		printk("# PUB_H3B_T4A_WRITE=BLOCKED error=%d "
		       "publication=disabled nonzero_output=disabled "
		       "instance=RNG64_ACCEPTED qualified_blank=NOT_CLAIMED\n",
		       bridge_result.driver_result);
	} else {
		printk("# PUB_H3B_T4A_WRITE=DRIVER_OK publication=disabled "
		       "nonzero_output=disabled instance=RNG64_ACCEPTED "
		       "qualified_blank=NOT_CLAIMED\n");
	}
	if (bridge_result.complete_status != VRES13_DOP_OK) {
		printk("# PUB_H3B_T4A_COMPLETE=BLOCKED status=%d "
		       "publication=disabled nonzero_output=disabled "
		       "instance=RNG64_ACCEPTED qualified_blank=NOT_CLAIMED\n",
		       bridge_result.complete_status);
	} else {
		printk("# PUB_H3B_T4A_COMPLETE=OK publication=disabled "
		       "nonzero_output=disabled instance=RNG64_ACCEPTED "
		       "qualified_blank=NOT_CLAIMED\n");
	}
	if (bridge_result.blank_record_valid || bridge_result.blank_policy_valid) {
		printk("# PUB_H3B_T4A_BLANK_RECORD=BLOCKED record=%d policy=%d "
		       "publication=disabled nonzero_output=disabled "
		       "instance=RNG64_ACCEPTED qualified_blank=NOT_CLAIMED\n",
		       bridge_result.blank_record_valid ? 1 : 0,
		       bridge_result.blank_policy_valid ? 1 : 0);
		return 0;
	}
	printk("# PUB_H3B_T4A_BLANK_RECORD=ABSENT policy=ABSENT "
	       "publication=disabled nonzero_output=disabled "
	       "instance=RNG64_ACCEPTED qualified_blank=NOT_CLAIMED\n");
	if (bridge_result.authorization_eligible_at_begin ||
	    bridge_result.driver_result != 0 ||
	    bridge_result.complete_status != VRES13_DOP_OK) {
		return 0;
	}
	#if defined(M6_VRES13_PUB_H3C_P5_STATIC_ACTIVE)
	printk("# PUB_H3C_P5_MODE=STATIC_ACTIVE publication=enabled "
	       "bitmap=BOOT_VRES13 scheduler_us=1000 stale_us=20000\n");
		if (!vres13_zephyr_display_owner_active_start(&publication)) {
		printk("# PUB_H3C_P5_ACTIVE_START=BLOCKED\n");
		return 0;
		}
	#elif defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE)
	printk("# P5_DYNAMIC_FACE_MODE=ENABLED hold_full_cycles=4 "
	       "frames=FRAME,ROBOT_FACE\n");
	if (!vres13_zephyr_display_owner_active_start(&publication) ||
	    !vres13_zephyr_dynamic_face_owner_start(&publication,
		instance_result.instance_id)) {
		printk("# P5_DYNAMIC_FACE_START=BLOCKED\n");
		return 0;
	}
#elif defined(M6_VRES13_WEB2)
	printk("# WEB2_MODE=ENABLED default_off=1 uart=zephyr_console baud=115200\n");
	if (!vres13_zephyr_display_owner_active_start(&publication) ||
	    !vres13_zephyr_web2_owner_start(&publication)) {
		printk("# WEB2_START=BLOCKED\n");
		return 0;
	}
#elif defined(M6_VRES13_WEB3)
	printk("# WEB3_MODE=ENABLED default_off=1 uart=zephyr_console baud=115200 frames_max=4\n");
	if (!vres13_zephyr_display_owner_active_start(&publication) ||
	    !vres13_zephyr_web3_owner_start(&publication, instance_result.instance_id)) {
		printk("# WEB3_START=BLOCKED\n");
		return 0;
	}
#elif defined(M6_VRES13_PUB_H3C_P4_STATE_ONLY)
	printk("# PUB_H3C_P4_MODE=STATE_ONLY publication=enabled "
	       "physical_active=disabled nonzero_output=disabled freshness_us=10000\n");
#else
	printk("# PUB_H3C_P3_HARD_GATE=CLOSED publication=disabled "
	       "active=disabled nonzero_output=disabled\n");
#endif
	#if !defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE) && !defined(M6_VRES13_WEB2) && !defined(M6_VRES13_WEB3)
	if (vres13_runtime_submit(&publication.runtime, &initial) ==
	    VRES13_RUNTIME_OK) {
		k_sem_give(&compiler_wakeup);
	} else {
		printk("# PUB_H3A_RESULT=BLOCKED status=SUBMIT "
		       "publication=disabled nonzero_output=disabled "
		       "instance=RNG64_ACCEPTED\n");
	}
	#endif
	if (!vres13_zephyr_sensor_adapter_start(&publication,
		instance_result.instance_id, VRES13_H3A_INITIAL_SYNC_EPOCH)) {
		printk("# PUB_H3C_P2_SENSOR_START=BLOCKED fault=1 "
		       "publication=disabled nonzero_output=disabled\n");
	}
	#if defined(M6_VRES13_WEB2_HEALTH_DIAG)
	k_sem_give(&health_start);
	#endif
	return 0;
}
