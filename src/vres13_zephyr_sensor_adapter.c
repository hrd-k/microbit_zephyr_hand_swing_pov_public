#include "vres13_zephyr_sensor_adapter.h"

#include "vres13_motion_estimator.h"
#include "vres13_zephyr_display_owner.h"
#if defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE)
#include "vres13_zephyr_dynamic_face_owner.h"
#endif
#if defined(M6_VRES13_WEB2)
#include "vres13_zephyr_web2_owner.h"
#include "vres13_zephyr_liveness.h"
#endif
#if defined(M6_VRES13_WEB3)
#include "vres13_zephyr_web3_owner.h"
#endif

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "vres13_console_tx.h"
#define printk(...) VRES13_PRINTK(__VA_ARGS__)
#include <zephyr/sys/atomic.h>

#include <limits.h>
#include <errno.h>
#include <string.h>

#define ACCEL_NODE DT_ALIAS(accel0)
#define SENSOR_HZ 200U
#define SENSOR_PERIOD_US (1000000U / SENSOR_HZ)
#define FULL_SCALE_G 4
#define SENSOR_THREAD_STACK_SIZE 1536
#define SENSOR_THREAD_PRIORITY 6
#define SENSOR_REPORT_STACK_SIZE 1536
#define SENSOR_REPORT_PRIORITY 10
#define SENSOR_REPORT_MAX_PER_SECOND 8U

struct sensor_report_record {
	struct vres13_qeb_observation observation;
	enum vres13_publication_reason publication_reason;
	enum vres13_qeb_reason qeb_reason;
	enum vres13_runtime_status sync_status;
	struct vres13_display_blank_bridge_result blank;
	bool sync_attempted;
	bool blank_attempted;
	bool safety_zero_blocked;
};

K_MSGQ_DEFINE(sensor_report_queue, sizeof(struct sensor_report_record), 16, 4);
static atomic_t sensor_report_drops;

static const struct device *const accel = DEVICE_DT_GET(ACCEL_NODE);
static struct vres13_publication_state *adapter_publication;
static uint64_t adapter_instance;
static uint32_t adapter_epoch;
K_SEM_DEFINE(adapter_start, 0, 1);
extern struct k_sem compiler_wakeup;

static uint64_t monotonic_us(void)
{
	return k_ticks_to_us_floor64(k_uptime_ticks());
}

static int configure_sensor(void)
{
	struct sensor_value full_scale;
	struct sensor_value frequency = { .val1 = SENSOR_HZ, .val2 = 0 };
	int ret;

	if (!device_is_ready(accel)) return -ENODEV;
	sensor_g_to_ms2(FULL_SCALE_G, &full_scale);
	ret = sensor_attr_set(accel, SENSOR_CHAN_ACCEL_XYZ,
		SENSOR_ATTR_FULL_SCALE, &full_scale);
	if (ret == 0)
		ret = sensor_attr_set(accel, SENSOR_CHAN_ACCEL_XYZ,
			SENSOR_ATTR_SAMPLING_FREQUENCY, &frequency);
	return ret;
}

static void observe(struct vres13_qeb_observation *observation)
{
	uint64_t now = monotonic_us();
	struct sensor_report_record report = { 0 };
	enum vres13_publication_reason publication_reason;
	enum vres13_qeb_reason qeb_reason;

	if (now < observation->sample_t_us) {
		observation->sensor_failure = true;
		now = observation->sample_t_us;
	}
	/* publication_observe is the self-locking API.  No adapter lock is held. */
	publication_reason = vres13_publication_observe(adapter_publication,
		observation, now);
	report.publication_reason = publication_reason;
#if defined(M6_VRES13_PUB_H3C_P5_STATIC_ACTIVE) || \
	defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE) || defined(M6_VRES13_WEB2) || defined(M6_VRES13_WEB3)
	vres13_zephyr_display_owner_motion_observe(observation, now);
	if (observation->stop || observation->timeout || observation->sensor_failure ||
	    observation->sync_transition == VRES13_QEB_SYNC_TO_LOST) {
		if (!vres13_zephyr_display_owner_safety_zero())
			report.safety_zero_blocked = true;
	}
#endif
	#if defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE)
	vres13_zephyr_dynamic_face_owner_notify();
	#endif
	#if defined(M6_VRES13_WEB2)
	vres13_zephyr_web2_owner_notify();
	#endif
	#if defined(M6_VRES13_WEB3)
	vres13_zephyr_web3_owner_notify();
	#endif
	qeb_reason = vres13_publication_last_qeb_reason(adapter_publication);
	report.observation = *observation;
	report.qeb_reason = qeb_reason;
#if defined(M6_VRES13_PUB_H3C_P4_STATE_ONLY)
	if (publication_reason != VRES13_PUBLICATION_NOT_BOUNDARY) {
		struct vres13_publication_snapshot snapshot;

		/* Snapshot takes the existing aggregate lock internally.  UART is
		 * deliberately performed only after that lock has been released. */
		vres13_publication_get_snapshot(adapter_publication,
			publication_reason, &snapshot);
		printk("# PUB_H3C_P4_RESULT=%d successes=%u active=%d epoch=%u "
		       "request=%u content=%u frame=%u geometry=%u blank=%u "
		       "rejected=%u exhausted=%d physical_active=disabled "
		       "nonzero_output=disabled\n",
		       snapshot.result, snapshot.successes,
		       snapshot.active_valid ? 1 : 0, snapshot.sync_epoch,
		       snapshot.active_identity.request_generation,
		       snapshot.active_identity.content_generation,
		       snapshot.active_identity.frame_generation,
		       snapshot.active_identity.geometry_generation,
		       snapshot.consumed_blank_operation_sequence,
		       snapshot.rejected_total, snapshot.exhausted ? 1 : 0);
	}
#endif
	/* Dynamic FACE and WEB2 own retained-content recovery.  Calling the legacy
	 * mailbox rebind first would not create the fresh monotonic request required
	 * to certify ACTIVE in the new epoch. */
	#if !defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE) && !defined(M6_VRES13_WEB2) && !defined(M6_VRES13_WEB3)
	if (qeb_reason == VRES13_QEB_REASON_ACQUISITION_EVENT ||
	    vres13_publication_sync_recovery_needed(adapter_publication)) {
		enum vres13_runtime_status sync_status =
			vres13_publication_reacquire_sync(adapter_publication,
				observation->sync_epoch);
		struct vres13_display_blank_bridge_result blank = { 0 };

		report.sync_attempted = true;
		report.sync_status = sync_status;
		if (sync_status == VRES13_RUNTIME_OK) {
			k_sem_give(&compiler_wakeup);
			blank = vres13_zephyr_display_owner_blank_qualified(
				adapter_publication);
			report.blank_attempted = true;
			report.blank = blank;
		}
	}
	#endif
	if (observation->event != VRES13_QEB_EVENT_NONE ||
	    observation->sync_transition != VRES13_QEB_SYNC_NONE ||
	    observation->sensor_failure || observation->stop || observation->timeout) {
		if (k_msgq_put(&sensor_report_queue, &report, K_NO_WAIT) != 0)
			atomic_inc(&sensor_report_drops);
	}
}

static void sensor_report_thread(void *a, void *b, void *c)
{
	uint32_t emitted;
	ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(c);
	for (;;) {
		k_sleep(K_SECONDS(1));
		for (emitted = 0U; emitted < SENSOR_REPORT_MAX_PER_SECOND; ++emitted) {
			struct sensor_report_record r;
			if (k_msgq_get(&sensor_report_queue, &r, K_NO_WAIT) != 0) break;
			if (r.safety_zero_blocked)
				printk("# PUB_H3C_P5_SAFETY_ZERO=BLOCKED\n");
			if (r.sync_attempted)
				printk("# PUB_H3C_P3_SYNC epoch=%u status=%d blank=%d "
				       "begin=%d write=%d complete=%d\n",
				       r.observation.sync_epoch, r.sync_status,
				       r.blank_attempted ? 1 : 0, r.blank.begin_status,
				       r.blank.driver_result, r.blank.complete_status);
			printk("# PUB_H3C_P2_QEB sample=%u event_seq=%u epoch=%u event=%d interval=%d "
			       "period=%u quality=%d sync=%d transition=%d pub_reason=%d "
			       "qeb_reason=%s fault=%d report_drops=%u\n",
			       r.observation.sample_sequence, r.observation.event_sequence,
			       r.observation.sync_epoch,
			       r.observation.event, r.observation.interval_status,
			       r.observation.full_period_us, r.observation.period_quality,
			       r.observation.sync_state, r.observation.sync_transition,
			       r.publication_reason, vres13_qeb_reason_string(r.qeb_reason),
			       r.qeb_reason == VRES13_QEB_REASON_DIAGNOSTIC_EXHAUSTED ||
			       r.observation.sensor_failure,
			       (uint32_t)atomic_get(&sensor_report_drops));
		}
	}
}

K_THREAD_DEFINE(vres13_sensor_report_thread_id, SENSOR_REPORT_STACK_SIZE,
	sensor_report_thread, NULL, NULL, NULL, SENSOR_REPORT_PRIORITY, 0, 0);

static void sensor_thread(void *a, void *b, void *c)
{
	struct vres13_motion_estimator estimator;
	uint32_t sample_sequence = 0U;
	uint32_t event_sequence = 0U;
	int64_t next_ticks;
	int ret;

	ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(c);
	k_sem_take(&adapter_start, K_FOREVER);
	ret = configure_sensor();
	if (ret != 0) {
		struct vres13_qeb_observation failure = {
			.runtime_instance_id = adapter_instance,
			.sync_epoch = adapter_epoch,
			.sample_sequence = 1U,
			.sample_t_us = monotonic_us(),
			.interval_status = VRES13_QEB_INTERVAL_NONE,
			.sync_state = VRES13_QEB_SYNC_LOST,
			.sensor_failure = true,
		};
		if (failure.sample_t_us == 0U) failure.sample_t_us = 1U;
		observe(&failure);
		printk("# PUB_H3C_P2_SENSOR_INIT=BLOCKED error=%d hz=200 fault=1 "
		       "publication=disabled nonzero_output=disabled\n", ret);
		return;
	}
	printk("# PUB_H3C_P2_SENSOR_INIT=OK device=accel0 hz=200 range_g=4 "
	       "source=REAL publication=disabled nonzero_output=disabled\n");
	vres13_motion_estimator_init(&estimator);
	next_ticks = k_uptime_ticks();
	for (;;) {
		struct vres13_qeb_observation observation;
		struct vres13_motion_result result;
		struct sensor_value ax, ay;
		uint64_t sample_t_us;

		next_ticks += k_us_to_ticks_near64(SENSOR_PERIOD_US);
		k_sleep(K_TIMEOUT_ABS_TICKS(next_ticks));
		if (sample_sequence == UINT32_MAX) {
			struct vres13_qeb_observation failure = {
				.runtime_instance_id = adapter_instance,
				.sync_epoch = adapter_epoch,
				.sample_t_us = monotonic_us(),
				.interval_status = VRES13_QEB_INTERVAL_NONE,
				.sync_state = estimator.sync_state,
				.sensor_failure = true,
			};
			observe(&failure);
			printk("# PUB_H3C_P2_SENSOR_FAULT=SEQUENCE_EXHAUSTED fault=1\n");
			return;
		}
		++sample_sequence;
		#if defined(M6_VRES13_WEB2)
		vres13_zephyr_liveness_note(VRES13_LIVE_SENSOR_SAMPLE);
		#endif
		sample_t_us = monotonic_us();
		ret = sensor_sample_fetch_chan(accel, SENSOR_CHAN_ACCEL_XYZ);
		if (ret == 0) ret = sensor_channel_get(accel, SENSOR_CHAN_ACCEL_X, &ax);
		if (ret == 0) ret = sensor_channel_get(accel, SENSOR_CHAN_ACCEL_Y, &ay);
		memset(&observation, 0, sizeof(observation));
		observation.runtime_instance_id = adapter_instance;
		observation.sync_epoch = adapter_epoch;
		observation.sample_sequence = sample_sequence;
		observation.sample_t_us = sample_t_us;
		observation.sync_state = estimator.sync_state;
		if (ret != 0) {
			observation.interval_status = VRES13_QEB_INTERVAL_NONE;
			observation.sensor_failure = true;
			observe(&observation);
			printk("# PUB_H3C_P2_SENSOR_FAULT=READ error=%d fault=1\n", ret);
			return;
		}
		vres13_motion_estimator_process(&estimator, sample_t_us,
			sensor_value_to_micro(&ax), sensor_value_to_micro(&ay), &result);
		if (result.event != VRES13_QEB_EVENT_NONE) {
			#if defined(M6_VRES13_WEB2)
			vres13_zephyr_liveness_note(VRES13_LIVE_SENSOR_EVENT);
			#endif
			if (event_sequence == UINT32_MAX) {
				observation.sensor_failure = true;
				observation.interval_status = VRES13_QEB_INTERVAL_NONE;
				observe(&observation);
				printk("# PUB_H3C_P2_SENSOR_FAULT=EVENT_EXHAUSTED fault=1\n");
				return;
			}
			observation.event_sequence = ++event_sequence;
		}
		if (result.sync_transition == VRES13_QEB_SYNC_TO_LOST) {
			if (adapter_epoch == UINT32_MAX) {
				observation.sensor_failure = true;
				observation.interval_status = VRES13_QEB_INTERVAL_NONE;
				observe(&observation);
				printk("# PUB_H3C_P2_SENSOR_FAULT=EPOCH_EXHAUSTED fault=1\n");
				return;
			}
			++adapter_epoch;
			observation.sync_epoch = adapter_epoch;
		}
		observation.event = result.event;
		observation.interval_status = result.interval_status;
		observation.full_period_us = result.full_period_us;
		observation.period_quality = result.period_quality;
		observation.sync_state = result.sync_state;
		observation.sync_transition = result.sync_transition;
		observe(&observation);
	}
}

K_THREAD_DEFINE(vres13_sensor_thread_id, SENSOR_THREAD_STACK_SIZE, sensor_thread,
	NULL, NULL, NULL, SENSOR_THREAD_PRIORITY, 0, 0);

bool vres13_zephyr_sensor_adapter_start(struct vres13_publication_state *publication,
	uint64_t runtime_instance_id, uint32_t initial_sync_epoch)
{
	if (publication == NULL || runtime_instance_id == 0U || initial_sync_epoch == 0U)
		return false;
	adapter_publication = publication;
	adapter_instance = runtime_instance_id;
	adapter_epoch = initial_sync_epoch;
	k_sem_give(&adapter_start);
	return true;
}
