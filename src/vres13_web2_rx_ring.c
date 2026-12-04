#include "vres13_web2_rx_ring.h"

#include <string.h>

void vres13_web2_rx_ring_init(struct vres13_web2_rx_ring *ring)
{
	memset(ring, 0, sizeof(*ring));
}

bool vres13_web2_rx_ring_put_isr(struct vres13_web2_rx_ring *ring, uint8_t byte)
{
	uint16_t next;

	ring->bytes++;
	if (ring->dropping_line) {
		ring->dropped_bytes++;
		if (byte == '\n') {
			ring->dropping_line = false;
			ring->overflow_lines++;
			ring->epoch++;
		}
		return false;
	}
	next = (uint16_t)((ring->head + 1U) % VRES13_WEB2_RX_RING_SIZE);
	if (next == ring->tail) {
		ring->dropped_bytes++;
		ring->dropping_line = true;
		return false;
	}
	ring->entries[ring->head].byte = byte;
	ring->entries[ring->head].epoch = ring->epoch;
	ring->head = next;
	return true;
}

bool vres13_web2_rx_ring_get(struct vres13_web2_rx_ring *ring,
	struct vres13_web2_rx_entry *entry)
{
	uint16_t tail = ring->tail;

	if (tail == ring->head) return false;
	*entry = ring->entries[tail];
	ring->tail = (uint16_t)((tail + 1U) % VRES13_WEB2_RX_RING_SIZE);
	return true;
}
