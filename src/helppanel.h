#ifndef BLOCKFORGE_C_HELPPANEL_H
#define BLOCKFORGE_C_HELPPANEL_H

#include <stddef.h>

#include "bindings.h"

/* The in-game controls panel. Rows are built from the live bindings, so a key
 * the player rebound shows its new name, and each row also carries the gamepad
 * button that does the same thing. The panel pages instead of scrolling when
 * the window is too short for every row.
 *
 * Building rows and placing them on a page is plain string and integer work,
 * so the headless `helppanel` check covers it without a window or a GPU. */

#define BG_HELP_COLUMNS 2
#define BG_HELP_MAX_ROWS 32
#define BG_HELP_LABEL_MAX 28
#define BG_HELP_KEY_MAX 16
#define BG_HELP_PAD_MAX 16
#define BG_HELP_PITCH 26 /* layout pixels between two rows */

typedef struct {
    char label[BG_HELP_LABEL_MAX];
    char key[BG_HELP_KEY_MAX];
    char pad[BG_HELP_PAD_MAX]; /* gamepad button, empty when there is none */
    int action;                /* BG_ACTION_*, or -1 for a fixed control */
} BgHelpRow;

/* Fills `rows` with the rebindable actions in their table order, then the fixed
 * mouse and keyboard controls, and returns how many were written. A missing
 * binding table still lists every row, with its actions shown as unbound. */
int bg_help_rows(const BgBindings *bindings, BgHelpRow *rows, int max_rows);

/* The key an action is pressed with ("W", "L SHIFT"), or "UNBOUND" when the
 * table holds no key for it. */
const char *bg_help_key_label(const BgBindings *bindings, int action, char *out, size_t size);

/* The gamepad button for an action ("A", "L STICK"), or "" for an unknown one.
 * Pad buttons are fixed, so rebinding a key never changes this. */
const char *bg_help_pad_label(int action, char *out, size_t size);

/* Rows one column holds in a panel `panel_height` pixels tall. Never fewer than
 * one, so a tiny window pages rather than dividing by zero. */
int bg_help_rows_per_column(int panel_height);

/* How many rows one page holds. */
int bg_help_page_rows(int rows_per_column);

/* Pages needed for `count` rows, always at least one. */
int bg_help_pages(int count, int rows_per_column);

/* A page number inside 0..pages-1; a nonsense page becomes page 0. */
int bg_help_clamp_page(int page, int pages);

/* Where a row lands on the page: which page, which column, which line. */
int bg_help_row_page(int row, int rows_per_column);
int bg_help_row_column(int row, int rows_per_column);
int bg_help_row_line(int row, int rows_per_column);

#endif /* BLOCKFORGE_C_HELPPANEL_H */
