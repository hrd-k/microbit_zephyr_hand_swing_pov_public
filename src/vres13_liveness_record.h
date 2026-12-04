#ifndef VRES13_LIVENESS_RECORD_H
#define VRES13_LIVENESS_RECORD_H

#include <stddef.h>
#include <stdint.h>

#define VRES13_LIVENESS_LINE_CAPACITY 512U

struct vres13_liveness_record {
	uint64_t boot_id;
	uint64_t uptime_ms;
	uint32_t reset_cause;
	uint32_t sensor_samples;
	uint32_t sensor_events;
	uint32_t compiler_wakes;
	uint32_t compiler_passes;
	uint32_t web2_wakes;
	uint32_t web2_loops;
	uint32_t active_ticks;
	uint32_t active_updates;
	uint32_t web2_ack_complete;
	uint32_t web2_snapshot_complete;
	uint32_t web2_decision_complete;
	uint32_t web2_diag_attempt;
	uint32_t web2_diag_complete;
	uint32_t web2_rx_stats_complete;
	uint32_t accepted_epoch;
	uint32_t mailbox_request;
	uint32_t staged_request;
	uint32_t active_request;
	uint32_t console_attempts;
	uint32_t console_completions;
	uint32_t console_active;
	uint32_t failed_closed;
};

int vres13_liveness_format(char *buffer, size_t size,
	const struct vres13_liveness_record *record);

#endif
