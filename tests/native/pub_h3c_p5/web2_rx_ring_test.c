#include "vres13_web2_rx_ring.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
	struct vres13_web2_rx_ring ring;
	struct vres13_web2_rx_entry entry;
	vres13_web2_rx_ring_init(&ring);
	for (unsigned int i = 0; i < 86U; ++i)
		assert(vres13_web2_rx_ring_put_isr(&ring, (uint8_t)i));
	for (unsigned int i = 0; i < 86U; ++i) {
		assert(vres13_web2_rx_ring_get(&ring, &entry));
		assert(entry.byte == (uint8_t)i && entry.epoch == 0U);
	}
	assert(!vres13_web2_rx_ring_get(&ring, &entry));
	vres13_web2_rx_ring_init(&ring);
	for (unsigned int i = 0; i < VRES13_WEB2_RX_RING_SIZE - 1U; ++i)
		assert(vres13_web2_rx_ring_put_isr(&ring, 'A'));
	assert(!vres13_web2_rx_ring_put_isr(&ring, 'B'));
	assert(!vres13_web2_rx_ring_put_isr(&ring, 'C'));
	assert(!vres13_web2_rx_ring_put_isr(&ring, '\n'));
	assert(ring.overflow_lines == 1U && ring.dropped_bytes == 3U);
	while (vres13_web2_rx_ring_get(&ring, &entry)) assert(entry.epoch == 0U);
	assert(vres13_web2_rx_ring_put_isr(&ring, '@'));
	assert(vres13_web2_rx_ring_put_isr(&ring, '\n'));
	assert(vres13_web2_rx_ring_get(&ring, &entry) && entry.byte == '@' && entry.epoch == 1U);
	assert(vres13_web2_rx_ring_get(&ring, &entry) && entry.byte == '\n' && entry.epoch == 1U);
	puts("WEB2_RX_RING_HOST=PASS");
	return 0;
}
