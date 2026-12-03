/* Builds a real .zip texture pack on disk and checks that named tile images
 * inside it land on the right atlas tiles, whether the entry is stored or
 * DEFLATE-compressed and whatever folder it sits in. */

#include "texture.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

static int g_failures;

#define CHECK(condition, what)                                             \
    do {                                                                   \
        if (!(condition)) {                                                \
            fprintf(stderr, "FAIL: %s\n", what);                           \
            ++g_failures;                                                  \
        }                                                                  \
    } while (0)

/* ------------------------------------------------------------ byte buffer */

typedef struct {
    unsigned char *data;
    size_t size;
    size_t capacity;
} Buffer;

static void buf_put(Buffer *buffer, const void *bytes, size_t count) {
    if (buffer->size + count > buffer->capacity) {
        size_t next = buffer->capacity ? buffer->capacity : 256;
        while (next < buffer->size + count) {
            next *= 2;
        }
        unsigned char *grown = (unsigned char *)realloc(buffer->data, next);
        if (!grown) {
            fprintf(stderr, "out of memory\n");
            exit(2);
        }
        buffer->data = grown;
        buffer->capacity = next;
    }
    memcpy(buffer->data + buffer->size, bytes, count);
    buffer->size += count;
}

static void buf_u16(Buffer *buffer, unsigned value) {
    const unsigned char bytes[2] = { (unsigned char)(value & 0xFFu),
                                     (unsigned char)((value >> 8) & 0xFFu) };
    buf_put(buffer, bytes, 2);
}

static void buf_u32(Buffer *buffer, unsigned value) {
    const unsigned char bytes[4] = { (unsigned char)(value & 0xFFu),
                                     (unsigned char)((value >> 8) & 0xFFu),
                                     (unsigned char)((value >> 16) & 0xFFu),
                                     (unsigned char)((value >> 24) & 0xFFu) };
    buf_put(buffer, bytes, 4);
}

/* PNG lengths and dimensions are big-endian, unlike the zip fields. */
static void buf_be32(Buffer *buffer, unsigned value) {
    const unsigned char bytes[4] = { (unsigned char)((value >> 24) & 0xFFu),
                                     (unsigned char)((value >> 16) & 0xFFu),
                                     (unsigned char)((value >> 8) & 0xFFu),
                                     (unsigned char)(value & 0xFFu) };
    buf_put(buffer, bytes, 4);
}

/* ---------------------------------------------------------------- zip out */

typedef struct {
    const char *name;
    const unsigned char *bytes;
    size_t size;       /* bytes as stored in the archive */
    size_t plain_size; /* bytes after decompression */
    unsigned method;   /* 0 stored, 8 deflate */
    unsigned offset;
} Entry;

static bool write_zip(const char *path, Entry *entries, int count) {
    Buffer out;
    memset(&out, 0, sizeof(out));

    for (int i = 0; i < count; ++i) {
        Entry *entry = &entries[i];
        const size_t name_length = strlen(entry->name);
        entry->offset = (unsigned)out.size;
        buf_u32(&out, 0x04034b50u);          /* local file header */
        buf_u16(&out, 20);                   /* version needed */
        buf_u16(&out, 0);                    /* flags */
        buf_u16(&out, entry->method);
        buf_u16(&out, 0);                    /* time */
        buf_u16(&out, 0);                    /* date */
        buf_u32(&out, 0);                    /* crc, the reader does not check */
        buf_u32(&out, (unsigned)entry->size);       /* compressed */
        buf_u32(&out, (unsigned)entry->plain_size); /* uncompressed */
        buf_u16(&out, (unsigned)name_length);
        buf_u16(&out, 0);                     /* extra */
        buf_put(&out, entry->name, name_length);
        buf_put(&out, entry->bytes, entry->size);
    }

    const size_t directory_start = out.size;
    for (int i = 0; i < count; ++i) {
        Entry *entry = &entries[i];
        const size_t name_length = strlen(entry->name);
        buf_u32(&out, 0x02014b50u);           /* central directory header */
        buf_u16(&out, 20);                    /* version made by */
        buf_u16(&out, 20);                    /* version needed */
        buf_u16(&out, 0);                     /* flags */
        buf_u16(&out, entry->method);
        buf_u16(&out, 0);
        buf_u16(&out, 0);
        buf_u32(&out, 0);
        buf_u32(&out, (unsigned)entry->size);
        buf_u32(&out, (unsigned)entry->plain_size);
        buf_u16(&out, (unsigned)name_length);
        buf_u16(&out, 0);                      /* extra */
        buf_u16(&out, 0);                      /* comment */
        buf_u16(&out, 0);                      /* disk */
        buf_u16(&out, 0);                      /* internal attrs */
        buf_u32(&out, 0);                      /* external attrs */
        buf_u32(&out, entry->offset);
        buf_put(&out, entry->name, name_length);
    }
    const size_t directory_size = out.size - directory_start;

    buf_u32(&out, 0x06054b50u);                /* end of central directory */
    buf_u16(&out, 0);
    buf_u16(&out, 0);
    buf_u16(&out, (unsigned)count);
    buf_u16(&out, (unsigned)count);
    buf_u32(&out, (unsigned)directory_size);
    buf_u32(&out, (unsigned)directory_start);
    buf_u16(&out, 0);

    bool ok = false;
    FILE *file = fopen(path, "wb");
    if (file) {
        ok = fwrite(out.data, 1, out.size, file) == out.size;
        fclose(file);
    }
    free(out.data);
    return ok;
}

/* --------------------------------------------------------------- images */

/* A 2x2 uncompressed 24-bit BMP in one colour. */
static size_t make_bmp(unsigned char *out, unsigned char r, unsigned char g, unsigned char b) {
    const size_t row_bytes = 8; /* 2 px * 3 bytes, padded to 4 */
    const size_t pixel_bytes = row_bytes * 2;
    const size_t total = 54 + pixel_bytes;
    memset(out, 0, total);
    out[0] = 'B';
    out[1] = 'M';
    out[2] = (unsigned char)(total & 0xFFu);
    out[3] = (unsigned char)((total >> 8) & 0xFFu);
    out[4] = (unsigned char)((total >> 16) & 0xFFu);
    out[5] = (unsigned char)((total >> 24) & 0xFFu);
    out[10] = 54;
    out[14] = 40;
    out[18] = 2;  /* width */
    out[22] = 2;  /* height */
    out[26] = 1;  /* planes */
    out[28] = 24; /* bits per pixel */
    for (int y = 0; y < 2; ++y) {
        unsigned char *row = out + 54 + (size_t)y * row_bytes;
        for (int x = 0; x < 2; ++x) {
            row[x * 3 + 0] = b;
            row[x * 3 + 1] = g;
            row[x * 3 + 2] = r;
        }
    }
    return total;
}

/* A 2x2 RGBA PNG whose IDAT is a zlib stream with one stored DEFLATE block, so
 * the pack reader's DEFLATE path is exercised without needing a compressor. */
static size_t make_png(unsigned char *out, unsigned char r, unsigned char g, unsigned char b) {
    unsigned char scanlines[18];
    memset(scanlines, 0, sizeof(scanlines));
    for (int y = 0; y < 2; ++y) {
        unsigned char *line = scanlines + (size_t)y * 9;
        line[0] = 0; /* filter: none */
        for (int x = 0; x < 2; ++x) {
            line[1 + x * 4 + 0] = r;
            line[1 + x * 4 + 1] = g;
            line[1 + x * 4 + 2] = b;
            line[1 + x * 4 + 3] = 255;
        }
    }
    unsigned char deflate[64];
    size_t deflate_size = 0;
    deflate[deflate_size++] = 0x01;                    /* final, stored */
    deflate[deflate_size++] = (unsigned char)(sizeof(scanlines) & 0xFFu);
    deflate[deflate_size++] = (unsigned char)((sizeof(scanlines) >> 8) & 0xFFu);
    deflate[deflate_size++] = (unsigned char)(~sizeof(scanlines) & 0xFFu);
    deflate[deflate_size++] = (unsigned char)((~sizeof(scanlines) >> 8) & 0xFFu);
    memcpy(deflate + deflate_size, scanlines, sizeof(scanlines));
    deflate_size += sizeof(scanlines);

    Buffer png;
    memset(&png, 0, sizeof(png));
    static const unsigned char signature[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    buf_put(&png, signature, sizeof(signature));

    buf_be32(&png, 13);
    buf_put(&png, "IHDR", 4);
    buf_be32(&png, 2);                      /* width */
    buf_be32(&png, 2);                      /* height */
    png.data[png.size++] = 8;               /* bit depth */
    png.data[png.size++] = 6;               /* RGBA */
    png.data[png.size++] = 0;               /* compression */
    png.data[png.size++] = 0;               /* filter */
    png.data[png.size++] = 0;               /* interlace */
    buf_u32(&png, 0);                       /* crc, unchecked */

    const size_t idat_size = deflate_size + 2;
    buf_be32(&png, (unsigned)idat_size);
    buf_put(&png, "IDAT", 4);
    png.data[png.size++] = 0x78;            /* zlib header */
    png.data[png.size++] = 0x01;
    buf_put(&png, deflate, deflate_size);
    buf_u32(&png, 0);                       /* adler32, unchecked */

    buf_be32(&png, 0);
    buf_put(&png, "IEND", 4);
    buf_be32(&png, 0);

    memcpy(out, png.data, png.size);
    const size_t size = png.size;
    free(png.data);
    return size;
}

/* ---------------------------------------------------------------- checks */

/* The stored-entry rule, checked on its own so a pack that lies about its
 * sizes is refused by arithmetic rather than by reading past its own data. */
static void check_stored_entry_rule(void) {
    /* A small archive holding one entry whose data starts at 43. */
    CHECK(bg_texture_stored_entry_fits(120, 43, 4, 4), "a stored entry that fits is accepted");
    CHECK(!bg_texture_stored_entry_fits(120, 43, 4, 500000),
          "an entry claiming more bytes than it stores is refused");
    CHECK(!bg_texture_stored_entry_fits(120, 43, 6, 4),
          "an entry whose two sizes disagree is refused");
    CHECK(!bg_texture_stored_entry_fits(120, 118, 4, 4),
          "an entry running past the end of the archive is refused");
    CHECK(!bg_texture_stored_entry_fits(120, 500, 4, 4),
          "an entry starting past the end of the archive is refused");
    CHECK(bg_texture_stored_entry_fits(120, 120, 0, 0), "an empty entry at the end is harmless");
    CHECK(!bg_texture_stored_entry_fits(SIZE_MAX, SIZE_MAX - 2, 10, 10),
          "a size that would wrap is refused");
}

static void expect_pixel(const unsigned char *atlas, int atlas_width, int x, int y,
                         unsigned char r, unsigned char g, unsigned char b, const char *what) {
    const unsigned char *p = atlas + ((size_t)y * (size_t)atlas_width + (size_t)x) * 4;
    if (p[0] != r || p[1] != g || p[2] != b) {
        fprintf(stderr, "FAIL: %s at (%d,%d) was %u,%u,%u\n", what, x, y, p[0], p[1], p[2]);
        ++g_failures;
    }
}

int main(void) {
    const char *path = "check_texturepack_pack.zip";
    unsigned char bmp[128];
    unsigned char png[256];
    const size_t bmp_size = make_bmp(bmp, 200, 30, 20);
    const size_t png_size = make_png(png, 20, 200, 40);

    /* A zip DEFLATE entry compresses the whole file, so wrap the PNG in a
     * stored DEFLATE block to stand in for a real packer's output. */
    unsigned char deflated[512];
    size_t deflated_size = 0;
    deflated[deflated_size++] = 0x01; /* final, stored block */
    deflated[deflated_size++] = (unsigned char)(png_size & 0xFFu);
    deflated[deflated_size++] = (unsigned char)((png_size >> 8) & 0xFFu);
    deflated[deflated_size++] = (unsigned char)(~png_size & 0xFFu);
    deflated[deflated_size++] = (unsigned char)((~png_size >> 8) & 0xFFu);
    memcpy(deflated + deflated_size, png, png_size);
    deflated_size += png_size;

    Entry entries[3];
    memset(entries, 0, sizeof(entries));
    entries[0].name = "assets/texture/stone.bmp"; /* stored, nested folder */
    entries[0].bytes = bmp;
    entries[0].size = bmp_size;
    entries[0].plain_size = bmp_size;
    entries[0].method = 0;
    entries[1].name = "textures/block/Dirt.PNG"; /* deflate, mixed case */
    entries[1].bytes = deflated;
    entries[1].size = deflated_size;
    entries[1].plain_size = png_size;
    entries[1].method = 8;
    entries[2].name = "readme.txt"; /* must be ignored */
    entries[2].bytes = (const unsigned char *)"not art";
    entries[2].size = 7;
    entries[2].plain_size = 7;
    entries[2].method = 0;

    CHECK(write_zip(path, entries, 3), "wrote a texture pack zip");

    /* The atlas is 4x4 tiles of 4 px, enough to prove the addressing. */
    enum { TILE = 4, COLS = 4, WIDTH = TILE * COLS, HEIGHT = TILE * COLS };
    static const char *const names[] = { NULL, "stone", "dirt", "grass_top" };
    unsigned char atlas[WIDTH * HEIGHT * 4];
    memset(atlas, 0, sizeof(atlas));

    texture_pack_select(path);
    char source[256];
    const int applied = texture_apply_pack(atlas, WIDTH, HEIGHT, TILE, names, 4, source,
                                           sizeof(source));
    CHECK(applied == 2, "two named tiles were applied");
    CHECK(strcmp(source, path) == 0, "the pack path is reported back");
    expect_pixel(atlas, WIDTH, TILE + 1, 1, 200, 30, 20, "stone tile");
    expect_pixel(atlas, WIDTH, 2 * TILE + 1, 1, 20, 200, 40, "dirt tile");
    /* No art for grass_top: that tile must stay untouched. */
    const unsigned char *untouched = atlas + ((size_t)TILE * (size_t)WIDTH + 0) * 4;
    CHECK(untouched[0] == 0 && untouched[1] == 0 && untouched[2] == 0 && untouched[3] == 0,
          "a named tile with no image is left alone");

    check_stored_entry_rule();

    /* The same lie, end to end: an archive whose stored entry claims 500 KB of
     * payload while its data is four bytes long. Nothing may be applied, and the
     * atlas must not be read past the file. */
    const char *bad_path = "check_texturepack_bad.zip";
    Entry bad;
    memset(&bad, 0, sizeof(bad));
    bad.name = "stone.bmp";
    bad.bytes = bmp;
    bad.size = 4;
    bad.plain_size = 500000;
    bad.method = 0;
    CHECK(write_zip(bad_path, &bad, 1), "wrote an archive that lies about its sizes");
    texture_pack_select(bad_path);
    memset(atlas, 0, sizeof(atlas));
    const int lied = texture_apply_pack(atlas, WIDTH, HEIGHT, TILE, names, 4, source,
                                        sizeof(source));
    CHECK(lied == 0, "a lying stored entry applies nothing");
    expect_pixel(atlas, WIDTH, TILE + 1, 1, 0, 0, 0, "the atlas is untouched by it");
    texture_pack_select(NULL);
    remove(bad_path);

    /* Selection is a setting, so clearing it must fall back cleanly. */
    texture_pack_select(NULL);
    memset(atlas, 0, sizeof(atlas));
    const int without = texture_apply_pack(atlas, WIDTH, HEIGHT, TILE, names, 4, source,
                                           sizeof(source));
    CHECK(without == 0, "no pack in texturepacks/ means nothing is applied");

    /* The settings screen lists texturepacks/*.zip, sorted, ignoring anything
     * that is not an archive. */
#ifdef _WIN32
    _mkdir("texturepacks");
#else
    mkdir("texturepacks", 0755);
#endif
    CHECK(write_zip("texturepacks/bravo.zip", entries, 1), "wrote a second pack");
    CHECK(write_zip("texturepacks/alpha.zip", entries, 1), "wrote a third pack");
    FILE *notes = fopen("texturepacks/notes.txt", "wb");
    if (notes) {
        fputs("not a pack", notes);
        fclose(notes);
    }
    static char listed[BG_TEXTURE_PACK_LIST_MAX][BG_TEXTURE_PACK_NAME_MAX];
    const int packs = texture_pack_list(listed, BG_TEXTURE_PACK_LIST_MAX);
    CHECK(packs == 2, "only .zip files are listed");
    CHECK(packs == 2 && strcmp(listed[0], "alpha.zip") == 0 &&
              strcmp(listed[1], "bravo.zip") == 0,
          "the pack list is sorted by name");
    CHECK(texture_pack_list(listed, 1) == 1, "the pack list honours its limit");

    /* A listed pack can be pinned by path and painted straight away, which is
     * what the settings picker does at runtime. */
    texture_pack_select("texturepacks/alpha.zip");
    memset(atlas, 0, sizeof(atlas));
    const int picked = texture_apply_pack(atlas, WIDTH, HEIGHT, TILE, names, 4, source,
                                          sizeof(source));
    CHECK(picked == 1, "a pack chosen from the list is applied");
    expect_pixel(atlas, WIDTH, TILE + 1, 1, 200, 30, 20, "stone from the chosen pack");
    texture_pack_select(NULL);

    remove("texturepacks/bravo.zip");
    remove("texturepacks/alpha.zip");
    remove("texturepacks/notes.txt");
#ifdef _WIN32
    _rmdir("texturepacks");
#else
    rmdir("texturepacks");
#endif

    remove(path);
    if (g_failures) {
        fprintf(stderr, "%d texture pack check(s) failed\n", g_failures);
        return 1;
    }
    printf("texture pack checks passed\n");
    return 0;
}
