#include "vres13_liveness_record.h"

#include <stdbool.h>

struct writer {
	char *buffer;
	size_t size;
	size_t used;
	bool failed;
};

static void append_char(struct writer *w, char value)
{
	if (w->failed) return;
	if (w->used + 1U >= w->size) {
		w->failed = true;
		return;
	}
	w->buffer[w->used++] = value;
}

static void append_text(struct writer *w, const char *text)
{
	while (*text != '\0') append_char(w, *text++);
}

static void append_uint(struct writer *w, uint64_t value, unsigned base,
	unsigned width)
{
	char digits[20];
	unsigned count = 0U;
	static const char symbols[] = "0123456789abcdef";

	do {
		digits[count++] = symbols[value % base];
		value /= base;
	} while (value != 0U);
	while (count < width) digits[count++] = '0';
	while (count > 0U) append_char(w, digits[--count]);
}

#define TEXT(value) append_text(&w, (value))
#define U32(value) append_uint(&w, (value), 10U, 0U)

int vres13_liveness_format(char *buffer, size_t size,
	const struct vres13_liveness_record *r)
{
	struct writer w = { .buffer = buffer, .size = size };

	if (buffer == NULL || size == 0U || r == NULL) return -1;
	TEXT("# WEB2_HEALTH boot=0x"); append_uint(&w, r->boot_id, 16U, 16U);
	TEXT(" uptime_ms="); append_uint(&w, r->uptime_ms, 10U, 0U);
	TEXT(" reset=0x"); append_uint(&w, r->reset_cause, 16U, 8U);
	TEXT(" sensor="); U32(r->sensor_samples); TEXT("/"); U32(r->sensor_events);
	TEXT(" compiler="); U32(r->compiler_wakes); TEXT("/"); U32(r->compiler_passes);
	TEXT(" web2="); U32(r->web2_wakes); TEXT("/"); U32(r->web2_loops);
	TEXT(" active="); U32(r->active_ticks); TEXT("/"); U32(r->active_updates);
	TEXT(" postrx="); U32(r->web2_ack_complete); TEXT("/");
	U32(r->web2_snapshot_complete); TEXT("/"); U32(r->web2_decision_complete);
	TEXT(" diag="); U32(r->web2_diag_attempt); TEXT("/");
	U32(r->web2_diag_complete); TEXT(" rxstats="); U32(r->web2_rx_stats_complete);
	TEXT(" controller="); U32(r->accepted_epoch);
	TEXT(" mailbox="); U32(r->mailbox_request);
	TEXT(" staged="); U32(r->staged_request);
	TEXT(" active_req="); U32(r->active_request);
	TEXT(" console="); U32(r->console_attempts); TEXT("/");
	U32(r->console_completions); TEXT("/"); U32(r->console_active);
	TEXT(" fault="); U32(r->failed_closed); append_char(&w, '\n');
	if (w.failed) {
		buffer[0] = '\0';
		return -1;
	}
	buffer[w.used] = '\0';
	return (int)w.used;
}
