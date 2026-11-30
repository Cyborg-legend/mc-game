#ifndef BLOCKFORGE_C_CHUNKCODEC_H
#define BLOCKFORGE_C_CHUNKCODEC_H

#include "bg.h"

#include <stdbool.h>
#include <stddef.h>

/* Saves store chunks as runs of identical block ids rather than 4096 raw
 * bytes. Encoding a whole chunk into one buffer lets the save write it with a
 * single fwrite instead of two per run, which is where most of a large save's
 * time went. The byte layout is unchanged, so existing worlds load as before:
 *
 *   uint32 run_count
 *   run_count * { uint16 block_count, uint8 block_id }
 *
 * Numbers are written in the host's byte order, exactly as the save always
 * has. */

/* A run list is at most one 3-byte entry per block plus the run count. */
#define BG_CHUNK_ENCODE_MAX (4u + (size_t)CHUNK_VOLUME * 3u)

/* Writes count blocks to out; returns the bytes written, or 0 when the buffer
 * is too small or an argument is empty. */
size_t bg_chunk_encode(const BlockId *blocks, size_t count, unsigned char *out, size_t capacity);

/* Rebuilds count blocks from an encoded run list. Refuses truncated data, an
 * unknown block id, a zero-length run and a run that would overflow. */
bool bg_chunk_decode(const unsigned char *in, size_t size, BlockId *blocks, size_t count);

#endif /* BLOCKFORGE_C_CHUNKCODEC_H */
