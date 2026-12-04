#ifndef VRES13_ZEPHYR_SENSOR_ADAPTER_H
#define VRES13_ZEPHYR_SENSOR_ADAPTER_H

#include "vres13_publication_state.h"

#include <stdint.h>

bool vres13_zephyr_sensor_adapter_start(struct vres13_publication_state *publication,
	uint64_t runtime_instance_id, uint32_t initial_sync_epoch);

#endif
