#include "vres13_zephyr_dynamic_face_owner.h"

#include "vres13_dynamic_face_controller.h"
#include "vres13_dynamic_face_owner_logic.h"
#include "vres13_zephyr_display_owner.h"

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "vres13_console_tx.h"
#define printk(...) VRES13_PRINTK(__VA_ARGS__)
#include <zephyr/sys/atomic.h>

#define CONTROLLER_STACK_SIZE 4096
#define CONTROLLER_PRIORITY 8

static struct vres13_dynamic_face_controller controller;
static struct vres13_publication_state *owner_publication;
static bool owner_started;
K_SEM_DEFINE(controller_wakeup, 0, 1);
extern struct k_sem compiler_wakeup;
#if defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE_HW1_DIAG)
static atomic_t diagnostic_notifications;
static atomic_t diagnostic_dispatches;
#endif

static void fail_closed(enum vres13_dynamic_face_status status)
{
	bool zero_ok;

	vres13_publication_fail_closed(owner_publication);
	zero_ok = vres13_zephyr_display_owner_safety_zero();
	printk("# P5_DYNAMIC_FACE_FAULT status=%d reset_only=1 zero=%s\n",
		status, zero_ok ? "OK" : "BLOCKED");
}

static enum vres13_dynamic_face_blank_outcome qualified_blank(void)
{
	struct vres13_display_blank_bridge_result blank =
		vres13_zephyr_display_owner_blank_qualified(owner_publication);

	return vres13_dynamic_face_blank_classify(blank.begin_status,
		blank.driver_attempted, blank.driver_result, blank.complete_status,
		blank.blank_record_valid, blank.blank_policy_valid);
}

static void controller_thread(void *a, void *b, void *c)
{
	bool bootstrapped = false;
	struct vres13_dynamic_face_blank_retry blank_retry = { 0 };
	uint32_t logged_stop_sequence = 0U;
	uint32_t logged_publication_sequence = 0U;
	uint32_t logged_held_cycles = 0U;

	ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(c);
	for (;;) {
		struct vres13_publication_controller_snapshot snapshot;
		enum vres13_dynamic_face_status status;

		k_sem_take(&controller_wakeup, K_FOREVER);
#if defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE_HW1_DIAG)
		atomic_inc(&diagnostic_dispatches);
#endif
		vres13_publication_get_controller_snapshot(owner_publication, &snapshot);
		if (snapshot.stop_sequence != logged_stop_sequence) {
			logged_stop_sequence = snapshot.stop_sequence;
			printk("# P5_DYNAMIC_FACE_STOP reason=COALESCED sequence=%u "
			       "zero=SEE_SENSOR_REPORT\n",
			       logged_stop_sequence);
		}
		if (snapshot.failed_closed) {
			fail_closed(VRES13_DYNAMIC_FACE_FAULT);
			return;
		}
		if (!bootstrapped) {
			if (!snapshot.running || !snapshot.synchronized || !snapshot.sync_ok ||
			    snapshot.accepted_sync_epoch == 0U)
				continue;
			status = vres13_dynamic_face_bootstrap_start(&controller,
				owner_publication, snapshot.accepted_sync_epoch);
			if (status == VRES13_DYNAMIC_FACE_SYNC_CHANGED)
				continue;
			if (status != VRES13_DYNAMIC_FACE_REQUESTED) {
				fail_closed(status);
				return;
			}
			bootstrapped = true;
			printk("# P5_DYNAMIC_FACE_REQUEST frame=0 frame_gen=1 request=%u "
			       "epoch=%u\n", controller.pending.request_generation,
			       controller.pending.sync_epoch);
			k_sem_give(&compiler_wakeup);
			continue;
		}

		for (;;) {
			status = vres13_dynamic_face_update(&controller, owner_publication);
			if (status == VRES13_DYNAMIC_FACE_FAULT ||
			    status == VRES13_DYNAMIC_FACE_EXHAUSTED) {
				fail_closed(status);
				return;
			}
			if (status == VRES13_DYNAMIC_FACE_RECOVERY_NEEDED) {
				bool certified_replay = controller.published_valid;
				vres13_publication_get_controller_snapshot(owner_publication,
					&snapshot);
				if (!snapshot.running || !snapshot.synchronized || !snapshot.sync_ok)
					break;
				status = vres13_dynamic_face_resume(&controller, owner_publication,
					snapshot.accepted_sync_epoch);
				if (status == VRES13_DYNAMIC_FACE_REQUESTED)
					printk("# P5_DYNAMIC_FACE_RECOVERY kind=%s request=%u epoch=%u\n",
					       certified_replay ? "CERTIFIED_REPLAY" : "FIRST_FRAME",
					       controller.pending.request_generation,
					       controller.pending.sync_epoch);
			}
			if (status == VRES13_DYNAMIC_FACE_REQUESTED) {
				printk("# P5_DYNAMIC_FACE_REQUEST frame=%u frame_gen=%u request=%u "
				       "epoch=%u\n", controller.pending.frame_or_step,
				       controller.pending.frame_generation,
				       controller.pending.request_generation,
				       controller.pending.sync_epoch);
				k_sem_give(&compiler_wakeup);
			}
			if (status == VRES13_DYNAMIC_FACE_NO_CHANGE ||
			    status == VRES13_DYNAMIC_FACE_RECOVERY_NEEDED)
				break;
		}
		if (controller.publication_sequence != logged_publication_sequence) {
			logged_publication_sequence = controller.publication_sequence;
			printk("# P5_DYNAMIC_FACE_PUBLICATION frame=%u frame_gen=%u request=%u "
			       "epoch=%u publication=%u boundary=%u\n",
			       controller.published.frame_or_step,
			       controller.published.frame_generation,
			       controller.published.request_generation,
			       controller.published.sync_epoch, controller.publication_sequence,
			       controller.accepted_boundary_sequence);
		}
		if (controller.held_cycles != logged_held_cycles) {
			logged_held_cycles = controller.held_cycles;
			printk("# P5_DYNAMIC_FACE_HOLD frame=%u cycles=%u boundary=%u\n",
			       controller.published.frame_or_step, controller.held_cycles,
			       controller.accepted_boundary_sequence);
		}
		if (controller.pending_valid) {
			enum vres13_dynamic_face_blank_action action;
			enum vres13_dynamic_face_blank_outcome outcome;
			vres13_publication_get_controller_snapshot(owner_publication, &snapshot);
			action = vres13_dynamic_face_blank_next(&blank_retry,
				&controller.pending, &snapshot);
			if (action == VRES13_DYNAMIC_FACE_BLANK_FAULT) {
				fail_closed(VRES13_DYNAMIC_FACE_FAULT);
				return;
			}
			if (action == VRES13_DYNAMIC_FACE_BLANK_ATTEMPT) {
				outcome = qualified_blank();
				vres13_dynamic_face_blank_result(&blank_retry, outcome);
			}
		}
	}
}

K_THREAD_DEFINE(vres13_dynamic_face_thread_id, CONTROLLER_STACK_SIZE,
	controller_thread, NULL, NULL, NULL, CONTROLLER_PRIORITY, 0, 0);

bool vres13_zephyr_dynamic_face_owner_start(
	struct vres13_publication_state *publication, uint64_t runtime_instance_id)
{
	if (owner_started || publication == NULL || runtime_instance_id == 0U)
		return false;
	owner_publication = publication;
	vres13_dynamic_face_init(&controller, runtime_instance_id);
	owner_started = true;
	return true;
}

void vres13_zephyr_dynamic_face_owner_notify(void)
{
	if (owner_started) {
#if defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE_HW1_DIAG)
		atomic_inc(&diagnostic_notifications);
#endif
		k_sem_give(&controller_wakeup);
	}
}

#if defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE_HW1_DIAG)
void vres13_zephyr_dynamic_face_owner_diag_report(void)
{
	struct vres13_publication_controller_snapshot snapshot;
	size_t unused = 0U;
	size_t total = vres13_dynamic_face_thread_id->stack_info.size;
	int stack_status = k_thread_stack_space_get(vres13_dynamic_face_thread_id,
		&unused);

	vres13_publication_get_controller_snapshot(owner_publication, &snapshot);
	printk("# P5_DYNAMIC_FACE_HW1_DIAG notify=%u dispatch=%u running=%d "
	       "sync=%d sync_ok=%d epoch=%u stop=%u boundary_valid=%d "
	       "boundary=%u qualified=%d active_valid=%d publication=%u "
	       "failed_closed=%d controller_stack=%zu/%zu stack_status=%d\n",
	       (uint32_t)atomic_get(&diagnostic_notifications),
	       (uint32_t)atomic_get(&diagnostic_dispatches),
	       snapshot.running ? 1 : 0, snapshot.synchronized ? 1 : 0,
	       snapshot.sync_ok ? 1 : 0, snapshot.accepted_sync_epoch,
	       snapshot.stop_sequence, snapshot.boundary_valid ? 1 : 0,
	       snapshot.boundary.boundary_sequence,
	       snapshot.boundary.qualified ? 1 : 0,
	       snapshot.active_valid ? 1 : 0,
	       snapshot.active_valid ? snapshot.active.publication_sequence : 0U,
	       snapshot.failed_closed ? 1 : 0,
	       stack_status == 0 && unused <= total ? total - unused : 0U,
	       total, stack_status);
}
#endif
