/* Headless check: the recipe book's shelves. EVERY recipe lands on exactly one
 * kind shelf, so nothing is hidden for good; READY follows what the pack can
 * afford; the visible list keeps table order, respects its capacity, and the
 * selection steps and wraps inside it. */
#include "recipebook.h"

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

static int list_for(const BgStack *pack, bool table, bool heat, BgBookFilter filter,
                    int *out, int capacity) {
    return bg_book_list(pack, table, heat, filter, out, capacity);
}

int main(void) {
    BgStack pack[INVENTORY_SLOTS];
    int rows[BG_BOOK_MAX_ROWS];
    int all[BG_BOOK_MAX_ROWS];
    int tools[BG_BOOK_MAX_ROWS];
    int build[BG_BOOK_MAX_ROWS];
    int food[BG_BOOK_MAX_ROWS];

    expect(BG_BOOK_MAX_ROWS >= recipe_count(), "the book can show every recipe at once");

    /* --- the shelf names are labels, and the cycle visits them all --- */
    for (int f = 0; f < BG_BOOK_FILTER_COUNT; ++f) {
        const char *name = bg_book_filter_name((BgBookFilter)f);
        expect(name && name[0] != '\0', "every shelf has a name");
        expect(bg_book_filter_next((BgBookFilter)f) ==
                   (BgBookFilter)((f + 1) % BG_BOOK_FILTER_COUNT),
               "the shelf cycle advances by one");
    }
    expect(bg_book_filter_next((BgBookFilter)BG_BOOK_FILTER_COUNT) == BG_BOOK_ALL,
           "the cycle wraps back to ALL from the end");
    expect(bg_book_filter_next((BgBookFilter)-3) == BG_BOOK_ALL,
           "a bogus shelf restarts from ALL");
    expect(bg_book_filter_name((BgBookFilter)77) != NULL, "a bogus shelf still has a name");

    /* --- a shelf number nobody knows behaves as ALL --- */
    expect(bg_book_matches((BgBookFilter)-1, recipe_at(0), false),
           "a negative shelf matches every recipe");
    expect(bg_book_matches((BgBookFilter)BG_BOOK_FILTER_COUNT, recipe_at(0), false),
           "a shelf past the end matches every recipe");
    expect(bg_book_matches((BgBookFilter)99, recipe_at(2), false),
           "a wild shelf number matches every recipe");
    expect(!bg_book_matches(BG_BOOK_ALL, NULL, false), "a missing recipe matches no shelf");

    /* --- ALL shows every recipe, in table order --- */
    inventory_clear(pack);
    const int all_count = list_for(pack, false, false, BG_BOOK_ALL, all, BG_BOOK_MAX_ROWS);
    expect(all_count == recipe_count(), "ALL shows every recipe");
    int ordered = 1;
    for (int i = 0; i < all_count; ++i) {
        if (all[i] != i) {
            ordered = 0;
        }
    }
    expect(ordered, "ALL keeps recipe-table order");

    /* --- the kind shelves split the book between them, with nothing lost --- */
    const int tool_count = list_for(pack, false, false, BG_BOOK_TOOLS, tools, BG_BOOK_MAX_ROWS);
    const int build_count = list_for(pack, false, false, BG_BOOK_BUILD, build, BG_BOOK_MAX_ROWS);
    const int food_count = list_for(pack, false, false, BG_BOOK_FOOD, food, BG_BOOK_MAX_ROWS);
    expect(tool_count + build_count + food_count == all_count,
           "every recipe sits on exactly one kind shelf");
    expect(tool_count > 0 && build_count > 0 && food_count > 0,
           "every kind shelf has something on it");

    int disjoint = 1;
    for (int i = 0; i < tool_count; ++i) {
        for (int j = 0; j < build_count; ++j) {
            if (tools[i] == build[j]) {
                disjoint = 0;
            }
        }
        if (bg_book_index_of(food, food_count, tools[i]) >= 0) {
            disjoint = 0;
        }
    }
    for (int j = 0; j < build_count; ++j) {
        if (bg_book_index_of(food, food_count, build[j]) >= 0) {
            disjoint = 0;
        }
    }
    expect(disjoint, "no recipe appears on two kind shelves");

    /* The picks are tools, the blocks are not, the cooked meal is food. */
    int found_pick = -1;
    int found_planks = -1;
    int found_cook = -1;
    for (int i = 0; i < recipe_count(); ++i) {
        const BgRecipe *recipe = recipe_at(i);
        if (!recipe) {
            continue;
        }
        if (recipe->output.item == BG_ITEM_WOOD_PICK) {
            found_pick = i;
        } else if (recipe->output.item == BG_PLANKS) {
            found_planks = i;
        } else if (recipe->output.item == BG_ITEM_SEARED_MEAT) {
            found_cook = i;
        }
    }
    expect(found_pick >= 0 && bg_book_index_of(tools, tool_count, found_pick) >= 0,
           "a pick is on the TOOLS shelf");
    expect(found_planks >= 0 && bg_book_index_of(build, build_count, found_planks) >= 0,
           "planks are on the BUILD shelf");
    expect(found_cook >= 0 && bg_book_index_of(food, food_count, found_cook) >= 0,
           "seared meat is on the FOOD shelf");
    expect(bg_book_index_of(tools, tool_count, found_cook) < 0,
           "the food recipe is not on the TOOLS shelf");

    /* --- READY follows the pack --- */
    expect(list_for(pack, false, false, BG_BOOK_CRAFTABLE, rows, BG_BOOK_MAX_ROWS) == 0,
           "an empty pack has nothing ready");
    expect(list_for(NULL, false, false, BG_BOOK_CRAFTABLE, rows, BG_BOOK_MAX_ROWS) == 0,
           "no pack at all has nothing ready");
    expect(list_for(NULL, false, false, BG_BOOK_ALL, rows, BG_BOOK_MAX_ROWS) == recipe_count(),
           "the kind shelves still list without a pack");

    inventory_add(pack, BG_WOOD, 1); /* planks are one click away, not yet made */
    const int ready_before = list_for(pack, false, false, BG_BOOK_CRAFTABLE, rows,
                                      BG_BOOK_MAX_ROWS);
    expect(ready_before == 1, "one affordable recipe is ready");
    expect(rows[0] == found_planks, "the ready row is the plank recipe");

    inventory_add(pack, BG_PLANKS, 3);
    inventory_add(pack, BG_ITEM_STICK, 2);
    const int ready_after = list_for(pack, true, false, BG_BOOK_CRAFTABLE, rows, BG_BOOK_MAX_ROWS);
    expect(ready_after > ready_before, "more materials mean more ready recipes");
    expect(bg_book_index_of(rows, ready_after, found_pick) >= 0,
           "a table brings the pick within reach");

    /* Every READY row really is craftable, and only READY rows are. */
    int ready_ok = 1;
    for (int i = 0; i < ready_after; ++i) {
        const BgRecipe *recipe = recipe_at(rows[i]);
        if (!recipe || !recipe_can_craft(pack, recipe, true, false)) {
            ready_ok = 0;
        }
    }
    expect(ready_ok, "every READY row can actually be crafted");

    int all_ready_ok = 1;
    for (int i = 0; i < all_count; ++i) {
        const BgRecipe *recipe = recipe_at(all[i]);
        if (!recipe) {
            continue;
        }
        const bool can = recipe_can_craft(pack, recipe, true, false);
        if (can && bg_book_index_of(rows, ready_after, all[i]) < 0) {
            all_ready_ok = 0;
        }
    }
    expect(all_ready_ok, "no affordable recipe is missing from READY");

    /* --- the list respects its capacity --- */
    const int capped = list_for(pack, true, false, BG_BOOK_ALL, rows, 3);
    expect(capped == 3, "the list stops at its capacity");
    expect(rows[0] == all[0] && rows[1] == all[1] && rows[2] == all[2],
           "a capped list keeps the first rows in order");
    expect(list_for(pack, true, false, BG_BOOK_ALL, rows, 0) == 0,
           "no room means no rows");
    expect(bg_book_list(pack, true, false, BG_BOOK_ALL, NULL, 8) == 0,
           "no output array means no rows");

    /* --- looking a recipe up --- */
    expect(bg_book_index_of(all, all_count, all[4]) == 4, "a visible recipe is found");
    expect(bg_book_index_of(all, all_count, 9999) < 0, "a missing recipe is not found");
    expect(bg_book_index_of(NULL, 4, 0) < 0, "no list finds nothing");
    expect(bg_book_index_of(all, 0, 0) < 0, "an empty list finds nothing");

    /* --- stepping the selection inside the shelf --- */
    expect(bg_book_step(all, all_count, all[0], 1) == all[1], "down moves to the next row");
    expect(bg_book_step(all, all_count, all[1], -1) == all[0], "up moves to the previous row");
    expect(bg_book_step(all, all_count, all[all_count - 1], 1) == all[0],
           "down wraps to the top");
    expect(bg_book_step(all, all_count, all[0], -1) == all[all_count - 1],
           "up wraps to the bottom");
    expect(bg_book_step(all, 3, all[0], 2) == all[2], "a longer step lands on its row");
    expect(bg_book_step(all, 3, all[2], 2) == all[1], "a longer step wraps");

    /* A selection the shelf hides lands on the first row going down and the
     * last going up, so a filter change never strands the cursor. */
    expect(bg_book_step(rows, ready_after, all[0] + 500, 1) == rows[0],
           "a hidden selection lands on the first visible row");
    expect(bg_book_step(rows, ready_after, all[0] + 500, -1) == rows[ready_after - 1],
           "a hidden selection lands on the last visible row going up");
    expect(bg_book_step(all, all_count, all[0], 0) == all[0], "a zero step keeps the row");
    expect(bg_book_step(all, 0, 0, 1) < 0, "an empty shelf has nothing to select");
    expect(bg_book_step(NULL, 5, 0, 1) < 0, "no list has nothing to select");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
