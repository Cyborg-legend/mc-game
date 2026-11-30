#include "worldlist.h"

#include <stdio.h>
#include <string.h>

static int lower_char(int c) {
    return (c >= 'A' && c <= 'Z') ? c + ('a' - 'A') : c;
}

/* Case-insensitive comparison that never leaves the sign of the difference. */
static int name_compare(const char *a, const char *b) {
    while (*a && *b) {
        const int ca = lower_char((unsigned char)*a);
        const int cb = lower_char((unsigned char)*b);
        if (ca != cb) {
            return ca < cb ? -1 : 1;
        }
        ++a;
        ++b;
    }
    if (*a) {
        return 1;
    }
    if (*b) {
        return -1;
    }
    return 0;
}

const char *bg_world_sort_name(int sort) {
    switch (sort) {
        case BG_WORLD_SORT_RECENT:
            return "RECENT";
        case BG_WORLD_SORT_NAME:
            return "NAME";
        case BG_WORLD_SORT_CREATED:
            return "CREATED";
        default:
            return "";
    }
}

int bg_world_sort_clamp(int sort) {
    if (sort < 0 || sort >= BG_WORLD_SORT_COUNT) {
        return BG_WORLD_SORT_RECENT;
    }
    return sort;
}

int bg_world_sort_next(int sort) {
    return (bg_world_sort_clamp(sort) + 1) % BG_WORLD_SORT_COUNT;
}

int bg_world_compare(int sort, const BgWorldMeta *a, const BgWorldMeta *b) {
    if (!a || !b) {
        return 0;
    }
    switch (bg_world_sort_clamp(sort)) {
        case BG_WORLD_SORT_NAME: {
            const int by_name = name_compare(a->name, b->name);
            if (by_name != 0) {
                return by_name;
            }
            break;
        }
        case BG_WORLD_SORT_CREATED:
            break;
        case BG_WORLD_SORT_RECENT:
        default: {
            /* A world that has never been entered is the least recent of all,
             * so it sits after every played world instead of looking new. */
            const int a_never = a->played == 0;
            const int b_never = b->played == 0;
            if (a_never != b_never) {
                return a_never ? 1 : -1;
            }
            if (!a_never && a->played != b->played) {
                return a->played > b->played ? -1 : 1;
            }
            break;
        }
    }
    /* Every order falls back to the slot id, so it is total and stable. */
    if (a->id != b->id) {
        return a->id < b->id ? -1 : 1;
    }
    return 0;
}

int bg_world_order(const BgWorldMeta *metas, int count, int sort, int *order) {
    if (!metas || !order || count <= 0) {
        return 0;
    }
    const int clamped = bg_world_sort_clamp(sort);
    for (int i = 0; i < count; ++i) {
        order[i] = i;
    }
    /* Insertion sort: the list is a handful of worlds, and this keeps equal
     * entries in the order they were read. */
    for (int i = 1; i < count; ++i) {
        const int moving = order[i];
        int j = i - 1;
        while (j >= 0 && bg_world_compare(clamped, &metas[order[j]], &metas[moving]) > 0) {
            order[j + 1] = order[j];
            --j;
        }
        order[j + 1] = moving;
    }
    return count;
}

int bg_world_find_name(const BgWorldMeta *metas, int count, const char *name, int skip) {
    if (!metas || !name || count <= 0) {
        return -1;
    }
    for (int i = 0; i < count; ++i) {
        if (i == skip) {
            continue;
        }
        if (name_compare(metas[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

const char *bg_world_unique_name(const BgWorldMeta *metas, int count, const char *base,
                                 char *out, size_t size) {
    if (!out || size == 0) {
        return NULL;
    }
    if (!base) {
        base = "";
    }
    if (bg_world_find_name(metas, count, base, -1) < 0) {
        snprintf(out, size, "%s", base);
        return out;
    }
    for (int suffix = 2; suffix < 1000; ++suffix) {
        char tail[8];
        snprintf(tail, sizeof(tail), " (%d)", suffix);
        const size_t room = size - 1;
        size_t keep = strlen(base);
        const size_t tail_len = strlen(tail);
        if (keep + tail_len > room) {
            keep = room > tail_len ? room - tail_len : 0;
        }
        char candidate[BG_WORLD_NAME_MAX * 2];
        snprintf(candidate, sizeof(candidate), "%.*s%s", (int)keep, base, tail);
        if (bg_world_find_name(metas, count, candidate, -1) < 0) {
            snprintf(out, size, "%s", candidate);
            return out;
        }
    }
    /* Every numbered name is taken: fall back to the plain base, truncated. */
    snprintf(out, size, "%s", base);
    return out;
}
