#include "bitmap_patterns.h"

#include <zephyr/sys/util.h>

static const uint16_t single_center_pixel_columns[M5BMP1_PATTERN_WIDTH] = {
	[16] = UINT16_C(0x010),
};

static const uint16_t center_vertical_stripe_columns[M5BMP1_PATTERN_WIDTH] = {
	[16] = BITMAP9_VALID_MASK,
};

static const uint16_t center_vertical_stripe_x15_columns[M5BMP1_PATTERN_WIDTH] = {
	[15] = BITMAP9_VALID_MASK,
};

static const uint16_t vertical_stripe_x12_columns[M5BMP1_PATTERN_WIDTH] = {
	[12] = BITMAP9_VALID_MASK,
};

static const uint16_t vertical_stripe_x19_columns[M5BMP1_PATTERN_WIDTH] = {
	[19] = BITMAP9_VALID_MASK,
};

static const uint16_t repeated_vertical_stripes_columns[M5BMP1_PATTERN_WIDTH] = {
	[0] = BITMAP9_VALID_MASK,
	[4] = BITMAP9_VALID_MASK,
	[8] = BITMAP9_VALID_MASK,
	[12] = BITMAP9_VALID_MASK,
	[16] = BITMAP9_VALID_MASK,
	[20] = BITMAP9_VALID_MASK,
	[24] = BITMAP9_VALID_MASK,
	[28] = BITMAP9_VALID_MASK,
};

static const uint16_t wide4_vertical_stripes_columns[M5BMP1_PATTERN_WIDTH] = {
	[4] = BITMAP9_VALID_MASK,
	[12] = BITMAP9_VALID_MASK,
	[20] = BITMAP9_VALID_MASK,
	[28] = BITMAP9_VALID_MASK,
};

static const uint16_t frame_9x32_columns[M5BMP1_PATTERN_WIDTH] = {
	BITMAP9_VALID_MASK,
	BIT(0) | BIT(8), BIT(0) | BIT(8), BIT(0) | BIT(8),
	BIT(0) | BIT(8), BIT(0) | BIT(8), BIT(0) | BIT(8),
	BIT(0) | BIT(8), BIT(0) | BIT(8), BIT(0) | BIT(8),
	BIT(0) | BIT(8), BIT(0) | BIT(8), BIT(0) | BIT(8),
	BIT(0) | BIT(8), BIT(0) | BIT(8), BIT(0) | BIT(8),
	BIT(0) | BIT(8), BIT(0) | BIT(8), BIT(0) | BIT(8),
	BIT(0) | BIT(8), BIT(0) | BIT(8), BIT(0) | BIT(8),
	BIT(0) | BIT(8), BIT(0) | BIT(8), BIT(0) | BIT(8),
	BIT(0) | BIT(8), BIT(0) | BIT(8), BIT(0) | BIT(8),
	BIT(0) | BIT(8), BIT(0) | BIT(8), BIT(0) | BIT(8),
	BITMAP9_VALID_MASK,
};

static const uint16_t x_9x32_columns[M5BMP1_PATTERN_WIDTH] = {
	BIT(0) | BIT(8), BIT(0) | BIT(8),
	BIT(1) | BIT(7), BIT(1) | BIT(7), BIT(1) | BIT(7), BIT(1) | BIT(7),
	BIT(2) | BIT(6), BIT(2) | BIT(6), BIT(2) | BIT(6), BIT(2) | BIT(6),
	BIT(3) | BIT(5), BIT(3) | BIT(5), BIT(3) | BIT(5), BIT(3) | BIT(5),
	BIT(4), BIT(4), BIT(4), BIT(4),
	BIT(3) | BIT(5), BIT(3) | BIT(5), BIT(3) | BIT(5), BIT(3) | BIT(5),
	BIT(2) | BIT(6), BIT(2) | BIT(6), BIT(2) | BIT(6), BIT(2) | BIT(6),
	BIT(1) | BIT(7), BIT(1) | BIT(7), BIT(1) | BIT(7), BIT(1) | BIT(7),
	BIT(0) | BIT(8), BIT(0) | BIT(8),
};

static const uint16_t frame_9x9_columns[9] = {
	BITMAP9_VALID_MASK,
	BIT(0) | BIT(8), BIT(0) | BIT(8), BIT(0) | BIT(8),
	BIT(0) | BIT(8), BIT(0) | BIT(8), BIT(0) | BIT(8),
	BIT(0) | BIT(8),
	BITMAP9_VALID_MASK,
};

static const uint16_t frame_9x8_columns[8] = {
	BITMAP9_VALID_MASK,
	BIT(0) | BIT(8), BIT(0) | BIT(8), BIT(0) | BIT(8),
	BIT(0) | BIT(8), BIT(0) | BIT(8), BIT(0) | BIT(8),
	BITMAP9_VALID_MASK,
};

static const uint16_t frame_9x16_columns[16] = {
	BITMAP9_VALID_MASK,
	BIT(0) | BIT(8), BIT(0) | BIT(8), BIT(0) | BIT(8),
	BIT(0) | BIT(8), BIT(0) | BIT(8), BIT(0) | BIT(8),
	BIT(0) | BIT(8), BIT(0) | BIT(8), BIT(0) | BIT(8),
	BIT(0) | BIT(8), BIT(0) | BIT(8), BIT(0) | BIT(8),
	BIT(0) | BIT(8), BIT(0) | BIT(8),
	BITMAP9_VALID_MASK,
};

/*
 * #.......#
 * #.......#
 * #.......#
 * #########
 * #.......#
 * #.......#
 * #.......#
 * #.......#
 * #.......#
 */
static const uint16_t glyph_h_9x9_columns[9] = {
	BITMAP9_VALID_MASK, BIT(3), BIT(3), BIT(3), BIT(3),
	BIT(3), BIT(3), BIT(3), BITMAP9_VALID_MASK,
};

/*
 * .##...##.
 * ####.####
 * #########
 * .#######.
 * ..#####..
 * ...###...
 * ....#....
 * .........
 * .........
 */
static const uint16_t heart_9x9_columns[9] = {
	BIT(1) | BIT(2),
	BIT(0) | BIT(1) | BIT(2) | BIT(3),
	BIT(0) | BIT(1) | BIT(2) | BIT(3) | BIT(4),
	BIT(1) | BIT(2) | BIT(3) | BIT(4) | BIT(5),
	BIT(2) | BIT(3) | BIT(4) | BIT(5) | BIT(6),
	BIT(1) | BIT(2) | BIT(3) | BIT(4) | BIT(5),
	BIT(0) | BIT(1) | BIT(2) | BIT(3) | BIT(4),
	BIT(0) | BIT(1) | BIT(2) | BIT(3),
	BIT(1) | BIT(2),
};

/*
 * ..#####..
 * .#.....#.
 * #.......#
 * #.#...#.#
 * #.......#
 * #.#...#.#
 * #..###..#
 * .#.....#.
 * ..#####..
 */
static const uint16_t smile_9x9_columns[9] = {
	BIT(2) | BIT(3) | BIT(4) | BIT(5) | BIT(6),
	BIT(1) | BIT(7),
	BIT(0) | BIT(3) | BIT(5) | BIT(8),
	BIT(0) | BIT(6) | BIT(8),
	BIT(0) | BIT(6) | BIT(8),
	BIT(0) | BIT(6) | BIT(8),
	BIT(0) | BIT(3) | BIT(5) | BIT(8),
	BIT(1) | BIT(7),
	BIT(2) | BIT(3) | BIT(4) | BIT(5) | BIT(6),
};

/*
 * ..#####..
 * .#.....#.
 * #..#.#..#
 * #.......#
 * #..###..#
 * #.#...#.#
 * #.#...#.#
 * .#.###.#.
 * ..#####..
 */
static const uint16_t face_surprise_9x9_columns[9] = {
	BIT(2) | BIT(3) | BIT(4) | BIT(5) | BIT(6),
	BIT(1) | BIT(7),
	BIT(0) | BIT(5) | BIT(6) | BIT(8),
	BIT(0) | BIT(2) | BIT(4) | BIT(7) | BIT(8),
	BIT(0) | BIT(4) | BIT(7) | BIT(8),
	BIT(0) | BIT(2) | BIT(4) | BIT(7) | BIT(8),
	BIT(0) | BIT(5) | BIT(6) | BIT(8),
	BIT(1) | BIT(7),
	BIT(2) | BIT(3) | BIT(4) | BIT(5) | BIT(6),
};

/*
 * ..#####..
 * .#.....#.
 * #.......#
 * #.#...#.#
 * #.......#
 * #.#####.#
 * #.#...#.#
 * .#.###.#.
 * ..#####..
 */
static const uint16_t face_big_smile_9x9_columns[9] = {
	BIT(2) | BIT(3) | BIT(4) | BIT(5) | BIT(6),
	BIT(1) | BIT(7),
	BIT(0) | BIT(3) | BIT(5) | BIT(6) | BIT(8),
	BIT(0) | BIT(5) | BIT(7) | BIT(8),
	BIT(0) | BIT(5) | BIT(7) | BIT(8),
	BIT(0) | BIT(5) | BIT(7) | BIT(8),
	BIT(0) | BIT(3) | BIT(5) | BIT(6) | BIT(8),
	BIT(1) | BIT(7),
	BIT(2) | BIT(3) | BIT(4) | BIT(5) | BIT(6),
};

/*
 * ..#####..
 * .#.....#.
 * #.......#
 * #.##.##.#
 * #.......#
 * #.......#
 * #.#####.#
 * .#.....#.
 * ..#####..
 */
static const uint16_t face_closed_eyes_neutral_9x9_columns[9] = {
	BIT(2) | BIT(3) | BIT(4) | BIT(5) | BIT(6),
	BIT(1) | BIT(7),
	BIT(0) | BIT(3) | BIT(6) | BIT(8),
	BIT(0) | BIT(3) | BIT(6) | BIT(8),
	BIT(0) | BIT(6) | BIT(8),
	BIT(0) | BIT(3) | BIT(6) | BIT(8),
	BIT(0) | BIT(3) | BIT(6) | BIT(8),
	BIT(1) | BIT(7),
	BIT(2) | BIT(3) | BIT(4) | BIT(5) | BIT(6),
};

/*
 * ....#....
 * .....#...
 * ......#..
 * #######..
 * #########
 * #######..
 * ......#..
 * .....#...
 * ....#....
 */
static const uint16_t arrow_9x9_columns[9] = {
	BIT(3) | BIT(4) | BIT(5), BIT(3) | BIT(4) | BIT(5),
	BIT(3) | BIT(4) | BIT(5), BIT(3) | BIT(4) | BIT(5),
	BIT(0) | BIT(3) | BIT(4) | BIT(5) | BIT(8),
	BIT(1) | BIT(3) | BIT(4) | BIT(5) | BIT(7),
	BIT(2) | BIT(3) | BIT(4) | BIT(5) | BIT(6),
	BIT(4), BIT(4),
};

/*
 * .........
 * .........
 * .##......
 * #..#.....
 * ....#....
 * .....#..#
 * ......##.
 * .........
 * .........
 */
static const uint16_t wave_9x9_columns[9] = {
	BIT(3), BIT(2), BIT(2), BIT(3), BIT(4),
	BIT(5), BIT(6), BIT(6), BIT(5),
};

/*
 * ....#....
 * ...#.#...
 * ..#...#..
 * .#.....#.
 * #.......#
 * .#.....#.
 * ..#...#..
 * ...#.#...
 * ....#....
 */
static const uint16_t diamond_9x9_columns[9] = {
	BIT(4), BIT(3) | BIT(5), BIT(2) | BIT(6),
	BIT(1) | BIT(7), BIT(0) | BIT(8), BIT(1) | BIT(7),
	BIT(2) | BIT(6), BIT(3) | BIT(5), BIT(4),
};

/*
 * ....#....
 * .#######.
 * #########
 * ##.###.##
 * ####.####
 * #.#####.#
 * ##.....##
 * .#######.
 * ..#####..
 */
static const uint16_t pumpkin_9x9_columns[9] = {
	UINT16_C(0x07c), UINT16_C(0x0de), UINT16_C(0x1b6),
	UINT16_C(0x1be), UINT16_C(0x1af), UINT16_C(0x1be),
	UINT16_C(0x1b6), UINT16_C(0x0de), UINT16_C(0x07c),
};

BUILD_ASSERT(ARRAY_SIZE(pumpkin_9x9_columns) == 9U);

/*
 * ...#........#...
 * ..###......###..
 * .#####....#####.
 * ................
 * ................
 * ................
 * ###...####...###
 * ################
 * ..####....####..
 */
static const uint16_t pumpkin_face16_v3_columns[16] = {
	UINT16_C(0x0c0), UINT16_C(0x0c4), UINT16_C(0x1c6), UINT16_C(0x187),
	UINT16_C(0x186), UINT16_C(0x184), UINT16_C(0x0c0), UINT16_C(0x0c0),
	UINT16_C(0x0c0), UINT16_C(0x0c0), UINT16_C(0x184), UINT16_C(0x186),
	UINT16_C(0x187), UINT16_C(0x1c6), UINT16_C(0x0c4), UINT16_C(0x0c0),
};

BUILD_ASSERT(ARRAY_SIZE(pumpkin_face16_v3_columns) == 16U);

/*
 * .......##.......
 * ..############..
 * .#............#.
 * #....#....#....#
 * #...###..###...#
 * #..............#
 * #..##..##..##..#
 * .#...##..##...#.
 * ..############..
 */
static const uint16_t pumpkin_outline16_stem_v5_columns[16] = {
	UINT16_C(0x078), UINT16_C(0x084), UINT16_C(0x102), UINT16_C(0x142),
	UINT16_C(0x152), UINT16_C(0x19a), UINT16_C(0x192), UINT16_C(0x143),
	UINT16_C(0x143), UINT16_C(0x192), UINT16_C(0x19a), UINT16_C(0x152),
	UINT16_C(0x142), UINT16_C(0x102), UINT16_C(0x084), UINT16_C(0x078),
};

BUILD_ASSERT(ARRAY_SIZE(pumpkin_outline16_stem_v5_columns) == 16U);

/*
 * ..#..........#..
 * .#.#..#..#..#.#.
 * #...##.##.##...#
 * #....##..##....#
 * #..............#
 * #..............#
 * #.###..##..###.#
 * .#...#.##.#...#.
 * ..#...#..#...#..
 */
static const uint16_t bat16_v1_columns[16] = {
	UINT16_C(0x07c), UINT16_C(0x082), UINT16_C(0x141), UINT16_C(0x042),
	UINT16_C(0x044), UINT16_C(0x08c), UINT16_C(0x10a), UINT16_C(0x0c4),
	UINT16_C(0x0c4), UINT16_C(0x10a), UINT16_C(0x08c), UINT16_C(0x044),
	UINT16_C(0x042), UINT16_C(0x141), UINT16_C(0x082), UINT16_C(0x07c),
};

BUILD_ASSERT(ARRAY_SIZE(bat16_v1_columns) == 16U);

/*
 * ..#..........#..
 * .#.#..#..#..#.#.
 * #...##.##.##...#
 * #....##..##....#
 * #......##......#
 * #......##......#
 * #.###..##..###.#
 * .#...#.##.#...#.
 * ..#...#..#...#..
 */
static const uint16_t bat16_v2_columns[16] = {
	UINT16_C(0x07c), UINT16_C(0x082), UINT16_C(0x141), UINT16_C(0x042),
	UINT16_C(0x044), UINT16_C(0x08c), UINT16_C(0x10a), UINT16_C(0x0f4),
	UINT16_C(0x0f4), UINT16_C(0x10a), UINT16_C(0x08c), UINT16_C(0x044),
	UINT16_C(0x042), UINT16_C(0x141), UINT16_C(0x082), UINT16_C(0x07c),
};

BUILD_ASSERT(ARRAY_SIZE(bat16_v2_columns) == 16U);

const struct bitmap9 m5bmp1_pattern_single_center_pixel = {
	.width = M5BMP1_PATTERN_WIDTH,
	.columns = single_center_pixel_columns,
};

const struct bitmap9 m5bmp1_pattern_center_vertical_stripe = {
	.width = M5BMP1_PATTERN_WIDTH,
	.columns = center_vertical_stripe_columns,
};

const struct bitmap9 m5bmp2_pattern_center_vertical_stripe_x15 = {
	.width = M5BMP1_PATTERN_WIDTH,
	.columns = center_vertical_stripe_x15_columns,
};

const struct bitmap9 m5bmp2_pattern_vertical_stripe_x12 = {
	.width = M5BMP1_PATTERN_WIDTH,
	.columns = vertical_stripe_x12_columns,
};

const struct bitmap9 m5bmp2_pattern_vertical_stripe_x19 = {
	.width = M5BMP1_PATTERN_WIDTH,
	.columns = vertical_stripe_x19_columns,
};

const struct bitmap9 m5bmp1_pattern_repeated_vertical_stripes = {
	.width = M5BMP1_PATTERN_WIDTH,
	.columns = repeated_vertical_stripes_columns,
};

const struct bitmap9 m5bmp2_pattern_wide4_vertical_stripes = {
	.width = M5BMP1_PATTERN_WIDTH,
	.columns = wide4_vertical_stripes_columns,
};

const struct bitmap9 m5bmp4_pattern_frame_9x32 = {
	.width = M5BMP1_PATTERN_WIDTH,
	.columns = frame_9x32_columns,
};

const struct bitmap9 m5bmp4_pattern_x_9x32 = {
	.width = M5BMP1_PATTERN_WIDTH,
	.columns = x_9x32_columns,
};

const struct bitmap9 m5vis_pattern_frame_9x9 = {
	.width = 9U,
	.columns = frame_9x9_columns,
};

const struct bitmap9 m5vis_pattern_frame_9x8 = {
	.width = 8U,
	.columns = frame_9x8_columns,
};

const struct bitmap9 m5vis_pattern_frame_9x16 = {
	.width = 16U,
	.columns = frame_9x16_columns,
};

const struct bitmap9 m5bmp5_pattern_glyph_h = {
	.width = 9U,
	.columns = glyph_h_9x9_columns,
};

const struct bitmap9 m5bmp5_pattern_heart = {
	.width = 9U,
	.columns = heart_9x9_columns,
};

const struct bitmap9 m5bmp5_pattern_smile = {
	.width = 9U,
	.columns = smile_9x9_columns,
};

const struct bitmap9 m6anim1_face_surprise = {
	.width = 9U,
	.columns = face_surprise_9x9_columns,
};

const struct bitmap9 m6anim1_face_big_smile = {
	.width = 9U,
	.columns = face_big_smile_9x9_columns,
};

const struct bitmap9 m6anim1_face_closed_eyes_neutral = {
	.width = 9U,
	.columns = face_closed_eyes_neutral_9x9_columns,
};

const struct bitmap9 m5bmp5_pattern_arrow = {
	.width = 9U,
	.columns = arrow_9x9_columns,
};

const struct bitmap9 m5bmp5_pattern_wave = {
	.width = 9U,
	.columns = wave_9x9_columns,
};

const struct bitmap9 m5bmp5_pattern_diamond = {
	.width = 9U,
	.columns = diamond_9x9_columns,
};

const struct bitmap9 m6anim1_pattern_pumpkin = {
	.width = 9U,
	.columns = pumpkin_9x9_columns,
};

const struct bitmap9 m6anim1_pattern_pumpkin_face16_v3 = {
	.width = 16U,
	.columns = pumpkin_face16_v3_columns,
};

const struct bitmap9 m6anim1_pattern_pumpkin_outline16_stem_v5 = {
	.width = 16U,
	.columns = pumpkin_outline16_stem_v5_columns,
};

const struct bitmap9 m6anim1_pattern_bat16_v1 = {
	.width = 16U,
	.columns = bat16_v1_columns,
};

const struct bitmap9 m6anim1_pattern_bat16_v2 = {
	.width = 16U,
	.columns = bat16_v2_columns,
};
