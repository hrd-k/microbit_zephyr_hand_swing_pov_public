#ifndef VRES13_WEB2_RX_RING_H
#define VRES13_WEB2_RX_RING_H

#include <stdbool.h>
#include <stdint.h>

#define VRES13_WEB2_RX_RING_SIZE 256U

struct vres13_web2_rx_entry {
	uint8_t byte;
	uint32_t epoch;
};

struct vres13_web2_rx_ring {
	struct vres13_web2_rx_entry entries[VRES13_WEB2_RX_RING_SIZE];
	volatile uint16_t head;
	volatile uint16_t tail;
	volatile uint32_t epoch;
	volatile uint32_t bytes;
	volatile uint32_t dropped_bytes;
	volatile uint32_t overflow_lines;
	volatile bool dropping_line;
};

void vres13_web2_rx_ring_init(struct vres13_web2_rx_ring *ring);
bool vres13_web2_rx_ring_put_isr(struct vres13_web2_rx_ring *ring, uint8_t byte);
bool vres13_web2_rx_ring_get(struct vres13_web2_rx_ring *ring,
	struct vres13_web2_rx_entry *entry);

#endif
