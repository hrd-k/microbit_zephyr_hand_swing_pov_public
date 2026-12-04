#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/display.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/time_units.h>
#include <zephyr/sys/util.h>

#include "bitmap_patterns.h"
#include "bitmap_renderer.h"

#define ACCEL_NODE DT_ALIAS(accel0)
#define ACCEL_BUS_NODE DT_BUS(ACCEL_NODE)
#define BUTTON_A_NODE DT_ALIAS(sw0)
#define BUTTON_B_NODE DT_ALIAS(sw1)
#define DISPLAY_NODE DT_CHOSEN(zephyr_display)
#define LED_REFRESH_HZ DT_PROP(DISPLAY_NODE, refresh_frequency)

#define CAPTURE_SECONDS 8U
#define TARGET_SAMPLE_HZ 200U
#define MAX_SAMPLES (CAPTURE_SECONDS * TARGET_SAMPLE_HZ)
#define ARM_DELAY_MS 1000U
#define IDLE_POLL_MS 10U
#define FULL_SCALE_G 4
#define HYSTERESIS_THRESHOLD_UM_S2 INT64_C(1961330)
#define MIN_EVENT_INTERVAL_US 60000U
#define MAX_EVENT_INTERVAL_US 450000U
#define SYNC_INACTIVITY_TIMEOUT_US 450000U
#define POV_HEIGHT 5U
#define PHASE_SHIFT_Q16 16384U
#define FORWARD_WINDOW_Q16 32768U
#define DISPLAY_TARGET_US 1000U
#define DISPLAY_THREAD_STACK_SIZE 1024U
#define DISPLAY_THREAD_PRIORITY 5
#define RELEASE_COMPILE_THREAD_STACK_SIZE 1024U
#define RELEASE_COMPILE_THREAD_PRIORITY 7
#define RELEASE_REPORT_THREAD_STACK_SIZE 1024U
#define RELEASE_REPORT_THREAD_PRIORITY 8
#define BUTTON_DEBOUNCE_SAMPLES 4U
#define DYN0_TEST_HOLD_FULL_CYCLES 4U
#define FACE_FRAME_COUNT 4U
#define FACE_HOLD_TARGET_MS 3000U
#define FACE_HOLD_TARGET_US (FACE_HOLD_TARGET_MS * 1000U)
#define CG_SHADOW_LED_OFFSET_Q15 2816U
#define CG_SHADOW_WARMUP_CYCLES 4U
#define CG_SHADOW_CONFIRM_CYCLES 3U
#define CG_SHADOW_NARROW_MAX UINT64_C(900000000)
#define CG_SHADOW_NATURAL_MIN UINT64_C(1100000000)

static uint32_t compile_render_plan(const struct bitmap9 *bitmap,
				    struct bitmap_render_plan *plan)
{
#if defined(M6CGGAP_SHADOW)
	return bitmap_renderer_compile_calibrated(bitmap, M5BMP2_SCALE_Q15,
		CG_SHADOW_LED_OFFSET_Q15, BITMAP_RENDERER_MAX_TRANSITIONS, plan);
#elif defined(M6CGGAP_OFFSET_CAL)
	return bitmap_renderer_compile_calibrated(bitmap, M5BMP2_SCALE_Q15,
		M6CGGAP_LED_OFFSET_Q15, BITMAP_RENDERER_MAX_TRANSITIONS, plan);
#else
	return bitmap_renderer_compile(bitmap, M5BMP2_SCALE_Q15,
		BITMAP_RENDERER_MAX_TRANSITIONS, plan);
#endif
}

#if defined(M5BMP6_PROFILE_RELEASE)
enum content_kind {
	CONTENT_STATIC,
	CONTENT_FLIPBOOK,
	CONTENT_SCROLL,
	CONTENT_CUSTOM,
};

enum content_id {
	CONTENT_ID_H = 0,
	CONTENT_ID_HEART = 1,
	CONTENT_ID_SMILE = 2,
	CONTENT_ID_FACE_ANIM = 3,
	CONTENT_ID_ARROW = 4,
	CONTENT_ID_WAVE = 5,
	CONTENT_ID_DIAMOND = 6,
	CONTENT_ID_HARAKEN_SCROLL = 7,
	CONTENT_ID_CUSTOM = 8,
	CONTENT_ID_PUMPKIN = 9,
	CONTENT_ID_PUMPKIN_FACE16_V3 = 10,
	CONTENT_ID_PUMPKIN_OUTLINE16_STEM_V5 = 11,
	CONTENT_ID_BAT16_V1 = 12,
	CONTENT_ID_BAT16_V2 = 13,
	CONTENT_COUNT = 14,
};

struct content_descriptor {
	enum content_id id;
	const char *name;
	enum content_kind kind;
	bool enabled;
	const struct bitmap9 *static_bitmap;
};

static const struct content_descriptor content_descriptors[CONTENT_COUNT] = {
	[CONTENT_ID_H] = {
		CONTENT_ID_H, "H", CONTENT_STATIC, true, &m5bmp5_pattern_glyph_h,
	},
	[CONTENT_ID_HEART] = {
		CONTENT_ID_HEART, "HEART", CONTENT_STATIC, true,
		&m5bmp5_pattern_heart,
	},
	[CONTENT_ID_SMILE] = {
		CONTENT_ID_SMILE, "SMILE", CONTENT_STATIC, true,
		&m5bmp5_pattern_smile,
	},
	[CONTENT_ID_FACE_ANIM] = {
		CONTENT_ID_FACE_ANIM, "FACE_ANIM", CONTENT_FLIPBOOK, true, NULL,
	},
	[CONTENT_ID_ARROW] = {
		CONTENT_ID_ARROW, "ARROW", CONTENT_STATIC, true,
		&m5bmp5_pattern_arrow,
	},
	[CONTENT_ID_WAVE] = {
		CONTENT_ID_WAVE, "WAVE", CONTENT_STATIC, true,
		&m5bmp5_pattern_wave,
	},
	[CONTENT_ID_DIAMOND] = {
		CONTENT_ID_DIAMOND, "DIAMOND", CONTENT_STATIC, true,
		&m5bmp5_pattern_diamond,
	},
	[CONTENT_ID_HARAKEN_SCROLL] = {
		CONTENT_ID_HARAKEN_SCROLL, "HARAKEN_SCROLL", CONTENT_SCROLL,
		false, NULL,
	},
	[CONTENT_ID_CUSTOM] = {
		CONTENT_ID_CUSTOM, "CUSTOM", CONTENT_CUSTOM, false, NULL,
	},
	[CONTENT_ID_PUMPKIN] = {
		CONTENT_ID_PUMPKIN, "PUMPKIN", CONTENT_STATIC, true,
		&m6anim1_pattern_pumpkin,
	},
	[CONTENT_ID_PUMPKIN_FACE16_V3] = {
		CONTENT_ID_PUMPKIN_FACE16_V3, "PUMPKIN_FACE16_V3",
		CONTENT_STATIC, true, &m6anim1_pattern_pumpkin_face16_v3,
	},
	[CONTENT_ID_PUMPKIN_OUTLINE16_STEM_V5] = {
		CONTENT_ID_PUMPKIN_OUTLINE16_STEM_V5,
		"PUMPKIN_OUTLINE16_STEM_V5", CONTENT_STATIC, true,
		&m6anim1_pattern_pumpkin_outline16_stem_v5,
	},
	[CONTENT_ID_BAT16_V1] = {
		CONTENT_ID_BAT16_V1, "BAT16_V1", CONTENT_STATIC, true,
		&m6anim1_pattern_bat16_v1,
	},
	[CONTENT_ID_BAT16_V2] = {
		CONTENT_ID_BAT16_V2, "BAT16_V2", CONTENT_STATIC, true,
		&m6anim1_pattern_bat16_v2,
	},
};

BUILD_ASSERT(ARRAY_SIZE(content_descriptors) == CONTENT_COUNT);

static const struct bitmap9 *const face_frames[FACE_FRAME_COUNT] = {
	&m5bmp5_pattern_smile,
	&m6anim1_face_surprise,
	&m6anim1_face_big_smile,
	&m6anim1_face_closed_eyes_neutral,
};

BUILD_ASSERT(ARRAY_SIZE(face_frames) == FACE_FRAME_COUNT);
#endif

enum motion_state {
	MOTION_STATE_NEGATIVE = -1,
	MOTION_STATE_UNKNOWN = 0,
	MOTION_STATE_POSITIVE = 1,
};

enum zero_cross_event {
	ZERO_CROSS_EVENT_POS_TO_NEG = -1,
	ZERO_CROSS_EVENT_NONE = 0,
	ZERO_CROSS_EVENT_NEG_TO_POS = 1,
};

enum interval_status {
	INTERVAL_STATUS_TOO_LONG = -2,
	INTERVAL_STATUS_TOO_SHORT = -1,
	INTERVAL_STATUS_NONE = 0,
	INTERVAL_STATUS_FIRST = 1,
	INTERVAL_STATUS_VALID = 2,
};

enum period_quality {
	PERIOD_QUALITY_MULTI_SPAN = -1,
	PERIOD_QUALITY_NONE = 0,
	PERIOD_QUALITY_CLEAN = 1,
};

enum sync_state {
	SYNC_STATE_LOST = -1,
	SYNC_STATE_OK = 1,
};

enum sync_transition {
	SYNC_TRANSITION_TO_LOST = -1,
	SYNC_TRANSITION_NONE = 0,
	SYNC_TRANSITION_TO_OK = 1,
};

enum phase_action {
	PHASE_ACTION_INVALIDATE = -1,
	PHASE_ACTION_NONE = 0,
	PHASE_ACTION_ACQUIRE = 1,
	PHASE_ACTION_CORRECT = 2,
};

enum display_mode {
	DISPLAY_MODE_ONE_WAY = 0,
	DISPLAY_MODE_BIDIRECTIONAL = 1,
};

struct capture_sample {
	uint64_t t_us;
	int64_t ax;
	int64_t ay;
	int64_t aproj;
	int64_t afilt;
	uint32_t event_interval_us;
	uint32_t half_period_us;
	uint32_t full_period_us;
	uint32_t smoothed_period_us;
	int8_t state;
	int8_t event;
	int8_t interval_status;
	int8_t period_quality;
	int8_t sync_state;
	int8_t sync_transition;
	int32_t phase_error_us;
	uint16_t phase_q16;
	int8_t phase_valid;
	int8_t phase_action;
};

static const struct device *const accel = DEVICE_DT_GET(ACCEL_NODE);
static const struct device *const accel_bus = DEVICE_DT_GET(ACCEL_BUS_NODE);
static const struct device *const display = DEVICE_DT_GET(DISPLAY_NODE);
static const struct gpio_dt_spec button_a = GPIO_DT_SPEC_GET(BUTTON_A_NODE, gpios);
static const struct gpio_dt_spec button_b = GPIO_DT_SPEC_GET(BUTTON_B_NODE, gpios);
#if defined(M5BMP6_PROFILE_DEBUG_CAPTURE)
static struct capture_sample samples[MAX_SAMPLES];
#endif
#if defined(M5BMP6_PROFILE_RELEASE)
static struct bitmap_render_plan release_plans[2];
static const struct bitmap9 *m5bmp2_selected_bitmap = &m5bmp5_pattern_glyph_h;
static const char *m5bmp2_selected_pattern_name = "H";
#else
static struct bitmap_render_plan bmp2_plan;
#if defined(M5BMP2_PATTERN_CENTER_X12)
static const struct bitmap9 *const m5bmp2_selected_bitmap =
	&m5bmp2_pattern_vertical_stripe_x12;
static const char m5bmp2_selected_pattern_name[] =
	"CENTER_X12_VERTICAL_STRIPE";
#elif defined(M5BMP2_PATTERN_CENTER_X15)
static const struct bitmap9 *const m5bmp2_selected_bitmap =
	&m5bmp2_pattern_center_vertical_stripe_x15;
static const char m5bmp2_selected_pattern_name[] =
	"CENTER_X15_VERTICAL_STRIPE";
#elif defined(M5BMP2_PATTERN_CENTER_X16)
static const struct bitmap9 *const m5bmp2_selected_bitmap =
	&m5bmp1_pattern_center_vertical_stripe;
static const char m5bmp2_selected_pattern_name[] =
	"CENTER_X16_VERTICAL_STRIPE";
#elif defined(M5BMP2_PATTERN_CENTER_X19)
static const struct bitmap9 *const m5bmp2_selected_bitmap =
	&m5bmp2_pattern_vertical_stripe_x19;
static const char m5bmp2_selected_pattern_name[] =
	"CENTER_X19_VERTICAL_STRIPE";
#elif defined(M5BMP2_PATTERN_REPEATED)
static const struct bitmap9 *const m5bmp2_selected_bitmap =
	&m5bmp1_pattern_repeated_vertical_stripes;
static const char m5bmp2_selected_pattern_name[] =
	"REPEATED_VERTICAL_STRIPES";
#elif defined(M5BMP2_PATTERN_WIDE4)
static const struct bitmap9 *const m5bmp2_selected_bitmap =
	&m5bmp2_pattern_wide4_vertical_stripes;
static const char m5bmp2_selected_pattern_name[] =
	"WIDE4_VERTICAL_STRIPES";
#elif defined(M5BMP2_PATTERN_FRAME)
static const struct bitmap9 *const m5bmp2_selected_bitmap =
	&m5bmp4_pattern_frame_9x32;
static const char m5bmp2_selected_pattern_name[] = "FRAME_9X32";
#elif defined(M5BMP2_PATTERN_X)
static const struct bitmap9 *const m5bmp2_selected_bitmap =
	&m5bmp4_pattern_x_9x32;
static const char m5bmp2_selected_pattern_name[] = "X_9X32";
#elif defined(M5BMP2_PATTERN_VIS_FRAME9)
static const struct bitmap9 *const m5bmp2_selected_bitmap =
	&m5vis_pattern_frame_9x9;
static const char m5bmp2_selected_pattern_name[] = "FRAME_9X9";
#elif defined(M5BMP2_PATTERN_VIS_FRAME8)
static const struct bitmap9 *const m5bmp2_selected_bitmap =
	&m5vis_pattern_frame_9x8;
static const char m5bmp2_selected_pattern_name[] = "FRAME_9X8";
#elif defined(M5BMP2_PATTERN_VIS_FRAME16)
static const struct bitmap9 *const m5bmp2_selected_bitmap =
	&m5vis_pattern_frame_9x16;
static const char m5bmp2_selected_pattern_name[] = "FRAME_9X16";
#elif defined(M5BMP2_PATTERN_BMP5_GLYPH_H)
static const struct bitmap9 *const m5bmp2_selected_bitmap =
	&m5bmp5_pattern_glyph_h;
static const char m5bmp2_selected_pattern_name[] = "BMP5_GLYPH_H";
#elif defined(M5BMP2_PATTERN_BMP5_HEART)
static const struct bitmap9 *const m5bmp2_selected_bitmap =
	&m5bmp5_pattern_heart;
static const char m5bmp2_selected_pattern_name[] = "BMP5_HEART";
#elif defined(M5BMP2_PATTERN_BMP5_SMILE)
static const struct bitmap9 *const m5bmp2_selected_bitmap =
	&m5bmp5_pattern_smile;
static const char m5bmp2_selected_pattern_name[] = "BMP5_SMILE";
#elif defined(M5BMP2_PATTERN_BMP5_ARROW)
static const struct bitmap9 *const m5bmp2_selected_bitmap =
	&m5bmp5_pattern_arrow;
static const char m5bmp2_selected_pattern_name[] = "BMP5_ARROW";
#elif defined(M5BMP2_PATTERN_BMP5_WAVE)
static const struct bitmap9 *const m5bmp2_selected_bitmap =
	&m5bmp5_pattern_wave;
static const char m5bmp2_selected_pattern_name[] = "BMP5_WAVE";
#elif defined(M5BMP2_PATTERN_BMP5_DIAMOND)
static const struct bitmap9 *const m5bmp2_selected_bitmap =
	&m5bmp5_pattern_diamond;
static const char m5bmp2_selected_pattern_name[] = "BMP5_DIAMOND";
#else
#error "Exactly one M5BMP2 pattern compile definition is required"
#endif
#endif
static uint8_t pixel_buffer[POV_HEIGHT];
static const struct display_buffer_descriptor pixel_desc = {
	.buf_size = sizeof(pixel_buffer),
	.width = POV_HEIGHT,
	.height = POV_HEIGHT,
	.pitch = 8,
};

struct display_shared_state {
	bool capture_active;
	bool display_idle;
	bool worker_active;
	enum display_mode capture_mode;
	bool phase_valid;
	uint64_t time_origin_us;
	uint64_t phase_anchor_t_us;
	uint32_t phase_anchor_q16;
	uint32_t phase_period_us;
};

struct motion_estimator {
	int64_t projected_dc;
	int64_t filtered_accel;
	enum motion_state motion_state;
	bool projected_dc_seeded;
	bool filter_seeded;
	bool interval_reference_established;
	uint64_t reference_event_t_us;
	enum zero_cross_event reference_event_direction;
	bool same_direction_established[2];
	uint64_t same_direction_event_t_us[2];
	bool direction_dirty[2];
	bool smoother_seeded;
	uint32_t smoothed_period_us;
	enum sync_state sync_state;
	bool accepted_event_established;
	uint64_t last_accepted_event_t_us;
	bool phase_valid;
	uint64_t phase_anchor_t_us;
	uint32_t phase_anchor_q16;
	uint32_t phase_period_us;
};

#if defined(M6CGGAP_SHADOW)
enum cg_shadow_class {
	CG_SHADOW_UNKNOWN,
	CG_SHADOW_NATURAL,
	CG_SHADOW_NARROW,
};

enum cg_shadow_evidence {
	CG_SHADOW_EVIDENCE_DEADBAND,
	CG_SHADOW_EVIDENCE_NATURAL,
	CG_SHADOW_EVIDENCE_NARROW,
};

struct cg_shadow_audit {
	uint32_t cycle;
	uint32_t full_period_us;
	int64_t min_afilt;
	int64_t max_afilt;
	uint64_t amplitude_mm_s2;
	uint64_t metric_raw;
	uint32_t transition_count;
	uint8_t warmup_remaining;
	uint8_t warmup;
	uint8_t confirmation_count;
	uint8_t evidence;
	uint8_t pending_class;
	uint8_t confirmed_class;
};

struct cg_shadow_classifier {
	int64_t min_afilt[2];
	int64_t max_afilt[2];
	bool extrema_valid[2];
	uint32_t clean_cycles;
	uint32_t transition_count;
	uint32_t audit_drop_count;
	enum cg_shadow_class pending_class;
	enum cg_shadow_class confirmed_class;
	uint8_t confirmation_count;
};

K_MSGQ_DEFINE(cg_shadow_audit_msgq, sizeof(struct cg_shadow_audit), 8, 4);
static struct cg_shadow_classifier cg_shadow;
#endif

struct display_diagnostics {
	uint32_t timing_count;
	uint64_t dt_min_us;
	uint64_t dt_max_us;
	uint64_t dt_total_us;
	uint32_t deadline_miss;
	uint32_t updates;
	uint32_t off_transitions;
	uint32_t failures;
	uint32_t forward_ticks;
	uint32_t reverse_blank_ticks;
	uint32_t rtl_ticks;
	uint32_t ltr_ticks;
	uint32_t rtl_transitions;
	uint32_t ltr_transitions;
	uint32_t transitions_crossed;
	uint32_t max_transitions_per_tick;
	uint32_t multi_transition_ticks;
	uint32_t residency_intervals_below_5000_us;
};

static struct k_spinlock display_state_lock;
static struct display_shared_state display_state = {
	.display_idle = true,
};
static struct display_diagnostics display_diag;
#if defined(M6CGGAP_DIAG)
enum cg_gap_direction {
	CG_GAP_REVERSE_RTL = 0,
	CG_GAP_FORWARD_LTR = 1,
	CG_GAP_DIRECTION_COUNT = 2,
};

struct cg_gap_direction_diagnostics {
	uint32_t crossing_count[BITMAP_RENDERER_MAX_TRANSITIONS];
	uint32_t intermediate_skip_count[BITMAP_RENDERER_MAX_TRANSITIONS];
	uint32_t total_crossings;
	uint32_t multi_transition_ticks;
	uint32_t min_phase_period_us;
	uint32_t max_phase_period_us;
};

struct cg_gap_diagnostics {
	struct cg_gap_direction_diagnostics direction[CG_GAP_DIRECTION_COUNT];
	bool bout_started;
	bool collecting;
	bool report_queued;
	bool report_emitted;
};

static struct cg_gap_diagnostics cg_gap_diag;
#endif
#if defined(M5BMP6_PROFILE_RELEASE)
static atomic_t display_deadline_miss_count;
static atomic_t display_failure_count;
#define RECORD_DISPLAY_DEADLINE_MISS() atomic_inc(&display_deadline_miss_count)
#define RECORD_DISPLAY_FAILURE() atomic_inc(&display_failure_count)
#else
#define RECORD_DISPLAY_DEADLINE_MISS() do { } while (false)
#define RECORD_DISPLAY_FAILURE() do { } while (false)
#endif
K_SEM_DEFINE(display_start_sem, 0, 1);

#if defined(M5BMP6_PROFILE_RELEASE)
struct release_plan_state {
	uint8_t active_index;
	uint8_t staging_content_id;
	uint8_t active_content_id;
	uint8_t staging_frame_index;
	uint8_t active_frame_index;
	bool staging_pending;
	bool staging_face_advance;
	bool compile_outstanding;
	uint8_t compile_content_id;
	uint8_t compile_frame_index;
	const struct bitmap9 *compile_bitmap;
	bool compile_face_advance;
	bool report_pending;
	uint32_t completed_cycles;
	uint32_t swap_count;
	uint32_t face_frame_swaps;
	uint64_t face_active_us;
	uint32_t compile_failures;
};

static struct release_plan_state release_plan_state;
K_SEM_DEFINE(release_compile_sem, 0, 1);
K_SEM_DEFINE(release_report_sem, 0, 1);
#endif

static uint64_t monotonic_us(void)
{
	return k_ticks_to_us_floor64(k_uptime_ticks());
}

static const struct bitmap_direction_plan *m5bmp2_oneway_active_plan(void)
{
#if defined(M5BMP6_PROFILE_RELEASE)
	return &release_plans[release_plan_state.active_index].reverse;
#else
	return &bmp2_plan.reverse;
#endif
}

static const struct bitmap_render_plan *active_render_plan(void)
{
#if defined(M5BMP6_PROFILE_RELEASE)
	return &release_plans[release_plan_state.active_index];
#else
	return &bmp2_plan;
#endif
}

#if defined(M5BMP6_PROFILE_RELEASE)
static bool active_render_plan_valid(void)
{
	bool valid;
	k_spinlock_key_t key = k_spin_lock(&display_state_lock);

	valid = release_plans[release_plan_state.active_index].status ==
		BITMAP_RENDER_OK;
	k_spin_unlock(&display_state_lock, key);
	return valid;
}
#endif

static int write_framebuffer(const uint8_t framebuffer[static POV_HEIGHT])
{
	memcpy(pixel_buffer, framebuffer, sizeof(pixel_buffer));

	return display_write(display, 0, 0, &pixel_desc, pixel_buffer);
}

static int clear_display(void)
{
	memset(pixel_buffer, 0, sizeof(pixel_buffer));

	return display_write(display, 0, 0, &pixel_desc, pixel_buffer);
}

static int initialize_display(void)
{
	int ret;

	if (!device_is_ready(display)) {
		printk("# M4C_DISPLAY=FAIL device_not_ready\n");
		return -ENODEV;
	}

	ret = clear_display();
	if (ret != 0) {
		printk("# M4C_DISPLAY=FAIL initial_clear=%d\n", ret);
		return ret;
	}

	ret = display_blanking_off(display);
	if (ret != 0) {
		printk("# M4C_DISPLAY=FAIL blanking_off=%d\n", ret);
		return ret;
	}

	printk("# M4C_DISPLAY=READY\n");
	return 0;
}

#if defined(M5BMP6_PROFILE_DEBUG_CAPTURE)
static const char *display_mode_name(enum display_mode mode)
{
	return mode == DISPLAY_MODE_BIDIRECTIONAL ? "BIDIRECTIONAL" : "ONE_WAY";
}
#endif

static void get_active_plan_phase_intervals(uint16_t *minimum, uint16_t *maximum)
{
	const struct bitmap_direction_plan *active_plan =
		m5bmp2_oneway_active_plan();
	uint16_t previous = 0U;

	*minimum = UINT16_MAX;
	*maximum = 0U;
	for (uint8_t i = 0U; i < active_plan->transition_count; ++i) {
		uint16_t phase = active_plan->transitions[i].half_phase_q15;
		uint16_t interval = phase - previous;

		if (interval != 0U && interval < *minimum) {
			*minimum = interval;
		}
		if (interval > *maximum) {
			*maximum = interval;
		}
		previous = phase;
	}
	if (previous < FORWARD_WINDOW_Q16) {
		uint16_t interval = FORWARD_WINDOW_Q16 - previous;

		if (interval < *minimum) {
			*minimum = interval;
		}
		if (interval > *maximum) {
			*maximum = interval;
		}
	}
	if (*minimum == UINT16_MAX) {
		*minimum = 0U;
	}
}

static void print_bmp2_plan_diagnostics(void)
{
	const struct bitmap_render_plan *plan = active_render_plan();
	uint16_t minimum;
	uint16_t maximum;

	get_active_plan_phase_intervals(&minimum, &maximum);
	printk("# M5BMP2_PLAN pattern=%s logical_width=%u scale_q15=%u "
	       "status=%u active_cells=%u merged_runs=%u clipping_count=%u "
	       "degraded_collision_count=%u capacity_overflow_count=%u "
	       "selected_A_track_count=%u selected_B_track_count=%u "
	       "selected_C_track_count=%u far_track_count=0 "
	       "invalid_order_count=%u plan_accepted=%u "
	       "forward_transition_count=%u reverse_transition_count=%u\n",
	       m5bmp2_selected_pattern_name, plan->width, M5BMP2_SCALE_Q15,
	       plan->status,
	       plan->diagnostics.active_cells,
	       plan->diagnostics.merged_runs,
	       plan->diagnostics.clipped_unrenderable,
	       plan->diagnostics.degraded_collisions,
	       plan->diagnostics.capacity_overflow,
	       plan->diagnostics.selected_tracks[0],
	       plan->diagnostics.selected_tracks[1],
	       plan->diagnostics.selected_tracks[2],
	       plan->diagnostics.invalid_order,
	       plan->status == BITMAP_RENDER_OK ? 1U : 0U,
	       plan->forward.transition_count,
	       plan->reverse.transition_count);
	printk("# M5BMP2_PLAN_RESIDENCY min_nonzero_active_plan_phase_q15=%u "
	       "max_active_plan_phase_q15=%u\n", minimum, maximum);
}

#if defined(M6CGGAP_DIAG)
static void print_cg_gap_framebuffer(const char *record, const char *direction,
				     uint8_t index, const uint8_t framebuffer[POV_HEIGHT])
{
	printk("# CG_GAP_%s direction=%s index=%u fb=%02x,%02x,%02x,%02x,%02x\n",
	       record, direction, index, framebuffer[0], framebuffer[1],
	       framebuffer[2], framebuffer[3], framebuffer[4]);
}

static void print_cg_gap_direction_plan(const char *direction,
					const struct bitmap_direction_plan *plan)
{
	printk("# CG_GAP_PLAN direction=%s transition_count=%u\n",
	       direction, plan->transition_count);
	print_cg_gap_framebuffer("INITIAL", direction, 0U,
				 plan->initial_framebuffer);
	for (uint8_t i = 0U; i < plan->transition_count; ++i) {
		const struct bitmap_render_transition *transition =
			&plan->transitions[i];

		printk("# CG_GAP_TRANS direction=%s index=%u half_phase_q15=%u "
		       "source_first=%u source_count=%u "
		       "fb=%02x,%02x,%02x,%02x,%02x\n",
		       direction, i, transition->half_phase_q15,
		       transition->source_first, transition->source_count,
		       transition->framebuffer[0], transition->framebuffer[1],
		       transition->framebuffer[2], transition->framebuffer[3],
		       transition->framebuffer[4]);
	}
	if (plan->transition_count == 0U) {
		printk("# CG_GAP_STATE direction=%s state=INITIAL start=0 end=32768 "
		       "delta_q15=32768 fb=%02x,%02x,%02x,%02x,%02x\n",
		       direction, plan->initial_framebuffer[0],
		       plan->initial_framebuffer[1], plan->initial_framebuffer[2],
		       plan->initial_framebuffer[3], plan->initial_framebuffer[4]);
		return;
	}
	printk("# CG_GAP_STATE direction=%s state=INITIAL start=0 end=%u "
	       "delta_q15=%u fb=%02x,%02x,%02x,%02x,%02x\n",
	       direction, plan->transitions[0].half_phase_q15,
	       plan->transitions[0].half_phase_q15,
	       plan->initial_framebuffer[0], plan->initial_framebuffer[1],
	       plan->initial_framebuffer[2], plan->initial_framebuffer[3],
	       plan->initial_framebuffer[4]);
	for (uint8_t i = 0U; i < plan->transition_count; ++i) {
		uint16_t start = plan->transitions[i].half_phase_q15;
		uint16_t end = i + 1U < plan->transition_count ?
			plan->transitions[i + 1U].half_phase_q15 : FORWARD_WINDOW_Q16;

		printk("# CG_GAP_STATE direction=%s state=TRANSITION index=%u "
		       "start=%u end=%u delta_q15=%u fb=%02x,%02x,%02x,%02x,%02x\n",
		       direction, i, start, end, end - start,
		       plan->transitions[i].framebuffer[0],
		       plan->transitions[i].framebuffer[1],
		       plan->transitions[i].framebuffer[2],
		       plan->transitions[i].framebuffer[3],
		       plan->transitions[i].framebuffer[4]);
	}
}

static void print_cg_gap_plan_dump(const struct bitmap_render_plan *plan)
{
	print_cg_gap_direction_plan("REVERSE/RTL", &plan->reverse);
	print_cg_gap_direction_plan("FORWARD/LTR", &plan->forward);
}
#endif

static enum motion_state update_motion_state(enum motion_state state,
					     int64_t filtered_accel)
{
	if (state == MOTION_STATE_UNKNOWN) {
		if (filtered_accel >= HYSTERESIS_THRESHOLD_UM_S2) {
			return MOTION_STATE_POSITIVE;
		}
		if (filtered_accel <= -HYSTERESIS_THRESHOLD_UM_S2) {
			return MOTION_STATE_NEGATIVE;
		}
	} else if (state == MOTION_STATE_POSITIVE) {
		if (filtered_accel <= -HYSTERESIS_THRESHOLD_UM_S2) {
			return MOTION_STATE_NEGATIVE;
		}
	} else if (filtered_accel >= HYSTERESIS_THRESHOLD_UM_S2) {
		return MOTION_STATE_POSITIVE;
	}

	return state;
}

static enum zero_cross_event get_zero_cross_event(enum motion_state previous,
						  enum motion_state current)
{
	if (previous == MOTION_STATE_POSITIVE &&
	    current == MOTION_STATE_NEGATIVE) {
		return ZERO_CROSS_EVENT_POS_TO_NEG;
	}
	if (previous == MOTION_STATE_NEGATIVE &&
	    current == MOTION_STATE_POSITIVE) {
		return ZERO_CROSS_EVENT_NEG_TO_POS;
	}

	return ZERO_CROSS_EVENT_NONE;
}

static uint16_t predict_phase_q16(uint64_t t_us, uint64_t anchor_t_us,
				  uint32_t anchor_q16, uint32_t period_us)
{
	uint64_t elapsed_us = t_us - anchor_t_us;
	uint64_t phase_advance = (elapsed_us * UINT64_C(65536)) / period_us;

	return (uint16_t)((anchor_q16 + phase_advance) & UINT64_C(0xffff));
}

static void publish_display_phase(bool capture_active,
				  enum display_mode capture_mode,
				  uint64_t time_origin_us, bool phase_valid,
				  uint64_t phase_anchor_t_us,
				  uint32_t phase_anchor_q16,
				  uint32_t phase_period_us)
{
	k_spinlock_key_t key = k_spin_lock(&display_state_lock);

	display_state.capture_active = capture_active;
	display_state.capture_mode = capture_mode;
	display_state.time_origin_us = time_origin_us;
	display_state.phase_valid = phase_valid;
	display_state.phase_anchor_t_us = phase_anchor_t_us;
	display_state.phase_anchor_q16 = phase_anchor_q16;
	display_state.phase_period_us = phase_period_us;
	if (capture_active && phase_valid) {
		display_state.display_idle = false;
	}
	k_spin_unlock(&display_state_lock, key);
}

static void display_thread(void *unused1, void *unused2, void *unused3)
{
	ARG_UNUSED(unused1);
	ARG_UNUSED(unused2);
	ARG_UNUSED(unused3);

	for (;;) {
		int64_t schedule_start_ticks;
		uint64_t schedule_slot;
		uint32_t previous_eval_cycles = 0U;
		bool have_previous_eval = false;
		bool displayed_framebuffer_valid = false;
		const struct bitmap_direction_plan *tracked_plan = NULL;
#if defined(M5BMP6_PROFILE_RELEASE)
		bool have_previous_shifted_phase = false;
		uint16_t previous_shifted_phase = 0U;
#endif
		uint16_t previous_active_phase = 0U;
		uint8_t active_cursor = 0U;
		uint8_t active_framebuffer[POV_HEIGHT] = { 0U };
		uint8_t displayed_framebuffer[POV_HEIGHT] = { 0U };

		k_sem_take(&display_start_sem, K_FOREVER);
#if defined(M5BMP6_PROFILE_DEBUG_CAPTURE)
		memset(&display_diag, 0, sizeof(display_diag));
		display_diag.dt_min_us = UINT64_MAX;
#endif
		k_spinlock_key_t start_key = k_spin_lock(&display_state_lock);

		display_state.worker_active = true;
		k_spin_unlock(&display_state_lock, start_key);
		schedule_start_ticks = k_uptime_ticks();
		schedule_slot = 0U;

		for (;;) {
			struct display_shared_state snapshot;
			uint32_t eval_cycles;
			uint64_t now_us;
			bool should_display = false;
			uint8_t desired_framebuffer[POV_HEIGHT] = { 0U };
			uint32_t crossed_this_tick = 0U;
			k_spinlock_key_t key;
			int ret;

			key = k_spin_lock(&display_state_lock);
			snapshot = display_state;
			k_spin_unlock(&display_state_lock, key);

			if (!snapshot.capture_active) {
#if defined(M5BMP6_PROFILE_RELEASE)
				have_previous_shifted_phase = false;
#endif
				if (!displayed_framebuffer_valid ||
				    memcmp(displayed_framebuffer, desired_framebuffer,
					   sizeof(desired_framebuffer)) != 0) {
					ret = clear_display();
					if (ret == 0) {
						memset(displayed_framebuffer, 0,
						       sizeof(displayed_framebuffer));
						displayed_framebuffer_valid = true;
						display_diag.off_transitions++;
					} else {
						display_diag.failures++;
						RECORD_DISPLAY_FAILURE();
					}
				}
				key = k_spin_lock(&display_state_lock);
				display_state.display_idle = true;
				display_state.worker_active = false;
				k_spin_unlock(&display_state_lock, key);
				break;
			}

			eval_cycles = k_cycle_get_32();
			if (have_previous_eval) {
				uint64_t dt_us = k_cyc_to_us_floor32(
					eval_cycles - previous_eval_cycles);

				if (dt_us < display_diag.dt_min_us) {
					display_diag.dt_min_us = dt_us;
				}
				if (dt_us > display_diag.dt_max_us) {
					display_diag.dt_max_us = dt_us;
				}
				display_diag.dt_total_us += dt_us;
				display_diag.timing_count++;
			}
			previous_eval_cycles = eval_cycles;
			have_previous_eval = true;

			now_us = monotonic_us() - snapshot.time_origin_us;
			if (snapshot.phase_valid && snapshot.phase_period_us != 0U &&
			    now_us >= snapshot.phase_anchor_t_us) {
				uint16_t phase_q16 = predict_phase_q16(
					now_us, snapshot.phase_anchor_t_us,
					snapshot.phase_anchor_q16,
					snapshot.phase_period_us);
				uint32_t shifted_phase =
					((uint32_t)phase_q16 + PHASE_SHIFT_Q16) & 0xffffU;
				const struct bitmap_direction_plan *selected_plan = NULL;
				uint16_t local_phase = 0U;
				bool service_rtl = false;
#if defined(M5BMP6_PROFILE_RELEASE)
				const struct bitmap_render_plan *plan_snapshot;
				bool wake_compile_worker = false;
				bool full_cycle_boundary = have_previous_shifted_phase &&
					shifted_phase < previous_shifted_phase;

				key = k_spin_lock(&display_state_lock);
				if (full_cycle_boundary) {
					release_plan_state.completed_cycles++;
					if (release_plan_state.active_content_id ==
					    CONTENT_ID_FACE_ANIM) {
						release_plan_state.face_active_us +=
							snapshot.phase_period_us;
					}
					bool publish_staging = release_plan_state.staging_pending;
#if defined(M6DYN0_TEST)
					publish_staging = publish_staging &&
						release_plan_state.completed_cycles >=
							DYN0_TEST_HOLD_FULL_CYCLES;
#else
					if (publish_staging &&
					    release_plan_state.staging_content_id ==
						CONTENT_ID_FACE_ANIM &&
					    release_plan_state.active_content_id ==
						CONTENT_ID_FACE_ANIM) {
						publish_staging =
							!release_plan_state.staging_face_advance ||
							release_plan_state.face_active_us >=
								FACE_HOLD_TARGET_US;
					}
#endif
					if (publish_staging) {
#if !defined(M6DYN0_TEST)
						bool intra_face =
							release_plan_state.staging_face_advance;
#endif

						release_plan_state.active_index ^= 1U;
						release_plan_state.active_content_id =
							release_plan_state.staging_content_id;
						release_plan_state.active_frame_index =
							release_plan_state.staging_frame_index;
						release_plan_state.staging_pending = false;
						release_plan_state.completed_cycles = 0U;
						release_plan_state.swap_count++;
						release_plan_state.report_pending = true;
#if !defined(M6DYN0_TEST)
						if (release_plan_state.active_content_id ==
						    CONTENT_ID_FACE_ANIM) {
							release_plan_state.face_active_us = 0U;
							if (intra_face) {
								release_plan_state.face_frame_swaps++;
							}
							release_plan_state.compile_content_id =
								CONTENT_ID_FACE_ANIM;
							release_plan_state.compile_frame_index =
								(release_plan_state.active_frame_index + 1U) %
								FACE_FRAME_COUNT;
							release_plan_state.compile_bitmap = face_frames[
								release_plan_state.compile_frame_index];
							release_plan_state.compile_face_advance = true;
							release_plan_state.compile_outstanding = true;
							wake_compile_worker = true;
						}
#endif
					}
				}
				plan_snapshot = &release_plans[release_plan_state.active_index];
				k_spin_unlock(&display_state_lock, key);
				if (wake_compile_worker) {
					k_sem_give(&release_compile_sem);
				}
				previous_shifted_phase = (uint16_t)shifted_phase;
				have_previous_shifted_phase = true;
#endif

				if (shifted_phase < FORWARD_WINDOW_Q16) {
#if defined(M5BMP6_PROFILE_RELEASE)
					selected_plan = &plan_snapshot->reverse;
#else
					selected_plan = &bmp2_plan.reverse;
#endif
					local_phase = (uint16_t)shifted_phase;
					service_rtl = true;
				} else if (snapshot.capture_mode ==
					   DISPLAY_MODE_BIDIRECTIONAL) {
#if defined(M5BMP6_PROFILE_RELEASE)
					selected_plan = &plan_snapshot->forward;
#else
					selected_plan = &bmp2_plan.forward;
#endif
					local_phase = (uint16_t)(shifted_phase -
						FORWARD_WINDOW_Q16);
				}

				if (selected_plan != NULL) {
#if defined(M6CGGAP_DIAG)
					uint8_t first_crossed;
					bool cg_collecting;
					enum cg_gap_direction cg_direction = service_rtl ?
						CG_GAP_REVERSE_RTL : CG_GAP_FORWARD_LTR;
					struct cg_gap_direction_diagnostics *cg_direction_diag =
						&cg_gap_diag.direction[cg_direction];

					key = k_spin_lock(&display_state_lock);
					if (!cg_gap_diag.report_queued && !cg_gap_diag.report_emitted) {
						cg_gap_diag.bout_started = true;
						cg_gap_diag.collecting = true;
					}
					cg_collecting = cg_gap_diag.collecting;
					k_spin_unlock(&display_state_lock, key);
					if (cg_collecting) {
						if (cg_direction_diag->min_phase_period_us == 0U ||
						    snapshot.phase_period_us <
							cg_direction_diag->min_phase_period_us) {
							cg_direction_diag->min_phase_period_us =
								snapshot.phase_period_us;
						}
						if (snapshot.phase_period_us >
						    cg_direction_diag->max_phase_period_us) {
							cg_direction_diag->max_phase_period_us =
								snapshot.phase_period_us;
						}
					}
#endif
					if (selected_plan != tracked_plan ||
					    local_phase < previous_active_phase) {
						memcpy(active_framebuffer,
						       selected_plan->initial_framebuffer,
						       sizeof(active_framebuffer));
						active_cursor = 0U;
						tracked_plan = selected_plan;
						for (uint8_t i = 0U;
						     i <= selected_plan->transition_count;
						     ++i) {
							uint16_t start = i == 0U ? 0U :
								selected_plan->transitions[i - 1U]
									.half_phase_q15;
							uint16_t end =
								i == selected_plan->transition_count ?
								FORWARD_WINDOW_Q16 :
								selected_plan->transitions[i]
									.half_phase_q15;
							uint32_t residency_us = (uint32_t)(
								(uint64_t)(end - start) *
								snapshot.phase_period_us /
								UINT64_C(65536));

							if (end > start && residency_us < 5000U) {
								display_diag
									.residency_intervals_below_5000_us++;
							}
						}
					}
#if defined(M6CGGAP_DIAG)
					first_crossed = active_cursor;
#endif
					while (active_cursor < selected_plan->transition_count &&
					       selected_plan->transitions[active_cursor]
						       .half_phase_q15 <= local_phase) {
						memcpy(active_framebuffer,
						       selected_plan->transitions[active_cursor]
							.framebuffer,
						       sizeof(active_framebuffer));
						active_cursor++;
						crossed_this_tick++;
					}
#if defined(M6CGGAP_DIAG)
					if (cg_collecting) {
						for (uint8_t i = first_crossed; i < active_cursor; ++i) {
							cg_direction_diag->crossing_count[i]++;
						}
						cg_direction_diag->total_crossings += crossed_this_tick;
						if (crossed_this_tick > 1U) {
							cg_direction_diag->multi_transition_ticks++;
							for (uint8_t i = first_crossed;
							     i + 1U < active_cursor; ++i) {
								cg_direction_diag->intermediate_skip_count[i]++;
							}
						}
					}
#endif
					memcpy(desired_framebuffer, active_framebuffer,
					       sizeof(desired_framebuffer));
					previous_active_phase = local_phase;
					if (service_rtl) {
						display_diag.forward_ticks++;
						display_diag.rtl_ticks++;
						display_diag.rtl_transitions += crossed_this_tick;
					} else {
						display_diag.ltr_ticks++;
						display_diag.ltr_transitions += crossed_this_tick;
					}
					should_display = true;
				} else {
					tracked_plan = NULL;
					display_diag.reverse_blank_ticks++;
				}
			} else {
				tracked_plan = NULL;
#if defined(M5BMP6_PROFILE_RELEASE)
				have_previous_shifted_phase = false;
#endif
			}
			display_diag.transitions_crossed += crossed_this_tick;
			if (crossed_this_tick > display_diag.max_transitions_per_tick) {
				display_diag.max_transitions_per_tick = crossed_this_tick;
			}
			if (crossed_this_tick > 1U) {
				display_diag.multi_transition_ticks++;
			}

			if (should_display) {
				if (!displayed_framebuffer_valid ||
				    memcmp(displayed_framebuffer, desired_framebuffer,
					   sizeof(desired_framebuffer)) != 0) {
					ret = write_framebuffer(desired_framebuffer);
					if (ret == 0) {
						memcpy(displayed_framebuffer,
						       desired_framebuffer,
						       sizeof(displayed_framebuffer));
						displayed_framebuffer_valid = true;
						display_diag.updates++;
					} else {
						display_diag.failures++;
						RECORD_DISPLAY_FAILURE();
					}
				}
			} else if (!displayed_framebuffer_valid ||
				   memcmp(displayed_framebuffer, desired_framebuffer,
					  sizeof(desired_framebuffer)) != 0) {
				ret = clear_display();
				if (ret == 0) {
					memset(displayed_framebuffer, 0,
					       sizeof(displayed_framebuffer));
					displayed_framebuffer_valid = true;
					display_diag.off_transitions++;
				} else {
					display_diag.failures++;
					RECORD_DISPLAY_FAILURE();
				}
			}
			key = k_spin_lock(&display_state_lock);
			display_state.display_idle = !should_display;
			k_spin_unlock(&display_state_lock, key);

			schedule_slot++;
			int64_t next_deadline_ticks = schedule_start_ticks +
				k_us_to_ticks_near64(schedule_slot * DISPLAY_TARGET_US);

			if (k_uptime_ticks() > next_deadline_ticks) {
				display_diag.deadline_miss++;
				RECORD_DISPLAY_DEADLINE_MISS();
			}
			k_sleep(K_TIMEOUT_ABS_TICKS(next_deadline_ticks));
		}
	}
}

K_THREAD_DEFINE(display_thread_id, DISPLAY_THREAD_STACK_SIZE, display_thread,
		NULL, NULL, NULL, DISPLAY_THREAD_PRIORITY, 0, 0);

static int32_t phase_error_to_us(uint16_t predicted_q16,
				 uint32_t expected_q16, uint32_t period_us)
{
	uint32_t wrapped = ((uint32_t)predicted_q16 - expected_q16) & 0xffffU;
	int32_t error_q16 = wrapped >= 32768U ?
		(int32_t)wrapped - 65536 : (int32_t)wrapped;
	int64_t error_us = (int64_t)error_q16 * period_us / 65536;

	return (int32_t)error_us;
}

static enum interval_status classify_event_interval(
		enum zero_cross_event event, uint64_t event_t_us,
		bool *reference_established, uint64_t *reference_event_t_us,
		uint32_t *event_interval_us)
{
	uint64_t interval_us;

	*event_interval_us = 0U;
	if (event == ZERO_CROSS_EVENT_NONE) {
		return INTERVAL_STATUS_NONE;
	}

	if (!*reference_established) {
		*reference_established = true;
		*reference_event_t_us = event_t_us;
		return INTERVAL_STATUS_FIRST;
	}

	interval_us = event_t_us - *reference_event_t_us;
	*event_interval_us = (uint32_t)interval_us;
	if (interval_us < MIN_EVENT_INTERVAL_US) {
		return INTERVAL_STATUS_TOO_SHORT;
	}

	*reference_event_t_us = event_t_us;
	if (interval_us > MAX_EVENT_INTERVAL_US) {
		return INTERVAL_STATUS_TOO_LONG;
	}

	return INTERVAL_STATUS_VALID;
}

static void estimate_raw_periods(
		enum zero_cross_event event, enum interval_status interval_status,
		uint64_t event_t_us, uint32_t event_interval_us,
		enum zero_cross_event *reference_event_direction,
		bool same_direction_established[2],
		uint64_t same_direction_event_t_us[2], uint32_t *half_period_us,
		uint32_t *full_period_us)
{
	size_t direction_index;

	*half_period_us = 0U;
	*full_period_us = 0U;

	if (interval_status == INTERVAL_STATUS_NONE ||
	    interval_status == INTERVAL_STATUS_TOO_SHORT) {
		return;
	}

	direction_index = event == ZERO_CROSS_EVENT_POS_TO_NEG ? 0U : 1U;

	if (interval_status == INTERVAL_STATUS_TOO_LONG) {
		same_direction_established[0] = false;
		same_direction_established[1] = false;
	}

	if (interval_status == INTERVAL_STATUS_VALID) {
		if (event != *reference_event_direction) {
			*half_period_us = event_interval_us;
		}
		if (same_direction_established[direction_index]) {
			*full_period_us = (uint32_t)(event_t_us -
				same_direction_event_t_us[direction_index]);
		}
	}

	*reference_event_direction = event;
	same_direction_established[direction_index] = true;
	same_direction_event_t_us[direction_index] = event_t_us;
}

static enum period_quality update_period_smoother(
		enum zero_cross_event event, enum interval_status interval_status,
		uint32_t full_period_us, bool direction_dirty[2],
		bool *smoother_seeded, uint32_t *smoothed_period_us)
{
	size_t direction_index;
	enum period_quality quality = PERIOD_QUALITY_NONE;

	if (interval_status == INTERVAL_STATUS_FIRST ||
	    interval_status == INTERVAL_STATUS_TOO_LONG) {
		direction_dirty[0] = false;
		direction_dirty[1] = false;
		*smoother_seeded = false;
		*smoothed_period_us = 0U;
		return quality;
	}

	if (interval_status != INTERVAL_STATUS_TOO_SHORT &&
	    interval_status != INTERVAL_STATUS_VALID) {
		return quality;
	}

	direction_index = event == ZERO_CROSS_EVENT_POS_TO_NEG ? 0U : 1U;
	if (interval_status == INTERVAL_STATUS_TOO_SHORT) {
		direction_dirty[direction_index] = true;
		return quality;
	}

	if (full_period_us != 0U) {
		if (direction_dirty[direction_index]) {
			quality = PERIOD_QUALITY_MULTI_SPAN;
		} else {
			quality = PERIOD_QUALITY_CLEAN;
			if (!*smoother_seeded) {
				*smoothed_period_us = full_period_us;
				*smoother_seeded = true;
			} else {
				int64_t smooth = *smoothed_period_us;
				int64_t raw = full_period_us;

				smooth = smooth + (raw - smooth) / 2;
				*smoothed_period_us = (uint32_t)smooth;
			}
		}
	}

	/* Every accepted event becomes the direction's new clean anchor. */
	direction_dirty[direction_index] = false;
	return quality;
}

static void process_motion_sample(struct motion_estimator *estimator,
				  uint64_t sample_t_us, int64_t raw_ax,
				  int64_t raw_ay, enum display_mode mode,
				  struct capture_sample *sample)
{
	int64_t projected_accel = ((raw_ax - raw_ay) * INT64_C(23170)) /
		INT64_C(32768);
	int64_t motion_accel;
	enum motion_state previous_motion_state = estimator->motion_state;
	uint32_t expected_q16;

	memset(sample, 0, sizeof(*sample));
	if (!estimator->projected_dc_seeded) {
		estimator->projected_dc = projected_accel;
		estimator->projected_dc_seeded = true;
		motion_accel = 0;
	} else {
		estimator->projected_dc +=
			(projected_accel - estimator->projected_dc) / 128;
		motion_accel = projected_accel - estimator->projected_dc;
	}
	if (!estimator->filter_seeded) {
		estimator->filtered_accel = motion_accel;
		estimator->filter_seeded = true;
	} else {
		estimator->filtered_accel +=
			(motion_accel - estimator->filtered_accel) / 4;
	}
	estimator->motion_state = update_motion_state(estimator->motion_state,
						      estimator->filtered_accel);
	sample->event = (int8_t)get_zero_cross_event(previous_motion_state,
						       estimator->motion_state);
	sample->interval_status = (int8_t)classify_event_interval(
		(enum zero_cross_event)sample->event, sample_t_us,
		&estimator->interval_reference_established,
		&estimator->reference_event_t_us, &sample->event_interval_us);
	estimate_raw_periods((enum zero_cross_event)sample->event,
		(enum interval_status)sample->interval_status, sample_t_us,
		sample->event_interval_us, &estimator->reference_event_direction,
		estimator->same_direction_established,
		estimator->same_direction_event_t_us, &sample->half_period_us,
		&sample->full_period_us);
	sample->period_quality = (int8_t)update_period_smoother(
		(enum zero_cross_event)sample->event,
		(enum interval_status)sample->interval_status, sample->full_period_us,
		estimator->direction_dirty, &estimator->smoother_seeded,
		&estimator->smoothed_period_us);

	if (sample->interval_status == INTERVAL_STATUS_FIRST ||
	    sample->interval_status == INTERVAL_STATUS_VALID ||
	    sample->interval_status == INTERVAL_STATUS_TOO_LONG) {
		estimator->accepted_event_established = true;
		estimator->last_accepted_event_t_us = sample_t_us;
	}
	if (sample->interval_status == INTERVAL_STATUS_TOO_LONG &&
	    estimator->sync_state == SYNC_STATE_OK) {
		estimator->sync_state = SYNC_STATE_LOST;
		sample->sync_transition = SYNC_TRANSITION_TO_LOST;
	}
	if (estimator->sync_state == SYNC_STATE_OK &&
	    estimator->accepted_event_established &&
	    sample_t_us - estimator->last_accepted_event_t_us >
		SYNC_INACTIVITY_TIMEOUT_US) {
		estimator->sync_state = SYNC_STATE_LOST;
		sample->sync_transition = SYNC_TRANSITION_TO_LOST;
		estimator->smoother_seeded = false;
		estimator->smoothed_period_us = 0U;
	}
	if (estimator->sync_state == SYNC_STATE_LOST &&
	    sample->period_quality == PERIOD_QUALITY_CLEAN &&
	    estimator->smoothed_period_us != 0U) {
		estimator->sync_state = SYNC_STATE_OK;
		sample->sync_transition = SYNC_TRANSITION_TO_OK;
	}

	if (estimator->sync_state == SYNC_STATE_LOST) {
		if (estimator->phase_valid) {
			sample->phase_action = PHASE_ACTION_INVALIDATE;
		}
		estimator->phase_valid = false;
		estimator->phase_anchor_t_us = 0U;
		estimator->phase_anchor_q16 = 0U;
		estimator->phase_period_us = 0U;
	} else if (sample->sync_transition == SYNC_TRANSITION_TO_OK) {
		estimator->phase_anchor_t_us = sample_t_us;
		estimator->phase_anchor_q16 =
			sample->event == ZERO_CROSS_EVENT_POS_TO_NEG ? 0U : 32768U;
		estimator->phase_period_us =
			sample->period_quality == PERIOD_QUALITY_CLEAN &&
			sample->full_period_us != 0U ? sample->full_period_us :
			estimator->smoothed_period_us;
		estimator->phase_valid = true;
		sample->phase_q16 = (uint16_t)estimator->phase_anchor_q16;
		sample->phase_action = PHASE_ACTION_ACQUIRE;
	} else if (estimator->phase_valid) {
		sample->phase_q16 = predict_phase_q16(sample_t_us,
			estimator->phase_anchor_t_us, estimator->phase_anchor_q16,
			estimator->phase_period_us);
		if (sample->interval_status == INTERVAL_STATUS_VALID &&
		    sample->event != ZERO_CROSS_EVENT_NONE) {
			expected_q16 = sample->event == ZERO_CROSS_EVENT_POS_TO_NEG ?
				0U : 32768U;
			sample->phase_error_us = phase_error_to_us(sample->phase_q16,
				expected_q16, estimator->phase_period_us);
			if (mode == DISPLAY_MODE_BIDIRECTIONAL) {
				if (sample->period_quality == PERIOD_QUALITY_CLEAN &&
				    sample->full_period_us != 0U) {
					estimator->phase_anchor_t_us = sample_t_us;
					estimator->phase_anchor_q16 = sample->phase_q16;
					estimator->phase_period_us = sample->full_period_us;
				}
			} else if (sample->event == ZERO_CROSS_EVENT_NEG_TO_POS) {
				estimator->phase_anchor_t_us = sample_t_us;
				estimator->phase_anchor_q16 = expected_q16;
				if (sample->period_quality == PERIOD_QUALITY_CLEAN &&
				    sample->full_period_us != 0U) {
					estimator->phase_period_us = sample->full_period_us;
				}
				sample->phase_q16 = (uint16_t)expected_q16;
				sample->phase_action = PHASE_ACTION_CORRECT;
			}
		}
	}

	sample->t_us = sample_t_us;
	sample->ax = raw_ax;
	sample->ay = raw_ay;
	sample->aproj = projected_accel;
	sample->afilt = estimator->filtered_accel;
	sample->smoothed_period_us = estimator->smoothed_period_us;
	sample->state = (int8_t)estimator->motion_state;
	sample->sync_state = (int8_t)estimator->sync_state;
	sample->phase_valid = (int8_t)estimator->phase_valid;
}

static int configure_sensor(uint16_t target_hz)
{
	struct sensor_value full_scale;
	struct sensor_value frequency = { .val1 = target_hz, .val2 = 0 };
	int ret;

	sensor_g_to_ms2(FULL_SCALE_G, &full_scale);
	ret = sensor_attr_set(accel, SENSOR_CHAN_ACCEL_XYZ,
			      SENSOR_ATTR_FULL_SCALE, &full_scale);
	if (ret != 0) {
		printk("# CONFIG=FAIL full_scale_g=%d ret=%d\n", FULL_SCALE_G, ret);
		return ret;
	}

	ret = sensor_attr_set(accel, SENSOR_CHAN_ACCEL_XYZ,
			      SENSOR_ATTR_SAMPLING_FREQUENCY, &frequency);
	if (ret != 0) {
		printk("# CONFIG=FAIL target_hz=%u ret=%d\n", target_hz, ret);
		return ret;
	}

	printk("# CONFIG=PASS target_hz=%u full_scale_g=%d\n",
	       target_hz, FULL_SCALE_G);
	return 0;
}

static void print_m5bmp2_metadata(void)
{
	printk("# POV boot milestone=%s renderer=WORLD_SPACE_BITMAP "
	       "pattern=%s width=%u display_mode=BIDIRECTIONAL "
	       "scale_q15=%u matrix_refresh=%u display_target_us=1000 "
	       "sensor_hz=200\n",
#if defined(M5BMP6_PROFILE_RELEASE)
	       "M5-BMP6/RELEASE",
#elif defined(M5BMP2_PATTERN_VIS_FRAME8) || defined(M5BMP2_PATTERN_VIS_FRAME9) || \
	defined(M5BMP2_PATTERN_VIS_FRAME16)
	       "M5-VIS-a",
#elif defined(M5BMP2_PATTERN_BMP5_GLYPH_H) || \
	defined(M5BMP2_PATTERN_BMP5_HEART) || \
	defined(M5BMP2_PATTERN_BMP5_SMILE) || \
	defined(M5BMP2_PATTERN_BMP5_ARROW) || \
	defined(M5BMP2_PATTERN_BMP5_WAVE) || \
	defined(M5BMP2_PATTERN_BMP5_DIAMOND)
	       "M5-BMP5",
#else
	       "M5-BMP3-a",
#endif
	       m5bmp2_selected_pattern_name, m5bmp2_selected_bitmap->width,
	       M5BMP2_SCALE_Q15, LED_REFRESH_HZ);
	printk("# M5V_BOARD_ORIENTATION=LEFT45_CCW\n");
	printk("# M5V_ACCEL_PROJECTION=ax_minus_ay_q15_23170\n");
	printk("# M5V_VERTICAL_LEVELS=9\n");
	printk("# M5V_HORIZONTAL_COLUMNS=%u\n", m5bmp2_selected_bitmap->width);
	printk("# M5V_LED_REFRESH_HZ=%u\n", LED_REFRESH_HZ);
	printk("# M5V_DISPLAY_TARGET_US=1000\n");
	printk("# M5V_SENSOR_HZ=200\n");
	printk("# M5BMP2_SCALE_Q15=%u\n", M5BMP2_SCALE_Q15);
	printk("# M5BMP2_PATTERN=%s\n", m5bmp2_selected_pattern_name);
	printk("# M5BMP2_MAPPING=world_space_bitmap_shm\n");
	printk("# M5BMP2_COMPILER_FORWARD_PHYSICAL=LEFT_TO_RIGHT\n");
	printk("# M5BMP2_COMPILER_REVERSE_PHYSICAL=RIGHT_TO_LEFT\n");
	printk("# M5BMP2_ONEWAY_PHYSICAL=RIGHT_TO_LEFT\n");
	printk("# M5BMP2_ONEWAY_ACTIVE_PLAN=REVERSE\n");
	printk("# M5BMP2_PHASE_POLICY=INACTIVE_HALF_HARD_CORRECTION\n");
	printk("# M5BMP2_POS_TO_NEG_PHASE_ACTION=OBSERVE_ONLY\n");
	printk("# M5BMP2_NEG_TO_POS_PHASE_ACTION=HARD_CORRECT\n");
	printk("# M5BMP3_MODE=BIDIRECTIONAL\n");
	printk("# M5BMP3_RTL_PHYSICAL=RIGHT_TO_LEFT\n");
	printk("# M5BMP3_RTL_PLAN=REVERSE\n");
	printk("# M5BMP3_LTR_PHYSICAL=LEFT_TO_RIGHT\n");
	printk("# M5BMP3_LTR_PLAN=FORWARD\n");
	printk("# M5BMP3_PHASE_POLICY=VISIBLE_HALVES_CONTINUOUS_PERIOD_RETUNE\n");
	printk("# M5BMP3_POS_TO_NEG_PHASE_ACTION=OBSERVE_ONLY\n");
	printk("# M5BMP3_NEG_TO_POS_PHASE_ACTION=OBSERVE_ONLY\n");
#if defined(M5BMP2_PATTERN_FRAME) || defined(M5BMP2_PATTERN_X)
	printk("# M5BMP4_MODE=BIDIRECTIONAL\n");
	printk("# M5BMP4_GEOMETRY_PATTERN=%s\n",
	       m5bmp2_selected_pattern_name);
#endif
}

#if defined(M5BMP6_PROFILE_DEBUG_CAPTURE)
static void dump_capture(uint16_t target_hz, size_t sample_count,
			 uint32_t deadline_miss, uint32_t read_failures,
			 uint64_t fetch_min_us, uint64_t fetch_max_us,
			 uint64_t fetch_total_us,
			 const struct display_diagnostics *display_results,
			 enum display_mode capture_mode, int64_t final_projected_dc)
{
	uint64_t dt_min_us = 0U;
	uint64_t dt_max_us = 0U;
	uint64_t dt_total_us = 0U;
	uint64_t dt_avg_us = 0U;
	uint64_t fetch_avg_us = 0U;
	uint64_t display_dt_avg_us = 0U;
	uint32_t pos_to_neg_count = 0U;
	uint32_t neg_to_pos_count = 0U;
	uint32_t interval_first_count = 0U;
	uint32_t interval_valid_count = 0U;
	uint32_t interval_too_short_count = 0U;
	uint32_t interval_too_long_count = 0U;
	uint32_t half_period_count = 0U;
	uint32_t full_period_count = 0U;
	uint32_t full_only_count = 0U;
	uint32_t smooth_clean_count = 0U;
	uint32_t smooth_multi_span_count = 0U;
	uint32_t smooth_update_count = 0U;
	uint32_t smooth_reset_count = 0U;
	uint32_t sync_to_ok_count = 0U;
	uint32_t sync_to_lost_count = 0U;
	uint32_t phase_acquire_count = 0U;
	uint32_t phase_correct_count = 0U;
	uint32_t phase_invalidate_count = 0U;
	int8_t final_sync_state = SYNC_STATE_LOST;

	if (sample_count > 1U) {
		dt_min_us = UINT64_MAX;
		for (size_t i = 1U; i < sample_count; ++i) {
			uint64_t dt_us = samples[i].t_us - samples[i - 1U].t_us;

			if (dt_us < dt_min_us) {
				dt_min_us = dt_us;
			}
			if (dt_us > dt_max_us) {
				dt_max_us = dt_us;
			}
			dt_total_us += dt_us;
		}
		dt_avg_us = dt_total_us / (sample_count - 1U);
	}

	if (sample_count > 0U) {
		fetch_avg_us = fetch_total_us / sample_count;
	} else {
		fetch_min_us = 0U;
	}
	if (display_results->timing_count > 0U) {
		display_dt_avg_us = display_results->dt_total_us /
			display_results->timing_count;
	}

	for (size_t i = 0U; i < sample_count; ++i) {
		if (samples[i].event == ZERO_CROSS_EVENT_POS_TO_NEG) {
			pos_to_neg_count++;
		} else if (samples[i].event == ZERO_CROSS_EVENT_NEG_TO_POS) {
			neg_to_pos_count++;
		}

		if (samples[i].interval_status == INTERVAL_STATUS_FIRST) {
			interval_first_count++;
		} else if (samples[i].interval_status == INTERVAL_STATUS_VALID) {
			interval_valid_count++;
		} else if (samples[i].interval_status == INTERVAL_STATUS_TOO_SHORT) {
			interval_too_short_count++;
		} else if (samples[i].interval_status == INTERVAL_STATUS_TOO_LONG) {
			interval_too_long_count++;
		}

		if (samples[i].half_period_us != 0U) {
			half_period_count++;
		}
		if (samples[i].full_period_us != 0U) {
			full_period_count++;
			if (samples[i].half_period_us == 0U) {
				full_only_count++;
			}
		}
		if (samples[i].period_quality == PERIOD_QUALITY_CLEAN) {
			smooth_clean_count++;
			smooth_update_count++;
		} else if (samples[i].period_quality == PERIOD_QUALITY_MULTI_SPAN) {
			smooth_multi_span_count++;
		}
		if (samples[i].interval_status == INTERVAL_STATUS_TOO_LONG) {
			smooth_reset_count++;
		}
		if (samples[i].sync_transition == SYNC_TRANSITION_TO_OK) {
			sync_to_ok_count++;
		} else if (samples[i].sync_transition ==
			   SYNC_TRANSITION_TO_LOST) {
			sync_to_lost_count++;
		}
		if (samples[i].phase_action == PHASE_ACTION_ACQUIRE) {
			phase_acquire_count++;
		} else if (samples[i].phase_action == PHASE_ACTION_CORRECT) {
			phase_correct_count++;
		} else if (samples[i].phase_action == PHASE_ACTION_INVALIDATE) {
			phase_invalidate_count++;
		}
		final_sync_state = samples[i].sync_state;
	}

	printk("# target_hz=%u\n", target_hz);
	printk("# full_scale_g=%d\n", FULL_SCALE_G);
	printk("# sample_count=%u\n", (unsigned int)sample_count);
	printk("# dt_min_us=%llu\n", (unsigned long long)dt_min_us);
	printk("# dt_max_us=%llu\n", (unsigned long long)dt_max_us);
	printk("# dt_avg_us=%llu\n", (unsigned long long)dt_avg_us);
	printk("# deadline_miss=%u\n", deadline_miss);
	printk("# sensor_fetch_min_us=%llu\n", (unsigned long long)fetch_min_us);
	printk("# sensor_fetch_max_us=%llu\n", (unsigned long long)fetch_max_us);
	printk("# sensor_fetch_avg_us=%llu\n", (unsigned long long)fetch_avg_us);
	printk("# sensor_read_failures=%u\n", read_failures);
	printk("# M3C_EVENT_COUNT total=%u pos_to_neg=%u neg_to_pos=%u\n",
	       pos_to_neg_count + neg_to_pos_count, pos_to_neg_count,
	       neg_to_pos_count);
	printk("# M3D_INTERVAL_COUNT first=%u valid=%u too_short=%u too_long=%u\n",
	       interval_first_count, interval_valid_count,
	       interval_too_short_count, interval_too_long_count);
	printk("# M3E_PERIOD_COUNT half=%u full=%u full_only=%u\n",
	       half_period_count, full_period_count, full_only_count);
	printk("# M3F_SMOOTH_COUNT clean=%u multi_span=%u updates=%u resets=%u\n",
	       smooth_clean_count, smooth_multi_span_count, smooth_update_count,
	       smooth_reset_count);
	printk("# M3G_SYNC_COUNT to_ok=%u to_lost=%u final=%d\n",
	       sync_to_ok_count, sync_to_lost_count, (int)final_sync_state);
	printk("# M5B_PHASE_COUNT acquire=%u correct=%u invalidate=%u\n",
	       phase_acquire_count, phase_correct_count, phase_invalidate_count);
	printk("# M4C_CAPTURE_MODE=%s\n", display_mode_name(capture_mode));
	printk("# M5DA_DISPLAY_TIMING target_us=%u count=%u dt_min_us=%llu "
	       "dt_max_us=%llu dt_avg_us=%llu deadline_miss=%u\n",
	       DISPLAY_TARGET_US, display_results->timing_count,
	       (unsigned long long)(display_results->timing_count > 0U ?
			display_results->dt_min_us : 0U),
	       (unsigned long long)display_results->dt_max_us,
	       (unsigned long long)display_dt_avg_us,
	       display_results->deadline_miss);
	printk("# M5DA_DISPLAY_COUNT updates=%u off_transitions=%u failures=%u "
	       "forward_ticks=%u reverse_blank_ticks=%u\n",
	       display_results->updates, display_results->off_transitions,
	       display_results->failures, display_results->forward_ticks,
	       display_results->reverse_blank_ticks);
	printk("# M5BMP2_TRANSITION_SERVICE crossed=%u max_per_tick=%u "
	       "multi_transition_ticks=%u framebuffer_updates=%u "
	       "blank_off_transitions=%u display_failures=%u\n",
	       display_results->transitions_crossed,
	       display_results->max_transitions_per_tick,
	       display_results->multi_transition_ticks,
	       display_results->updates, display_results->off_transitions,
	       display_results->failures);
	printk("# M5BMP2_RESIDENCY evaluated_intervals_below_5000_us=%u\n",
	       display_results->residency_intervals_below_5000_us);
	printk("# M5BMP3_DIRECTION_SERVICE rtl_ticks=%u ltr_ticks=%u "
	       "rtl_transitions=%u ltr_transitions=%u\n",
	       display_results->rtl_ticks, display_results->ltr_ticks,
	       display_results->rtl_transitions,
	       display_results->ltr_transitions);
	printk("# M6ORI_DC final_offset_um_s2=%lld divisor=128\n",
	       (long long)final_projected_dc);
	printk("sample,t_us,ax,ay,aproj,afilt,state,event,event_interval_us,interval_status,"
	       "half_period_us,full_period_us,period_quality,smoothed_period_us,"
	       "sync_state,sync_transition,phase_valid,phase_q16,phase_error_us,"
	       "phase_action\n");

	for (size_t i = 0U; i < sample_count; ++i) {
		printk("%u,%llu,%lld,%lld,%lld,%lld,%d,%d,%u,%d,%u,%u,%d,%u,%d,%d,"
		       "%d,%u,%d,%d\n",
		       (unsigned int)i,
		       (unsigned long long)samples[i].t_us,
		       (long long)samples[i].ax,
		       (long long)samples[i].ay,
		       (long long)samples[i].aproj,
		       (long long)samples[i].afilt,
		       (int)samples[i].state,
		       (int)samples[i].event,
		       samples[i].event_interval_us,
		       (int)samples[i].interval_status,
		       samples[i].half_period_us,
		       samples[i].full_period_us,
		       (int)samples[i].period_quality,
		       samples[i].smoothed_period_us,
		       (int)samples[i].sync_state,
		       (int)samples[i].sync_transition,
		       (int)samples[i].phase_valid,
		       (unsigned int)samples[i].phase_q16,
		       samples[i].phase_error_us,
		       (int)samples[i].phase_action);
	}
}

static void capture(uint16_t target_hz, enum display_mode capture_mode)
{
	const uint32_t period_us = 1000000U / target_hz;
	const size_t target_samples = CAPTURE_SECONDS * target_hz;
	uint64_t capture_start_us;
	int64_t capture_start_ticks;
	uint64_t fetch_min_us = UINT64_MAX;
	uint64_t fetch_max_us = 0U;
	uint64_t fetch_total_us = 0U;
	uint32_t deadline_miss = 0U;
	uint32_t read_failures = 0U;
	size_t sample_count = 0U;
	struct motion_estimator estimator = {
		.motion_state = MOTION_STATE_UNKNOWN,
		.sync_state = SYNC_STATE_LOST,
	};
	struct display_diagnostics display_results;

	printk("# ARM target_hz=%u mode=%s\n", target_hz,
	       display_mode_name(capture_mode));
	if (configure_sensor(target_hz) != 0) {
		printk("# CAPTURE=FAIL target_hz=%u reason=configuration\n", target_hz);
		return;
	}

	k_msleep(ARM_DELAY_MS);
	printk("# CAPTURE=START target_hz=%u duration_s=%u mode=%s\n",
	       target_hz, CAPTURE_SECONDS, display_mode_name(capture_mode));
	print_m5bmp2_metadata();
	print_bmp2_plan_diagnostics();
	printk("# M5DB_LED_REFRESH_HZ=%u\n", LED_REFRESH_HZ);
	printk("# M5DB_COLUMNS=%u\n", bmp2_plan.width);
	printk("# M5DB_DISPLAY_TARGET_US=1000\n");
	printk("# M5DB_SENSOR_HZ=200\n");
	printk("# M5DB_MAPPING=position_corrected_shm\n");

	capture_start_ticks = k_uptime_ticks();
	capture_start_us = monotonic_us();
	publish_display_phase(true, capture_mode, capture_start_us, false,
			      0U, 0U, 0U);
	k_sem_give(&display_start_sem);

	for (size_t slot = 0U; slot < target_samples; ++slot) {
		struct sensor_value ax;
		struct sensor_value ay;
		uint32_t sample_cycles;
		uint64_t sample_absolute_us;
		uint32_t fetch_end_cycles;
		uint32_t fetch_us;
		int64_t deadline_ticks;
		int ret;

		deadline_ticks = capture_start_ticks +
			k_us_to_ticks_near64((uint64_t)(slot + 1U) * period_us);
		k_sleep(K_TIMEOUT_ABS_TICKS(deadline_ticks));

		sample_cycles = k_cycle_get_32();
		sample_absolute_us = monotonic_us();
		ret = sensor_sample_fetch_chan(accel, SENSOR_CHAN_ACCEL_XYZ);
		if (ret == 0) {
			ret = sensor_channel_get(accel, SENSOR_CHAN_ACCEL_X, &ax);
		}
		if (ret == 0) {
			ret = sensor_channel_get(accel, SENSOR_CHAN_ACCEL_Y, &ay);
		}
		fetch_end_cycles = k_cycle_get_32();
		fetch_us = k_cyc_to_us_ceil32(fetch_end_cycles - sample_cycles);

		if (ret != 0) {
			read_failures++;
			publish_display_phase(true, capture_mode, capture_start_us,
					      false, 0U, 0U, 0U);
		} else {
			int64_t raw_ax = sensor_value_to_micro(&ax);
			int64_t raw_ay = sensor_value_to_micro(&ay);
			uint64_t sample_t_us = sample_absolute_us - capture_start_us;
			process_motion_sample(&estimator, sample_t_us, raw_ax, raw_ay,
				capture_mode, &samples[sample_count]);
			sample_count++;
			publish_display_phase(true, capture_mode, capture_start_us,
					      estimator.sync_state == SYNC_STATE_OK &&
					      estimator.phase_valid,
					      estimator.phase_anchor_t_us,
					      estimator.phase_anchor_q16,
					      estimator.phase_period_us);
			if (fetch_us < fetch_min_us) {
				fetch_min_us = fetch_us;
			}
			if (fetch_us > fetch_max_us) {
				fetch_max_us = fetch_us;
			}
			fetch_total_us += fetch_us;
		}

		if ((slot + 1U) < target_samples &&
		    k_uptime_ticks() > capture_start_ticks +
			k_us_to_ticks_near64((uint64_t)(slot + 2U) * period_us)) {
			deadline_miss++;
		}
	}

	publish_display_phase(false, capture_mode, capture_start_us, false,
			      0U, 0U, 0U);
	for (;;) {
		bool display_idle;
		k_spinlock_key_t key = k_spin_lock(&display_state_lock);

		display_idle = display_state.display_idle;
		k_spin_unlock(&display_state_lock, key);
		if (display_idle) {
			break;
		}
		k_usleep(DISPLAY_TARGET_US);
	}
	display_results = display_diag;

	if (read_failures == 0U) {
		printk("# CAPTURE=COMPLETE status=PASS\n");
	} else {
		printk("# CAPTURE=COMPLETE status=FAIL read_failures=%u\n",
		       read_failures);
	}
	dump_capture(target_hz, sample_count, deadline_miss, read_failures,
		     fetch_min_us, fetch_max_us, fetch_total_us, &display_results,
		     capture_mode, estimator.projected_dc);
}
#endif

#if defined(M5BMP6_PROFILE_RELEASE)
#if !defined(M6DYN0_TEST) && !defined(M6CGGAP_SHADOW)
static uint8_t previous_enabled_content(uint8_t current_id)
{
	uint8_t candidate = current_id;

	if (current_id >= CONTENT_COUNT) {
		return current_id;
	}
	for (uint8_t searched = 0U; searched < CONTENT_COUNT; ++searched) {
		candidate = candidate == 0U ? CONTENT_COUNT - 1U : candidate - 1U;
		if (content_descriptors[candidate].enabled) {
			return candidate;
		}
	}

	return current_id;
}

static uint8_t next_enabled_content(uint8_t current_id)
{
	uint8_t candidate = current_id;

	if (current_id >= CONTENT_COUNT) {
		return current_id;
	}
	for (uint8_t searched = 0U; searched < CONTENT_COUNT; ++searched) {
		candidate = (candidate + 1U) % CONTENT_COUNT;
		if (content_descriptors[candidate].enabled) {
			return candidate;
		}
	}

	return current_id;
}
#endif

#if !defined(M6DYN0_TEST) && !defined(M6CGGAP_SHADOW)
struct release_buttons {
	bool stable_a;
	bool stable_b;
	bool candidate_a;
	bool candidate_b;
	uint8_t candidate_count;
	bool gesture_active;
	bool saw_a;
	bool saw_b;
};
#endif

struct release_diagnostics {
	uint64_t sensor_sample_count;
	uint64_t sensor_dt_min_us;
	uint64_t sensor_dt_max_us;
	uint64_t sensor_dt_total_us;
	uint64_t previous_sample_t_us;
	uint32_t sensor_deadline_miss;
	uint32_t sensor_read_failures;
	uint32_t sync_to_ok_count;
	uint32_t sync_to_lost_count;
	uint32_t phase_acquire_count;
	uint32_t phase_invalidate_count;
};

struct release_report_snapshot {
	uint64_t time_origin_us;
	size_t active_pattern;
	struct release_diagnostics sensor_diag;
	struct release_plan_state plan_state;
	struct display_diagnostics display_diag;
	uint32_t plan_status;
	uint32_t display_deadline_miss;
	uint32_t display_failures;
#if defined(M6CGGAP_SHADOW)
	uint32_t shadow_audit_drops;
	uint32_t shadow_transition_count;
	uint8_t shadow_confirmed_class;
#endif
};

static struct release_report_snapshot release_report_snapshot;
static atomic_t release_report_busy;

static void update_release_diagnostics(struct release_diagnostics *diag,
				       const struct capture_sample *sample)
{
	if (diag->sensor_sample_count > 0U) {
		uint64_t dt_us = sample->t_us - diag->previous_sample_t_us;

		if (dt_us < diag->sensor_dt_min_us) {
			diag->sensor_dt_min_us = dt_us;
		}
		if (dt_us > diag->sensor_dt_max_us) {
			diag->sensor_dt_max_us = dt_us;
		}
		diag->sensor_dt_total_us += dt_us;
	}
	diag->previous_sample_t_us = sample->t_us;
	diag->sensor_sample_count++;
	if (sample->sync_transition == SYNC_TRANSITION_TO_OK) {
		diag->sync_to_ok_count++;
	} else if (sample->sync_transition == SYNC_TRANSITION_TO_LOST) {
		diag->sync_to_lost_count++;
	}
	if (sample->phase_action == PHASE_ACTION_ACQUIRE) {
		diag->phase_acquire_count++;
	} else if (sample->phase_action == PHASE_ACTION_INVALIDATE) {
		diag->phase_invalidate_count++;
	}
}

#if defined(M6CGGAP_SHADOW)
static const char *cg_shadow_class_name(enum cg_shadow_class motion_class)
{
	switch (motion_class) {
	case CG_SHADOW_NATURAL:
		return "NATURAL";
	case CG_SHADOW_NARROW:
		return "NARROW";
	default:
		return "UNKNOWN";
	}
}

static const char *cg_shadow_evidence_name(enum cg_shadow_evidence evidence)
{
	switch (evidence) {
	case CG_SHADOW_EVIDENCE_NATURAL:
		return "NATURAL";
	case CG_SHADOW_EVIDENCE_NARROW:
		return "NARROW";
	default:
		return "DEADBAND";
	}
}

static void cg_shadow_track_sample(struct cg_shadow_classifier *classifier,
				   const struct motion_estimator *estimator,
				   const struct capture_sample *sample)
{
	struct cg_shadow_audit audit;
	enum cg_shadow_evidence evidence;
	enum cg_shadow_class evidence_class = CG_SHADOW_UNKNOWN;
	size_t completed_direction;
	uint64_t range;
	uint64_t period_ms;

	for (size_t i = 0U; i < ARRAY_SIZE(classifier->extrema_valid); ++i) {
		if (!estimator->same_direction_established[i]) {
			classifier->extrema_valid[i] = false;
			continue;
		}
		if (!classifier->extrema_valid[i]) {
			classifier->min_afilt[i] = sample->afilt;
			classifier->max_afilt[i] = sample->afilt;
			classifier->extrema_valid[i] = true;
		} else {
			classifier->min_afilt[i] = MIN(classifier->min_afilt[i], sample->afilt);
			classifier->max_afilt[i] = MAX(classifier->max_afilt[i], sample->afilt);
		}
	}

	if (sample->full_period_us == 0U ||
	    sample->event == ZERO_CROSS_EVENT_NONE) {
		return;
	}
	completed_direction = sample->event == ZERO_CROSS_EVENT_POS_TO_NEG ? 0U : 1U;
	if (sample->period_quality != PERIOD_QUALITY_CLEAN) {
		/* Do not carry rejected multi-span extrema into the next cycle. */
		classifier->min_afilt[completed_direction] = sample->afilt;
		classifier->max_afilt[completed_direction] = sample->afilt;
		classifier->extrema_valid[completed_direction] = true;
		return;
	}
	if (!classifier->extrema_valid[completed_direction]) {
		return;
	}

	memset(&audit, 0, sizeof(audit));
	audit.cycle = ++classifier->clean_cycles;
	audit.full_period_us = sample->full_period_us;
	audit.min_afilt = classifier->min_afilt[completed_direction];
	audit.max_afilt = classifier->max_afilt[completed_direction];
	range = audit.max_afilt >= audit.min_afilt ?
		(uint64_t)audit.max_afilt - (uint64_t)audit.min_afilt : 0U;
	audit.amplitude_mm_s2 = range / UINT64_C(2000);
	period_ms = sample->full_period_us / 1000U;
	if (period_ms != 0U && audit.amplitude_mm_s2 >
	    UINT64_MAX / period_ms / period_ms) {
		audit.metric_raw = UINT64_MAX;
	} else {
		audit.metric_raw = audit.amplitude_mm_s2 * period_ms * period_ms;
	}

	if (audit.metric_raw < CG_SHADOW_NARROW_MAX) {
		evidence = CG_SHADOW_EVIDENCE_NARROW;
		evidence_class = CG_SHADOW_NARROW;
	} else if (audit.metric_raw > CG_SHADOW_NATURAL_MIN) {
		evidence = CG_SHADOW_EVIDENCE_NATURAL;
		evidence_class = CG_SHADOW_NATURAL;
	} else {
		evidence = CG_SHADOW_EVIDENCE_DEADBAND;
	}

	if (classifier->clean_cycles <= CG_SHADOW_WARMUP_CYCLES) {
		classifier->pending_class = CG_SHADOW_UNKNOWN;
		classifier->confirmation_count = 0U;
	} else if (evidence_class == CG_SHADOW_UNKNOWN ||
		   evidence_class == classifier->confirmed_class) {
		classifier->pending_class = CG_SHADOW_UNKNOWN;
		classifier->confirmation_count = 0U;
	} else {
		if (classifier->pending_class != evidence_class) {
			classifier->pending_class = evidence_class;
			classifier->confirmation_count = 1U;
		} else if (classifier->confirmation_count < CG_SHADOW_CONFIRM_CYCLES) {
			classifier->confirmation_count++;
		}
		if (classifier->confirmation_count == CG_SHADOW_CONFIRM_CYCLES) {
			classifier->confirmed_class = evidence_class;
			classifier->transition_count++;
			classifier->pending_class = CG_SHADOW_UNKNOWN;
			classifier->confirmation_count = 0U;
		}
	}

	audit.evidence = (uint8_t)evidence;
	audit.pending_class = (uint8_t)classifier->pending_class;
	audit.confirmed_class = (uint8_t)classifier->confirmed_class;
	audit.confirmation_count = classifier->confirmation_count;
	audit.transition_count = classifier->transition_count;
	audit.warmup = classifier->clean_cycles <= CG_SHADOW_WARMUP_CYCLES;
	audit.warmup_remaining = classifier->clean_cycles < CG_SHADOW_WARMUP_CYCLES ?
		CG_SHADOW_WARMUP_CYCLES - classifier->clean_cycles : 0U;
	if (k_msgq_put(&cg_shadow_audit_msgq, &audit, K_NO_WAIT) != 0) {
		classifier->audit_drop_count++;
	} else {
		k_sem_give(&release_report_sem);
	}

	/* The event sample starts the next overlapping same-direction cycle. */
	classifier->min_afilt[completed_direction] = sample->afilt;
	classifier->max_afilt[completed_direction] = sample->afilt;
}

static void print_cg_shadow_audit(const struct cg_shadow_audit *audit)
{
	printk("# CG_SHADOW cycle=%u period_us=%u afilt_min=%lld afilt_max=%lld "
	       "amplitude_mm_s2=%llu metric=%llu evidence=%s warmup=%u warmup_remaining=%u "
	       "pending=%s confirm=%u confirmed=%s transitions=%u led_offset_q15=%u\n",
	       audit->cycle, audit->full_period_us,
	       (long long)audit->min_afilt, (long long)audit->max_afilt,
	       (unsigned long long)audit->amplitude_mm_s2,
	       (unsigned long long)audit->metric_raw,
	       cg_shadow_evidence_name((enum cg_shadow_evidence)audit->evidence),
	       audit->warmup, audit->warmup_remaining,
	       cg_shadow_class_name((enum cg_shadow_class)audit->pending_class),
	       audit->confirmation_count,
	       cg_shadow_class_name((enum cg_shadow_class)audit->confirmed_class),
	       audit->transition_count, CG_SHADOW_LED_OFFSET_Q15);
}
#endif

#if !defined(M6DYN0_TEST)
static void print_release_switch_status(
		const struct release_report_snapshot *snapshot)
{
	printk("# R_SUM p=%u st=%u swaps=%u cf=%u sm=%u sf=%u dm=%u df=%u\n",
	       (unsigned int)snapshot->active_pattern, snapshot->plan_status,
	       snapshot->plan_state.swap_count,
	       snapshot->plan_state.compile_failures,
	       snapshot->sensor_diag.sensor_deadline_miss,
	       snapshot->sensor_diag.sensor_read_failures,
	       snapshot->display_deadline_miss,
	       snapshot->display_failures);
}
#endif

#if defined(M6CGGAP_DIAG)
static void print_cg_gap_runtime_direction(enum cg_gap_direction direction,
					   const char *name,
					   const struct bitmap_direction_plan *plan)
{
	const struct cg_gap_direction_diagnostics *diag =
		&cg_gap_diag.direction[direction];

	printk("# CG_GAP_DIR direction=%s total_crossings=%u "
	       "multi_transition_ticks=%u min_phase_period_us=%u "
	       "max_phase_period_us=%u\n",
	       name, diag->total_crossings, diag->multi_transition_ticks,
	       diag->min_phase_period_us, diag->max_phase_period_us);
	for (uint8_t i = 0U; i < plan->transition_count; ++i) {
		printk("# CG_GAP_TRANS_SUM direction=%s index=%u crossing_count=%u "
		       "intermediate_skip_count=%u\n",
		       name, i, diag->crossing_count[i],
		       diag->intermediate_skip_count[i]);
	}
}

static void print_cg_gap_runtime_report(
		const struct release_report_snapshot *snapshot)
{
	printk("# CG_GAP_SUM bout=1 swaps=%u dtmax_us=%llu display_deadline=%u "
	       "display_failures=%u sensor_deadline=%u sensor_read_failures=%u\n",
	       snapshot->plan_state.swap_count,
	       (unsigned long long)snapshot->display_diag.dt_max_us,
	       snapshot->display_deadline_miss, snapshot->display_failures,
	       snapshot->sensor_diag.sensor_deadline_miss,
	       snapshot->sensor_diag.sensor_read_failures);
	print_cg_gap_runtime_direction(CG_GAP_REVERSE_RTL, "REVERSE/RTL",
				       &release_plans[0].reverse);
	print_cg_gap_runtime_direction(CG_GAP_FORWARD_LTR, "FORWARD/LTR",
				       &release_plans[0].forward);
}
#endif

static const struct bitmap9 *release_bitmap(uint8_t content_id,
					     uint8_t frame_index)
{
	const struct content_descriptor *descriptor;

	if (content_id >= CONTENT_COUNT) {
		return NULL;
	}
	descriptor = &content_descriptors[content_id];
	if (!descriptor->enabled) {
		return NULL;
	}
	if (descriptor->kind == CONTENT_STATIC && frame_index == 0U) {
		return descriptor->static_bitmap;
	}
	if (content_id == CONTENT_ID_FACE_ANIM &&
	    descriptor->kind == CONTENT_FLIPBOOK &&
	    frame_index < FACE_FRAME_COUNT) {
		return face_frames[frame_index];
	}
	return NULL;
}

static bool compile_release_staging(const struct bitmap9 *bitmap,
				    uint8_t content_id, uint8_t frame_index,
				    bool face_advance)
{
	uint8_t staging_index;
	uint32_t status;
	k_spinlock_key_t key;

	if (bitmap == NULL || bitmap != release_bitmap(content_id, frame_index)) {
		key = k_spin_lock(&display_state_lock);
		release_plan_state.compile_outstanding = false;
		release_plan_state.compile_failures++;
		k_spin_unlock(&display_state_lock, key);
		return false;
	}

	key = k_spin_lock(&display_state_lock);
	staging_index = release_plan_state.active_index ^ 1U;
	k_spin_unlock(&display_state_lock, key);
	status = compile_render_plan(bitmap, &release_plans[staging_index]);
	key = k_spin_lock(&display_state_lock);
	if (status == BITMAP_RENDER_OK &&
	    staging_index != release_plan_state.active_index) {
		release_plan_state.staging_content_id = content_id;
		release_plan_state.staging_frame_index = frame_index;
		release_plan_state.staging_face_advance = face_advance;
		release_plan_state.staging_pending = true;
	} else {
		release_plan_state.compile_failures++;
	}
	release_plan_state.compile_outstanding = false;
	k_spin_unlock(&display_state_lock, key);

	return status == BITMAP_RENDER_OK;
}

static bool queue_release_staging_compile(uint8_t content_id,
					  uint8_t frame_index,
					  bool replace_staging,
					  bool face_advance)
{
	const struct bitmap9 *bitmap = release_bitmap(content_id, frame_index);
	bool queued = false;
	k_spinlock_key_t key = k_spin_lock(&display_state_lock);

	if (bitmap != NULL && !release_plan_state.compile_outstanding &&
	    (!release_plan_state.staging_pending || replace_staging)) {
		if (replace_staging) {
			release_plan_state.staging_pending = false;
		}
		release_plan_state.compile_content_id = content_id;
		release_plan_state.compile_frame_index = frame_index;
		release_plan_state.compile_bitmap = bitmap;
		release_plan_state.compile_face_advance = face_advance;
		release_plan_state.compile_outstanding = true;
		queued = true;
	}
	k_spin_unlock(&display_state_lock, key);
	if (queued) {
		k_sem_give(&release_compile_sem);
	}

	return queued;
}

static void release_compile_thread(void *unused1, void *unused2, void *unused3)
{
	ARG_UNUSED(unused1);
	ARG_UNUSED(unused2);
	ARG_UNUSED(unused3);

	for (;;) {
		uint8_t content_id;
		uint8_t frame_index;
		const struct bitmap9 *bitmap;
		bool face_advance;
		k_spinlock_key_t key;

		k_sem_take(&release_compile_sem, K_FOREVER);
		key = k_spin_lock(&display_state_lock);
		content_id = release_plan_state.compile_content_id;
		frame_index = release_plan_state.compile_frame_index;
		bitmap = release_plan_state.compile_bitmap;
		face_advance = release_plan_state.compile_face_advance;
		k_spin_unlock(&display_state_lock, key);

		(void)compile_release_staging(bitmap, content_id, frame_index,
			face_advance);

		key = k_spin_lock(&display_state_lock);
		release_plan_state.report_pending = true;
		k_spin_unlock(&display_state_lock, key);
	}
}

K_THREAD_DEFINE(release_compile_thread_id, RELEASE_COMPILE_THREAD_STACK_SIZE,
		release_compile_thread, NULL, NULL, NULL,
		RELEASE_COMPILE_THREAD_PRIORITY, 0, 0);

#if defined(M6DYN0_TEST)
static void print_dyn0_status(
		const struct release_report_snapshot *snapshot)
{
	printk("# DYN0_SUM a=%u s=%u swaps=%u cf=%u sm=%u sf=%u dm=%u df=%u\n",
	       snapshot->plan_state.active_content_id,
	       snapshot->plan_state.staging_content_id,
	       snapshot->plan_state.swap_count,
	       snapshot->plan_state.compile_failures,
	       snapshot->sensor_diag.sensor_deadline_miss,
	       snapshot->sensor_diag.sensor_read_failures,
	       snapshot->display_deadline_miss,
	       snapshot->display_failures);
}
#endif

static void queue_release_status_quiescent(
		uint64_t time_origin_us, size_t active_pattern,
		const struct release_diagnostics *sensor_diag)
{
	struct release_report_snapshot snapshot;
	k_spinlock_key_t key = k_spin_lock(&display_state_lock);

	if (!release_plan_state.report_pending || !display_state.display_idle ||
	    !atomic_cas(&release_report_busy, 0, 1)) {
		k_spin_unlock(&display_state_lock, key);
		return;
	}
	snapshot.time_origin_us = time_origin_us;
	snapshot.active_pattern = active_pattern;
	snapshot.sensor_diag = *sensor_diag;
	snapshot.plan_state = release_plan_state;
	snapshot.display_diag = display_diag;
	snapshot.plan_status =
		release_plans[release_plan_state.active_index].status;
	snapshot.display_deadline_miss =
		(uint32_t)atomic_get(&display_deadline_miss_count);
	snapshot.display_failures =
		(uint32_t)atomic_get(&display_failure_count);
#if defined(M6CGGAP_SHADOW)
	snapshot.shadow_audit_drops = cg_shadow.audit_drop_count;
	snapshot.shadow_transition_count = cg_shadow.transition_count;
	snapshot.shadow_confirmed_class = (uint8_t)cg_shadow.confirmed_class;
#endif
	release_plan_state.report_pending = false;
#if defined(M6CGGAP_DIAG)
	if (cg_gap_diag.bout_started && !cg_gap_diag.report_emitted) {
		cg_gap_diag.report_queued = true;
		cg_gap_diag.collecting = false;
	}
#endif
	release_report_snapshot = snapshot;
	k_spin_unlock(&display_state_lock, key);
	k_sem_give(&release_report_sem);
}

static void release_report_thread(void *unused1, void *unused2, void *unused3)
{
	ARG_UNUSED(unused1);
	ARG_UNUSED(unused2);
	ARG_UNUSED(unused3);

	for (;;) {
		struct release_report_snapshot snapshot;
		bool worker_stopped;
#if defined(M6CGGAP_SHADOW)
		struct cg_shadow_audit shadow_audit;
#endif
#if defined(M6CGGAP_DIAG)
		bool print_cg_gap_report;
#endif
		k_spinlock_key_t key;

		k_sem_take(&release_report_sem, K_FOREVER);
#if defined(M6CGGAP_SHADOW)
		while (k_msgq_get(&cg_shadow_audit_msgq, &shadow_audit, K_NO_WAIT) == 0) {
			print_cg_shadow_audit(&shadow_audit);
		}
		if (!atomic_get(&release_report_busy)) {
			continue;
		}
#endif
		key = k_spin_lock(&display_state_lock);
		snapshot = release_report_snapshot;
		k_spin_unlock(&display_state_lock, key);

		publish_display_phase(false, DISPLAY_MODE_BIDIRECTIONAL,
			snapshot.time_origin_us, false, 0U, 0U, 0U);
		for (;;) {
			key = k_spin_lock(&display_state_lock);
			worker_stopped = display_state.display_idle &&
				!display_state.worker_active;
			k_spin_unlock(&display_state_lock, key);
			if (worker_stopped) {
				break;
			}
			k_usleep(DISPLAY_TARGET_US);
		}
#if defined(M6CGGAP_DIAG)
		key = k_spin_lock(&display_state_lock);
		print_cg_gap_report = cg_gap_diag.report_queued &&
			!cg_gap_diag.report_emitted;
		k_spin_unlock(&display_state_lock, key);
		if (print_cg_gap_report) {
			print_cg_gap_runtime_report(&snapshot);
			key = k_spin_lock(&display_state_lock);
			cg_gap_diag.report_emitted = true;
			k_spin_unlock(&display_state_lock, key);
		}
#endif
#if defined(M6DYN0_TEST)
		print_dyn0_status(&snapshot);
#else
		print_release_switch_status(&snapshot);
#if defined(M6CGGAP_SHADOW)
		printk("# CG_SHADOW_SUM confirmed=%s transitions=%u audit_drops=%u "
		       "led_offset_q15=%u sensor_deadline=%u sensor_read_failures=%u "
		       "display_deadline=%u display_failures=%u\n",
		       cg_shadow_class_name((enum cg_shadow_class)
			       snapshot.shadow_confirmed_class),
		       snapshot.shadow_transition_count, snapshot.shadow_audit_drops,
		       CG_SHADOW_LED_OFFSET_Q15,
		       snapshot.sensor_diag.sensor_deadline_miss,
		       snapshot.sensor_diag.sensor_read_failures,
		       snapshot.display_deadline_miss, snapshot.display_failures);
#endif
		printk("# D_SUM dtmax=%llu tr=%u mx=%u mt=%u r5=%u up=%u\n",
		       (unsigned long long)snapshot.display_diag.dt_max_us,
		       snapshot.display_diag.transitions_crossed,
		       snapshot.display_diag.max_transitions_per_tick,
		       snapshot.display_diag.multi_transition_ticks,
		       snapshot.display_diag.residency_intervals_below_5000_us,
		       snapshot.display_diag.updates);
		if (snapshot.plan_state.active_content_id == CONTENT_ID_FACE_ANIM) {
			printk("# ANIM_SUM f=%u fs=%u au=%llu next=%u ready=%u\n",
			       snapshot.plan_state.active_frame_index,
			       snapshot.plan_state.face_frame_swaps,
			       (unsigned long long)snapshot.plan_state.face_active_us,
			       snapshot.plan_state.staging_frame_index,
			       snapshot.plan_state.staging_pending &&
			       snapshot.plan_state.staging_content_id ==
				CONTENT_ID_FACE_ANIM ? 1U : 0U);
		}
#endif
		publish_display_phase(true, DISPLAY_MODE_BIDIRECTIONAL,
			snapshot.time_origin_us, false, 0U, 0U, 0U);
		atomic_clear(&release_report_busy);
		k_sem_give(&display_start_sem);
	}
}

K_THREAD_DEFINE(release_report_thread_id, RELEASE_REPORT_THREAD_STACK_SIZE,
		release_report_thread, NULL, NULL, NULL,
		RELEASE_REPORT_THREAD_PRIORITY, 0, 0);

#if !defined(M6DYN0_TEST) && !defined(M6CGGAP_SHADOW)
static int update_release_buttons(struct release_buttons *buttons, bool raw_a,
				  bool raw_b)
{
	if (raw_a != buttons->candidate_a || raw_b != buttons->candidate_b) {
		buttons->candidate_a = raw_a;
		buttons->candidate_b = raw_b;
		buttons->candidate_count = 1U;
		return 0;
	}
	if (buttons->candidate_count < BUTTON_DEBOUNCE_SAMPLES) {
		buttons->candidate_count++;
		if (buttons->candidate_count < BUTTON_DEBOUNCE_SAMPLES) {
			return 0;
		}
	}
	if (buttons->stable_a == raw_a && buttons->stable_b == raw_b) {
		return 0;
	}
	buttons->stable_a = raw_a;
	buttons->stable_b = raw_b;
	if (raw_a || raw_b) {
		buttons->gesture_active = true;
		buttons->saw_a |= raw_a;
		buttons->saw_b |= raw_b;
		return 0;
	}
	if (!buttons->gesture_active) {
		return 0;
	}
	buttons->gesture_active = false;
	if (buttons->saw_a && !buttons->saw_b) {
		buttons->saw_a = false;
		buttons->saw_b = false;
		return -1;
	}
	if (buttons->saw_b && !buttons->saw_a) {
		buttons->saw_a = false;
		buttons->saw_b = false;
		return 1;
	}
	buttons->saw_a = false;
	buttons->saw_b = false;
	return 0;
}
#endif

static void run_release(void)
{
	const uint32_t period_us = 1000000U / TARGET_SAMPLE_HZ;
	struct motion_estimator estimator = {
		.motion_state = MOTION_STATE_UNKNOWN,
		.sync_state = SYNC_STATE_LOST,
	};
#if !defined(M6DYN0_TEST) && !defined(M6CGGAP_SHADOW)
	struct release_buttons buttons = { 0 };
#endif
	struct release_diagnostics release_diag = {
		.sensor_dt_min_us = UINT64_MAX,
	};
	uint64_t time_origin_us = monotonic_us();
	int64_t schedule_start_ticks = k_uptime_ticks();
	uint64_t slot = 0U;
	bool checkpoint_100_ms = false;
	bool checkpoint_500_ms = false;
	bool checkpoint_1000_ms = false;
#if !defined(M6DYN0_TEST)
	uint8_t active_content_id = CONTENT_ID_H;
	uint8_t requested_content_id = CONTENT_ID_H;
	bool content_pending = false;
#endif
	uint32_t observed_swap_count = 0U;
#if defined(M6DYN0_TEST)
	(void)compile_release_staging(&m5bmp5_pattern_heart,
		CONTENT_ID_HEART, 0U, false);
	release_plan_state.report_pending = true;
#endif

	display_diag.dt_min_us = UINT64_MAX;
	publish_display_phase(true, DISPLAY_MODE_BIDIRECTIONAL, time_origin_us,
			      false, 0U, 0U, 0U);
	k_sem_give(&display_start_sem);
	for (;;) {
		struct sensor_value ax;
		struct sensor_value ay;
		struct capture_sample sample;
		uint64_t sample_t_us;
		int a_state;
		int b_state;
#if !defined(M6DYN0_TEST) && !defined(M6CGGAP_SHADOW)
		int request;
#endif
		int fetch_ret;
		int get_ret = -ENODATA;
		int ret;

		slot++;
		k_sleep(K_TIMEOUT_ABS_TICKS(schedule_start_ticks +
			k_us_to_ticks_near64(slot * period_us)));
		sample_t_us = monotonic_us() - time_origin_us;
		fetch_ret = sensor_sample_fetch_chan(accel, SENSOR_CHAN_ACCEL_XYZ);
		ret = fetch_ret;
		if (ret == 0) {
			get_ret = sensor_channel_get(accel, SENSOR_CHAN_ACCEL_X, &ax);
			ret = get_ret;
		}
		if (ret == 0) {
			get_ret = sensor_channel_get(accel, SENSOR_CHAN_ACCEL_Y, &ay);
			ret = get_ret;
		}
		if (slot == 1U) {
#if !defined(M6CGGAP_RT_QUIET_CHECKPOINTS)
			printk("# RELEASE_CHECKPOINT point=FIRST_LOOP uptime_ms=%lld "
			       "fetch_ret=%d get_ret=%d\n",
			       k_uptime_get(), fetch_ret, get_ret);
#endif
		}
		if (!checkpoint_100_ms && sample_t_us >= 100000U) {
			checkpoint_100_ms = true;
#if !defined(M6CGGAP_RT_QUIET_CHECKPOINTS)
			printk("# RELEASE_CHECKPOINT point=100MS uptime_ms=%lld\n",
			       k_uptime_get());
#endif
		}
		if (!checkpoint_500_ms && sample_t_us >= 500000U) {
			checkpoint_500_ms = true;
#if !defined(M6CGGAP_RT_QUIET_CHECKPOINTS)
			printk("# RELEASE_CHECKPOINT point=500MS uptime_ms=%lld\n",
			       k_uptime_get());
#endif
		}
		if (!checkpoint_1000_ms && sample_t_us >= 1000000U) {
			checkpoint_1000_ms = true;
#if !defined(M6CGGAP_RT_QUIET_CHECKPOINTS)
			printk("# RELEASE_CHECKPOINT point=1000MS uptime_ms=%lld\n",
			       k_uptime_get());
#endif
		}
		if (ret != 0) {
			release_diag.sensor_read_failures++;
			publish_display_phase(!atomic_get(&release_report_busy),
				DISPLAY_MODE_BIDIRECTIONAL,
				time_origin_us, false, 0U, 0U, 0U);
		} else {
			process_motion_sample(&estimator, sample_t_us,
				sensor_value_to_micro(&ax), sensor_value_to_micro(&ay),
				DISPLAY_MODE_BIDIRECTIONAL, &sample);
			update_release_diagnostics(&release_diag, &sample);
#if defined(M6CGGAP_SHADOW)
			cg_shadow_track_sample(&cg_shadow, &estimator, &sample);
			if (sample.sync_transition == SYNC_TRANSITION_TO_LOST) {
				k_spinlock_key_t key = k_spin_lock(&display_state_lock);

				release_plan_state.report_pending = true;
				k_spin_unlock(&display_state_lock, key);
			}
#endif
#if defined(M6CGGAP_RT_CONTROL_REPORT)
			if (sample.sync_transition == SYNC_TRANSITION_TO_LOST) {
				k_spinlock_key_t key = k_spin_lock(&display_state_lock);

				release_plan_state.report_pending = true;
				k_spin_unlock(&display_state_lock, key);
			}
#endif
#if defined(M6CGGAP_DIAG)
			if (sample.sync_transition == SYNC_TRANSITION_TO_LOST) {
				k_spinlock_key_t key = k_spin_lock(&display_state_lock);

				if (cg_gap_diag.bout_started && !cg_gap_diag.report_queued &&
				    !cg_gap_diag.report_emitted) {
					cg_gap_diag.collecting = false;
					release_plan_state.report_pending = true;
				}
				k_spin_unlock(&display_state_lock, key);
			}
#endif
			publish_display_phase(!atomic_get(&release_report_busy),
				DISPLAY_MODE_BIDIRECTIONAL,
				time_origin_us,
				estimator.sync_state == SYNC_STATE_OK &&
				estimator.phase_valid &&
				active_render_plan_valid(),
				estimator.phase_anchor_t_us,
				estimator.phase_anchor_q16,
				estimator.phase_period_us);
		}
		if (k_uptime_ticks() > schedule_start_ticks +
		    k_us_to_ticks_near64((slot + 1U) * period_us)) {
			release_diag.sensor_deadline_miss++;
		}

		a_state = gpio_pin_get_dt(&button_a);
		b_state = gpio_pin_get_dt(&button_b);
#if !defined(M6DYN0_TEST)
#if defined(M6CGGAP_SHADOW)
		ARG_UNUSED(a_state);
		ARG_UNUSED(b_state);
#else
		if (a_state >= 0 && b_state >= 0) {
			request = update_release_buttons(&buttons, a_state != 0,
				b_state != 0);
			if (request < 0) {
				requested_content_id =
					previous_enabled_content(requested_content_id);
				content_pending = true;
			} else if (request > 0) {
				requested_content_id =
					next_enabled_content(requested_content_id);
				content_pending = true;
			}
		}
#endif
#else
		ARG_UNUSED(a_state);
		ARG_UNUSED(b_state);
#endif

#if !defined(M6DYN0_TEST)
		if (content_pending && !estimator.phase_valid &&
		    !atomic_get(&release_report_busy)) {
			bool display_idle;
			bool compile_outstanding;
			k_spinlock_key_t key = k_spin_lock(&display_state_lock);

			display_idle = display_state.display_idle;
			compile_outstanding = release_plan_state.compile_outstanding;
			k_spin_unlock(&display_state_lock, key);
			if (display_idle && !compile_outstanding) {
				publish_display_phase(false, DISPLAY_MODE_BIDIRECTIONAL,
					time_origin_us, false, 0U, 0U, 0U);
				for (;;) {
					key = k_spin_lock(&display_state_lock);
					display_idle = display_state.display_idle &&
						!display_state.worker_active;
					k_spin_unlock(&display_state_lock, key);
					if (display_idle) {
						break;
					}
					k_usleep(DISPLAY_TARGET_US);
				}
				if (queue_release_staging_compile(requested_content_id, 0U,
					true, false)) {
					content_pending = false;
				} else {
					key = k_spin_lock(&display_state_lock);
					release_plan_state.report_pending = true;
					k_spin_unlock(&display_state_lock, key);
				}
				publish_display_phase(true, DISPLAY_MODE_BIDIRECTIONAL,
					time_origin_us, false, 0U, 0U, 0U);
				k_sem_give(&display_start_sem);
			}
		}
		{
			uint32_t swap_count;
			uint8_t active_content;
			uint8_t active_frame;
			k_spinlock_key_t key = k_spin_lock(&display_state_lock);

			swap_count = release_plan_state.swap_count;
			active_content = release_plan_state.active_content_id;
			active_frame = release_plan_state.active_frame_index;
			k_spin_unlock(&display_state_lock, key);
			if (swap_count != observed_swap_count) {
				observed_swap_count = swap_count;
				active_content_id = active_content;
				m5bmp2_selected_bitmap = release_bitmap(active_content,
					active_frame);
				m5bmp2_selected_pattern_name =
					content_descriptors[active_content].name;
			}
		}
#else
		{
			uint32_t swap_count;
			uint8_t active_content;
			k_spinlock_key_t key = k_spin_lock(&display_state_lock);

			swap_count = release_plan_state.swap_count;
			active_content = release_plan_state.active_content_id;
			k_spin_unlock(&display_state_lock, key);
			if (swap_count != observed_swap_count) {
				uint8_t next_content = active_content == CONTENT_ID_H ?
					CONTENT_ID_HEART : CONTENT_ID_H;

				observed_swap_count = swap_count;
				m5bmp2_selected_bitmap =
					content_descriptors[active_content].static_bitmap;
				m5bmp2_selected_pattern_name =
					content_descriptors[active_content].name;
				(void)queue_release_staging_compile(next_content, 0U, false,
					false);
			}
		}
#endif
		if (!estimator.phase_valid) {
			queue_release_status_quiescent(time_origin_us,
#if defined(M6DYN0_TEST)
				0U,
#else
				active_content_id,
#endif
				&release_diag);
		}
	}
}
#endif

int main(void)
{
#if defined(M5BMP6_PROFILE_DEBUG_CAPTURE)
	enum display_mode selected_mode = DISPLAY_MODE_BIDIRECTIONAL;
	bool previous_b = false;
#endif
	int ret;
	uint32_t reset_cause = 0U;
	int reset_cause_ret;

	printk("# BOOT_STAGE stage=MAIN_ENTRY uptime_ms=%lld\n", k_uptime_get());
	reset_cause_ret = hwinfo_get_reset_cause(&reset_cause);
	printk("# RESET_CAUSE uptime_ms=%lld ret=%d mask=0x%08x\n",
	       k_uptime_get(), reset_cause_ret, reset_cause);
	if (reset_cause_ret == 0) {
		(void)hwinfo_clear_reset_cause();
	}

	(void)compile_render_plan(m5bmp2_selected_bitmap,
#if defined(M5BMP6_PROFILE_RELEASE)
		&release_plans[0]);
#else
		&bmp2_plan);
#endif
	print_m5bmp2_metadata();
	printk("# M5BMP6_PROFILE=%s\n",
#if defined(M5BMP6_PROFILE_RELEASE)
	       "RELEASE");
#else
	       "DEBUG_CAPTURE");
#endif

#if defined(M5BMP6_PROFILE_RELEASE)
	printk("# R_MAP 0=H 1=HEART 2=SMILE 3=FACE_ANIM 4=ARROW 5=WAVE "
	       "6=DIAMOND 7=HARAKEN_SCROLL 8=CUSTOM 9=PUMPKIN "
	       "10=PUMPKIN_FACE16_V3 11=PUMPKIN_OUTLINE16_STEM_V5 "
	       "12=BAT16_V1 13=BAT16_V2\n");
	printk("# R_ENABLED 0,1,2,3,4,5,6,9,10,11,12,13\n");
	printk("# FACE_ANIM frames=4 hold_ms=%u "
	       "order=SMILE,SURPRISE,BIG_SMILE,CLOSED_EYES_NEUTRAL\n",
	       FACE_HOLD_TARGET_MS);
#if defined(M6DYN0_TEST)
	printk("# M6DYN0_TEST=ON hold_full_cycles=%u\n",
	       DYN0_TEST_HOLD_FULL_CYCLES);
#else
	printk("# M6DYN0_TEST=OFF\n");
#endif
#endif

#if defined(M6CGGAP_OFFSET_CAL)
	printk("# M6CGGAP_OFFSET_CAL=ON cell_pitch_q15=1408 "
	       "led_offset_q15=%u\n", M6CGGAP_LED_OFFSET_Q15);
#endif
#if defined(M6CGGAP_RT_CONTROL_REPORT)
	printk("# M6CGGAP_RT_CONTROL_REPORT=ON trigger=SYNC_TO_LOST "
	       "output=R_SUM,D_SUM\n");
#endif
#if defined(M6CGGAP_SHADOW)
	printk("# M6CGGAP_SHADOW=ON glyph=H cell_pitch_q15=1408 "
	       "led_offset_q15=%u warmup_cycles=%u confirm_cycles=%u "
	       "narrow_below=%llu natural_above=%llu render_action=NONE\n",
	       CG_SHADOW_LED_OFFSET_Q15, CG_SHADOW_WARMUP_CYCLES,
	       CG_SHADOW_CONFIRM_CYCLES,
	       (unsigned long long)CG_SHADOW_NARROW_MAX,
	       (unsigned long long)CG_SHADOW_NATURAL_MIN);
#endif
	print_bmp2_plan_diagnostics();
	if (active_render_plan()->status != BITMAP_RENDER_OK) {
		printk("# M5BMP2_DISPLAY=NOT_STARTED reason=plan_compile_failed\n");
		return 0;
	}
#if defined(M6CGGAP_DIAG)
	printk("# M6CGGAP_DIAG=ON\n");
	print_cg_gap_plan_dump(active_render_plan());
#endif
	printk("# M5DB_LED_REFRESH_HZ=%u\n", LED_REFRESH_HZ);
	printk("# M5DB_COLUMNS=%u\n", active_render_plan()->width);
	printk("# M5DB_DISPLAY_TARGET_US=1000\n");
	printk("# M5DB_SENSOR_HZ=200\n");
	printk("# M5DB_MAPPING=position_corrected_shm\n");
	printk("# M5B_PHASE_PREDICTOR=clean_raw_full\n");
	printk("# M5B_SYNC_TIMEOUT_US=450000\n");
	printk("# M4C_MODE_DEFAULT=BIDIRECTIONAL\n");
	printk("# M4C_MODE_FIXED=BIDIRECTIONAL\n");
	printk("# M4C_FORWARD_PHYSICAL=RIGHT_TO_LEFT\n");
	printk("# M4C_PHASE_SHIFT_Q16=16384\n");
	printk("# M4C_FORWARD_WINDOW_Q16=0..32767\n");
	printk("# M4C_ONE_WAY_REVERSE_DISPLAY=OFF\n");
	printk("# M4C_SYNC_LOST_DISPLAY=OFF\n");
	printk("# M4A4_CAPTURE_SECONDS=8\n");
	printk("# M4A4_PHASE_PREDICTOR clean_raw_full\n");
	printk("# M4A4_MAX_EVENT_INTERVAL_US=450000\n");
	printk("# M4A4_SYNC_TIMEOUT_US=450000\n");
	printk("# M4A4_PHASE_Q16 one=65536 half=32768\n");
	printk("# M4A4_EVENT_PHASE pos_to_neg=0 neg_to_pos=32768\n");
	printk("# M4A4_PHASE_ACTION -1=INVALIDATE 0=NONE 1=ACQUIRE 2=CORRECT\n");
	printk("# M3B_CONFIG target_hz=200 full_scale_g=4 iir_alpha=1/4 "
	       "hysteresis_g=0.20 offset_removal=projected_dc_iir "
	       "offset_divisor=128\n");
	printk("# M3B_STATE_MAP -1=NEGATIVE 0=UNKNOWN 1=POSITIVE\n");
	printk("# M3C_EVENT_MAP -1=POS_TO_NEG 0=NONE 1=NEG_TO_POS\n");
	printk("# M3D_INTERVAL_LIMITS min_us=60000 max_us=450000\n");
	printk("# M3D_INTERVAL_MAP -2=TOO_LONG -1=TOO_SHORT 0=NONE "
	       "1=FIRST 2=VALID\n");
	printk("# M3E_PERIOD_MODE direct_same_direction_full_period\n");
	printk("# M3F_SMOOTHER iir_alpha=1/2 input=clean_direct_full\n");
	printk("# M3F_PERIOD_QUALITY -1=MULTI_SPAN 0=NONE 1=CLEAN\n");
	printk("# M3G_SYNC_MAP -1=SYNC_LOST 1=SYNC_OK\n");
	printk("# M3G_SYNC_TRANSITION -1=TO_LOST 0=NONE 1=TO_OK\n");
	printk("# M3G_INACTIVITY_TIMEOUT_US=450000\n");
	printk("# TIMING_SOURCE=k_uptime_ticks/k_ticks_to_us_floor64\n");
	printk("# ACCEL_DEVICE=%s\n", accel->name);

	printk("# BOOT_STAGE stage=PRE_DISPLAY uptime_ms=%lld\n", k_uptime_get());
	ret = initialize_display();
	printk("# BOOT_STAGE stage=POST_DISPLAY uptime_ms=%lld ret=%d\n",
	       k_uptime_get(), ret);
	if (ret != 0) {
		return 0;
	}
	bool accel_ready = device_is_ready(accel);
	bool accel_bus_ready = device_is_ready(accel_bus);

	printk("# BOOT_ACCEL_DIAG uptime_ms=%lld accel=%s accel_ready=%d "
	       "bus=%s bus_ready=%d\n",
	       k_uptime_get(), accel->name, accel_ready,
	       accel_bus->name, accel_bus_ready);
	if (!accel_ready) {
		printk("# ACCEL_DEVICE=NOT_READY\n");
		return 0;
	}
	if (!gpio_is_ready_dt(&button_a) || !gpio_is_ready_dt(&button_b)) {
		printk("# BUTTONS=NOT_READY\n");
		return 0;
	}

	ret = gpio_pin_configure_dt(&button_a, GPIO_INPUT);
	if (ret == 0) {
		ret = gpio_pin_configure_dt(&button_b, GPIO_INPUT);
	}
	if (ret != 0) {
		printk("# BUTTONS=FAIL ret=%d\n", ret);
		return 0;
	}

	printk("# ACCEL_DEVICE=READY\n");
	printk("# UNIT=um_s2\n");
	printk("# SELECTED target_hz=%u\n", TARGET_SAMPLE_HZ);
	ret = configure_sensor(TARGET_SAMPLE_HZ);
	if (ret != 0) {
		printk("# M5BMP6_SENSOR_CONFIG=FAIL target_hz=%u ret=%d runtime_not_started\n",
		       TARGET_SAMPLE_HZ, ret);
		return 0;
	}
	printk("# BOOT_STAGE stage=SENSOR_CONFIG_PASS uptime_ms=%lld\n",
	       k_uptime_get());

#if defined(M5BMP6_PROFILE_RELEASE)
	printk("# BOOT_STAGE stage=RELEASE_ENTER uptime_ms=%lld\n", k_uptime_get());
#if defined(M6CGGAP_RT_QUIET_CHECKPOINTS)
	printk("# M6CGGAP_RT_QUIET_CHECKPOINTS=ON release_checkpoints=SUPPRESSED\n");
#endif
	run_release();
#else
	for (;;) {
		int a_state = gpio_pin_get_dt(&button_a);
		int b_state = gpio_pin_get_dt(&button_b);
		bool b_pressed;

		if (a_state < 0 || b_state < 0) {
			printk("# BUTTON_READ=FAIL a=%d b=%d\n", a_state, b_state);
			k_msleep(100U);
			continue;
		}

		b_pressed = b_state != 0;
		if (b_pressed && !previous_b) {
			capture(TARGET_SAMPLE_HZ, selected_mode);
		}

		previous_b = b_pressed;
		k_msleep(IDLE_POLL_MS);
	}
#endif
}
