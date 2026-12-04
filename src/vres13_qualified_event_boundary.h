#ifndef VRES13_QUALIFIED_EVENT_BOUNDARY_H
#define VRES13_QUALIFIED_EVENT_BOUNDARY_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum vres13_qeb_event {
	VRES13_QEB_EVENT_POS_TO_NEG = -1,
	VRES13_QEB_EVENT_NONE = 0,
	VRES13_QEB_EVENT_NEG_TO_POS = 1
};

enum vres13_qeb_interval_status {
	VRES13_QEB_INTERVAL_TOO_LONG = -2,
	VRES13_QEB_INTERVAL_TOO_SHORT = -1,
	VRES13_QEB_INTERVAL_NONE = 0,
	VRES13_QEB_INTERVAL_FIRST = 1,
	VRES13_QEB_INTERVAL_VALID = 2
};

enum vres13_qeb_period_quality {
	VRES13_QEB_PERIOD_MULTI_SPAN = -1,
	VRES13_QEB_PERIOD_NONE = 0,
	VRES13_QEB_PERIOD_CLEAN = 1
};

enum vres13_qeb_sync_state {
	VRES13_QEB_SYNC_LOST = -1,
	VRES13_QEB_SYNC_OK = 1
};

enum vres13_qeb_sync_transition {
	VRES13_QEB_SYNC_TO_LOST = -1,
	VRES13_QEB_SYNC_NONE = 0,
	VRES13_QEB_SYNC_TO_OK = 1
};

enum vres13_qeb_reason {
	VRES13_QEB_REASON_NONE = 0,
	VRES13_QEB_REASON_BAD_ARGUMENT,
	VRES13_QEB_REASON_POLICY_INVALID,
	VRES13_QEB_REASON_POLICY_CHANGED,
	VRES13_QEB_REASON_INSTANCE_ZERO,
	VRES13_QEB_REASON_INSTANCE_MISMATCH,
	VRES13_QEB_REASON_EPOCH_ZERO,
	VRES13_QEB_REASON_EPOCH_MISMATCH,
	VRES13_QEB_REASON_EPOCH_SEQUENCE,
	VRES13_QEB_REASON_EPOCH_EXHAUSTED,
	VRES13_QEB_REASON_SAMPLE_ZERO,
	VRES13_QEB_REASON_SAMPLE_SEQUENCE,
	VRES13_QEB_REASON_SAMPLE_EXHAUSTED,
	VRES13_QEB_REASON_EVENT_SEQUENCE,
	VRES13_QEB_REASON_EVENT_EXHAUSTED,
	VRES13_QEB_REASON_TIMESTAMP_ZERO,
	VRES13_QEB_REASON_TIMESTAMP_ORDER,
	VRES13_QEB_REASON_FUTURE_OBSERVATION,
	VRES13_QEB_REASON_OBSERVATION_EXPIRED,
	VRES13_QEB_REASON_MALFORMED_ENUM,
	VRES13_QEB_REASON_MALFORMED_PAIR,
	VRES13_QEB_REASON_MALFORMED_PERIOD,
	VRES13_QEB_REASON_SYNC_TRANSITION,
	VRES13_QEB_REASON_SYNC_NOT_OK,
	VRES13_QEB_REASON_ACQUISITION_EVENT,
	VRES13_QEB_REASON_SYNC_LOSS,
	VRES13_QEB_REASON_STOP,
	VRES13_QEB_REASON_TIMEOUT,
	VRES13_QEB_REASON_SENSOR_FAILURE,
	VRES13_QEB_REASON_INTERVAL_FIRST,
	VRES13_QEB_REASON_INTERVAL_TOO_SHORT,
	VRES13_QEB_REASON_INTERVAL_TOO_LONG,
	VRES13_QEB_REASON_PERIOD_MULTI_SPAN,
	VRES13_QEB_REASON_WRONG_DIRECTION,
	VRES13_QEB_REASON_PERIOD_ZERO,
	VRES13_QEB_REASON_PERIOD_MISMATCH,
	VRES13_QEB_REASON_PERIOD_RANGE,
	VRES13_QEB_REASON_BOUNDARY_EXHAUSTED,
	VRES13_QEB_REASON_NO_RECORD,
	VRES13_QEB_REASON_RECORD_EXPIRED,
	VRES13_QEB_REASON_TOKEN_INSTANCE,
	VRES13_QEB_REASON_TOKEN_EPOCH,
	VRES13_QEB_REASON_TOKEN_STALE,
	VRES13_QEB_REASON_TOKEN_MUTATED,
	VRES13_QEB_REASON_ALREADY_CONSUMED,
	VRES13_QEB_REASON_DIAGNOSTIC_EXHAUSTED,
	VRES13_QEB_REASON_EXPLICIT_INVALIDATION,
	VRES13_QEB_REASON_COUNT
};

struct vres13_qeb_policy {
	uint32_t qualifier_policy_id;
	bool observation_age_enabled;
	uint64_t max_observation_age_us;
	bool boundary_age_enabled;
	uint64_t max_boundary_age_us;
};

struct vres13_qeb_observation {
	uint64_t runtime_instance_id;
	uint32_t sync_epoch;
	uint32_t sample_sequence;
	uint64_t sample_t_us;
	uint32_t event_sequence;
	enum vres13_qeb_event event;
	enum vres13_qeb_interval_status interval_status;
	uint32_t full_period_us;
	enum vres13_qeb_period_quality period_quality;
	enum vres13_qeb_sync_state sync_state;
	enum vres13_qeb_sync_transition sync_transition;
	bool stop;
	bool timeout;
	bool sensor_failure;
};

struct vres13_qeb_event_fact {
	uint32_t sample_sequence;
	uint32_t event_sequence;
	uint64_t sample_t_us;
	enum vres13_qeb_event direction;
	enum vres13_qeb_interval_status interval_status;
};

struct vres13_qeb_record {
	uint64_t runtime_instance_id;
	uint32_t boundary_sequence;
	uint32_t sync_epoch;
	enum vres13_qeb_event endpoint_direction;
	struct vres13_qeb_event_fact e[3];
	uint32_t closing_full_period_us;
	enum vres13_qeb_period_quality closing_period_quality;
	uint64_t created_at_monotonic_us;
	struct vres13_qeb_policy policy;
};

struct vres13_qeb_diagnostics {
	uint32_t reason[VRES13_QEB_REASON_COUNT];
	uint32_t samples_accepted;
	uint32_t events_accepted;
	uint32_t spans_opened;
	uint32_t spans_completed;
	uint32_t boundaries_created;
	uint32_t boundaries_superseded;
	uint32_t boundaries_consumed;
	uint32_t records_invalidated;
	uint32_t sync_losses;
	uint32_t sync_reacquisitions;
	bool exhausted;
};

/* Public layout permits allocation without an allocator. Treat all fields as private. */
struct vres13_qeb {
	uint64_t runtime_instance_id;
	uint32_t current_epoch;
	uint32_t last_sample_sequence;
	uint32_t last_event_sequence;
	uint32_t last_boundary_sequence;
	uint64_t last_sample_t_us;
	struct vres13_qeb_policy policy;
	struct vres13_qeb_event_fact partial[3];
	struct vres13_qeb_record record;
	struct vres13_qeb_diagnostics diagnostics;
	uint8_t partial_count;
	bool policy_established;
	bool sample_established;
	bool event_established;
	bool sync_ok;
	bool epoch_exhausted;
	bool sample_exhausted;
	bool event_exhausted;
	bool boundary_exhausted;
	bool record_present;
	bool last_record_consumed;
};

bool vres13_qeb_init(struct vres13_qeb *qualifier,
			 uint64_t runtime_instance_id, uint32_t initial_sync_epoch);
enum vres13_qeb_reason vres13_qeb_observe(struct vres13_qeb *qualifier,
		const struct vres13_qeb_observation *observation,
		const struct vres13_qeb_policy *policy, uint64_t now_monotonic_us);
enum vres13_qeb_reason vres13_qeb_snapshot(struct vres13_qeb *qualifier,
		const struct vres13_qeb_policy *policy, uint64_t now_monotonic_us,
		struct vres13_qeb_record *record_out);
enum vres13_qeb_reason vres13_qeb_consume(struct vres13_qeb *qualifier,
		const struct vres13_qeb_record *token,
		const struct vres13_qeb_policy *policy, uint64_t now_monotonic_us);
enum vres13_qeb_reason vres13_qeb_invalidate(struct vres13_qeb *qualifier,
		enum vres13_qeb_reason reason);
bool vres13_qeb_has_record(const struct vres13_qeb *qualifier);
bool vres13_qeb_record_preflight_locked(const struct vres13_qeb *qualifier,
	const struct vres13_qeb_record *record,
	const struct vres13_qeb_policy *policy, uint64_t now_monotonic_us);
void vres13_qeb_record_commit_consume_locked(struct vres13_qeb *qualifier);
const char *vres13_qeb_reason_string(enum vres13_qeb_reason reason);

#ifdef __cplusplus
}
#endif

#endif
