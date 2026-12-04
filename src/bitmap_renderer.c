#include "bitmap_renderer.h"

#include <limits.h>
#include <string.h>

#define WORLD_Q30_ONE (UINT32_C(1) << 30)
#define INVERSE_SHM_LUT_BITS 7U
#define INVERSE_SHM_LUT_SIZE (UINT32_C(1) << INVERSE_SHM_LUT_BITS)
#define MAX_RUNS (BITMAP_RENDERER_MAX_WIDTH * BITMAP9_HEIGHT)

const struct bitmap_physical_led
	bitmap_renderer_geometry[BITMAP_RENDERER_LED_COUNT] = {
	{ 0, 0, 4, -4 }, { 0, 1, 3, -3 }, { 0, 2, 2, -2 },
	{ 0, 3, 1, -1 }, { 0, 4, 0,  0 }, { 1, 0, 5, -3 },
	{ 1, 1, 4, -2 }, { 1, 2, 3, -1 }, { 1, 3, 2,  0 },
	{ 1, 4, 1,  1 }, { 2, 0, 6, -2 }, { 2, 1, 5, -1 },
	{ 2, 2, 4,  0 }, { 2, 3, 3,  1 }, { 2, 4, 2,  2 },
	{ 3, 0, 7, -1 }, { 3, 1, 6,  0 }, { 3, 2, 5,  1 },
	{ 3, 3, 4,  2 }, { 3, 4, 3,  3 }, { 4, 0, 8,  0 },
	{ 4, 1, 7,  1 }, { 4, 2, 6,  2 }, { 4, 3, 5,  3 },
	{ 4, 4, 4,  4 },
};

/*
 * Exact table nodes are round-half-up(32768*acos(1-2*i/128)/pi).
 * Between nodes linear interpolation uses round-half-up. This is wholly
 * integer at runtime. Endpoints are exact; interpolation is monotone.
 */
static const uint16_t inverse_shm_q15_lut[INVERSE_SHM_LUT_SIZE + 1U] = {
	0, 1846, 2614, 3206, 3707, 4150, 4553, 4924, 5271, 5599,
	5909, 6207, 6492, 6766, 7031, 7289, 7538, 7782, 8019, 8251,
	8477, 8700, 8918, 9132, 9342, 9549, 9753, 9954, 10153, 10349,
	10542, 10733, 10923, 11110, 11295, 11479, 11661, 11841, 12020,
	12198, 12375, 12550, 12724, 12897, 13069, 13240, 13410, 13580,
	13748, 13916, 14084, 14250, 14417, 14582, 14748, 14912, 15077,
	15241, 15405, 15568, 15732, 15895, 16058, 16221, 16384, 16547,
	16710, 16873, 17036, 17200, 17363, 17527, 17691, 17856, 18020,
	18186, 18351, 18518, 18684, 18852, 19020, 19188, 19358, 19528,
	19699, 19871, 20044, 20218, 20393, 20570, 20748, 20927, 21107,
	21289, 21473, 21658, 21845, 22035, 22226, 22419, 22615, 22814,
	23015, 23219, 23426, 23636, 23850, 24068, 24291, 24517, 24749,
	24986, 25230, 25479, 25737, 26002, 26276, 26561, 26859, 27169,
	27497, 27844, 28215, 28618, 29061, 29562, 30154, 30922, 32768,
};

struct selected_cell {
	int8_t geometry_index;
};

struct render_run {
	uint32_t left_q30;
	uint32_t right_q30;
	uint16_t source_first;
	uint8_t source_count;
	uint8_t physical_index;
};

static struct selected_cell selected[BITMAP9_HEIGHT][BITMAP_RENDERER_MAX_WIDTH];
static struct render_run runs[MAX_RUNS];

static uint32_t divide_round_half_up(uint64_t numerator, uint32_t denominator)
{
	return (uint32_t)((numerator + denominator / 2U) / denominator);
}

static uint32_t cell_edge_q30(uint32_t viewport_origin_q30, uint16_t edge,
			      uint32_t scale_q30)
{
	return viewport_origin_q30 + (uint32_t)((uint64_t)edge * scale_q30);
}

uint16_t bitmap_renderer_inverse_shm_q30(uint32_t position_q30)
{
	uint32_t index;
	uint32_t remainder;
	uint32_t step = WORLD_Q30_ONE / INVERSE_SHM_LUT_SIZE;
	uint32_t low;
	uint32_t delta;

	if (position_q30 >= WORLD_Q30_ONE) {
		return UINT16_C(32768);
	}
	index = position_q30 / step;
	remainder = position_q30 % step;
	low = inverse_shm_q15_lut[index];
	delta = inverse_shm_q15_lut[index + 1U] - low;
	return (uint16_t)(low + divide_round_half_up((uint64_t)delta * remainder,
						       step));
}

static int compare_candidate(uint32_t left_a, uint32_t right_a, int8_t d_a,
			     uint8_t r_a, uint8_t c_a, uint32_t left_b,
			     uint32_t right_b, int8_t d_b, uint8_t r_b,
			     uint8_t c_b, int8_t previous_d)
{
	uint32_t margin_a = left_a < WORLD_Q30_ONE - right_a ?
		left_a : WORLD_Q30_ONE - right_a;
	uint32_t margin_b = left_b < WORLD_Q30_ONE - right_b ?
		left_b : WORLD_Q30_ONE - right_b;
	uint8_t abs_a = d_a < 0 ? (uint8_t)-d_a : (uint8_t)d_a;
	uint8_t abs_b = d_b < 0 ? (uint8_t)-d_b : (uint8_t)d_b;

	if (abs_a != abs_b) {
		return abs_a < abs_b;
	}
	if (margin_a != margin_b) {
		return margin_a > margin_b;
	}
	if ((d_a == previous_d) != (d_b == previous_d)) {
		return d_a == previous_d;
	}
	if (d_a != d_b) {
		return d_a < d_b;
	}
	if (r_a != r_b) {
		return r_a < r_b;
	}
	return c_a < c_b;
}

static int select_cells(const struct bitmap9 *bitmap, uint16_t cell_pitch_q15,
			uint16_t led_offset_q15,
			uint32_t viewport_origin_q30,
			struct bitmap_render_plan *plan)
{
	uint16_t x;
	uint8_t y;
	int8_t previous_d[BITMAP9_HEIGHT];
	uint32_t cell_pitch_q30 = (uint32_t)cell_pitch_q15 << 15;
	uint32_t led_offset_q30 = (uint32_t)led_offset_q15 << 15;

	memset(selected, -1, sizeof(selected));
	for (y = 0U; y < BITMAP9_HEIGHT; ++y) {
		previous_d[y] = INT8_MIN;
	}
	for (x = 0U; x < bitmap->width; ++x) {
		uint32_t cell_left = cell_edge_q30(viewport_origin_q30, x,
						   cell_pitch_q30);
		uint32_t cell_right = cell_edge_q30(viewport_origin_q30,
						    (uint16_t)(x + 1U),
						    cell_pitch_q30);

		for (y = 0U; y < BITMAP9_HEIGHT; ++y) {
			int best = -1;
			uint32_t best_left = 0U;
			uint32_t best_right = 0U;
			uint8_t i;

			if ((bitmap->columns[x] & (UINT16_C(1) << y)) == 0U) {
				previous_d[y] = INT8_MIN;
				continue;
			}
			plan->diagnostics.active_cells++;
			for (i = 0U; i < BITMAP_RENDERER_LED_COUNT; ++i) {
				const struct bitmap_physical_led *led =
					&bitmap_renderer_geometry[i];
				int64_t left;
				int64_t right;

				if (led->virtual_row != y || led->d_world < -1 ||
				    led->d_world > 1) {
					continue;
				}
				left = (int64_t)cell_left -
					(int64_t)led->d_world * led_offset_q30;
				right = (int64_t)cell_right -
					 (int64_t)led->d_world * led_offset_q30;
				if (left < 0 || right > WORLD_Q30_ONE || left >= right) {
					continue;
				}
				if (best < 0 || compare_candidate((uint32_t)left,
						(uint32_t)right, led->d_world,
						led->row, led->column, best_left,
						best_right,
						bitmap_renderer_geometry[best].d_world,
						bitmap_renderer_geometry[best].row,
						bitmap_renderer_geometry[best].column,
						previous_d[y])) {
					best = i;
					best_left = (uint32_t)left;
					best_right = (uint32_t)right;
				}
			}
			if (best < 0) {
				plan->diagnostics.clipped_unrenderable++;
				previous_d[y] = INT8_MIN;
				continue;
			}
			selected[y][x].geometry_index = (int8_t)best;
			previous_d[y] = bitmap_renderer_geometry[best].d_world;
			plan->diagnostics.selected_tracks[previous_d[y] + 1]++;
		}
	}
	return plan->diagnostics.clipped_unrenderable == 0U;
}

static uint16_t merge_runs(const struct bitmap9 *bitmap,
			   uint16_t cell_pitch_q15, uint16_t led_offset_q15,
			   uint32_t viewport_origin_q30)
{
	uint16_t count = 0U;
	uint8_t y;
	uint32_t cell_pitch_q30 = (uint32_t)cell_pitch_q15 << 15;
	uint32_t led_offset_q30 = (uint32_t)led_offset_q15 << 15;

	for (y = 0U; y < BITMAP9_HEIGHT; ++y) {
		uint16_t x = 0U;

		while (x < bitmap->width) {
			int8_t geometry_index = selected[y][x].geometry_index;
			uint16_t first;
			uint16_t last;
			int8_t d;

			if (geometry_index < 0) {
				x++;
				continue;
			}
			first = x;
			last = x;
			while (last + 1U < bitmap->width &&
			       selected[y][last + 1U].geometry_index == geometry_index) {
				last++;
			}
			d = bitmap_renderer_geometry[geometry_index].d_world;
			runs[count].left_q30 = (uint32_t)((int64_t)cell_edge_q30(
				viewport_origin_q30, first, cell_pitch_q30) -
				(int64_t)d * led_offset_q30);
			runs[count].right_q30 = (uint32_t)((int64_t)cell_edge_q30(
				viewport_origin_q30, (uint16_t)(last + 1U),
				cell_pitch_q30) -
				(int64_t)d * led_offset_q30);
			runs[count].source_first = (uint16_t)(first * BITMAP9_HEIGHT + y);
			runs[count].source_count = (uint8_t)(last - first + 1U);
			runs[count].physical_index = (uint8_t)geometry_index;
			count++;
			x = (uint16_t)(last + 1U);
		}
	}
	return count;
}

static void refs_to_framebuffer(const uint8_t refs[BITMAP_RENDERER_LED_COUNT],
				uint8_t framebuffer[5])
{
	uint8_t i;

	memset(framebuffer, 0, 5U);
	for (i = 0U; i < BITMAP_RENDERER_LED_COUNT; ++i) {
		if (refs[i] != 0U) {
			framebuffer[bitmap_renderer_geometry[i].row] |=
				(uint8_t)(UINT8_C(1) << bitmap_renderer_geometry[i].column);
		}
	}
}

static uint16_t run_phase(const struct render_run *run, bool reverse, bool leave)
{
	uint32_t position;

	if (!reverse) {
		position = leave ? run->right_q30 : run->left_q30;
	} else {
		position = WORLD_Q30_ONE -
			(leave ? run->left_q30 : run->right_q30);
	}
	return bitmap_renderer_inverse_shm_q30(position);
}

static int compile_direction(uint16_t run_count, bool reverse, uint8_t limit,
			     struct bitmap_direction_plan *direction,
			     struct bitmap_render_plan *plan)
{
	uint8_t refs[BITMAP_RENDERER_LED_COUNT] = { 0 };
	uint8_t previous[5];
	uint16_t phase = 0U;
	uint16_t i;

	for (i = 0U; i < run_count; ++i) {
		if (run_phase(&runs[i], reverse, false) == 0U) {
			refs[runs[i].physical_index]++;
		}
	}
	refs_to_framebuffer(refs, direction->initial_framebuffer);
	memcpy(previous, direction->initial_framebuffer, sizeof(previous));

	while (phase < UINT16_C(32768)) {
		uint16_t next = UINT16_MAX;
		uint16_t source_first = UINT16_MAX;
		uint8_t source_count = 0U;
		uint8_t current[5];

		for (i = 0U; i < run_count; ++i) {
			uint16_t enter = run_phase(&runs[i], reverse, false);
			uint16_t leave = run_phase(&runs[i], reverse, true);

			if (enter > phase && enter < next) {
				next = enter;
			}
			if (leave > phase && leave < next) {
				next = leave;
			}
		}
		if (next == UINT16_MAX) {
			break;
		}
		/* Leaves and enters at one quantized phase are one atomic group. */
		for (i = 0U; i < run_count; ++i) {
			if (run_phase(&runs[i], reverse, true) == next) {
				if (refs[runs[i].physical_index] == 0U) {
					plan->diagnostics.degraded_collisions++;
				} else {
					refs[runs[i].physical_index]--;
				}
				source_first = runs[i].source_first < source_first ?
					runs[i].source_first : source_first;
				source_count++;
			}
		}
		for (i = 0U; i < run_count; ++i) {
			if (run_phase(&runs[i], reverse, false) == next && next != 0U) {
				if (refs[runs[i].physical_index] == UINT8_MAX) {
					plan->diagnostics.degraded_collisions++;
				} else {
					refs[runs[i].physical_index]++;
				}
				source_first = runs[i].source_first < source_first ?
					runs[i].source_first : source_first;
				source_count++;
			}
		}
		refs_to_framebuffer(refs, current);
		if (memcmp(current, previous, sizeof(current)) != 0) {
			struct bitmap_render_transition *transition;

			if (direction->transition_count >= limit) {
				plan->diagnostics.capacity_overflow++;
				return 0;
			}
			transition = &direction->transitions[direction->transition_count++];
			transition->half_phase_q15 = next;
			memcpy(transition->framebuffer, current, sizeof(current));
			transition->flags = (next == UINT16_C(32768)) ? 1U : 0U;
			transition->source_first = source_first;
			transition->source_count = source_count;
			memcpy(previous, current, sizeof(previous));
		}
		phase = next;
	}
	return 1;
}

uint32_t bitmap_renderer_compile(const struct bitmap9 *bitmap,
				 uint16_t projected_pitch_q15,
				 uint8_t transition_limit,
				 struct bitmap_render_plan *plan)
{
	return bitmap_renderer_compile_calibrated(bitmap, projected_pitch_q15,
		projected_pitch_q15, transition_limit, plan);
}

uint32_t bitmap_renderer_compile_calibrated(const struct bitmap9 *bitmap,
					    uint16_t cell_pitch_q15,
					    uint16_t led_offset_q15,
					    uint8_t transition_limit,
					    struct bitmap_render_plan *plan)
{
	uint16_t x;
	uint16_t run_count;
	uint32_t scale_q30;
	uint32_t viewport_origin_q30;
	uint64_t viewport_width_q30;

	if (plan == NULL) {
		return BITMAP_RENDER_INVALID_ARGUMENT;
	}
	memset(plan, 0, sizeof(*plan));
	if (bitmap == NULL || bitmap->columns == NULL) {
		plan->status = BITMAP_RENDER_INVALID_ARGUMENT;
		return plan->status;
	}
	plan->width = bitmap->width;
	plan->projected_pitch_q15 = cell_pitch_q15;
	plan->led_offset_q15 = led_offset_q15;
	if (bitmap->width == 0U || bitmap->width > BITMAP_RENDERER_MAX_WIDTH) {
		plan->status |= BITMAP_RENDER_INVALID_WIDTH;
	}
	if (cell_pitch_q15 == 0U || cell_pitch_q15 >= UINT16_C(32768) ||
	    led_offset_q15 == 0U || led_offset_q15 >= UINT16_C(32768)) {
		plan->status |= BITMAP_RENDER_INVALID_SCALE;
	}
	if (transition_limit == 0U || transition_limit > BITMAP_RENDERER_MAX_TRANSITIONS) {
		plan->status |= BITMAP_RENDER_INVALID_ARGUMENT;
	}
	if (plan->status != BITMAP_RENDER_OK) {
		return plan->status;
	}
	scale_q30 = (uint32_t)cell_pitch_q15 << 15;
	viewport_width_q30 = (uint64_t)bitmap->width * scale_q30;
	if (viewport_width_q30 > WORLD_Q30_ONE) {
		plan->status |= BITMAP_RENDER_VIEWPORT_NOT_FIT;
		return plan->status;
	}
	viewport_origin_q30 = divide_round_half_up(
		WORLD_Q30_ONE - viewport_width_q30, 2U);
	for (x = 0U; x < bitmap->width; ++x) {
		if ((bitmap->columns[x] & (uint16_t)~BITMAP9_VALID_MASK) != 0U) {
			plan->status |= BITMAP_RENDER_RESERVED_BITS;
		}
	}
	if (plan->status != BITMAP_RENDER_OK) {
		return plan->status;
	}
	if (!select_cells(bitmap, cell_pitch_q15, led_offset_q15,
			  viewport_origin_q30, plan)) {
		plan->status |= BITMAP_RENDER_CLIPPED_UNRENDERABLE;
	}
	run_count = merge_runs(bitmap, cell_pitch_q15, led_offset_q15,
			       viewport_origin_q30);
	plan->diagnostics.merged_runs = run_count;
	if (!compile_direction(run_count, false, transition_limit, &plan->forward,
			       plan) ||
	    !compile_direction(run_count, true, transition_limit, &plan->reverse,
			       plan)) {
		plan->status |= BITMAP_RENDER_CAPACITY_OVERFLOW;
	}
	if (plan->diagnostics.degraded_collisions != 0U) {
		plan->status |= BITMAP_RENDER_DEGRADED_COLLISION;
	}
	return plan->status;
}
