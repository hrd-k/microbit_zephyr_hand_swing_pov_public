#ifndef BITMAP_RENDERER_H
#define BITMAP_RENDERER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BITMAP9_HEIGHT 9U
#define BITMAP9_VALID_MASK UINT16_C(0x01ff)
#define BITMAP_RENDERER_MAX_WIDTH 32U
#define BITMAP_RENDERER_MAX_TRANSITIONS 99U
#define BITMAP_RENDERER_LED_COUNT 25U

struct bitmap9 {
	uint16_t width;
	const uint16_t *columns;
};

struct bitmap_physical_led {
	uint8_t row;
	uint8_t column;
	uint8_t virtual_row;
	int8_t d_world;
};

enum bitmap_render_status {
	BITMAP_RENDER_OK = 0U,
	BITMAP_RENDER_INVALID_ARGUMENT = 1U << 0,
	BITMAP_RENDER_INVALID_WIDTH = 1U << 1,
	BITMAP_RENDER_RESERVED_BITS = 1U << 2,
	BITMAP_RENDER_INVALID_SCALE = 1U << 3,
	BITMAP_RENDER_CLIPPED_UNRENDERABLE = 1U << 4,
	BITMAP_RENDER_DEGRADED_COLLISION = 1U << 5,
	BITMAP_RENDER_INVALID_ORDER = 1U << 6,
	BITMAP_RENDER_CAPACITY_OVERFLOW = 1U << 7,
	BITMAP_RENDER_VIEWPORT_NOT_FIT = 1U << 8,
};

struct bitmap_render_transition {
	uint16_t half_phase_q15;
	uint8_t framebuffer[5];
	uint8_t flags;
	uint16_t source_first;
	uint8_t source_count;
};

struct bitmap_direction_plan {
	uint8_t initial_framebuffer[5];
	uint8_t transition_count;
	struct bitmap_render_transition
		transitions[BITMAP_RENDERER_MAX_TRANSITIONS];
};

struct bitmap_render_diagnostics {
	uint16_t active_cells;
	uint16_t merged_runs;
	uint16_t clipped_unrenderable;
	uint16_t degraded_collisions;
	uint16_t invalid_order;
	uint16_t capacity_overflow;
	uint16_t selected_tracks[3]; /* indexes are d_world + 1 */
};

struct bitmap_render_plan {
	uint32_t status;
	uint16_t width;
	uint16_t projected_pitch_q15;
	uint16_t led_offset_q15;
	struct bitmap_render_diagnostics diagnostics;
	struct bitmap_direction_plan forward;
	struct bitmap_direction_plan reverse;
};

/* Complete LEFT45_CCW table. Selection uses only entries with |d_world| <= 1. */
extern const struct bitmap_physical_led
	bitmap_renderer_geometry[BITMAP_RENDERER_LED_COUNT];

/*
 * Compile both half-strokes. projected_pitch_q15 is an explicit normalized
 * world-distance input, not a hardware-calibrated constant. transition_limit
 * must be 1..99; the smaller values support deterministic capacity testing.
 * No dynamic allocation is used. The compiler uses private scratch storage,
 * so calls must be externally serialized.
 */
uint32_t bitmap_renderer_compile(const struct bitmap9 *bitmap,
				 uint16_t projected_pitch_q15,
				 uint8_t transition_limit,
				 struct bitmap_render_plan *plan);

/*
 * Compile with independent logical-cell pitch and physical-LED compensation.
 * Both Q15 inputs must be in 1..32767. projected_pitch_q15 in the resulting
 * plan retains its meaning as the logical cell pitch.
 */
uint32_t bitmap_renderer_compile_calibrated(const struct bitmap9 *bitmap,
					    uint16_t cell_pitch_q15,
					    uint16_t led_offset_q15,
					    uint8_t transition_limit,
					    struct bitmap_render_plan *plan);

/* Deterministic Q30 world-position to Q15 half-phase conversion. */
uint16_t bitmap_renderer_inverse_shm_q30(uint32_t position_q30);

#endif
