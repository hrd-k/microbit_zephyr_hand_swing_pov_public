#ifndef VRES13_WEB2_PROTOCOL_H
#define VRES13_WEB2_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define VRES13_WEB2_LINE_MAX 112U
#define VRES13_WEB2_PAYLOAD_HEX 64U

enum vres13_web2_parse_status {
	VRES13_WEB2_PARSE_OK = 0,
	VRES13_WEB2_PARSE_FORMAT,
	VRES13_WEB2_PARSE_SEQUENCE,
	VRES13_WEB2_PARSE_DIMENSIONS,
	VRES13_WEB2_PARSE_BITMAP,
	VRES13_WEB2_PARSE_CHECKSUM,
	VRES13_WEB2_PARSE_OVERSIZE
};

struct vres13_web2_frame {
	uint32_t sequence;
	uint16_t columns[16];
};

uint32_t vres13_web2_crc32(const void *data, size_t length);
enum vres13_web2_parse_status vres13_web2_parse_line(const char *line,
	size_t length, struct vres13_web2_frame *frame);
const char *vres13_web2_parse_status_string(enum vres13_web2_parse_status status);

#endif
