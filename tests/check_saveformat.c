/* Headless check: save compatibility. The game has shipped five save versions,
 * so this fixture writes one file in every historical layout by hand and loads
 * it with the real loader. A change to save.c that drops an old layout, or that
 * quietly redefines a field, fails here instead of on a player's world.
 *
 * The current version is also round-tripped through save_world/load_world, and
 * a damaged save is shown to fall back to its rotating backup.
 */
#include "backup.h"
#include "bg.h"
#include "chunkcodec.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define FIXTURE_SEED 4242ull

static int checks = 0;
static int failures = 0;

static void expect(int ok, const char *what) {
    ++checks;
    if (!ok) {
        ++failures;
        printf("FAIL: %s\n", what);
    }
}

static int nearly(float a, float b) {
    return fabsf(a - b) < 0.0005f;
}

/* ------------------------------------------------------------- writing */

static void put_bytes(FILE *file, const void *data, size_t size) {
    if (size > 0) {
        fwrite(data, size, 1, file);
    }
}

static void put_u8(FILE *file, unsigned value) {
    const uint8_t byte = (uint8_t)value;
    put_bytes(file, &byte, sizeof(byte));
}

static void put_u16(FILE *file, unsigned value) {
    const uint16_t half = (uint16_t)value;
    put_bytes(file, &half, sizeof(half));
}

static void put_u32(FILE *file, uint32_t value) {
    put_bytes(file, &value, sizeof(value));
}

static void put_u64(FILE *file, uint64_t value) {
    put_bytes(file, &value, sizeof(value));
}

static void put_i32(FILE *file, int value) {
    put_bytes(file, &value, sizeof(value));
}

static void put_f32(FILE *file, float value) {
    put_bytes(file, &value, sizeof(value));
}

/* The two chunks every fixture holds: a stone-and-dirt floor in chunk 0 and a
 * single sand block in chunk 1. */
static void build_chunks(Chunk *first, Chunk *second) {
    memset(first, 0, sizeof(*first));
    memset(second, 0, sizeof(*second));
    first->blocks[0] = BG_STONE;
    first->blocks[1] = BG_DIRT;
    first->blocks[100] = BG_WOOD;
    second->blocks[5] = BG_SAND;
}

static void put_chunks(FILE *file, unsigned version, const Chunk *first, const Chunk *second) {
    const Chunk *chunks[2] = { first, second };
    for (int i = 0; i < 2; ++i) {
        const uint64_t key = (uint64_t)i; /* chunk (0,0,0) then (1,0,0) */
        put_bytes(file, &key, sizeof(key));
        if (version >= 3u) {
            static unsigned char buffer[BG_CHUNK_ENCODE_MAX];
            const size_t size =
                bg_chunk_encode(chunks[i]->blocks, CHUNK_VOLUME, buffer, sizeof(buffer));
            put_bytes(file, buffer, size);
        } else {
            put_bytes(file, chunks[i]->blocks, sizeof(chunks[i]->blocks));
        }
    }
}

static FILE *open_fixture(const char *path, unsigned version) {
    FILE *file = fopen(path, "wb");
    if (!file) {
        return NULL;
    }
    put_u32(file, 0x43524642u); /* "BFRC" */
    put_u32(file, version);
    put_u64(file, FIXTURE_SEED);
    put_u8(file, 0); /* upperworld */
    put_u32(file, 2); /* two chunks */
    return file;
}

/* Versions 1 and 2 kept nine hotbar slots and no pack. */
static void put_legacy_inventory(FILE *file, unsigned version) {
    if (version == 1u) {
        put_u32(file, BG_STONE);
        put_u32(file, BG_DIRT);
        for (int i = 2; i < 9; ++i) {
            put_u32(file, 0);
        }
        return;
    }
    put_u16(file, BG_STONE);
    put_u8(file, 42);
    put_u16(file, BG_DIRT);
    put_u8(file, 5);
    for (int i = 2; i < 9; ++i) {
        put_u16(file, 0);
        put_u8(file, 0);
    }
}

/* Versions 3 and later keep the hotbar and the pack, with tool wear. */
static void put_modern_inventory(FILE *file) {
    put_u16(file, BG_STONE);
    put_u8(file, 42);
    put_u8(file, 0);
    put_u16(file, BG_ITEM_EMBER_PICK);
    put_u8(file, 1);
    put_u8(file, 3);
    for (int i = 2; i < INVENTORY_SLOTS; ++i) {
        put_u16(file, 0);
        put_u8(file, 0);
        put_u8(file, 0);
    }
}

static void put_pose(FILE *file, int selected, int health) {
    put_i32(file, selected);
    put_i32(file, health);
    put_f32(file, 1.5f);
    put_f32(file, 64.0f);
    put_f32(file, -2.25f);
    put_f32(file, 0.5f);
    put_f32(file, -0.25f);
}

static void put_container(FILE *file, int x, int y, int z) {
    put_i32(file, x);
    put_i32(file, y);
    put_i32(file, z);
    for (int i = 0; i < CHEST_SLOTS; ++i) {
        if (i == 0) {
            put_u16(file, BG_WOOD);
            put_u8(file, 12);
            put_u8(file, 0);
        } else if (i == 5) {
            put_u16(file, BG_ITEM_MEAT);
            put_u8(file, 3);
            put_u8(file, 0);
        } else {
            put_u16(file, 0);
            put_u8(file, 0);
            put_u8(file, 0);
        }
    }
}

/* Version 1: raw chunks, block ids as the whole inventory, no position, no
 * time of day, no containers, no hunger. */
static int write_v1(const char *path) {
    Chunk first;
    Chunk second;
    build_chunks(&first, &second);
    FILE *file = open_fixture(path, 1u);
    if (!file) {
        return 0;
    }
    put_chunks(file, 1u, &first, &second);
    put_legacy_inventory(file, 1u);
    put_i32(file, 2);  /* selected */
    put_i32(file, 17); /* health */
    const int ok = fclose(file) == 0;
    return ok;
}

/* Version 2: raw chunks, item/count pairs for nine slots, position added. */
static int write_v2(const char *path) {
    Chunk first;
    Chunk second;
    build_chunks(&first, &second);
    FILE *file = open_fixture(path, 2u);
    if (!file) {
        return 0;
    }
    put_chunks(file, 2u, &first, &second);
    put_legacy_inventory(file, 2u);
    put_pose(file, 1, 9);
    const int ok = fclose(file) == 0;
    return ok;
}

/* Version 3: run-length chunks, the full pack with wear, time of day, quest and
 * boss flags, and an empty container list. */
static int write_v3(const char *path) {
    Chunk first;
    Chunk second;
    build_chunks(&first, &second);
    FILE *file = open_fixture(path, 3u);
    if (!file) {
        return 0;
    }
    put_chunks(file, 3u, &first, &second);
    put_modern_inventory(file);
    put_pose(file, 3, 11);
    put_f32(file, 0.6f);
    put_u8(file, 2); /* quest stage */
    put_u8(file, 1); /* boss defeated */
    put_u32(file, 0); /* no containers */
    const int ok = fclose(file) == 0;
    return ok;
}

/* Version 4: the Cinderhold flags and the container list arrive. */
static int write_v4(const char *path) {
    Chunk first;
    Chunk second;
    build_chunks(&first, &second);
    FILE *file = open_fixture(path, 4u);
    if (!file) {
        return 0;
    }
    put_chunks(file, 4u, &first, &second);
    put_modern_inventory(file);
    put_pose(file, 4, 13);
    put_f32(file, 0.7f);
    put_u8(file, 3);
    put_u8(file, 1);
    put_u8(file, 1); /* cinder gate opened */
    put_u8(file, 1); /* sovereign defeated */
    put_u32(file, 1); /* one chest */
    put_container(file, 2, 65, -3);
    const int ok = fclose(file) == 0;
    return ok;
}

/* Version 5: hunger joined the player record. */
static int write_v5(const char *path) {
    Chunk first;
    Chunk second;
    build_chunks(&first, &second);
    FILE *file = open_fixture(path, 5u);
    if (!file) {
        return 0;
    }
    put_chunks(file, 5u, &first, &second);
    put_modern_inventory(file);
    put_pose(file, 5, 15);
    put_f32(file, 0.8f);
    put_u8(file, 4);
    put_u8(file, 0);
    put_u8(file, 0);
    put_u8(file, 0);
    put_u32(file, 0);
    put_f32(file, 7.5f);  /* hunger */
    put_f32(file, 3.25f); /* saturation */
    const int ok = fclose(file) == 0;
    return ok;
}

/* ------------------------------------------------------------- loading */

static void load_into(const char *path, World *world, BgPlayer *player, int *ok) {
    world_init(world);
    player_init(player);
    *ok = load_world(path, world, player);
}

/* The two chunks are in every fixture, so one helper checks both. */
static void expect_terrain(const World *world, const char *version) {
    const Chunk *first = world_chunk((World *)world, 0, 0, 0, false);
    const Chunk *second = world_chunk((World *)world, 1, 0, 0, false);
    expect(first != NULL, version);
    expect(second != NULL, version);
    if (first) {
        expect(first->blocks[0] == BG_STONE, "chunk block 0 survives");
        expect(first->blocks[1] == BG_DIRT, "chunk block 1 survives");
        expect(first->blocks[100] == BG_WOOD, "chunk block 100 survives");
        expect(first->blocks[200] == BG_AIR, "empty block stays empty");
    }
    if (second) {
        expect(second->blocks[5] == BG_SAND, "the second chunk survives");
    }
}

static void cleanup(const char *path) {
    remove(path);
    for (int slot = 0; slot < BG_BACKUP_SLOTS; ++slot) {
        char backup[192];
        if (bg_backup_path(path, slot, backup, sizeof(backup)) == 0) {
            remove(backup);
        }
    }
}

int main(void) {
    World world;
    BgPlayer player;
    int ok = 0;
    const char *path = "check_saveformat.sav";

    /* --- version 1: block ids, no position, no hunger --- */
    cleanup(path);
    expect(write_v1(path), "a version 1 fixture is written");
    load_into(path, &world, &player, &ok);
    expect(ok, "a version 1 save loads");
    expect(world.seed == FIXTURE_SEED, "version 1 keeps the seed");
    expect(world.dimension == BG_UPPERWORLD, "version 1 keeps the realm");
    expect_terrain(&world, "version 1 terrain");
    expect(player.inventory[0].item == BG_STONE, "version 1 reads a block id as an item");
    expect(player.inventory[0].count == 1, "version 1 gives one of it");
    expect(player.inventory[1].item == BG_DIRT, "version 1 reads the second slot");
    expect(player.selected == 2, "version 1 keeps the held slot");
    expect(player.health == 17, "version 1 keeps health");
    expect(nearly(player.hunger.level, BG_HUNGER_MAX), "version 1 gets a full hunger bar");
    expect(nearly(world.time_of_day, 0.18f), "version 1 starts at the default hour");
    expect(world.quest_stage == 0 && !world.boss_defeated, "version 1 has no quest");
    world_free(&world);

    /* --- version 2: item/count pairs and a saved position --- */
    cleanup(path);
    expect(write_v2(path), "a version 2 fixture is written");
    load_into(path, &world, &player, &ok);
    expect(ok, "a version 2 save loads");
    expect_terrain(&world, "version 2 terrain");
    expect(player.inventory[0].item == BG_STONE && player.inventory[0].count == 42,
           "version 2 keeps a count");
    expect(player.inventory[1].item == BG_DIRT && player.inventory[1].count == 5,
           "version 2 keeps the second stack");
    expect(player.selected == 1 && player.health == 9, "version 2 keeps the pose");
    expect(nearly(player.x, 1.5f) && nearly(player.y, 64.0f) && nearly(player.z, -2.25f),
           "version 2 keeps the position");
    expect(nearly(player.yaw, 0.5f) && nearly(player.pitch, -0.25f), "version 2 keeps the look");
    expect(nearly(player.hunger.level, BG_HUNGER_MAX), "version 2 still gets a full bar");
    world_free(&world);

    /* --- version 3: run-length chunks, the pack, quest and boss --- */
    cleanup(path);
    expect(write_v3(path), "a version 3 fixture is written");
    load_into(path, &world, &player, &ok);
    expect(ok, "a version 3 save loads");
    expect_terrain(&world, "version 3 terrain");
    expect(player.inventory[0].item == BG_STONE && player.inventory[0].count == 42,
           "version 3 keeps the first stack");
    expect(player.inventory[1].item == BG_ITEM_EMBER_PICK, "version 3 keeps a pack slot");
    expect(player.inventory[1].damage == 3, "version 3 keeps tool wear");
    expect(player.selected == 3 && player.health == 11, "version 3 keeps the pose");
    expect(nearly(world.time_of_day, 0.6f), "version 3 keeps the hour");
    expect(world.quest_stage == 2, "version 3 keeps the quest stage");
    expect(world.boss_defeated, "version 3 keeps the boss flag");
    expect(!world.cinder_open, "version 3 has no Cinderhold gate");
    expect(world.container_count == 0, "version 3 has no chests");
    world_free(&world);

    /* --- version 4: the Cinderhold flags and a chest full of things --- */
    cleanup(path);
    expect(write_v4(path), "a version 4 fixture is written");
    load_into(path, &world, &player, &ok);
    expect(ok, "a version 4 save loads");
    expect(world.quest_stage == 3, "version 4 keeps the quest stage");
    expect(world.cinder_open && world.cinder_boss_defeated, "version 4 keeps both gate flags");
    expect(world.container_count == 1, "version 4 keeps the chest count");
    if (world.container_count == 1) {
        const BgContainer *chest = &world.containers[0];
        expect(chest->x == 2 && chest->y == 65 && chest->z == -3, "the chest keeps its place");
        expect(chest->slots[0].item == BG_WOOD && chest->slots[0].count == 12,
               "the chest keeps its first stack");
        expect(chest->slots[5].item == BG_ITEM_MEAT && chest->slots[5].count == 3,
               "the chest keeps a later stack");
    }
    expect(nearly(player.hunger.level, BG_HUNGER_MAX), "version 4 gets a full hunger bar");
    world_free(&world);

    /* --- version 5: hunger and saturation --- */
    cleanup(path);
    expect(write_v5(path), "a version 5 fixture is written");
    load_into(path, &world, &player, &ok);
    expect(ok, "a version 5 save loads");
    expect(nearly(world.time_of_day, 0.8f), "version 5 keeps the hour");
    expect(world.quest_stage == 4, "version 5 keeps the quest stage");
    expect(nearly(player.hunger.level, 7.5f), "version 5 keeps the hunger bar");
    expect(nearly(player.hunger.saturation, 3.25f), "version 5 keeps saturation");
    world_free(&world);

    /* --- the current version round-trips through the real writer --- */
    cleanup(path);
    world_init(&world);
    player_init(&player);
    world_set_seed(&world, 777u);
    world_set_dimension(&world, BG_UNDERWORLD);
    Chunk *saved = world_chunk(&world, 0, 0, 0, true);
    if (saved) {
        saved->blocks[7] = BG_EMBERLODE;
    }
    player.inventory[3].item = BG_ITEM_EMBERHEART;
    player.inventory[3].count = 1;
    player.health = 12;
    world.quest_stage = 4;
    world.cinder_open = true;
    player.hunger.level = 6.5f;
    player.hunger.saturation = 2.0f;
    expect(save_world(path, &world, &player), "the current version writes");
    world_free(&world);

    load_into(path, &world, &player, &ok);
    expect(ok, "the current version reads back");
    expect(world.seed == 777u, "the round trip keeps the seed");
    expect(world.dimension == BG_UNDERWORLD, "the round trip keeps the realm");
    expect(world.quest_stage == 4 && world.cinder_open, "the round trip keeps the flags");
    expect(nearly(player.hunger.level, 6.5f), "the round trip keeps hunger");
    expect(player.inventory[3].item == BG_ITEM_EMBERHEART, "the round trip keeps the pack");
    expect(player.health == 12, "the round trip keeps health");
    const Chunk *round_trip = world_chunk(&world, 0, 0, 0, false);
    expect(round_trip && round_trip->blocks[7] == BG_EMBERLODE, "the round trip keeps the blocks");

    /* --- a damaged save falls back to the rotating backup --- */
    expect(save_world(path, &world, &player), "a second save rotates the backup");
    FILE *truncate = fopen(path, "wb");
    expect(truncate != NULL, "the live save can be damaged");
    if (truncate) {
        const unsigned char junk[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
        fwrite(junk, 1, sizeof(junk), truncate);
        fclose(truncate);
    }
    world_free(&world);
    load_into(path, &world, &player, &ok);
    expect(ok, "a damaged save loads from its backup");
    expect(world.seed == 777u, "the backup is the same world");
    expect(player.health == 12, "the backup keeps the player");
    world_free(&world);

    cleanup(path);
    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
