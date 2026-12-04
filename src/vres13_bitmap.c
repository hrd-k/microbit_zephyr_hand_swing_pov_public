#include "vres13_bitmap.h"

#include <string.h>

static const uint16_t inverse_lut[129] = {
	0,1846,2614,3206,3707,4150,4553,4924,5271,5599,5909,6207,
	6492,6766,7031,7289,7538,7782,8019,8251,8477,8700,8918,9132,
	9342,9549,9753,9954,10153,10349,10542,10733,10923,11110,11295,
	11479,11661,11841,12020,12198,12375,12550,12724,12897,13069,
	13240,13410,13580,13748,13916,14084,14250,14417,14582,14748,
	14912,15077,15241,15405,15568,15732,15895,16058,16221,16384,
	16547,16710,16873,17036,17200,17363,17527,17691,17856,18020,
	18186,18351,18518,18684,18852,19020,19188,19358,19528,19699,
	19871,20044,20218,20393,20570,20748,20927,21107,21289,21473,
	21658,21845,22035,22226,22419,22615,22814,23015,23219,23426,
	23636,23850,24068,24291,24517,24749,24986,25230,25479,25737,
	26002,26276,26561,26859,27169,27497,27844,28215,28618,29061,
	29562,30154,30922,32768
};

const struct vres13_geometry vres13_default_geometry = {
	VRES13_PITCH_Q30, VRES13_ORIGIN_Q30, 0U,
	{{0,0,4,2}, {1,0,3,0}, {2,0,2,-2}, {3,1,3,1}, {4,1,2,-1},
	 {5,2,3,2}, {6,2,2,0}, {7,2,1,-2}, {8,3,2,1}, {9,3,1,-1},
	 {10,4,2,2}, {11,4,1,0}, {12,4,0,-2}}
};

uint16_t vres13_inverse_shm_q15(uint32_t p)
{
	const uint32_t step = VRES13_Q30_ONE / 128U;
	uint32_t index, remainder, low, delta;
	if (p >= VRES13_Q30_ONE) return UINT16_C(32768);
	index = p / step; remainder = p % step; low = inverse_lut[index];
	delta = (uint32_t)inverse_lut[index + 1U] - low;
	return (uint16_t)(low + ((uint64_t)delta * remainder + step / 2U) / step);
}

static bool geometry_valid(const struct vres13_geometry *g)
{
	uint32_t used = 0U;
	uint64_t width;
	if (g == NULL || g->pitch_q30 == 0U) return false;
	width = (uint64_t)g->pitch_q30 * VRES13_WIDTH;
	if (width > VRES13_Q30_ONE || (uint64_t)g->origin_q30 + width > VRES13_Q30_ONE) return false;
	for (uint8_t i = 0U; i < VRES13_HEIGHT; ++i) {
		const struct vres13_led *l = &g->leds[i];
		uint8_t index;
		if (l->virtual_row != i || l->physical_row >= 5U || l->physical_column >= 5U ||
		    l->x_class < -2 || l->x_class > 2 ||
		    (int)l->virtual_row != 4 + 2 * (int)l->physical_row - (int)l->physical_column ||
		    (int)l->x_class != (int)l->physical_row + 2 * (int)l->physical_column - 6) return false;
		index = (uint8_t)(l->physical_row * 5U + l->physical_column);
		if ((used & (UINT32_C(1) << index)) != 0U) return false;
		used |= UINT32_C(1) << index;
	}
	return true;
}

static enum vres13_status add_boundary(struct vres13_compile_workspace *w,
		uint8_t *count, uint16_t phase, uint16_t bit, bool on)
{
	uint8_t i;
	for (i = 0U; i < *count && w->boundaries[i].phase != phase; ++i) {}
	if (i == *count) {
		if (*count >= VRES13_EVENT_CAPACITY) return VRES13_ERR_CAPACITY;
		w->boundaries[i].phase = phase; w->boundaries[i].off_mask = 0U;
		w->boundaries[i].on_mask = 0U; ++*count;
	}
	if (((uint16_t)(w->boundaries[i].off_mask | w->boundaries[i].on_mask) & bit) != 0U)
		return VRES13_ERR_COLLISION;
	if (on) w->boundaries[i].on_mask |= bit; else w->boundaries[i].off_mask |= bit;
	return VRES13_OK;
}

static void sort_boundaries(struct vres13_boundary *b, uint8_t count)
{
	for (uint8_t i = 1U; i < count; ++i) {
		struct vres13_boundary v = b[i]; uint8_t j = i;
		while (j > 0U && b[j - 1U].phase > v.phase) { b[j] = b[j - 1U]; --j; }
		b[j] = v;
	}
}

static enum vres13_status compile_direction(const struct vres13_bitmap *bitmap,
		const struct vres13_geometry *g, bool reverse,
		struct vres13_compile_workspace *w, struct vres13_direction_plan *out)
{
	uint8_t count = 0U;
	memset(w->boundaries, 0, sizeof(w->boundaries));
	memset(out, 0, sizeof(*out));
	for (uint8_t y = 0U; y < VRES13_HEIGHT; ++y) {
		uint8_t x = 0U;
		while (x < VRES13_WIDTH) {
			uint8_t end; int64_t offset, left, right; uint16_t enter, leave, bit;
			while (x < VRES13_WIDTH && (bitmap->columns[x] & (UINT16_C(1) << y)) == 0U) ++x;
			if (x == VRES13_WIDTH) break;
			end = x;
			while (end + 1U < VRES13_WIDTH && (bitmap->columns[end + 1U] & (UINT16_C(1) << y)) != 0U) ++end;
			offset = (int64_t)g->leds[y].x_class * (int64_t)g->gain_q30;
			left = (int64_t)g->origin_q30 + (int64_t)x * g->pitch_q30 - offset;
			right = (int64_t)g->origin_q30 + (int64_t)(end + 1U) * g->pitch_q30 - offset;
			if (left < 0 || right > (int64_t)VRES13_Q30_ONE || left >= right) return VRES13_ERR_CLIPPING;
			if (!reverse) { enter = vres13_inverse_shm_q15((uint32_t)left); leave = vres13_inverse_shm_q15((uint32_t)right); }
			else { enter = vres13_inverse_shm_q15(VRES13_Q30_ONE - (uint32_t)right); leave = vres13_inverse_shm_q15(VRES13_Q30_ONE - (uint32_t)left); }
			if (enter >= leave) return VRES13_ERR_ZERO_DWELL;
			bit = (uint16_t)(UINT16_C(1) << y);
			{ enum vres13_status s = add_boundary(w, &count, enter, bit, true); if (s != VRES13_OK) return s; }
			{ enum vres13_status s = add_boundary(w, &count, leave, bit, false); if (s != VRES13_OK) return s; }
			x = (uint8_t)(end + 1U);
		}
	}
	sort_boundaries(w->boundaries, count);
	{ uint16_t state = out->initial_channels;
		for (uint8_t i = 0U; i < count; ++i) {
			const struct vres13_boundary *b = &w->boundaries[i];
			if ((b->off_mask & b->on_mask) != 0U || (state & b->on_mask) != 0U ||
			    (state & b->off_mask) != b->off_mask) return VRES13_ERR_COLLISION;
			state &= (uint16_t)~b->off_mask; state |= b->on_mask;
			if (out->event_count == VRES13_EVENT_CAPACITY) return VRES13_ERR_CAPACITY;
			out->events[out->event_count].half_phase_q15 = b->phase;
			out->events[out->event_count].active_channels = state;
			++out->event_count;
		}
		if (state != 0U) return VRES13_ERR_PLAN;
	}
	return VRES13_OK;
}

bool vres13_plan_valid(const struct vres13_plan *p)
{
	if (p == NULL || p->valid != 1U || p->forward.event_count > VRES13_EVENT_CAPACITY ||
	    p->reverse.event_count > VRES13_EVENT_CAPACITY || p->forward.initial_channels != 0U ||
	    p->reverse.initial_channels != 0U) return false;
	for (uint8_t d = 0U; d < 2U; ++d) {
		const struct vres13_direction_plan *q = d ? &p->reverse : &p->forward;
		uint16_t previous = 0U;
		for (uint8_t i = 0U; i < q->event_count; ++i) {
			if ((q->events[i].active_channels & (uint16_t)~VRES13_VALID_MASK) != 0U ||
			    (i != 0U && q->events[i].half_phase_q15 <= previous)) return false;
			previous = q->events[i].half_phase_q15;
		}
		if (q->event_count != 0U && q->events[q->event_count - 1U].active_channels != 0U) return false;
	}
	return true;
}

enum vres13_status vres13_compile(const struct vres13_bitmap *b,
		const struct vres13_geometry *g, uint32_t cg, uint32_t gg,
		struct vres13_compile_workspace *w, struct vres13_plan *destination)
{
	enum vres13_status s;
	if (b == NULL || b->columns == NULL || g == NULL || w == NULL || destination == NULL ||
	    w == (const void *)destination) return VRES13_ERR_ARGUMENT;
	if (b->width != VRES13_WIDTH || b->height != VRES13_HEIGHT) return VRES13_ERR_DIMENSIONS;
	for (uint8_t x = 0U; x < VRES13_WIDTH; ++x)
		if ((b->columns[x] & (uint16_t)~VRES13_VALID_MASK) != 0U) return VRES13_ERR_RESERVED_BITS;
	if (!geometry_valid(g)) return VRES13_ERR_GEOMETRY;
	memset(&w->candidate, 0, sizeof(w->candidate));
	s = compile_direction(b, g, false, w, &w->candidate.forward); if (s != VRES13_OK) return s;
	s = compile_direction(b, g, true, w, &w->candidate.reverse); if (s != VRES13_OK) return s;
	w->candidate.content_generation = cg; w->candidate.geometry_generation = gg; w->candidate.valid = 1U;
	if (!vres13_plan_valid(&w->candidate)) return VRES13_ERR_PLAN;
	*destination = w->candidate;
	return VRES13_OK;
}

uint16_t vres13_channels_at(const struct vres13_direction_plan *d, uint16_t phase)
{
	uint8_t lo = 0U, hi;
	uint16_t state;
	if (d == NULL || d->event_count > VRES13_EVENT_CAPACITY) return 0U;
	hi = d->event_count; state = d->initial_channels;
	while (lo < hi) { uint8_t mid = (uint8_t)(lo + (uint8_t)(hi - lo) / 2U);
		if (d->events[mid].half_phase_q15 <= phase) lo = (uint8_t)(mid + 1U); else hi = mid; }
	if (lo != 0U) state = d->events[lo - 1U].active_channels;
	return (uint16_t)(state & VRES13_VALID_MASK);
}

bool vres13_lookup_q16(const struct vres13_plan *p, uint16_t phase, uint16_t offset, uint16_t *channels)
{
	if (channels == NULL) return false;
	*channels = 0U;
	if (!vres13_plan_valid(p)) return false;
	return vres13_lookup_q16_verified(p, phase, offset, channels);
}

bool vres13_lookup_q16_verified(const struct vres13_plan *p, uint16_t phase,
		uint16_t offset, uint16_t *channels)
{
	uint16_t shifted, local; bool reverse;
	if (channels == NULL) return false;
	*channels = 0U;
	if (p == NULL || p->valid != 1U ||
	    p->forward.event_count > VRES13_EVENT_CAPACITY ||
	    p->reverse.event_count > VRES13_EVENT_CAPACITY) return false;
	shifted = (uint16_t)(phase + offset); reverse = shifted >= UINT16_C(32768);
	local = reverse ? (uint16_t)(shifted - UINT16_C(32768)) : shifted;
	*channels = vres13_channels_at(reverse ? &p->reverse : &p->forward, local);
	return true;
}

void vres13_channels_to_frame(uint16_t channels, uint8_t frame[5])
{
	if (frame == NULL) return;
	memset(frame, 0, 5U);
	for (uint8_t i = 0U; i < VRES13_HEIGHT; ++i)
		if ((channels & (UINT16_C(1) << i)) != 0U)
			frame[vres13_default_geometry.leds[i].physical_row] |=
				(uint8_t)(1U << vres13_default_geometry.leds[i].physical_column);
}

bool vres13_plan_eligible(const struct vres13_plan *p, bool sync, bool pending, uint32_t cg, uint32_t gg)
{
	return sync && !pending && vres13_plan_valid(p) && p->content_generation == cg &&
		p->geometry_generation == gg;
}
