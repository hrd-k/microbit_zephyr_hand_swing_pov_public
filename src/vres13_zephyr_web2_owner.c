#include "vres13_zephyr_web2_owner.h"

#include "vres13_web2_protocol.h"
#include "vres13_web2_rx_ring.h"
#include "vres13_web2_publication_logic.h"
#include "vres13_web2_diag_record.h"
#include "vres13_zephyr_display_owner.h"
#include "vres13_zephyr_liveness.h"

#include <zephyr/console/console.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include <limits.h>
#include <string.h>

#include "vres13_console_tx.h"
#define printk(...) VRES13_PRINTK(__VA_ARGS__)

#define WEB2_STACK_SIZE 2048
#define WEB2_PRIORITY 9
#define CONSOLE_NODE DT_CHOSEN(zephyr_console)

static const struct device *const console_uart = DEVICE_DT_GET(CONSOLE_NODE);
static struct vres13_publication_state *owner_publication;
static struct vres13_identity pending_identity;
static uint16_t pending_bitmap[VRES13_WIDTH];
static uint32_t pending_sequence;
static uint32_t last_sequence;
static uint32_t content_generation = 1U;
static uint32_t rejected_at_submit;
static struct vres13_web2_rx_ring rx_ring;
static uint32_t rx_lines;
static uint32_t rx_errors;
static uint32_t rx_checksum_errors;
static uint32_t rx_framing_errors;
static uint32_t rx_uart_errors;
static bool pending;
static bool submitted;
static bool recovery_pending;
static struct vres13_identity retained_active;
static bool retained_active_valid;
static bool started;
static uint32_t last_recovery_report_epoch;
static enum vres13_runtime_status last_recovery_report_status = VRES13_RUNTIME_IDLE;
static uint32_t blank_driver_failures;
static enum vres13_web2_pipeline_action last_pipeline_action =
	VRES13_WEB2_PIPELINE_FAULT;
static enum vres13_web2_pipeline_reason last_pipeline_reason =
	VRES13_WEB2_BLOCK_FAILED_CLOSED;
/* These are used only by the single WEB2 owner thread. They are static so the
 * 2048-byte stack remains available to nested publication and console calls. */
static char web2_line[VRES13_WEB2_LINE_MAX + 1U];
static struct vres13_web2_frame parsed_frame;
static char pipeline_line[VRES13_WEB2_DIAG_LINE_CAPACITY];
K_SEM_DEFINE(web2_wakeup, 0, 1);
K_SEM_DEFINE(web2_start, 0, 1);
extern struct k_sem compiler_wakeup;

static void print_rx_stats(void)
{
	printk("# WEB2_RX_STATS bytes=%u lines=%u errors=%u overflow_lines=%u "
	       "dropped_bytes=%u checksum=%u framing=%u uart_errors=%u\n",
	       rx_ring.bytes, rx_lines, rx_errors, rx_ring.overflow_lines,
	       rx_ring.dropped_bytes, rx_checksum_errors, rx_framing_errors,
	       rx_uart_errors);
	vres13_zephyr_liveness_note(VRES13_LIVE_WEB2_RX_STATS_COMPLETE);
}

static void response_ready(void)
{
	printk("@V2,0,ACK,READY,WEB2_RXFIX,112\n");
	print_rx_stats();
}

static void response_nack(uint32_t sequence, const char *reason)
{
	printk("@V2,%u,NACK,%s\n", sequence, reason);
}

static void inspect_pending(void)
{
	static struct vres13_publication_controller_snapshot s;
	struct vres13_web2_pipeline_decision decision;
	vres13_publication_get_controller_snapshot(owner_publication, &s);
	vres13_zephyr_liveness_note(VRES13_LIVE_WEB2_SNAPSHOT_COMPLETE);
	/* A certified ACTIVE plan remains immutable on loss.  Once QEB accepts a
	 * later epoch, replay that exact logical content through the ordinary
	 * compiler, staging, qualified-blank and full-cycle gates. */
	if (!pending && !recovery_pending && retained_active_valid && s.running &&
	    s.synchronized && s.sync_ok && s.accepted_sync_epoch != 0U &&
	    s.accepted_sync_epoch > retained_active.sync_epoch) {
		uint32_t next_request = retained_active.request_generation;
		struct vres13_identity replay;
		enum vres13_runtime_status status;
		if (s.mailbox_valid && s.mailbox.request_generation > next_request)
			next_request = s.mailbox.request_generation;
		if (next_request == UINT32_MAX) {
			printk("# WEB2_RECOVERY epoch=%u status=EXHAUSTED retained=%u/%u/%u request=0\n",
			       s.accepted_sync_epoch, retained_active.request_generation,
			       retained_active.content_generation, retained_active.sync_epoch);
			vres13_publication_fail_closed(owner_publication);
			return;
		}
		status = vres13_publication_resume_active(owner_publication,
			&retained_active, next_request + 1U, s.accepted_sync_epoch, &replay);
		if (status != last_recovery_report_status ||
		    s.accepted_sync_epoch != last_recovery_report_epoch) {
			printk("# WEB2_RECOVERY epoch=%u status=%s retained=%u/%u/%u request=%u\n",
			       s.accepted_sync_epoch,
			       status == VRES13_RUNTIME_OK ? "SUBMITTED" :
			       status == VRES13_RUNTIME_EXHAUSTED ? "EXHAUSTED" : "RETRY",
			       retained_active.request_generation,
			       retained_active.content_generation, retained_active.sync_epoch,
			       status == VRES13_RUNTIME_OK ? replay.request_generation : 0U);
			last_recovery_report_status = status;
			last_recovery_report_epoch = s.accepted_sync_epoch;
		}
		if (status == VRES13_RUNTIME_OK) {
			pending_identity = replay;
			recovery_pending = true;
			submitted = true;
			k_sem_give(&compiler_wakeup);
		} else if (status == VRES13_RUNTIME_EXHAUSTED) {
			vres13_publication_fail_closed(owner_publication);
		}
		return;
	}
	if (!pending && !recovery_pending) return;
	decision = vres13_web2_pipeline_decide(&s, true, submitted,
		&pending_identity);
	vres13_zephyr_liveness_note(VRES13_LIVE_WEB2_DECISION_COMPLETE);
	if (decision.action != last_pipeline_action ||
	    decision.reason != last_pipeline_reason) {
		const struct vres13_web2_diag_record record = {
			.sequence = pending ? pending_sequence : 0U,
			.accepted_epoch = s.accepted_sync_epoch,
			.mailbox_request = s.mailbox_valid ? s.mailbox.request_generation : 0U,
			.staged_request = s.staged_candidate_valid ? s.staged_candidate.request_generation : 0U,
			.active_request = s.active_valid ? s.active.identity.request_generation : 0U,
			.publication_sequence = s.active_valid ? s.active.publication_sequence : 0U,
			.action = (uint32_t)decision.action,
			.reason = (uint32_t)decision.reason,
			.pending = pending ? 1U : 0U,
			.submitted = submitted ? 1U : 0U,
			.sync_ok = (s.synchronized && s.sync_ok) ? 1U : 0U,
		};
		vres13_zephyr_liveness_note(VRES13_LIVE_WEB2_DIAG_ATTEMPT);
		if (vres13_web2_diag_format(pipeline_line, sizeof(pipeline_line), &record) > 0 &&
		    vres13_console_tx_try_line(pipeline_line))
			vres13_zephyr_liveness_note(VRES13_LIVE_WEB2_DIAG_COMPLETE);
		last_pipeline_action = decision.action;
		last_pipeline_reason = decision.reason;
	}
	if (decision.action == VRES13_WEB2_PIPELINE_FAULT) {
		if (pending) response_nack(pending_sequence, "FAULT");
		pending = false; recovery_pending = false; return;
	}
	if (decision.action == VRES13_WEB2_PIPELINE_PUBLISHED) {
		retained_active = s.active.identity;
		retained_active_valid = true;
		if (pending)
			printk("@V2,%u,ACK,PUBLISHED,%u\n", pending_sequence,
			       s.active.publication_sequence);
		else
			printk("# WEB2_RECOVERY epoch=%u status=ACTIVE request=%u publication=%u\n",
			       s.active.identity.sync_epoch,
			       s.active.identity.request_generation,
			       s.active.publication_sequence);
		pending = false;
		recovery_pending = false;
		submitted = false;
		blank_driver_failures = 0U;
		return;
	}
	/* A synchronization epoch is part of publication authority.  Never carry
	 * an identity derived in an old epoch into a new one: leave that compile
	 * result stale and derive a fresh monotonic identity below. */
	if (decision.action == VRES13_WEB2_PIPELINE_RETRY_EPOCH) {
		submitted = false;
		if (recovery_pending) recovery_pending = false;
	}
	/* A compiler wakeup with neither the requested staged nor active identity
	 * means the private compile/validation rejected it. The current ACTIVE
	 * slot remains intact. */
	if (submitted && s.mailbox_valid &&
	    vres13_identity_equal(&s.mailbox, &pending_identity) &&
	    (!s.staged_candidate_valid ||
	     !vres13_identity_equal(&s.staged_candidate, &pending_identity))) {
		struct vres13_compiler_diagnostics d;
		vres13_runtime_get_diagnostics(&owner_publication->runtime, &d);
		if (d.rejected != rejected_at_submit) {
			if (pending) response_nack(pending_sequence, "COMPILE");
			pending = false; recovery_pending = false;
			submitted = false;
		}
	}
	if (decision.action == VRES13_WEB2_PIPELINE_QUALIFIED_BLANK) {
		struct vres13_display_blank_bridge_result blank =
			vres13_zephyr_display_owner_blank_qualified(owner_publication);
		if (blank.driver_attempted && blank.driver_result != 0) {
			if (++blank_driver_failures >= 3U) {
				vres13_publication_fail_closed(owner_publication);
				if (pending) response_nack(pending_sequence, "FAULT");
				pending = false; recovery_pending = false; submitted = false;
			}
		} else {
			blank_driver_failures = 0U;
		}
		return;
	}
	if (!pending || recovery_pending || submitted ||
	    decision.action != VRES13_WEB2_PIPELINE_SUBMIT)
		return;
	if (s.accepted_sync_epoch == 0U || content_generation == UINT32_MAX ||
	    (s.mailbox_valid && s.mailbox.request_generation == UINT32_MAX)) {
		response_nack(pending_sequence, "CAPACITY"); pending = false; return;
	}
	pending_identity = vres13_runtime_boot_identity();
	pending_identity.content_id = 2U;
	pending_identity.content_generation = ++content_generation;
	pending_identity.frame_or_step = 0U;
	pending_identity.frame_generation = content_generation;
	/* Logical identity carries no physical authority. The production submit
	 * transaction derives request generation and epoch under the control lock. */
	pending_identity.request_generation = 0U;
	pending_identity.sync_epoch = 0U;
	memcpy(pending_identity.bitmap, pending_bitmap, sizeof(pending_bitmap));
	{
		struct vres13_web2_submit_outcome outcome =
			vres13_web2_submit_candidate(owner_publication, &s,
				&pending_identity, s.accepted_sync_epoch);
		printk("# WEB2_SUBMIT seq=%u epoch=%u status=%s reason=%s\n",
		       pending_sequence, s.accepted_sync_epoch,
		       vres13_web2_submit_status_string(outcome.status),
		       vres13_web2_submit_reason_string(outcome.reason));
		if (outcome.status != VRES13_WEB2_SUBMIT_OK) {
			if (outcome.status == VRES13_WEB2_SUBMIT_EXHAUSTED) {
				response_nack(pending_sequence, "CAPACITY"); pending = false;
			} else if (outcome.status == VRES13_WEB2_SUBMIT_REJECTED) {
				response_nack(pending_sequence, "SUBMIT"); pending = false;
			}
			return;
		}
		pending_identity = outcome.identity;
	}
	submitted = true;
	{
		struct vres13_compiler_diagnostics d;
		vres13_runtime_get_diagnostics(&owner_publication->runtime, &d);
		rejected_at_submit = d.rejected;
	}
	k_sem_give(&compiler_wakeup);
}

static void accept_frame(const struct vres13_web2_frame *frame)
{
	enum vres13_web2_admission_action admission =
		vres13_web2_admission_decide(last_sequence, pending, frame->sequence);
	if (admission == VRES13_WEB2_ADMIT_STALE) { response_nack(frame->sequence, "STALE"); return; }
	last_sequence = frame->sequence;
	if (admission == VRES13_WEB2_ADMIT_BUSY || recovery_pending) {
		response_nack(frame->sequence, "BUSY"); return;
	}
	{
		static struct vres13_publication_controller_snapshot s;
		vres13_publication_get_controller_snapshot(owner_publication, &s);
		if (s.failed_closed) { response_nack(frame->sequence, "FAULT"); return; }
	}
	memcpy(pending_bitmap, frame->columns, sizeof(pending_bitmap));
	pending_sequence = frame->sequence; pending = true; submitted = false;
	blank_driver_failures = 0U;
	printk("@V2,%u,ACK,RECEIVED\n", frame->sequence);
	vres13_zephyr_liveness_note(VRES13_LIVE_WEB2_ACK_COMPLETE);
	inspect_pending();
}

static void web2_thread(void *a, void *b, void *c)
{
	size_t used = 0U;
	uint32_t line_epoch = 0U;
	uint32_t reported_overflow_lines = 0U;
	bool line_overflow = false;
	ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(c);
	k_sem_take(&web2_start, K_FOREVER);
	for (;;) {
		struct vres13_web2_rx_entry entry;
		vres13_zephyr_liveness_note(VRES13_LIVE_WEB2_LOOP);
		while (vres13_web2_rx_ring_get(&rx_ring, &entry)) {
			unsigned char ch = entry.byte;
			if (entry.epoch != line_epoch) {
				used = 0U;
				line_overflow = false;
				line_epoch = entry.epoch;
			}
			if (ch == '\n') {
				rx_lines++;
				if (line_overflow) {
					rx_errors++; rx_framing_errors++;
					response_nack(0U, "OVERSIZE");
					print_rx_stats();
				} else if (used == sizeof("@V2,0,HELLO") - 1U &&
				    memcmp(web2_line, "@V2,0,HELLO", used) == 0) {
					/* A new browser connection starts a fresh wire sequence
					 * namespace. A retained pending image remains bounded BUSY. */
					last_sequence = 0U;
					response_ready();
				} else {
					memset(&parsed_frame, 0, sizeof(parsed_frame));
					enum vres13_web2_parse_status ps =
						vres13_web2_parse_line(web2_line, used, &parsed_frame);
					if (ps == VRES13_WEB2_PARSE_OK) {
						accept_frame(&parsed_frame);
						print_rx_stats();
					}
					else {
						rx_errors++;
						if (ps == VRES13_WEB2_PARSE_CHECKSUM) rx_checksum_errors++;
						else rx_framing_errors++;
						response_nack(parsed_frame.sequence,
							vres13_web2_parse_status_string(ps));
						print_rx_stats();
					}
				}
				used = 0U; line_overflow = false;
			} else if (ch != '\r') {
				if (!line_overflow && used < VRES13_WEB2_LINE_MAX)
					web2_line[used++] = (char)ch;
				else line_overflow = true;
			}
		}
		if (reported_overflow_lines != rx_ring.overflow_lines) {
			rx_errors += rx_ring.overflow_lines - reported_overflow_lines;
			rx_framing_errors += rx_ring.overflow_lines - reported_overflow_lines;
			reported_overflow_lines = rx_ring.overflow_lines;
			response_nack(0U, "RX_OVERFLOW");
			print_rx_stats();
		}
		inspect_pending();
		(void)k_sem_take(&web2_wakeup, K_FOREVER);
	}
}

static void web2_uart_isr(const struct device *dev, void *user_data)
{
	uint8_t byte;
	bool wake = false;
	ARG_UNUSED(user_data);

	if (uart_irq_update(dev) < 0) return;
	while (uart_irq_rx_ready(dev) > 0 && uart_fifo_read(dev, &byte, 1) == 1) {
		if (vres13_web2_rx_ring_put_isr(&rx_ring, byte)) wake = true;
	}
	if (uart_err_check(dev) != 0) rx_uart_errors++;
	ARG_UNUSED(wake);
	k_sem_give(&web2_wakeup);
}

K_THREAD_DEFINE(vres13_web2_thread_id, WEB2_STACK_SIZE, web2_thread,
	NULL, NULL, NULL, WEB2_PRIORITY, 0, 0);

bool vres13_zephyr_web2_owner_start(struct vres13_publication_state *publication)
{
	int error;
	if (started || publication == NULL || !device_is_ready(console_uart)) return false;
	vres13_web2_rx_ring_init(&rx_ring);
	error = uart_irq_callback_user_data_set(console_uart, web2_uart_isr, NULL);
	if (error != 0) return false;
	owner_publication = publication; started = true;
	uart_irq_rx_enable(console_uart);
	uart_irq_err_enable(console_uart);
	printk("# WEB2_SESSION boot=0x%016llx uptime_ms=%lld recovery=certified_replay\n",
	       (unsigned long long)publication->runtime_instance_id,
	       (long long)k_uptime_get());
	printk("# WEB2_READY identity=WEB2_RXFIX transport=IRQ_RING ring=256 line_max=112\n");
	response_ready();
	k_sem_give(&web2_start);
	return true;
}

void vres13_zephyr_web2_owner_notify(void)
{
	if (started) {
		vres13_zephyr_liveness_note(VRES13_LIVE_WEB2_WAKE);
		k_sem_give(&web2_wakeup);
	}
}
