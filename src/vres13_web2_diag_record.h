#ifndef VRES13_WEB2_DIAG_RECORD_H
#define VRES13_WEB2_DIAG_RECORD_H

#include <stddef.h>
#include <stdint.h>

#define VRES13_WEB2_DIAG_LINE_CAPACITY 192U

struct vres13_web2_diag_record {
	uint32_t sequence, accepted_epoch, mailbox_request, staged_request;
	uint32_t active_request, publication_sequence, action, reason;
	uint8_t pending, submitted, sync_ok;
};

int vres13_web2_diag_format(char *buffer, size_t size,
	const struct vres13_web2_diag_record *record);

#endif
