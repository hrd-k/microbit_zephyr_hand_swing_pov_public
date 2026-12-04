#ifndef VRES13_BITMAP_H
#define VRES13_BITMAP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define VRES13_WIDTH 16U
#define VRES13_HEIGHT 13U
#define VRES13_EVENT_CAPACITY 85U
#define VRES13_VALID_MASK UINT16_C(0x1fff)
#define VRES13_Q30_ONE (UINT32_C(1) << 30)
#define VRES13_PITCH_Q30 (UINT32_C(1408) << 15)
#define VRES13_WINDOW_Q30 (VRES13_WIDTH * VRES13_PITCH_Q30)
#define VRES13_ORIGIN_Q30 ((VRES13_Q30_ONE - VRES13_WINDOW_Q30) / 2U)

struct vres13_bitmap {
	uint16_t width;
	uint16_t height;
	const uint16_t *columns;
};

struct vres13_led {
	uint8_t virtual_row;
	uint8_t physical_row;
	uint8_t physical_column;
	int8_t x_class;
};

struct vres13_geometry {
	uint32_t pitch_q30;
	uint32_t origin_q30;
	uint32_t gain_q30;
	struct vres13_led leds[VRES13_HEIGHT];
};

struct vres13_event {
	uint16_t half_phase_q15;
	uint16_t active_channels;
};

struct vres13_direction_plan {
	struct vres13_event events[VRES13_EVENT_CAPACITY];
	uint16_t initial_channels;
	uint8_t event_count;
	uint8_t reserved;
};

struct vres13_plan {
	struct vres13_direction_plan forward;
	struct vres13_direction_plan reverse;
	uint32_t content_generation;
	uint32_t geometry_generation;
	uint8_t valid;
	uint8_t reserved[3];
};

struct vres13_boundary {
	uint16_t phase;
	uint16_t off_mask;
	uint16_t on_mask;
};

struct vres13_compile_workspace {
	struct vres13_plan candidate;
	struct vres13_boundary boundaries[VRES13_EVENT_CAPACITY];
};

enum vres13_status {
	VRES13_OK = 0,
	VRES13_ERR_ARGUMENT,
	VRES13_ERR_DIMENSIONS,
	VRES13_ERR_RESERVED_BITS,
	VRES13_ERR_GEOMETRY,
	VRES13_ERR_CLIPPING,
	VRES13_ERR_ZERO_DWELL,
	VRES13_ERR_COLLISION,
	VRES13_ERR_CAPACITY,
	VRES13_ERR_PLAN
};

extern const struct vres13_geometry vres13_default_geometry;

uint16_t vres13_inverse_shm_q15(uint32_t position_q30);
enum vres13_status vres13_compile(const struct vres13_bitmap *bitmap,
					  const struct vres13_geometry *geometry,
					  uint32_t content_generation,
					  uint32_t geometry_generation,
					  struct vres13_compile_workspace *workspace,
					  struct vres13_plan *destination);
bool vres13_plan_valid(const struct vres13_plan *plan);
uint16_t vres13_channels_at(const struct vres13_direction_plan *direction,
			    uint16_t half_phase_q15);
bool vres13_lookup_q16(const struct vres13_plan *plan, uint16_t phase_q16,
		       uint16_t phase_offset_q16, uint16_t *channels);
/* The caller must hold immutable ownership of a previously validated plan. */
bool vres13_lookup_q16_verified(const struct vres13_plan *plan,
				uint16_t phase_q16, uint16_t phase_offset_q16,
				uint16_t *channels);
void vres13_channels_to_frame(uint16_t channels, uint8_t frame[5]);
bool vres13_plan_eligible(const struct vres13_plan *active,
			  bool sync_valid, bool pending,
			  uint32_t published_content_generation,
			  uint32_t published_geometry_generation);

#endif
