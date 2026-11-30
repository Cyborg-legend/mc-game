#ifndef BLOCKFORGE_C_WORLDLIST_H
#define BLOCKFORGE_C_WORLDLIST_H

#include <stddef.h>

#include "worldmeta.h"

/* Ordering and naming for the world list. The list is stored in slot order, so
 * the screen can show it sorted without rewriting the file: the caller asks for
 * a permutation and applies it to its own entries. Everything here is plain
 * string and integer work, so a headless check covers all of it. */

typedef enum {
    BG_WORLD_SORT_RECENT = 0, /* most recently played first, never played last */
    BG_WORLD_SORT_NAME,       /* A to Z, ignoring case */
    BG_WORLD_SORT_CREATED,    /* oldest slot first */
    BG_WORLD_SORT_COUNT
} BgWorldSort;

/* "RECENT", "NAME", "CREATED"; empty for an unknown order. */
const char *bg_world_sort_name(int sort);

/* The next order in the cycle; an unknown order starts the cycle again. */
int bg_world_sort_next(int sort);

/* A valid order, so a damaged settings file cannot put the list in no order at
 * all. */
int bg_world_sort_clamp(int sort);

/* Negative when `a` comes before `b` in this order, 0 when they tie. Ties are
 * broken by slot id so the result is stable whatever the input order. */
int bg_world_compare(int sort, const BgWorldMeta *a, const BgWorldMeta *b);

/* Fills `order` with the indices of `metas` in the requested order and returns
 * how many were written. Equal entries keep their input order. Returns 0 for
 * nothing to sort. */
int bg_world_order(const BgWorldMeta *metas, int count, int sort, int *order);

/* Index of the world whose name matches, ignoring case, skipping slot `skip`
 * (pass the world's own index while renaming so it may keep its name).
 * Returns -1 when no other world has that name. */
int bg_world_find_name(const BgWorldMeta *metas, int count, const char *name, int skip);

/* Writes a name not used by any entry: `base` itself when it is free, else the
 * first free "base (2)", "base (3)" and so on. The base is shortened as needed
 * so the suffix fits. Returns `out`, or NULL when there is nowhere to write. */
const char *bg_world_unique_name(const BgWorldMeta *metas, int count, const char *base,
                                 char *out, size_t size);

#endif /* BLOCKFORGE_C_WORLDLIST_H */
