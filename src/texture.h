#ifndef BLOCKFORGE_C_TEXTURE_H
#define BLOCKFORGE_C_TEXTURE_H

#include <stdbool.h>
#include <stddef.h>

/* Decodes a PNG or a BMP into a freshly allocated RGBA buffer. PNGs must be
 * 8-bit and non-interlaced (grey, grey+alpha, RGB, RGBA or palette); BMPs must
 * be uncompressed 24- or 32-bit. The caller frees *rgba. */
bool texture_load_rgba(const char *path, unsigned char **rgba, int *width, int *height);

/* Nearest-neighbour scales an image into one tile of a larger RGBA image. */
void texture_blit_tile(unsigned char *dst, int dst_width, int dst_height, int tile_x,
                       int tile_y, int tile_px, const unsigned char *src, int src_width,
                       int src_height);

/* Paints textures/atlas.(png|bmp) and textures/tile_NN.(png|bmp) over an atlas
 * that was already painted in code. Returns how many images were applied; a
 * missing folder or unreadable file is not an error, the painted tile stays. */
int texture_apply_overrides(unsigned char *rgba, int atlas_width, int atlas_height,
                            int tile_pixels);

/* Texture packs are .zip archives. They are found automatically in
 * texturepacks/ (selected.txt names one, otherwise pack.zip or default.zip), or
 * in textures/pack.zip. Inside, any .png/.bmp whose file name matches a tile
 * name (stone.png, grass_top.png, item_stick.png, ...) is painted over that
 * tile at any folder depth, and a full-size atlas.png repaints the whole atlas.
 * Returns how many images were applied; source receives the pack path used. */
int texture_apply_pack(unsigned char *rgba, int atlas_width, int atlas_height, int tile_pixels,
                       const char *const *tile_names, int tile_name_count, char *source,
                       size_t source_size);

/* Whether a stored (uncompressed) pack entry can be copied whole. A stored
 * entry holds its payload verbatim, so the two sizes in the archive must agree
 * and the bytes must lie inside the file; a pack that claims more than it
 * holds is refused instead of read past its own data. */
bool bg_texture_stored_entry_fits(size_t archive_size, size_t data_offset,
                                  size_t compressed_size, size_t uncompressed_size);

/* Pins the pack to one path instead of the automatic search. NULL resumes the
 * automatic search. */
void texture_pack_select(const char *path);

/* Names the .zip files in texturepacks/, sorted, so a menu can offer them.
 * Returns how many were written (at most max). */
#define BG_TEXTURE_PACK_NAME_MAX 64
#define BG_TEXTURE_PACK_LIST_MAX 32
int texture_pack_list(char names[][BG_TEXTURE_PACK_NAME_MAX], int max);

#endif /* BLOCKFORGE_C_TEXTURE_H */
