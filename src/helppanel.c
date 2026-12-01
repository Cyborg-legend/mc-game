#include "helppanel.h"

#include <stdio.h>

/* Controls the player cannot rebind: they are fixed keys, mouse buttons or pad
 * buttons. `pad` is the gamepad face, shoulder or menu button that does the
 * same thing; an empty string means the pad has no button for it. */
static const struct {
    const char *label;
    const char *key;
    const char *pad;
} kFixedRows[] = {
    { "MINE / ATTACK", "L MOUSE", "LT" },
    { "PLACE / USE", "R MOUSE", "RT" },
    { "HOTBAR SLOT", "1-9 / WHEEL", "D-PAD" },
    { "SORT ITEMS", "T", "" },
    { "SCREENSHOT", "F2", "" },
    { "DEBUG OVERLAY", "F3", "BACK" },
    { "CONTROLS", "H", "GUIDE/L3" },
    { "PAUSE", "ESC", "START" }
};

/* The pad button each rebindable action answers to, in action order. These come
 * from the pad decode table in gamepad.c, which is fixed. */
static const char *const kActionPads[BG_ACTION_COUNT] = {
    "L STICK", "L STICK", "L STICK", "L STICK", "A", "B", "Y", "LB", "X"
};

#define FIXED_ROWS ((int)(sizeof(kFixedRows) / sizeof(kFixedRows[0])))

static void copy_text(char *out, size_t size, const char *text) {
    if (!out || size == 0) {
        return;
    }
    snprintf(out, size, "%s", text ? text : "");
}

const char *bg_help_pad_label(int action, char *out, size_t size) {
    if (!out || size == 0) {
        return "";
    }
    if (action < 0 || action >= BG_ACTION_COUNT) {
        copy_text(out, size, "");
        return out;
    }
    copy_text(out, size, kActionPads[action]);
    return out;
}

const char *bg_help_key_label(const BgBindings *bindings, int action, char *out, size_t size) {
    if (!out || size == 0) {
        return "";
    }
    if (!bindings || action < 0 || action >= BG_ACTION_COUNT ||
        bindings->keys[action] <= 0) {
        copy_text(out, size, "UNBOUND");
        return out;
    }
    return bindings_key_name(bindings->keys[action], out, size);
}

int bg_help_rows(const BgBindings *bindings, BgHelpRow *rows, int max_rows) {
    if (!rows || max_rows <= 0) {
        return 0;
    }
    int count = 0;
    for (int action = 0; action < BG_ACTION_COUNT && count < max_rows; ++action) {
        BgHelpRow *row = &rows[count++];
        copy_text(row->label, sizeof(row->label), bindings_action_name(action));
        bg_help_key_label(bindings, action, row->key, sizeof(row->key));
        bg_help_pad_label(action, row->pad, sizeof(row->pad));
        row->action = action;
    }
    for (int i = 0; i < FIXED_ROWS && count < max_rows; ++i) {
        BgHelpRow *row = &rows[count++];
        copy_text(row->label, sizeof(row->label), kFixedRows[i].label);
        copy_text(row->key, sizeof(row->key), kFixedRows[i].key);
        copy_text(row->pad, sizeof(row->pad), kFixedRows[i].pad);
        row->action = -1;
    }
    return count;
}

int bg_help_rows_per_column(int panel_height) {
    if (panel_height <= 0) {
        return 1;
    }
    int rows = panel_height / BG_HELP_PITCH;
    if (rows < 1) {
        rows = 1;
    }
    if (rows > BG_HELP_MAX_ROWS) {
        rows = BG_HELP_MAX_ROWS;
    }
    return rows;
}

int bg_help_page_rows(int rows_per_column) {
    const int per_column = rows_per_column < 1 ? 1 : rows_per_column;
    return per_column * BG_HELP_COLUMNS;
}

int bg_help_pages(int count, int rows_per_column) {
    if (count <= 0) {
        return 1;
    }
    const int page_rows = bg_help_page_rows(rows_per_column);
    return (count + page_rows - 1) / page_rows;
}

int bg_help_clamp_page(int page, int pages) {
    if (pages < 1) {
        return 0;
    }
    if (page < 0) {
        return 0;
    }
    if (page >= pages) {
        return pages - 1;
    }
    return page;
}

int bg_help_row_page(int row, int rows_per_column) {
    if (row < 0) {
        return 0;
    }
    return row / bg_help_page_rows(rows_per_column);
}

int bg_help_row_column(int row, int rows_per_column) {
    if (row < 0) {
        return 0;
    }
    const int per_column = rows_per_column < 1 ? 1 : rows_per_column;
    return (row % bg_help_page_rows(per_column)) / per_column;
}

int bg_help_row_line(int row, int rows_per_column) {
    if (row < 0) {
        return 0;
    }
    const int per_column = rows_per_column < 1 ? 1 : rows_per_column;
    return row % per_column;
}
