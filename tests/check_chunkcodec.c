/* Exercises the run-list encoder and decoder the save format uses: the byte
 * layout existing saves rely on, a round trip of real-looking chunks, and the
 * corruption cases that must be refused rather than trusted. */

#include "chunkcodec.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void expect(int condition, const char *what) {
    if (!condition) {
        printf("FAIL %s\n", what);
        failures += 1;
    }
}

int main(void) {
    static BlockId blocks[CHUNK_VOLUME];
    static BlockId restored[CHUNK_VOLUME];
    static unsigned char encoded[BG_CHUNK_ENCODE_MAX];

    /* --- a simple run list has the layout older saves already use --- */
    const BlockId simple[5] = { BG_STONE, BG_STONE, BG_STONE, BG_DIRT, BG_AIR };
    const size_t simple_size = bg_chunk_encode(simple, 5, encoded, sizeof(encoded));
    expect(simple_size == 4 + 3 * 3, "three runs take three entries");
    uint32_t runs = 0;
    memcpy(&runs, encoded, sizeof(runs));
    expect(runs == 3, "the run count leads the chunk");
    uint16_t first_length = 0;
    memcpy(&first_length, encoded + 4, sizeof(first_length));
    expect(first_length == 3, "the first run keeps its length");
    expect(encoded[6] == (unsigned char)BG_STONE, "the first run keeps its block");
    uint16_t last_length = 0;
    memcpy(&last_length, encoded + 10, sizeof(last_length));
    expect(last_length == 1 && encoded[12] == (unsigned char)BG_AIR,
           "the trailing single block is its own run");

    memset(restored, 0xFF, sizeof(restored));
    expect(bg_chunk_decode(encoded, simple_size, restored, 5), "the hand-made chunk decodes");
    expect(memcmp(restored, simple, sizeof(simple)) == 0, "the decoded blocks match");

    /* --- a whole chunk of one block is a single run --- */
    for (int i = 0; i < CHUNK_VOLUME; ++i) {
        blocks[i] = BG_STONE;
    }
    size_t size = bg_chunk_encode(blocks, CHUNK_VOLUME, encoded, sizeof(encoded));
    expect(size == 7, "a solid chunk is one 7-byte run");
    expect(bg_chunk_decode(encoded, size, restored, CHUNK_VOLUME), "a solid chunk decodes");
    int solid = 1;
    for (int i = 0; i < CHUNK_VOLUME; ++i) {
        if (restored[i] != BG_STONE) {
            solid = 0;
            break;
        }
    }
    expect(solid, "every block of a solid chunk survives");

    /* --- the worst case: every block different, so one run per block --- */
    for (int i = 0; i < CHUNK_VOLUME; ++i) {
        blocks[i] = (BlockId)(1 + (i * 7) % (BG_BLOCK_COUNT - 1));
    }
    size = bg_chunk_encode(blocks, CHUNK_VOLUME, encoded, sizeof(encoded));
    expect(size > 0 && size <= BG_CHUNK_ENCODE_MAX, "a noisy chunk fits the buffer");
    memset(restored, 0, sizeof(restored));
    expect(bg_chunk_decode(encoded, size, restored, CHUNK_VOLUME), "a noisy chunk decodes");
    expect(memcmp(restored, blocks, sizeof(blocks)) == 0, "a noisy chunk round trips");

    /* --- a buffer that is one byte short is refused, not overrun --- */
    expect(bg_chunk_encode(simple, 5, encoded, simple_size - 1) == 0,
           "a short buffer refuses to encode");
    expect(bg_chunk_encode(simple, 5, encoded, sizeof(encoded)) == simple_size,
           "the same encode still works afterwards");

    /* --- corruption is refused --- */
    expect(!bg_chunk_decode(encoded, simple_size - 1, restored, 5), "a truncated chunk is refused");
    expect(!bg_chunk_decode(encoded, 3, restored, 5), "a chunk without a run count is refused");

    for (int i = 0; i < CHUNK_VOLUME; ++i) {
        blocks[i] = BG_DIRT;
    }
    size = bg_chunk_encode(blocks, CHUNK_VOLUME, encoded, sizeof(encoded));
    unsigned char corrupt[32];
    memcpy(corrupt, encoded, size < sizeof(corrupt) ? size : sizeof(corrupt));

    uint32_t zero_runs = 0;
    memcpy(corrupt, &zero_runs, sizeof(zero_runs));
    expect(!bg_chunk_decode(corrupt, size, restored, CHUNK_VOLUME), "zero runs is refused");

    memcpy(corrupt, encoded, size);
    corrupt[6] = (unsigned char)BG_BLOCK_COUNT; /* unknown block id */
    expect(!bg_chunk_decode(corrupt, size, restored, CHUNK_VOLUME),
           "an unknown block id is refused");

    memcpy(corrupt, encoded, size);
    const uint16_t zero_length = 0;
    memcpy(corrupt + 4, &zero_length, sizeof(zero_length));
    expect(!bg_chunk_decode(corrupt, size, restored, CHUNK_VOLUME), "a zero-length run is refused");

    memcpy(corrupt, encoded, size);
    const uint16_t too_long = (uint16_t)(CHUNK_VOLUME + 1);
    memcpy(corrupt + 4, &too_long, sizeof(too_long));
    expect(!bg_chunk_decode(corrupt, size, restored, CHUNK_VOLUME),
           "a run longer than the chunk is refused");

    memcpy(corrupt, encoded, size);
    const uint32_t too_many = (uint32_t)CHUNK_VOLUME + 1u;
    memcpy(corrupt, &too_many, sizeof(too_many));
    expect(!bg_chunk_decode(corrupt, size, restored, CHUNK_VOLUME),
           "more runs than blocks is refused");

    /* --- arguments --- */
    expect(bg_chunk_encode(NULL, 5, encoded, sizeof(encoded)) == 0, "null blocks are refused");
    expect(bg_chunk_encode(simple, 5, NULL, 64) == 0, "a null buffer is refused");
    expect(bg_chunk_encode(simple, 0, encoded, sizeof(encoded)) == 0, "an empty chunk is refused");
    expect(!bg_chunk_decode(NULL, 64, restored, 5), "a null buffer does not decode");
    expect(!bg_chunk_decode(encoded, 64, NULL, 5), "a null output does not decode");

    if (failures == 0) {
        printf("chunkcodec: all checks passed\n");
        return 0;
    }
    printf("chunkcodec: %d check(s) failed\n", failures);
    return 1;
}
