/* Headless check: water has depth. A column is measured through the body, so a
 * body on top of deep water still sees the whole column; shallow water is
 * waded, deep water is swum, and the move speed follows. */
#include "water.h"

#include <stdio.h>
#include <string.h>

static int checks = 0;
static int failures = 0;

static void expect(int ok, const char *what) {
    ++checks;
    if (!ok) {
        ++failures;
        printf("FAIL: %s\n", what);
    }
}

/* One 3x3 ground plan, y 0..31. */
#define GRID_Y 32
static BlockId grid[3][GRID_Y][3];

static void grid_clear(void) {
    for (int x = 0; x < 3; ++x) {
        for (int y = 0; y < GRID_Y; ++y) {
            for (int z = 0; z < 3; ++z) {
                grid[x][y][z] = BG_AIR;
            }
        }
    }
}

static BlockId grid_at(void *user, int x, int y, int z) {
    (void)user;
    if (x < 0 || x > 2 || z < 0 || z > 2 || y < 0 || y > GRID_Y - 1) {
        return BG_AIR;
    }
    return grid[x][y][z];
}

/* Stone up to and including `floor_top`, water from the next block up to
 * `surface`. */
static void grid_sea(int floor_top, int surface) {
    for (int x = 0; x < 3; ++x) {
        for (int z = 0; z < 3; ++z) {
            for (int y = 0; y <= floor_top; ++y) {
                grid[x][y][z] = BG_STONE;
            }
            for (int y = floor_top + 1; y <= surface; ++y) {
                grid[x][y][z] = BG_WATER;
            }
        }
    }
}

static int column(int x, int y, int z, int max_depth) {
    return bg_water_column(grid_at, NULL, x, y, z, max_depth);
}

int main(void) {
    grid_clear();

    /* --- a dry cell has no water in its column --- */
    grid_sea(10, 10); /* no water at all */
    expect(column(1, 11, 1, 96) == 0, "air has no water in its column");
    expect(column(1, 10, 1, 96) == 0, "stone has no water in its column");

    /* --- a one-block puddle is measured as one --- */
    grid_clear();
    grid_sea(10, 11);
    expect(column(1, 11, 1, 96) == 1, "a puddle is one block deep");
    expect(bg_water_kind(column(1, 11, 1, 96)) == BG_WATER_WADE,
           "a puddle is waded, not swum");

    /* --- the whole column counts around the body --- */
    grid_clear();
    grid_sea(10, 16); /* six blocks of water, 11..16 */
    expect(column(1, 14, 1, 96) == 6, "mid-water measures up to the surface and down to the bed");
    expect(column(1, 11, 1, 96) == 6, "the bed measures the same column");
    expect(column(1, 16, 1, 96) == 6,
           "a body on the surface still measures the water under it");
    expect(bg_water_kind(column(1, 16, 1, 96)) == BG_WATER_SWIM,
           "surface water over a deep column is swum, not waded");

    /* --- the measurement is capped, the kind is not --- */
    expect(column(1, 14, 1, 3) == 3, "the measurement stops at its cap");
    expect(bg_water_kind(3) == BG_WATER_SWIM, "the cap still reaches deep water");

    /* --- the wade/swim boundary --- */
    expect(bg_water_kind(0) == BG_WATER_DRY, "no water is dry");
    expect(bg_water_kind(-4) == BG_WATER_DRY, "a negative depth is dry");
    expect(bg_water_kind(1) == BG_WATER_WADE, "one block is waded");
    expect(bg_water_kind(BG_WATER_SWIM_DEPTH - 1) == BG_WATER_WADE,
           "just under the threshold is still waded");
    expect(bg_water_kind(BG_WATER_SWIM_DEPTH) == BG_WATER_SWIM,
           "the threshold starts swimming");
    expect(bg_water_kind(40) == BG_WATER_SWIM, "a deep sea is swum");

    /* --- speed follows the water --- */
    const float dry = bg_water_speed_factor(BG_WATER_DRY);
    const float wade = bg_water_speed_factor(BG_WATER_WADE);
    const float swim = bg_water_speed_factor(BG_WATER_SWIM);
    expect(dry == 1.0f, "dry ground keeps full speed");
    expect(wade > 0.0f && wade < dry, "wading is slower than walking");
    expect(swim > 0.0f && swim < wade, "swimming is slower than wading");

    /* --- a lake with a shelf: shallow at the edge, deep in the middle --- */
    grid_clear();
    grid_sea(10, 11); /* shallow, 1 deep */
    expect(bg_water_kind(column(1, 11, 1, 96)) == BG_WATER_WADE, "the shelf is waded");
    for (int y = 12; y <= 15; ++y) {
        grid[1][y][1] = BG_WATER; /* a hole in the middle of the lake */
    }
    expect(bg_water_kind(column(1, 11, 1, 96)) == BG_WATER_SWIM,
           "the same body of water is swum once the column is deep");
    expect(bg_water_kind(column(0, 11, 0, 96)) == BG_WATER_WADE,
           "the shallow edge of the lake is still waded");

    /* --- magma is not water, and nonsense arguments are safe --- */
    grid_clear();
    grid[1][11][1] = BG_MAGMA;
    expect(column(1, 11, 1, 96) == 0, "magma is not a water column");
    expect(bg_water_column(NULL, NULL, 0, 0, 0, 96) == 0, "no block source measures nothing");
    expect(column(1, 11, 1, 0) == 0, "a zero cap measures nothing");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
