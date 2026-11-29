#ifndef BLOCKFORGE_C_WINDOWSIZE_H
#define BLOCKFORGE_C_WINDOWSIZE_H

/* Windowed sizes the settings screen cycles through. A fullscreen window uses
 * the monitor's mode instead, but this table is remembered so leaving
 * fullscreen restores the size the player picked. The picker skips entries
 * larger than the monitor, so a laptop display is never shown a 2560x1440
 * option.
 *
 * Everything here is pure arithmetic so a headless check can cover it. */

#define BG_WINDOWSIZE_COUNT 4

int bg_windowsize_width(int slot);
int bg_windowsize_height(int slot);

/* Short settings-screen text, e.g. "1280 X 720". */
const char *bg_windowsize_label(int slot);

/* Slot after this one in `direction` (+1 or -1), wrapping. */
int bg_windowsize_next(int slot, int direction);

/* Keep a loaded or stored slot inside the table. */
int bg_windowsize_clamp(int slot);

/* The slot for an exact size, or -1 when it is not in the table. */
int bg_windowsize_find(int width, int height);

/* Largest slot whose size still fits inside a monitor work area, or -1 when
 * even the smallest entry is larger than the display. The settings screen uses
 * it so it never offers a window that would hang off the screen. */
int bg_windowsize_largest_fitting(int work_width, int work_height);

/* Clamp a slot to one the monitor can show. Falls back to the smallest entry
 * when nothing fits, because the game still needs a window. */
int bg_windowsize_fitting(int slot, int work_width, int work_height);

/* Slot after this one in `direction` (+1 or -1), wrapping among the sizes that
 * fit the monitor. */
int bg_windowsize_next_fitting(int slot, int direction, int work_width,
                               int work_height);

#endif /* BLOCKFORGE_C_WINDOWSIZE_H */
