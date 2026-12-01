/* Headless check: the controls panel. Every rebindable action must appear with
 * the key it is actually bound to, the fixed controls must still be listed, and
 * the page arithmetic must put every row on exactly one visible slot without
 * ever dividing by zero on a tiny window. */
#include "helppanel.h"

#include "gamepad.h"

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

static int row_is(const BgHelpRow *row, const char *label, const char *key) {
    return strcmp(row->label, label) == 0 && strcmp(row->key, key) == 0;
}

static int pad_is(const BgHelpRow *row, const char *pad) {
    return strcmp(row->pad, pad) == 0;
}

int main(void) {
    const int total = BG_ACTION_COUNT + 8;

    /* --- every action, with its default key --- */
    BgBindings bindings;
    bindings_default(&bindings);
    BgHelpRow rows[BG_HELP_MAX_ROWS];
    int count = bg_help_rows(&bindings, rows, BG_HELP_MAX_ROWS);
    expect(count == total, "every rebindable action and fixed control is listed");
    expect(row_is(&rows[0], "FORWARD", "W"), "forward shows W");
    expect(rows[0].action == BG_ACTION_FORWARD, "the first row names its action");
    expect(row_is(&rows[1], "BACK", "S"), "back shows S");
    expect(row_is(&rows[2], "LEFT", "A"), "left shows A");
    expect(row_is(&rows[3], "RIGHT", "D"), "right shows D");
    expect(row_is(&rows[4], "JUMP", "SPACE"), "jump shows SPACE");
    expect(row_is(&rows[5], "SPRINT", "L SHIFT"), "sprint shows the shift key");
    expect(row_is(&rows[6], "INVENTORY", "E"), "inventory shows E");
    expect(row_is(&rows[7], "DROP", "Q"), "drop shows Q");
    expect(row_is(&rows[8], "EAT", "F"), "eat shows F");

    /* --- and the pad button that does the same thing --- */
    expect(pad_is(&rows[0], "L STICK"), "forward is the left stick");
    expect(pad_is(&rows[1], "L STICK"), "back is the left stick");
    expect(pad_is(&rows[2], "L STICK"), "left is the left stick");
    expect(pad_is(&rows[3], "L STICK"), "right is the left stick");
    expect(pad_is(&rows[4], "A"), "jump is A");
    expect(pad_is(&rows[5], "B"), "sprint is B");
    expect(pad_is(&rows[6], "Y"), "inventory is Y");
    expect(pad_is(&rows[7], "LB"), "drop is the left bumper");
    expect(pad_is(&rows[8], "X"), "eat is X");

    /* --- the fixed controls come after them --- */
    const int fixed_first = BG_ACTION_COUNT;
    expect(row_is(&rows[fixed_first], "MINE / ATTACK", "L MOUSE"), "mining is the left button");
    expect(rows[fixed_first].action == -1, "a fixed control names no action");
    expect(row_is(&rows[fixed_first + 1], "PLACE / USE", "R MOUSE"), "placing is the right button");
    expect(row_is(&rows[fixed_first + 2], "HOTBAR SLOT", "1-9 / WHEEL"), "hotbar is the number row");
    expect(row_is(&rows[fixed_first + 3], "SORT ITEMS", "T"), "sorting is T");
    expect(row_is(&rows[fixed_first + 4], "SCREENSHOT", "F2"), "screenshots are F2");
    expect(row_is(&rows[fixed_first + 5], "DEBUG OVERLAY", "F3"), "debug is F3");
    expect(row_is(&rows[fixed_first + 6], "CONTROLS", "H"), "the panel says how to open itself");
    expect(row_is(&rows[fixed_first + 7], "PAUSE", "ESC"), "pause is ESC");
    expect(pad_is(&rows[fixed_first], "LT"), "mining is the left trigger");
    expect(pad_is(&rows[fixed_first + 1], "RT"), "placing is the right trigger");
    expect(pad_is(&rows[fixed_first + 2], "D-PAD"), "the hotbar is the d-pad");
    expect(pad_is(&rows[fixed_first + 3], ""), "sorting has no pad button");
    expect(pad_is(&rows[fixed_first + 4], ""), "screenshots have no pad button");
    expect(pad_is(&rows[fixed_first + 5], "BACK"), "debug is Back");
    expect(pad_is(&rows[fixed_first + 6], "GUIDE/L3"), "the panel is Guide or a stick click");
    expect(pad_is(&rows[fixed_first + 7], "START"), "pause is Start");

    /* Every pad label must fit the row's fixed buffer. */
    int pads_fit = 1;
    for (int i = 0; i < count; ++i) {
        if (strlen(rows[i].pad) >= BG_HELP_PAD_MAX) {
            pads_fit = 0;
        }
    }
    expect(pads_fit, "every pad label fits its field");

    /* --- and the pad column is the decoder's own table, not a copy --- */
    int shares = 1;
    for (int i = 0; i < count; ++i) {
        const char *expected =
            rows[i].action >= 0
                ? bg_pad_input_name(bg_pad_action_input(rows[i].action))
                : bg_pad_input_name(bg_pad_control_input(i - BG_ACTION_COUNT));
        if (strcmp(rows[i].pad, expected) != 0) {
            shares = 0;
        }
    }
    expect(shares, "every pad label comes from the shared pad table");
    expect(strcmp(rows[fixed_first + 6].pad,
                  bg_pad_input_name(bg_pad_control_input(BG_PAD_CTRL_CONTROLS))) == 0,
           "the panel button it advertises is the one the decoder reads");

    /* --- a rebound key is the one shown --- */
    expect(bindings_assign(&bindings, BG_ACTION_FORWARD, 'K'), "forward is rebound to K");
    expect(bindings_assign(&bindings, BG_ACTION_SPRINT, 344), "sprint is rebound to right shift");
    count = bg_help_rows(&bindings, rows, BG_HELP_MAX_ROWS);
    expect(row_is(&rows[0], "FORWARD", "K"), "the panel follows a rebound action");
    expect(row_is(&rows[5], "SPRINT", "R SHIFT"), "and a rebound modifier key");
    expect(pad_is(&rows[0], "L STICK"), "while the pad button stays put");
    expect(pad_is(&rows[5], "B"), "because pad buttons cannot be rebound");

    /* --- the pad label on its own --- */
    char pad[BG_HELP_PAD_MAX];
    expect(strcmp(bg_help_pad_label(BG_ACTION_INVENTORY, pad, sizeof(pad)), "Y") == 0,
           "the pad label of an action");
    expect(strcmp(bg_help_pad_label(-1, pad, sizeof(pad)), "") == 0, "no action, no pad button");
    expect(strcmp(bg_help_pad_label(BG_ACTION_COUNT, pad, sizeof(pad)), "") == 0,
           "one past the last action has no pad button");
    expect(strcmp(bg_help_pad_label(0, pad, 0), "") == 0, "a zero buffer returns empty text");

    /* --- an action with no key is shown as unbound, not as key 0 --- */
    bindings.keys[BG_ACTION_DROP] = 0;
    count = bg_help_rows(&bindings, rows, BG_HELP_MAX_ROWS);
    expect(row_is(&rows[7], "DROP", "UNBOUND"), "a missing key reads UNBOUND");

    /* --- a missing table still lists the panel --- */
    count = bg_help_rows(NULL, rows, BG_HELP_MAX_ROWS);
    expect(count == total, "the fixed controls survive a missing table");
    expect(row_is(&rows[0], "FORWARD", "UNBOUND"), "and every action reads UNBOUND");
    expect(pad_is(&rows[0], "L STICK"), "but its pad button is still listed");

    /* --- the row cap is honoured --- */
    expect(bg_help_rows(&bindings, rows, 3) == 3, "a short buffer takes three rows");
    expect(bg_help_rows(&bindings, rows, 0) == 0, "no room, no rows");
    expect(bg_help_rows(&bindings, NULL, 8) == 0, "no buffer, no rows");

    /* --- key labels on their own --- */
    char key[BG_HELP_KEY_MAX];
    bindings_default(&bindings);
    expect(strcmp(bg_help_key_label(&bindings, BG_ACTION_JUMP, key, sizeof(key)), "SPACE") == 0,
           "the key label of an action");
    expect(strcmp(bg_help_key_label(&bindings, -1, key, sizeof(key)), "UNBOUND") == 0,
           "no action, no key");
    expect(strcmp(bg_help_key_label(&bindings, BG_ACTION_COUNT, key, sizeof(key)), "UNBOUND") == 0,
           "one past the last action is unbound");
    expect(strcmp(bg_help_key_label(&bindings, BG_ACTION_EAT, key, 0), "") == 0,
           "a zero buffer returns empty text");

    /* --- how many rows fit --- */
    expect(bg_help_rows_per_column(0) == 1, "a zero-height panel still holds one row");
    expect(bg_help_rows_per_column(-40) == 1, "a negative height holds one row");
    expect(bg_help_rows_per_column(BG_HELP_PITCH) == 1, "one pitch holds one row");
    expect(bg_help_rows_per_column(BG_HELP_PITCH * 4) == 4, "four pitches hold four rows");
    expect(bg_help_rows_per_column(BG_HELP_PITCH * 4 + 25) == 4, "a partial row does not count");
    expect(bg_help_rows_per_column(100000) == BG_HELP_MAX_ROWS, "a huge panel is capped");
    expect(bg_help_page_rows(4) == 8, "a page holds both columns");
    expect(bg_help_page_rows(0) == BG_HELP_COLUMNS, "a nonsense height is one row per column");

    /* --- pages --- */
    expect(bg_help_pages(total, 9) == 1, "seventeen rows fit one page at nine per column");
    expect(bg_help_pages(18, 9) == 1, "exactly a page is one page");
    expect(bg_help_pages(19, 9) == 2, "one row over is a second page");
    expect(bg_help_pages(total, 4) == 3, "seventeen rows need three short pages");
    expect(bg_help_pages(total, 1) == 9, "one row per column pages nine times");
    expect(bg_help_pages(0, 4) == 1, "an empty panel still has a page");
    expect(bg_help_pages(-3, 4) == 1, "a negative count still has a page");

    /* --- page clamping --- */
    expect(bg_help_clamp_page(0, 3) == 0, "the first page stays");
    expect(bg_help_clamp_page(2, 3) == 2, "the last page stays");
    expect(bg_help_clamp_page(-1, 3) == 0, "a negative page becomes the first");
    expect(bg_help_clamp_page(7, 3) == 2, "a page past the end becomes the last");
    expect(bg_help_clamp_page(2, 0) == 0, "no pages means page zero");

    /* --- where a row lands --- */
    expect(bg_help_row_page(0, 4) == 0, "the first row is on page zero");
    expect(bg_help_row_column(0, 4) == 0, "the first row is in the first column");
    expect(bg_help_row_line(0, 4) == 0, "the first row is the first line");
    expect(bg_help_row_line(3, 4) == 3, "the fourth row is the fourth line");
    expect(bg_help_row_column(4, 4) == 1, "the fifth row starts the second column");
    expect(bg_help_row_line(4, 4) == 0, "at its first line");
    expect(bg_help_row_page(8, 4) == 1, "the ninth row starts a second page");
    expect(bg_help_row_page(16, 4) == 2, "the last of seventeen is on the third page");
    expect(bg_help_row_line(16, 4) == 0, "at the top of it");

    /* --- every row is on exactly one slot, and no row is off the end --- */
    for (int per = 1; per <= BG_HELP_MAX_ROWS; per *= 2) {
        const int pages = bg_help_pages(total, per);
        const int page_rows = bg_help_page_rows(per);
        int fits = 1;
        int placed = 0;
        for (int page = 0; page < pages; ++page) {
            int used[BG_HELP_MAX_ROWS * BG_HELP_COLUMNS];
            memset(used, 0, sizeof(used));
            for (int row = 0; row < total; ++row) {
                if (bg_help_row_page(row, per) != page) {
                    continue;
                }
                const int column = bg_help_row_column(row, per);
                const int line = bg_help_row_line(row, per);
                const int slot = line * BG_HELP_COLUMNS + column;
                if (column < 0 || column >= BG_HELP_COLUMNS || line < 0 || line >= per ||
                    slot >= page_rows || used[slot]) {
                    fits = 0;
                    continue;
                }
                used[slot] = 1;
                ++placed;
            }
        }
        expect(fits, "every row has its own slot and none overflows the panel");
        expect(placed == total, "every row is reachable by paging");
    }

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
