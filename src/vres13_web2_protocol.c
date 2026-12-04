#include "vres13_web2_protocol.h"

#include <limits.h>
#include <string.h>

static int hex_value(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

uint32_t vres13_web2_crc32(const void *data, size_t length)
{
	const unsigned char *p = data;
	uint32_t crc = UINT32_MAX;
	for (size_t i = 0; i < length; ++i) {
		crc ^= p[i];
		for (unsigned int bit = 0; bit < 8; ++bit)
			crc = (crc >> 1) ^ ((crc & 1U) ? UINT32_C(0xedb88320) : 0U);
	}
	return ~crc;
}

static bool decimal(const char *begin, const char *end, uint32_t *out)
{
	uint32_t value = 0;
	if (begin == end) return false;
	for (; begin != end; ++begin) {
		if (*begin < '0' || *begin > '9' ||
		    value > (UINT32_MAX - (uint32_t)(*begin - '0')) / 10U) return false;
		value = value * 10U + (uint32_t)(*begin - '0');
	}
	*out = value;
	return true;
}

enum vres13_web2_parse_status vres13_web2_parse_line(const char *line,
	size_t length, struct vres13_web2_frame *frame)
{
	const char *field[6], *end[6], *p;
	uint32_t number, expected = 0;
	if (!line || !frame) return VRES13_WEB2_PARSE_FORMAT;
	if (length > VRES13_WEB2_LINE_MAX) return VRES13_WEB2_PARSE_OVERSIZE;
	while (length && (line[length - 1] == '\n' || line[length - 1] == '\r')) --length;
	if (length < 1 || line[0] != '@') return VRES13_WEB2_PARSE_FORMAT;
	p = line + 1;
	for (unsigned int i = 0; i < 6; ++i) {
		field[i] = p;
		while (p < line + length && *p != ',') ++p;
		end[i] = p;
		if (i != 5) { if (p == line + length) return VRES13_WEB2_PARSE_FORMAT; ++p; }
	}
	if (p != line + length || end[0] - field[0] != 2 ||
	    memcmp(field[0], "V2", 2) != 0) return VRES13_WEB2_PARSE_FORMAT;
	if (!decimal(field[1], end[1], &frame->sequence) || frame->sequence == 0)
		return VRES13_WEB2_PARSE_SEQUENCE;
	if (!decimal(field[2], end[2], &number) || number != 16 ||
	    !decimal(field[3], end[3], &number) || number != 13)
		return VRES13_WEB2_PARSE_DIMENSIONS;
	if ((size_t)(end[4] - field[4]) != VRES13_WEB2_PAYLOAD_HEX)
		return VRES13_WEB2_PARSE_BITMAP;
	for (unsigned int col = 0; col < 16; ++col) {
		uint16_t value = 0;
		for (unsigned int nibble = 0; nibble < 4; ++nibble) {
			int h = hex_value(field[4][col * 4U + nibble]);
			if (h < 0) return VRES13_WEB2_PARSE_BITMAP;
			value = (uint16_t)((value << 4) | (uint16_t)h);
		}
		if ((value & UINT16_C(0xe000)) != 0) return VRES13_WEB2_PARSE_BITMAP;
		frame->columns[col] = value;
	}
	if ((size_t)(end[5] - field[5]) != 8) return VRES13_WEB2_PARSE_CHECKSUM;
	for (unsigned int i = 0; i < 8; ++i) {
		int h = hex_value(field[5][i]);
		if (h < 0) return VRES13_WEB2_PARSE_CHECKSUM;
		expected = (expected << 4) | (uint32_t)h;
	}
	if (vres13_web2_crc32(field[0], (size_t)(end[4] - field[0])) != expected)
		return VRES13_WEB2_PARSE_CHECKSUM;
	return VRES13_WEB2_PARSE_OK;
}

const char *vres13_web2_parse_status_string(enum vres13_web2_parse_status s)
{
	switch (s) {
	case VRES13_WEB2_PARSE_OK: return "OK";
	case VRES13_WEB2_PARSE_FORMAT: return "FORMAT";
	case VRES13_WEB2_PARSE_SEQUENCE: return "SEQUENCE";
	case VRES13_WEB2_PARSE_DIMENSIONS: return "DIMENSIONS";
	case VRES13_WEB2_PARSE_BITMAP: return "BITMAP";
	case VRES13_WEB2_PARSE_CHECKSUM: return "CHECKSUM";
	case VRES13_WEB2_PARSE_OVERSIZE: return "OVERSIZE";
	}
	return "FORMAT";
}
