#include "vres13_zephyr_liveness.h"

#include <zephyr/sys/atomic.h>

static atomic_t counters[VRES13_LIVE_COUNTER_COUNT];

void vres13_zephyr_liveness_note(enum vres13_liveness_counter counter)
{
	if ((unsigned int)counter < VRES13_LIVE_COUNTER_COUNT)
		(void)atomic_inc(&counters[counter]);
}

uint32_t vres13_zephyr_liveness_get(enum vres13_liveness_counter counter)
{
	if ((unsigned int)counter >= VRES13_LIVE_COUNTER_COUNT) return 0U;
	return (uint32_t)atomic_get(&counters[counter]);
}
