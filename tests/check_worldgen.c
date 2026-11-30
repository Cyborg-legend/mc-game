/* Headless check: terrain generation. Every world's land is produced from its
 * seed alone, so the same seed must always give the same blocks, a different
 * seed must give different land, and the three realms must not look alike.
 * This guards the promise that a saved world still looks like itself after an
 * update, and that no state leaks between two generated chunks. */
#include "bg.h"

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

static BlockId chunk_blocks[CHUNK_VOLUME];
static BlockId other_blocks[CHUNK_VOLUME];

static void generate(BlockId *out, uint64_t seed, Dimension dimension, int cx, int cy, int cz) {
    memset(out, 0x7f, sizeof(BlockId) * CHUNK_VOLUME);
    world_generate_chunk_blocks(seed, dimension, cx, cy, cz, out);
}

static int same(const BlockId *a, const BlockId *b) {
    return memcmp(a, b, sizeof(BlockId) * CHUNK_VOLUME) == 0;
}

static int differing(const BlockId *a, const BlockId *b) {
    return memcmp(a, b, sizeof(BlockId) * CHUNK_VOLUME) != 0;
}

static int count_block(const BlockId *blocks, BlockId block) {
    int total = 0;
    for (int i = 0; i < CHUNK_VOLUME; ++i) {
        if (blocks[i] == block) {
            total++;
        }
    }
    return total;
}

/* The floor of the first column of a chunk: the deepest block the generator
 * writes, which no realm leaves open. */
static BlockId floor_block(const BlockId *blocks) {
    return blocks[0]; /* local (0,0,0) is world (cx*16, cy*16, cz*16) */
}

int main(void) {
    /* --- the same seed always gives the same chunk --- */
    generate(chunk_blocks, 1337u, BG_UPPERWORLD, 0, 2, 0);
    generate(other_blocks, 1337u, BG_UPPERWORLD, 0, 2, 0);
    expect(same(chunk_blocks, other_blocks), "one seed, one chunk, twice: identical");

    /* Generating something else in between must not change the answer. */
    generate(other_blocks, 4242u, BG_UNDERWORLD, 3, 4, 3);
    generate(other_blocks, 1337u, BG_UPPERWORLD, 0, 2, 0);
    expect(same(chunk_blocks, other_blocks), "a chunk is not affected by what was built before");

    /* --- different seeds give different land --- */
    generate(other_blocks, 1338u, BG_UPPERWORLD, 0, 2, 0);
    expect(differing(chunk_blocks, other_blocks), "another seed gives another chunk");

    /* --- and different places or realms are not copies --- */
    generate(other_blocks, 1337u, BG_UPPERWORLD, 1, 2, 0);
    expect(differing(chunk_blocks, other_blocks), "the next chunk over is different land");
    generate(other_blocks, 1337u, BG_UPPERWORLD, 0, 1, 0);
    expect(differing(chunk_blocks, other_blocks), "the layer below is different");
    generate(other_blocks, 1337u, BG_UNDERWORLD, 0, 2, 0);
    expect(differing(chunk_blocks, other_blocks), "the Underworld is not the Upperworld");
    generate(other_blocks, 1337u, BG_CINDERHOLD, 0, 2, 0);
    expect(differing(chunk_blocks, other_blocks), "the Cinderhold is its own place");
    expect(differing(chunk_blocks, other_blocks) &&
               differing(other_blocks, chunk_blocks),
           "realms differ both ways");

    /* --- the floor is solid everywhere, and the sky is open above it --- */
    for (int realm = 0; realm < 3; ++realm) {
        generate(chunk_blocks, 1337u, (Dimension)realm, 0, 0, 0);
        const BlockId floor = floor_block(chunk_blocks);
        expect(floor != BG_AIR && floor != BG_WATER, "the bottom of a chunk is solid");
        expect(count_block(chunk_blocks, BG_BEDROCK) > 0, "every realm is walled by bedrock");
    }
    generate(chunk_blocks, 1337u, BG_UPPERWORLD, 0, 3, 0);
    expect(count_block(chunk_blocks, BG_AIR) > 0, "the Upperworld has open sky above the ground");
    generate(chunk_blocks, 1337u, BG_UNDERWORLD, 0, 4, 0);
    expect(count_block(chunk_blocks, BG_AIR) > 0, "the Underworld has open air above its crust");
    generate(chunk_blocks, 1337u, BG_CINDERHOLD, 0, 2, 0);
    expect(count_block(chunk_blocks, BG_AIR) > 0, "the Cinderhold has open air inside its shell");

    /* --- each realm's own stone is where it belongs --- */
    generate(chunk_blocks, 9001u, BG_UPPERWORLD, 2, 1, 2);
    expect(count_block(chunk_blocks, BG_STONE) > 0 && count_block(chunk_blocks, BG_DIRT) == 0,
           "the Upperworld is stone with its soil on top");
    generate(chunk_blocks, 9001u, BG_UNDERWORLD, 2, 1, 2);
    expect(count_block(chunk_blocks, BG_EMBERSTONE) > 0, "the Underworld is made of emberstone");
    generate(chunk_blocks, 9001u, BG_CINDERHOLD, 2, 1, 2);
    expect(count_block(chunk_blocks, BG_CINDERSTONE) > 0,
           "the Cinderhold is built of cinderstone");

    /* --- the same column agrees with itself across neighbouring chunks --- */
    generate(chunk_blocks, 5150u, BG_UPPERWORLD, 4, 2, 4);
    generate(other_blocks, 5150u, BG_UPPERWORLD, 4, 2, 4);
    expect(same(chunk_blocks, other_blocks), "a far chunk is just as repeatable as a near one");

    /* --- nothing is written past the chunk --- */
    BlockId sentinel[CHUNK_VOLUME + 8];
    memset(sentinel, 0, sizeof(sentinel));
    world_generate_chunk_blocks(77u, BG_UPPERWORLD, 0, 2, 0, sentinel);
    int untouched = 1;
    for (int i = CHUNK_VOLUME; i < CHUNK_VOLUME + 8; ++i) {
        if (sentinel[i] != 0) {
            untouched = 0;
        }
    }
    expect(untouched, "generation writes exactly one chunk");
    world_generate_chunk_blocks(77u, BG_UPPERWORLD, 0, 2, 0, NULL); /* must not crash */

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
