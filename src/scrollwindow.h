#ifndef BLOCKFORGE_C_SCROLLWINDOW_H
#define BLOCKFORGE_C_SCROLLWINDOW_H

#include <stdbool.h>
#include <stddef.h>

/* A list longer than the screen has to show a window of itself instead of
 * spilling past the buttons underneath. The window keeps whichever row is
 * selected on screen: stepping down past the last visible row scrolls by one,
 * and so does stepping back up past the first, so the selection never
 * disappears off the edge and a click on a visible row always lands on the row
 * the player sees there.
 *
 * Everything here is integer arithmetic over counts and rows, so the headless
 * `scrollwindow` check covers it without a window. */

/* Rows a list can show between `top` and `bottom` at `pitch` pixels a row. Zero
 * for a nonsense pitch or an empty span, so a bad measurement cannot promise
 * rows that are not there. */
int bg_scrollwindow_fit(float top, float bottom, float pitch);

/* Rows that fit between a list top and the row of buttons under it, leaving
 * `gap` pixels of clear space above them. The buttons are asked for their own
 * position, so the list and the button row cannot drift into each other: move
 * the buttons and the list follows. */
int bg_scrollwindow_rows_above(float top, float buttons_y, float gap, float pitch);

/* The first visible row that still shows `selected`. `first` is where the
 * window starts now and comes back clamped to a real window, so a resize, a
 * shorter list or a wrapped selection all end somewhere sane. */
int bg_scrollwindow_first(int first, int selected, int total, int fits);

/* The window after `steps` rows of mouse wheel, positive walking further down
 * the list. It stops at the first and last windows instead of running past
 * them, so one flick at either end does not leave a scroll to undo. */
int bg_scrollwindow_scroll(int first, int steps, int total, int fits);

/* The selection pulled into the window that shows it. A wheel moves the
 * window, not the choice, so without this Enter could play a row that is off
 * screen; clamping here keeps the highlight on a row the player can see. */
int bg_scrollwindow_pick(int first, int choice, int total, int fits);

/* Whether row `index` is inside the window and inside the list. */
bool bg_scrollwindow_visible(int first, int index, int total, int fits);

/* "3-11 OF 24" for a list longer than its window, and "" when every row is on
 * screen, so a short list shows nothing it does not need. Writes into out and
 * returns it. */
const char *bg_scrollwindow_label(int first, int total, int fits, char *out, size_t size);

#endif /* BLOCKFORGE_C_SCROLLWINDOW_H */
