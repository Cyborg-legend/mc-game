/* Headless check: the world list's three orders and the naming tools. Sorting
 * must be a permutation of the slots, a total order with stable ties, and must
 * put never-played worlds last; a copied or renamed world must never share a
 * name with another one, whatever case or length the player typed. */
#include "worldlist.h"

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

static void entry(BgWorldMeta *meta, int id, const char *name, uint64_t played) {
    memset(meta, 0, sizeof(*meta));
    meta->id = id;
    snprintf(meta->name, sizeof(meta->name), "%s", name);
    meta->seed = 100u + (uint64_t)id;
    meta->dimension = 0;
    meta->played = played;
}

static int same_order(const int *order, const int *wanted, int count) {
    for (int i = 0; i < count; ++i) {
        if (order[i] != wanted[i]) {
            return 0;
        }
    }
    return 1;
}

static int is_permutation(const int *order, int count) {
    int seen[16];
    if (count < 0 || count > 16) {
        return 0;
    }
    memset(seen, 0, sizeof(seen));
    for (int i = 0; i < count; ++i) {
        if (order[i] < 0 || order[i] >= count || seen[order[i]]) {
            return 0;
        }
        seen[order[i]] = 1;
    }
    return 1;
}

int main(void) {
    /* --- order names and the cycle --- */
    expect(strcmp(bg_world_sort_name(BG_WORLD_SORT_RECENT), "RECENT") == 0,
           "recent order is named");
    expect(strcmp(bg_world_sort_name(BG_WORLD_SORT_NAME), "NAME") == 0, "name order is named");
    expect(strcmp(bg_world_sort_name(BG_WORLD_SORT_CREATED), "CREATED") == 0,
           "created order is named");
    expect(bg_world_sort_name(-1)[0] == '\0', "an unknown order has no name");
    expect(bg_world_sort_name(BG_WORLD_SORT_COUNT)[0] == '\0',
           "an order past the end has no name");
    expect(bg_world_sort_next(BG_WORLD_SORT_RECENT) == BG_WORLD_SORT_NAME, "recent -> name");
    expect(bg_world_sort_next(BG_WORLD_SORT_NAME) == BG_WORLD_SORT_CREATED, "name -> created");
    expect(bg_world_sort_next(BG_WORLD_SORT_CREATED) == BG_WORLD_SORT_RECENT,
           "created wraps back to recent");
    expect(bg_world_sort_next(99) == BG_WORLD_SORT_NAME, "an unknown order restarts the cycle");
    expect(bg_world_sort_clamp(-5) == BG_WORLD_SORT_RECENT, "an unknown order clamps");
    expect(bg_world_sort_clamp(BG_WORLD_SORT_NAME) == BG_WORLD_SORT_NAME,
           "a known order is left alone");

    /* --- RECENT: newest first, never played last, ties by slot id --- */
    BgWorldMeta meta[6];
    entry(&meta[0], 4, "Delta", 500);
    entry(&meta[1], 2, "alpha", 0);
    entry(&meta[2], 7, "Bravo", 900);
    entry(&meta[3], 1, "charlie", 500);
    entry(&meta[4], 9, "Echo", 0);
    entry(&meta[5], 3, "Bravo", 900);
    int order[6];

    expect(bg_world_order(meta, 6, BG_WORLD_SORT_RECENT, order) == 6, "recent orders all six");
    expect(is_permutation(order, 6), "recent order is a permutation of the slots");
    expect(same_order(order, (const int[]){ 5, 2, 3, 0, 1, 4 }, 6),
           "recent puts the newest first and the never-played last");

    expect(bg_world_order(meta, 6, BG_WORLD_SORT_NAME, order) == 6, "name orders all six");
    expect(is_permutation(order, 6), "name order is a permutation of the slots");
    expect(same_order(order, (const int[]){ 1, 5, 2, 3, 0, 4 }, 6),
           "name sorts case-insensitively and ties by slot id");

    expect(bg_world_order(meta, 6, BG_WORLD_SORT_CREATED, order) == 6, "created orders all six");
    expect(same_order(order, (const int[]){ 3, 1, 5, 0, 2, 4 }, 6),
           "created sorts by slot id, oldest first");

    /* --- an unknown order behaves like RECENT rather than nothing --- */
    int unknown[6];
    expect(bg_world_order(meta, 6, 42, unknown) == 6, "an unknown order still orders");
    expect(same_order(unknown, (const int[]){ 5, 2, 3, 0, 1, 4 }, 6),
           "an unknown order falls back to recent");

    /* --- a tie in every field keeps input order --- */
    BgWorldMeta twins[3];
    entry(&twins[0], 5, "Same", 10);
    entry(&twins[1], 5, "Same", 10);
    entry(&twins[2], 5, "Same", 10);
    for (int s = 0; s < BG_WORLD_SORT_COUNT; ++s) {
        int twin_order[3];
        bg_world_order(twins, 3, s, twin_order);
        expect(same_order(twin_order, (const int[]){ 0, 1, 2 }, 3),
               "identical worlds keep their order");
    }

    /* --- compare agrees with the order it belongs to --- */
    expect(bg_world_compare(BG_WORLD_SORT_RECENT, &meta[2], &meta[0]) < 0,
           "the newer world compares first");
    expect(bg_world_compare(BG_WORLD_SORT_RECENT, &meta[1], &meta[4]) < 0,
           "never-played worlds break their tie by slot id");
    expect(bg_world_compare(BG_WORLD_SORT_NAME, &meta[1], &meta[2]) < 0,
           "names compare without regard to case");
    expect(bg_world_compare(BG_WORLD_SORT_CREATED, &meta[3], &meta[0]) < 0,
           "older slots compare first");
    expect(bg_world_compare(BG_WORLD_SORT_NAME, &meta[0], &meta[0]) == 0,
           "a world ties with itself");
    expect(bg_world_compare(BG_WORLD_SORT_NAME, NULL, &meta[0]) == 0,
           "no world, no comparison");

    /* --- degenerate inputs --- */
    expect(bg_world_order(NULL, 3, BG_WORLD_SORT_NAME, order) == 0, "no worlds to order");
    expect(bg_world_order(meta, 0, BG_WORLD_SORT_NAME, order) == 0, "an empty list orders to 0");
    expect(bg_world_order(meta, -4, BG_WORLD_SORT_NAME, order) == 0,
           "a nonsense count orders to 0");
    expect(bg_world_order(meta, 2, BG_WORLD_SORT_NAME, NULL) == 0, "nowhere to write no order");
    expect(bg_world_order(meta, 1, BG_WORLD_SORT_NAME, order) == 1 && order[0] == 0,
           "one world orders to itself");

    /* --- finding a name --- */
    expect(bg_world_find_name(meta, 6, "bravo", -1) == 2, "names match ignoring case");
    expect(bg_world_find_name(meta, 6, "bravo", 2) == 5, "a skipped slot is not matched");
    expect(bg_world_find_name(meta, 6, "zulu", -1) == -1, "an unused name is not found");
    expect(bg_world_find_name(meta, 6, "delta", -1) == 0, "a name is found by value");
    expect(bg_world_find_name(meta, 6, "", -1) == -1, "an empty name is not found");
    expect(bg_world_find_name(NULL, 6, "delta", -1) == -1, "no list, no name");
    expect(bg_world_find_name(meta, 6, NULL, -1) == -1, "no name, no match");

    /* --- unique names --- */
    char out[BG_WORLD_NAME_MAX];
    expect(bg_world_unique_name(meta, 6, "Foxtrot", out, sizeof(out)) == out,
           "a unique name writes into the buffer");
    expect(strcmp(out, "Foxtrot") == 0, "a free name is kept as typed");

    expect(bg_world_unique_name(meta, 6, "Bravo", out, sizeof(out)) == out,
           "a taken name gets a suffix");
    expect(strcmp(out, "Bravo (2)") == 0, "the first free suffix is (2)");

    BgWorldMeta taken[4];
    entry(&taken[0], 1, "Bravo", 0);
    entry(&taken[1], 2, "bravo (2)", 0);
    entry(&taken[2], 3, "Bravo (3)", 0);
    entry(&taken[3], 4, "Other", 0);
    expect(bg_world_unique_name(taken, 4, "Bravo", out, sizeof(out)) == out,
           "a heavily used name still resolves");
    expect(strcmp(out, "Bravo (4)") == 0, "the next unused number is chosen");

    /* Long names lose their tail, not the suffix, so the two copies stay
     * distinguishable on screen. */
    char long_base[BG_WORLD_NAME_MAX];
    memset(long_base, 'x', sizeof(long_base) - 1);
    long_base[sizeof(long_base) - 1] = '\0';
    BgWorldMeta long_meta[1];
    entry(&long_meta[0], 1, long_base, 0);
    char long_out[BG_WORLD_NAME_MAX];
    bg_world_unique_name(long_meta, 1, long_base, long_out, sizeof(long_out));
    expect(strlen(long_out) <= sizeof(long_out) - 1, "a long name still fits the buffer");
    expect(strstr(long_out, "(2)") != NULL, "a truncated name keeps its copy number");

    expect(bg_world_unique_name(meta, 6, "Bravo", out, 6) == out, "a tiny buffer is still written");
    expect(strlen(out) <= 5, "a tiny buffer is not overrun");
    expect(bg_world_unique_name(meta, 6, "Bravo", NULL, 8) == NULL, "nowhere to write, no name");
    expect(bg_world_unique_name(meta, 6, "Bravo", out, 0) == NULL, "a zero buffer writes nothing");
    expect(bg_world_unique_name(meta, 6, NULL, out, sizeof(out)) == out,
           "a missing name still resolves");
    expect(out[0] == '\0', "a missing name becomes a blank, which is free here");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
