#ifndef BLOCKFORGE_C_RECIPEBOOK_H
#define BLOCKFORGE_C_RECIPEBOOK_H

#include <stdbool.h>

#include "bg.h"

/* The crafting list is the recipe book. Eighteen rows on one shelf is a lot to
 * scroll through mid-fight, so it can be narrowed to the recipes that can be
 * made right now, or to one kind of thing. The filtering is plain arithmetic
 * over the recipe table, so a headless check can cover it. */

/* Rows the book can show at once. */
#define BG_BOOK_MAX_ROWS 64

typedef enum {
    BG_BOOK_ALL = 0,
    BG_BOOK_CRAFTABLE,
    BG_BOOK_TOOLS,
    BG_BOOK_BUILD,
    BG_BOOK_FOOD,
    BG_BOOK_FILTER_COUNT
} BgBookFilter;

const char *bg_book_filter_name(BgBookFilter filter);

/* The next shelf, wrapping; an out-of-range filter restarts at ALL. */
BgBookFilter bg_book_filter_next(BgBookFilter filter);

/* Whether a recipe belongs on the shelf. CRAFTABLE is decided by can_craft,
 * which the caller gets from recipe_can_craft. The three kind shelves split
 * every recipe once, so nothing is unreachable. */
bool bg_book_matches(BgBookFilter filter, const BgRecipe *recipe, bool can_craft);

/* Fills out[] with the recipe indices the shelf shows, in recipe-table order,
 * and returns how many were written (never more than capacity). */
int bg_book_list(const BgStack *pack, bool near_table, bool near_heat, BgBookFilter filter,
                 int *out, int capacity);

/* Where a recipe sits in the visible list, or -1 when the shelf hides it. */
int bg_book_index_of(const int *list, int count, int recipe);

/* Moves the selection within the visible list by `step`, wrapping; a recipe the
 * shelf hides (or none) starts from the first row for a forward step and the
 * last row for a backward one. Returns -1 when there is nothing to select. */
int bg_book_step(const int *list, int count, int current, int step);

#endif /* BLOCKFORGE_C_RECIPEBOOK_H */
