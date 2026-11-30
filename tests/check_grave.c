/* Headless check: the death rule. The pack moves whole into a grave, a grave
 * that cannot hold everything leaves the rest in the pack instead of eating it,
 * and the grave is picked out of the terrain wherever the body fell — mid-air,
 * in a tunnel, in water or on open ground. */
#include "grave.h"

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

static void stack_clear(BgStack *slots, int count) {
    memset(slots, 0, (size_t)count * sizeof(slots[0]));
}

static BgStack stack(uint16_t item, int count, int damage) {
    BgStack s;
    s.item = item;
    s.count = (uint8_t)count;
    s.damage = (uint8_t)damage;
    return s;
}

/* ---- a column world: 3x3 ground plan, y 0..23 ---- */
#define GRID_Y 24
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
        return BG_BEDROCK;
    }
    return grid[x][y][z];
}

/* Puts bedrock at the bottom and stone up to and including `top`. */
static void grid_floor(int top) {
    for (int x = 0; x < 3; ++x) {
        for (int z = 0; z < 3; ++z) {
            grid[x][0][z] = BG_BEDROCK;
            for (int y = 1; y <= top; ++y) {
                grid[x][y][z] = BG_STONE;
            }
        }
    }
}

static int site(int x, int y, int z, int min_y, int max_y, int *out_y) {
    int gx = -1, gy = -1, gz = -1;
    const bool found = bg_grave_site(grid_at, NULL, x, y, z, min_y, max_y, &gx, &gy, &gz);
    if (out_y) {
        *out_y = gy;
    }
    if (!found) {
        return 0;
    }
    return gx == x && gz == z ? 1 : -1;
}

int main(void) {
    /* --- the whole pack moves into an empty grave --- */
    BgStack pack[INVENTORY_SLOTS];
    BgStack grave[CHEST_SLOTS];

    stack_clear(pack, INVENTORY_SLOTS);
    stack_clear(grave, CHEST_SLOTS);
    pack[0] = stack(BG_ITEM_STICK, 5, 0);
    pack[1] = stack(BG_ITEM_WOOD_PICK, 1, 3);
    pack[4] = stack(BG_STONE, MAX_STACK, 0);
    expect(bg_grave_fill(pack, grave, CHEST_SLOTS) == 3, "every stack is buried");
    expect(grave[0].item == BG_ITEM_STICK && grave[0].count == 5, "the first stack is kept");
    expect(grave[1].item == BG_ITEM_WOOD_PICK && grave[1].count == 1 && grave[1].damage == 3,
           "a worn tool keeps its wear");
    expect(grave[2].item == BG_STONE && grave[2].count == MAX_STACK, "a full stack stays whole");
    expect(grave[3].count == 0, "the rest of the grave is left empty");
    int pack_left = 0;
    for (int i = 0; i < INVENTORY_SLOTS; ++i) {
        if (pack[i].count != 0) {
            ++pack_left;
        }
    }
    expect(pack_left == 0, "the pack is empty after the burial");

    /* --- a grave part filled by an earlier death takes the rest --- */
    stack_clear(pack, INVENTORY_SLOTS);
    stack_clear(grave, CHEST_SLOTS);
    grave[0] = stack(BG_DIRT, 7, 0);
    grave[2] = stack(BG_ITEM_MEAT, 1, 0);
    pack[0] = stack(BG_PLANKS, 4, 0);
    pack[1] = stack(BG_TORCH, 2, 0);
    expect(bg_grave_fill(pack, grave, CHEST_SLOTS) == 2, "both stacks go into the old grave");
    expect(grave[1].item == BG_PLANKS && grave[3].item == BG_TORCH,
           "free slots are filled in order, around what was already there");
    expect(grave[0].count == 7 && grave[2].item == BG_ITEM_MEAT,
           "what the grave already held is untouched");

    /* --- a full grave keeps the pack instead of deleting it --- */
    stack_clear(pack, INVENTORY_SLOTS);
    stack_clear(grave, CHEST_SLOTS);
    grave[0] = stack(BG_STONE, MAX_STACK, 0);
    grave[1] = stack(BG_DIRT, MAX_STACK, 0);
    pack[0] = stack(BG_PLANKS, 4, 0);
    pack[1] = stack(BG_ITEM_STICK, 8, 0);
    pack[2] = stack(BG_ITEM_EMBER_SHARD, 1, 0);
    expect(bg_grave_fill(pack, grave, 2) == 0, "a full grave takes nothing");
    expect(pack[0].count == 4 && pack[1].count == 8 && pack[2].count == 1,
           "the pack keeps what the grave could not hold");
    expect(bg_grave_fill(pack, grave, 3) == 1, "one free slot takes one stack");
    expect(pack[0].count == 0 && pack[1].count == 8, "the buried stack leaves the pack");

    /* --- nonsense arguments are safe --- */
    expect(bg_grave_fill(NULL, grave, CHEST_SLOTS) == 0, "no pack, nothing buried");
    expect(bg_grave_fill(pack, NULL, CHEST_SLOTS) == 0, "no grave, nothing buried");
    expect(bg_grave_fill(pack, grave, 0) == 0, "a grave with no slots buries nothing");

    /* --- open ground: the grave stands where the body fell --- */
    int y = -1;
    grid_clear();
    grid_floor(10);
    expect(site(1, 11, 1, 0, GRID_Y - 1, &y) == 1 && y == 11,
           "a death on open ground leaves the grave at the feet");
    expect(site(1, 20, 1, 0, GRID_Y - 1, &y) == 1 && y == 11,
           "a death mid-fall leaves the grave on the ground below");

    /* --- a tunnel: the grave is under the body, not above it --- */
    for (int ty = 7; ty <= 9; ++ty) {
        grid[1][ty][1] = BG_AIR;
    }
    expect(site(1, 7, 1, 0, GRID_Y - 1, &y) == 1 && y == 7,
           "a death in a tunnel leaves the grave in the tunnel");

    /* --- a body stuck in rock: the grave is lifted clear of it --- */
    grid[2][12][2] = BG_STONE;
    expect(site(2, 12, 2, 0, GRID_Y - 1, &y) == 1 && y == 13,
           "a death inside stone leaves the grave on top of it");

    /* --- water: the grave stands on the surface, not the lakebed --- */
    for (int wy = 11; wy <= 14; ++wy) {
        grid[0][wy][0] = BG_WATER;
    }
    expect(site(0, 12, 0, 0, GRID_Y - 1, &y) == 1 && y == 15,
           "a drowning leaves the grave above the water");

    /* --- no ground, or out of range: no grave --- */
    grid_clear();
    expect(site(1, 5, 1, 1, 8, &y) == 0, "no ground within reach means no grave");
    expect(site(1, 30, 1, 0, GRID_Y - 1, &y) == 0, "a spot above the sky has no grave");
    expect(site(1, -1, 1, 0, GRID_Y - 1, &y) == 0, "a spot below the world has no grave");
    expect(bg_grave_site(NULL, NULL, 0, 0, 0, 0, 10, NULL, NULL, NULL) == 0,
           "no block source means no grave");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
