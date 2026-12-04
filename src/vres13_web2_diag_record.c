#include "vres13_web2_diag_record.h"

#include <stdbool.h>

struct writer { char *buffer; size_t size, used; bool failed; };

static void append_char(struct writer *w, char value)
{
	if (w->failed) return;
	if (w->used + 1U >= w->size) { w->failed = true; return; }
	w->buffer[w->used++] = value;
}

static void append_text(struct writer *w, const char *text)
{
	while (*text != '\0') append_char(w, *text++);
}

static void append_u32(struct writer *w, uint32_t value)
{
	char digits[10];
	unsigned int count = 0U;
	do { digits[count++] = (char)('0' + value % 10U); value /= 10U; }
	while (value != 0U);
	while (count > 0U) append_char(w, digits[--count]);
}

#define TEXT(value) append_text(&w, (value))
#define U32(value) append_u32(&w, (value))

int vres13_web2_diag_format(char *buffer, size_t size,
	const struct vres13_web2_diag_record *r)
{
	struct writer w = { .buffer = buffer, .size = size };
	if (buffer == NULL || size == 0U || r == NULL) return -1;
	TEXT("# WEB2_PIPE seq="); U32(r->sequence);
	TEXT(" state="); U32(r->pending); TEXT("/"); U32(r->submitted);
	TEXT(" sync="); U32(r->sync_ok); TEXT("/"); U32(r->accepted_epoch);
	TEXT(" ids="); U32(r->mailbox_request); TEXT("/"); U32(r->staged_request);
	TEXT("/"); U32(r->active_request); TEXT(" pub="); U32(r->publication_sequence);
	TEXT(" action="); U32(r->action); TEXT(" reason="); U32(r->reason);
	append_char(&w, '\n');
	if (w.failed) { buffer[0] = '\0'; return -1; }
	buffer[w.used] = '\0';
	return (int)w.used;
}
