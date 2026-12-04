#include "vres13_web2_protocol.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static size_t make_line(char *line, size_t capacity, uint32_t sequence,
	const uint16_t columns[16], unsigned int width, unsigned int height)
{
	char body[96]; size_t used;
	int n = snprintf(body, sizeof(body), "V2,%u,%u,%u,", sequence, width, height);
	assert(n > 0); used = (size_t)n;
	for (unsigned int i = 0; i < 16; ++i) {
		n = snprintf(body + used, sizeof(body) - used, "%04x", columns[i]);
		assert(n == 4); used += 4U;
	}
	n = snprintf(line, capacity, "@%s,%08x\n", body,
		vres13_web2_crc32(body, used));
	assert(n > 0); return (size_t)n;
}

int main(void)
{
	uint16_t columns[16] = { 0x1fff, 1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048, 4096, 3, 7 };
	char line[128], damaged[128]; struct vres13_web2_frame frame;
	size_t length = make_line(line, sizeof(line), 41U, columns, 16U, 13U);
	assert(vres13_web2_parse_line(line, length, &frame) == VRES13_WEB2_PARSE_OK);
	assert(frame.sequence == 41U && memcmp(frame.columns, columns, sizeof(columns)) == 0);
	memcpy(damaged, line, length + 1U); damaged[20] = damaged[20] == '0' ? '1' : '0';
	assert(vres13_web2_parse_line(damaged, length, &frame) == VRES13_WEB2_PARSE_CHECKSUM);
	assert(vres13_web2_parse_line(line, length - 4U, &frame) == VRES13_WEB2_PARSE_CHECKSUM);
	assert(vres13_web2_parse_line(line, VRES13_WEB2_LINE_MAX + 1U, &frame) == VRES13_WEB2_PARSE_OVERSIZE);
	length = make_line(line, sizeof(line), 42U, columns, 15U, 13U);
	assert(vres13_web2_parse_line(line, length, &frame) == VRES13_WEB2_PARSE_DIMENSIONS);
	columns[5] = 0x2000U; length = make_line(line, sizeof(line), 43U, columns, 16U, 13U);
	assert(vres13_web2_parse_line(line, length, &frame) == VRES13_WEB2_PARSE_BITMAP);
	puts("WEB2_PROTOCOL_HOST=PASS"); return 0;
}
