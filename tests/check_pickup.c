/* Headless check: nothing a block, a chest or a mob hands over can be deleted
 * by a full pack, and a ground stack only leaves the ground by the amount the
 * pack actually took.
 *
 * The two rules live in `drops.c`: `bg_pickup_give` splits a stack between the
 * pack and the ground, and `drops_update` spends a picked-up stack exactly once
 * instead of banking it and handing it out again when a slot frees up. */

#include "bg.h"

#include <stdio.h>
#include <string.h>

static int checks;
static int failures;

static void expect(int ok, const char *what) {
    ++checks;
    if (!ok) {
        ++failures;
        printf("FAIL: %s\n", what);
    }
}

/* A player standing in an empty world: no chunks, so nothing collides and a
 * drop that is placed at their feet stays in reach. */
static void fresh(BgDrop *drops, int *drop_count, BgPlayer *player) {
    memset(drops, 0, sizeof(BgDrop) * MAX_DROPS);
    *drop_count = 0;
    memset(player, 0, sizeof(*player));
    inventory_clear(player->inventory);
    player->x = 0.5f;
    player->y = 40.0f;
    player->z = 0.5f;
    player->health = 20;
}

static int pack_count(const BgPlayer *player, uint16_t item) {
    return inventory_count(player->inventory, item);
}

static int ground_count(const BgDrop *drops, int drop_count, uint16_t item) {
    int total = 0;
    for (int i = 0; i < drop_count && i < MAX_DROPS; ++i) {
        if (drops[i].alive && drops[i].item == item) {
            total += drops[i].count;
        }
    }
    return total;
}

/* Puts one stack on the ground right where the player stands, as if it had just
 * been dropped there. */
static void place_drop(BgDrop *drops, int *drop_count, const BgPlayer *player, uint16_t item,
                       int count) {
    *drop_count = 0;
    memset(drops, 0, sizeof(BgDrop) * MAX_DROPS);
    if (!world_drop_item(drops, drop_count, player, item, count)) {
        return;
    }
    BgDrop *drop = &drops[0];
    drop->x = player->x;
    drop->y = player->y + 0.9f;
    drop->z = player->z;
    drop->prev_x = drop->x;
    drop->prev_y = drop->y;
    drop->prev_z = drop->z;
    drop->vx = drop->vy = drop->vz = 0.0f;
    drop->count = (uint8_t)count;
    drop->age = 0.5f; /* past the pickup delay */
}

int main(void) {
    BgDrop drops[MAX_DROPS];
    int drop_count = 0;
    BgPlayer player;
    World world;
    world_init(&world);

    /* ---- giving a stack: the pack first, the ground for the rest ---- */

    fresh(drops, &drop_count, &player);
    expect(bg_pickup_give(drops, &drop_count, &player, BG_PLANKS, 10) == 10,
           "an empty pack keeps the whole stack");
    expect(pack_count(&player, BG_PLANKS) == 10, "the planks are in the pack");
    expect(drop_count == 0, "nothing was thrown when it all fit");

    /* One slot with four spare places and no empty slot anywhere: the pack can
     * take four of the ten, and the other six have to go somewhere real. */
    fresh(drops, &drop_count, &player);
    for (int i = 1; i < INVENTORY_SLOTS; ++i) {
        player.inventory[i].item = BG_STONE;
        player.inventory[i].count = MAX_STACK;
    }
    player.inventory[0].item = BG_PLANKS;
    player.inventory[0].count = 60;
    expect(bg_pickup_give(drops, &drop_count, &player, BG_PLANKS, 10) == 4,
           "a nearly full stack takes only the room left");
    expect(pack_count(&player, BG_PLANKS) == 64, "the pack is topped up to the cap");
    expect(drop_count == 1, "the rest lands on the ground");
    expect(drop_count == 1 && drops[0].item == BG_PLANKS && drops[0].count == 6,
           "the ground stack holds exactly the remainder");
    expect(pack_count(&player, BG_PLANKS) + ground_count(drops, drop_count, BG_PLANKS) == 70,
           "topping up loses nothing");

    /* A pack with no room at all: the block still exists, beside the player. */
    fresh(drops, &drop_count, &player);
    for (int i = 0; i < INVENTORY_SLOTS; ++i) {
        player.inventory[i].item = BG_STONE;
        player.inventory[i].count = MAX_STACK;
    }
    expect(bg_pickup_give(drops, &drop_count, &player, BG_ITEM_EMBER_SHARD, 5) == 0,
           "a full pack keeps nothing");
    expect(drop_count == 1 && drops[0].item == BG_ITEM_EMBER_SHARD && drops[0].count == 5,
           "the whole shard stack is thrown instead of deleted");
    expect(pack_count(&player, BG_ITEM_EMBER_SHARD) +
               ground_count(drops, drop_count, BG_ITEM_EMBER_SHARD) == 5,
           "a full pack conserves the stack");

    /* Order of the arguments that mean "nothing to give". */
    fresh(drops, &drop_count, &player);
    expect(bg_pickup_give(drops, &drop_count, &player, BG_AIR, 4) == 0,
           "air is not given");
    expect(bg_pickup_give(drops, &drop_count, &player, BG_STONE, 0) == 0,
           "an empty stack is not given");
    expect(drop_count == 0 && pack_count(&player, BG_STONE) == 0,
           "nothing to give leaves both sides alone");
    expect(bg_pickup_give(NULL, &drop_count, &player, BG_STONE, 1) == 0,
           "a missing drop list is refused");

    /* ---- picking up: the ground only loses what the pack took ---- */

    fresh(drops, &drop_count, &player);
    for (int i = 1; i < INVENTORY_SLOTS; ++i) {
        player.inventory[i].item = BG_STONE;
        player.inventory[i].count = MAX_STACK;
    }
    player.inventory[0].item = BG_PLANKS;
    player.inventory[0].count = 60;
    place_drop(drops, &drop_count, &player, BG_PLANKS, 10);
    expect(drop_count == 1, "the ground stack exists");

    drops_update(drops, &drop_count, &world, &player, 0.016f);
    expect(pack_count(&player, BG_PLANKS) == 64, "the pickup fills the room left");
    expect(drop_count == 1 && drops[0].alive && drops[0].count == 6,
           "the ground keeps exactly what did not fit");
    expect(pack_count(&player, BG_PLANKS) + ground_count(drops, drop_count, BG_PLANKS) == 70,
           "a partial pickup duplicates nothing");

    /* Free a slot: the rest is collected, and nothing is invented along the way.
     * The old behaviour banked all ten and re-delivered them here, which would
     * take the count past the seventy that were ever in play. */
    inventory_remove(player.inventory, BG_STONE, MAX_STACK);
    for (int step = 0; step < 120; ++step) {
        drops_update(drops, &drop_count, &world, &player, 0.016f);
        if (pack_count(&player, BG_PLANKS) + ground_count(drops, drop_count, BG_PLANKS) != 70) {
            break;
        }
    }
    expect(pack_count(&player, BG_PLANKS) == 70, "the remainder is collected later");
    expect(ground_count(drops, drop_count, BG_PLANKS) == 0, "the ground stack is gone");
    expect(pack_count(&player, BG_PLANKS) + ground_count(drops, drop_count, BG_PLANKS) == 70,
           "no plank is created by picking up twice");

    /* Room for everything: the stack leaves the ground in one go. */
    fresh(drops, &drop_count, &player);
    place_drop(drops, &drop_count, &player, BG_ITEM_MEAT, 3);
    drops_update(drops, &drop_count, &world, &player, 0.016f);
    expect(pack_count(&player, BG_ITEM_MEAT) == 3, "an empty pack takes the whole stack");
    expect(ground_count(drops, drop_count, BG_ITEM_MEAT) == 0, "and the ground is clear");

    /* A tool is a stack of one, so the partial path cannot swallow it. */
    fresh(drops, &drop_count, &player);
    place_drop(drops, &drop_count, &player, BG_ITEM_STONE_PICK, 1);
    drops_update(drops, &drop_count, &world, &player, 0.016f);
    expect(pack_count(&player, BG_ITEM_STONE_PICK) == 1, "the pick is picked up");
    expect(ground_count(drops, drop_count, BG_ITEM_STONE_PICK) == 0, "and leaves the ground");

    world_free(&world);
    if (failures == 0) {
        printf("pickup: %d checks passed\n", checks);
    } else {
        printf("pickup: %d of %d checks failed\n", failures, checks);
    }
    return failures == 0 ? 0 : 1;
}
