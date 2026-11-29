#ifndef BLOCKFORGE_C_WINDOWSIZE_H
#define BLOCKFORGE_C_WINDOWSIZE_H

/* Windowed sizes the settings screen cycles through. A fullscreen window uses
 * the monitor's mode instead, but this table is remembered so leaving
 * fullscreen restores the size the player picked.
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

#endif /* BLOCKFORGE_C_WINDOWSIZE_H */
