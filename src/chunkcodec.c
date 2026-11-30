#include "chunkcodec.h"

#include <string.h>

/* A run is stored in a uint16, so a long stretch of one block is split rather
 * than silently wrapping. */
#define BG_CHUNK_RUN_MAX 65535u

static size_t run_length(const BlockId *blocks, size_t count, size_t start) {
    size_t run = 1;
    while (start + run < count && run < BG_CHUNK_RUN_MAX &&
           blocks[start + run] == blocks[start]) {
        run++;
    }
    return run;
}

size_t bg_chunk_encode(const BlockId *blocks, size_t count, unsigned char *out, size_t capacity) {
    if (!blocks || !out || count == 0 || capacity < 4) {
        return 0;
    }

    size_t runs = 0;
    for (size_t i = 0; i < count; i += run_length(blocks, count, i)) {
        runs++;
    }
    if (runs > 0xFFFFFFFFu || capacity < 4 + runs * 3) {
        return 0;
    }

    const uint32_t run_count = (uint32_t)runs;
    memcpy(out, &run_count, sizeof(run_count));
    size_t at = 4;
    for (size_t i = 0; i < count;) {
        const size_t run = run_length(blocks, count, i);
        const uint16_t stored = (uint16_t)run;
        const unsigned char block = (unsigned char)blocks[i];
        memcpy(out + at, &stored, sizeof(stored));
        out[at + 2] = block;
        at += 3;
        i += run;
    }
    return at;
}

bool bg_chunk_decode(const unsigned char *in, size_t size, BlockId *blocks, size_t count) {
    if (!in || !blocks || count == 0 || size < 4) {
        return false;
    }
    uint32_t runs = 0;
    memcpy(&runs, in, sizeof(runs));
    /* Every run fills at least one block, so more runs than blocks is corrupt. */
    if (runs == 0 || (size_t)runs > count || size < 4 + (size_t)runs * 3) {
        return false;
    }

    size_t at = 4;
    size_t filled = 0;
    for (uint32_t run = 0; run < runs; ++run) {
        uint16_t length = 0;
        memcpy(&length, in + at, sizeof(length));
        const unsigned char block = in[at + 2];
        at += 3;
        if (length == 0 || block >= BG_BLOCK_COUNT || filled + (size_t)length > count) {
            return false;
        }
        for (uint16_t n = 0; n < length; ++n) {
            blocks[filled++] = (BlockId)block;
        }
    }
    return filled == count;
}
