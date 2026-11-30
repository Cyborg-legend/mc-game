#include "recipebook.h"

static const char *const kFilterNames[BG_BOOK_FILTER_COUNT] = {
    "ALL", "READY", "TOOLS", "BUILD", "FOOD"
};

const char *bg_book_filter_name(BgBookFilter filter) {
    if (filter < 0 || filter >= BG_BOOK_FILTER_COUNT) {
        return kFilterNames[BG_BOOK_ALL];
    }
    return kFilterNames[filter];
}

BgBookFilter bg_book_filter_next(BgBookFilter filter) {
    const int next = (int)filter;
    if (next < 0 || next >= BG_BOOK_FILTER_COUNT) {
        return BG_BOOK_ALL;
    }
    return (BgBookFilter)((next + 1) % BG_BOOK_FILTER_COUNT);
}

/* Tools are the things you carry to do a job: the picks and the rift key. */
static bool book_is_tool(uint16_t item) {
    return item_pick_tier(item) > 0 || item_durability_max(item) > 0 ||
           item == BG_ITEM_RIFT_KEY;
}

static bool book_is_food(uint16_t item) {
    return bg_hunger_food(item, NULL, NULL);
}

bool bg_book_matches(BgBookFilter filter, const BgRecipe *recipe, bool can_craft) {
    if (!recipe) {
        return false;
    }
    /* A shelf number the book does not know shows everything, the same way its
     * name and its cycle fall back to ALL. */
    if (filter < 0 || filter >= BG_BOOK_FILTER_COUNT) {
        return true;
    }
    switch (filter) {
        case BG_BOOK_CRAFTABLE:
            return can_craft;
        case BG_BOOK_TOOLS:
            return book_is_tool(recipe->output.item);
        case BG_BOOK_FOOD:
            return book_is_food(recipe->output.item);
        case BG_BOOK_BUILD:
            return !book_is_tool(recipe->output.item) && !book_is_food(recipe->output.item);
        case BG_BOOK_ALL:
        default:
            return true;
    }
}

int bg_book_list(const BgStack *pack, bool near_table, bool near_heat, BgBookFilter filter,
                 int *out, int capacity) {
    if (!out || capacity <= 0) {
        return 0;
    }
    int count = 0;
    for (int i = 0; i < recipe_count() && count < capacity; ++i) {
        const BgRecipe *recipe = recipe_at(i);
        if (!recipe) {
            continue;
        }
        /* A pack is needed to judge what is affordable; without one only the
         * kind shelves can answer. */
        const bool can = pack && recipe_can_craft(pack, recipe, near_table, near_heat);
        if (bg_book_matches(filter, recipe, can)) {
            out[count++] = i;
        }
    }
    return count;
}

int bg_book_index_of(const int *list, int count, int recipe) {
    if (!list || count <= 0) {
        return -1;
    }
    for (int i = 0; i < count; ++i) {
        if (list[i] == recipe) {
            return i;
        }
    }
    return -1;
}

int bg_book_step(const int *list, int count, int current, int step) {
    if (!list || count <= 0) {
        return -1;
    }
    const int at = bg_book_index_of(list, count, current);
    if (at < 0) {
        return list[step < 0 ? count - 1 : 0];
    }
    int next = (at + step) % count;
    if (next < 0) {
        next += count;
    }
    return list[next];
}
