#ifndef BLOCKFORGE_C_UISCALE_H
#define BLOCKFORGE_C_UISCALE_H

/* Interface scale. The UI is laid out in "layout pixels" and stretched over
 * the whole framebuffer, so a larger scale makes every menu, the HUD and the
 * debug text bigger on the same display. World rendering is untouched.
 *
 * Everything here is pure arithmetic so a headless check can cover it. */

#define BG_UISCALE_COUNT 4

/* Multiplier for a slot: 0.75, 1.0, 1.25 or 1.5. Out-of-range slots clamp. */
float bg_uiscale_value(int slot);

/* Short settings-screen text, e.g. "100%". */
const char *bg_uiscale_label(int slot);

/* Slot after this one in `direction` (+1 or -1), wrapping. */
int bg_uiscale_next(int slot, int direction);

/* Keep a loaded or stored slot inside the table. */
int bg_uiscale_clamp(int slot);

/* Slot that reads 100%, the default. */
int bg_uiscale_default(void);

/* Layout size for a framebuffer at this scale, never below 320x180 unless the
 * framebuffer itself is smaller. Either output pointer may be NULL. */
void bg_uiscale_layout(int frame_width, int frame_height, int slot, int *ui_width,
                       int *ui_height);

#endif /* BLOCKFORGE_C_UISCALE_H */
