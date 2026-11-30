/*
 * modules_check: the checks of the font and the canvas (plan stage 10). Test code only.
 *
 *   modules_check font-own              the font module on a test font of this project's own: glyph numbers and
 *                                       glyphs worked by hand, refusals, the tiles it writes
 *   modules_check canvas-own            the canvas on shapes worked by hand, dot for dot
 *   modules_check font-record IMAGE     every code at both sizes: the module (given the card's font, read here from
 *                                       IMAGE) against the card's own routine run as it is (record.c), byte for byte,
 *                                       and the tiles texel for texel
 *   modules_check canvas-record IMAGE [SEEDS OPS]
 *                                       random drawing (every call, characters from the card's font and of this
 *                                       project's own) on the module and on the card's own routines, the whole bitmap
 *                                       compared after every call, every point read compared, maps compared
 *
 * The card's image is read only here, to run the record and to give the module the font a game would bring. Exit 0 when
 * every check holds, 1 when one fails.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "npce/canvas.h"
#include "npce/font.h"
#include "record.h"

void songs_own(void);
void songs_record(const uint8_t *image, uint32_t seeds, uint32_t steps);

int check_failures;
#define failures check_failures

#define CHECK(cond, ...) do { if (!(cond)) { failures++; if (failures <= 20) { printf("FAIL "); printf(__VA_ARGS__); \
    printf("\n"); } } } while (0)

/* ---- the engine's calls the modules make, kept for the checks ---- */

static uint8_t tile_texels[4096][64];   /* a tile set of 8 x 8 tiles, a byte a texel */
static uint32_t tiles_written;

void npce_tiles_write(npce_tiles t, uint32_t first, const void *data, uint32_t count, npce_tile_format f)
{
    const uint8_t *in = data;

    (void)t;
    for (uint32_t n = 0; n < count && first + n < 4096; n++) {
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++) {
                uint8_t v = 0;

                if (f == NPCE_TILES_PACKED)
                    v = in[n * 64 + y * 8 + x];
                else
                    for (int p = 0; p < 4; p++)
                        v |= (uint8_t)(((in[n * 32 + (p / 2) * 16 + y * 2 + (p & 1)] >> (7 - x)) & 1) << p);
                tile_texels[first + n][y * 8 + x] = v;
            }
        tiles_written++;
    }
}

static npce_map_entry map_entries[64][64];

void npce_map_write(npce_map m, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const npce_map_entry *e)
{
    (void)m;
    for (uint32_t j = 0; j < h; j++)
        for (uint32_t i = 0; i < w; i++)
            if (y + j < 64 && x + i < 64)
                map_entries[y + j][x + i] = e[j * w + i];
}

/* ---- the card's image, for the record and for the font a game would bring ---- */

static uint8_t *image;
static uint16_t card_codes[0x10000];
static uint32_t card_glyph_of[0x10000];
static uint8_t card_bits12[3623 * 24];
static npce_font card16, card12;

/* The card's font as a game converting from it would supply it: its table made by the card's own routine, run on each
 * code; its 16-dot glyphs as they are; its 12-dot glyphs unpacked from two rows in three bytes to a row in two. */
static void load_image(const char *path)
{
    FILE *f = fopen(path, "rb");
    uint32_t n = 0;

    image = malloc(262144);
    if (!f || fread(image, 1, 262144, f) != 262144) {
        printf("FAIL cannot read %s\n", path);
        exit(1);
    }
    fclose(f);
    rec_init(image);
    for (uint32_t code = 0; code < 0x10000; code++) {
        int32_t g = rec_font_index((uint16_t)code);

        if (g >= 0 && g < 3623) {
            card_codes[n] = (uint16_t)code;
            card_glyph_of[n++] = (uint32_t)g;
        }
    }
    for (uint32_t g = 0; g < 3623; g++)
        for (int i = 0; i < 6; i++) {
            const uint8_t *p = image + 0x30000 + g * 18 + 3 * i;
            uint8_t *o = card_bits12 + g * 24 + 4 * i;

            o[0] = p[0];
            o[1] = (uint8_t)(p[1] & 0xF0);
            o[2] = (uint8_t)((p[1] << 4) | (p[2] >> 4));
            o[3] = (uint8_t)(p[2] << 4);
        }
    card16 = (npce_font){ 16, 16, 3623, image + 0x10000, n, card_codes, card_glyph_of };
    card12 = (npce_font){ 12, 12, 3623, card_bits12, n, card_codes, card_glyph_of };
}

/* ---- the font ---- */

/* The tiles a glyph is written as hold its dots: set dots `ink`, the rest `paper`. */
static void check_tiles(const uint8_t glyph[32], const char *what)
{
    npce_tiles t = { 1 };

    npce_font_tiles(t, 0, glyph, 9, 4);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            int set = (glyph[2 * y + x / 8] >> (7 - x % 8)) & 1;
            uint8_t got = tile_texels[(y / 8) * 2 + x / 8][(y % 8) * 8 + x % 8];

            CHECK(got == (set ? 9 : 4), "%s: tile texel (%d, %d) %u, want %u", what, x, y, got, set ? 9 : 4);
        }
}

static void font_own(void)
{
    /* a font of this project's own, 12 x 12, three glyphs, every bit of each row set so the width shows */
    static uint8_t bits[3 * 12 * 2];
    static const uint16_t codes[] = { 0x0041, 0x8140, 0x889F };
    static const uint32_t glyphs[] = { 2, 0, 1 };
    npce_font font = { 12, 12, 3, bits, 3, codes, glyphs };
    uint8_t g[32];

    for (int i = 0; i < 3 * 12 * 2; i++)
        bits[i] = (uint8_t)(i % 2 ? 0xFF : 0xA0 + i / 24);   /* glyph n's rows: A0+n, FF */
    /* code 0x8140 is glyph 0: rows 0-11 A0 F0 (the second byte cut to 12 dots), rows 12-15 clear */
    CHECK(npce_font_glyph(&font, 0x8140, g) == 1, "8140 found");
    for (int r = 0; r < 16; r++)
        CHECK(g[2 * r] == (r < 12 ? 0xA0 : 0) && g[2 * r + 1] == (r < 12 ? 0xF0 : 0), "8140 row %d: %02X %02X", r,
              g[2 * r], g[2 * r + 1]);
    check_tiles(g, "glyph of 8140");
    CHECK(npce_font_glyph(&font, 0x0041, g) == 1 && g[0] == 0xA2 && g[22] == 0xA2 && g[24] == 0, "0041 is glyph 2");
    CHECK(npce_font_glyph(&font, 0x889F, g) == 1 && g[0] == 0xA1, "889F is glyph 1");
    memset(g, 0x5A, 32);
    CHECK(npce_font_glyph(&font, 0x8141, g) == 0 && g[0] == 0x5A, "8141 not held: refused, the buffer untouched");
    CHECK(npce_font_glyph(&font, 0x0040, g) == 0 && npce_font_glyph(&font, 0xFFFF, g) == 0, "codes below and above");
    /* 16 x 16: every dot of every row kept */
    {
        static uint8_t big[2 * 16 * 2];
        static const uint16_t c2[] = { 7, 9 };
        static const uint32_t g2[] = { 1, 0 };
        npce_font f16 = { 16, 16, 2, big, 2, c2, g2 };

        for (int i = 0; i < 64; i++)
            big[i] = (uint8_t)(i * 7);
        CHECK(npce_font_glyph(&f16, 7, g) == 1 && memcmp(g, big + 32, 32) == 0, "16 x 16 glyph 1 as it is");
        CHECK(npce_font_glyph(&f16, 8, g) == 0, "code 8 not held");
    }
    /* a glyph number past the font refused */
    {
        static const uint32_t bad[] = { 2, 0, 3 };
        npce_font f = { 12, 12, 3, bits, 3, codes, bad };

        CHECK(npce_font_glyph(&f, 0x889F, g) == 0, "a glyph past the font's end refused");
    }
}

static void font_record(void)
{
    uint32_t found = 0, refused = 0, past = 0;

    for (uint32_t code = 0; code < 0x10000; code++) {
        for (int twelve = 0; twelve < 2; twelve++) {
            uint8_t want[32], got[32];
            int r = rec_font((uint16_t)code, twelve, want);
            int m = npce_font_glyph(twelve ? &card12 : &card16, (uint16_t)code, got);

            if (r && !m && rec_font_index((uint16_t)code) >= 3623) {
                past++;     /* the card read past its font's glyphs (a first byte of 0xC0): not in the table */
                continue;
            }
            CHECK(r == m, "code %04X at %d dots: the card %s it, the module %s", code, twelve ? 12 : 16,
                  r ? "found" : "refused", m ? "found" : "refused");
            if (!r || !m) {
                refused++;
                continue;
            }
            found++;
            CHECK(memcmp(want, got, 32) == 0, "code %04X at %d dots: glyphs differ", code, twelve ? 12 : 16);
            if ((code & 0x3F) == 0)
                check_tiles(got, "card glyph");
        }
    }
    printf("     font: %u glyphs the same (codes x 2 sizes), %u refused by both, %u the card found past its "
           "font's glyphs, left out of the table\n", found, refused, past);
}

/* ---- the canvas ---- */

static npce_canvas canvas;

static uint8_t dot_of(const npce_canvas *c, uint8_t x, uint8_t y)
{
    uint32_t t = (uint32_t)(y / 8) * 32 + x / 8;
    uint8_t v = 0;

    for (int p = 0; p < 4; p++)
        v |= (uint8_t)(((c->bytes[t * 32 + (p / 2) * 16 + (y % 8) * 2 + (p & 1)] >> (7 - x % 8)) & 1) << p);
    return v;
}

/* Every dot as listed, the rest `rest`. */
static void expect(const char *what, uint8_t rest, const uint8_t (*dots)[3], int count)
{
    static uint8_t want[256][256];

    memset(want, rest, sizeof want);
    for (int i = 0; i < count; i++)
        want[dots[i][1]][dots[i][0]] = dots[i][2];
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++)
            CHECK(dot_of(&canvas, (uint8_t)x, (uint8_t)y) == want[y][x], "%s: dot (%d, %d) %u, want %u", what, x, y,
                  dot_of(&canvas, (uint8_t)x, (uint8_t)y), want[y][x]);
}

static void fresh(void)
{
    memset(&canvas, 0, sizeof canvas);
    npce_canvas_forget(&canvas);
}

static void canvas_own(void)
{
    uint8_t list[400][3];
    int n;

    fresh();
    npce_canvas_dot(&canvas, 3, 2, 5);
    {
        static const uint8_t d[][3] = { { 3, 2, 5 } };

        expect("a dot", 0, d, 1);
        CHECK(canvas.bytes[4] == 0x10 && canvas.bytes[20] == 0x10 && canvas.bytes[5] == 0 && canvas.bytes[21] == 0,
              "the dot in planes 0 and 2 of tile 0's row 2 (bytes 4 and 20)");
        CHECK(npce_canvas_point(&canvas, 3, 2) == 5 && npce_canvas_point(&canvas, 4, 2) == 0, "point of the dot");
    }

    fresh();
    npce_canvas_line(&canvas, 0, 0, 5, 2, 1);
    {
        /* Bresenham worked by hand: error 2 x 2 - 5 = -1, the dots (0,0) (1,0) (2,1) (3,1) (4,2) (5,2) */
        static const uint8_t d[][3] = { { 0, 0, 1 }, { 1, 0, 1 }, { 2, 1, 1 }, { 3, 1, 1 }, { 4, 2, 1 }, { 5, 2, 1 } };

        expect("a sloped line", 0, d, 6);
    }

    fresh();
    npce_canvas_line(&canvas, 10, 8, 10, 5, 2);     /* vertical: rows 5 to 7, the far end left out */
    npce_canvas_line(&canvas, 17, 20, 6, 20, 3);    /* horizontal: 6 to 17, across three tiles */
    n = 0;
    for (int y = 5; y < 8; y++) {
        list[n][0] = 10; list[n][1] = (uint8_t)y; list[n][2] = 2; n++;
    }
    for (int x = 6; x <= 17; x++) {
        list[n][0] = (uint8_t)x; list[n][1] = 20; list[n][2] = 3; n++;
    }
    expect("a vertical and a horizontal line", 0, (const uint8_t (*)[3])list, n);

    fresh();
    npce_canvas_box(&canvas, 33, 32, 30, 30, 4);    /* rows 30 and 32 whole, columns 30 and 33 on row 31 */
    npce_canvas_fill_box(&canvas, 41, 41, 40, 40, 6);
    {
        static const uint8_t d[][3] = { { 30, 30, 4 }, { 31, 30, 4 }, { 32, 30, 4 }, { 33, 30, 4 }, { 30, 32, 4 },
                                        { 31, 32, 4 }, { 32, 32, 4 }, { 33, 32, 4 }, { 30, 31, 4 }, { 33, 31, 4 },
                                        { 40, 40, 6 }, { 41, 40, 6 }, { 40, 41, 6 }, { 41, 41, 6 } };

        expect("a box and a filled box", 0, d, 14);
    }

    /* a fill inside a box, its outside another colour so the row-below scan finds no seed outside */
    fresh();
    npce_canvas_fill_box(&canvas, 0, 0, 255, 255, 1);
    npce_canvas_box(&canvas, 100, 10, 104, 14, 2);
    npce_canvas_fill_box(&canvas, 101, 11, 103, 13, 0);
    npce_canvas_dot(&canvas, 102, 12, 5);
    CHECK(npce_canvas_paint(&canvas, 101, 11, 3) == 0, "a fill away from row 0 answers 0");
    n = 0;
    for (int y = 10; y <= 14; y++)
        for (int x = 100; x <= 104; x++) {
            int edge = y == 10 || y == 14 || x == 100 || x == 104;

            list[n][0] = (uint8_t)x; list[n][1] = (uint8_t)y;
            list[n][2] = edge ? 2 : (x == 102 && y == 12) ? 5 : 3;
            n++;
        }
    expect("a fill of a box's inside, round a dot of another colour", 1, (const uint8_t (*)[3])list, n);
    npce_canvas_paint_border(&canvas, 102, 12, 7, 1u << 2);    /* up to colour 2: the inside, the dot with it */
    for (int i = 0; i < n; i++)
        if (list[i][2] != 2)
            list[i][2] = 7;
    expect("a border fill of the same", 1, (const uint8_t (*)[3])list, n);

    /* the held word, worked by hand: a point keys row 0's first word with its planes (all set, colour 15); a clear does
     * not forget them; a dot there then writes the held planes back with its own dot changed, so the cleared row's
     * other seven dots come back colour 15 */
    fresh();
    npce_canvas_fill_box(&canvas, 0, 0, 7, 0, 15);
    CHECK(npce_canvas_point(&canvas, 5, 0) == 15, "point before the clear");
    npce_canvas_clear(&canvas);
    npce_canvas_dot(&canvas, 6, 0, 0);              /* (6, 0): in the held word */
    {
        static const uint8_t d[][3] = { { 0, 0, 15 }, { 1, 0, 15 }, { 2, 0, 15 }, { 3, 0, 15 }, { 4, 0, 15 },
                                        { 5, 0, 15 }, { 7, 0, 15 } };

        expect("a dot in the held word after a clear brings its planes back", 0, d, 7);
    }

    /* a character: dot (cx, cy) of the glyph ink 7 where set, paper 1 where clear, from (250, 3): cut at the right edge */
    {
        uint8_t g[32];

        for (int k = 0; k < 32; k++)
            g[k] = (uint8_t)(0x81 ^ (k * 37));
        fresh();
        npce_canvas_char(&canvas, 250, 3, g, 0, 7, 1, 0);
        n = 0;
        for (int cy = 0; cy < 16; cy++)
            for (int cx = 0; cx < 16 && 250 + cx < 256; cx++) {
                list[n][0] = (uint8_t)(250 + cx); list[n][1] = (uint8_t)(3 + cy);
                list[n][2] = ((g[2 * cy + cx / 8] >> (7 - cx % 8)) & 1) ? 7 : 1;
                n++;
            }
        expect("a character cut at the right edge", 0, (const uint8_t (*)[3])list, n);
        /* paper left out, 12 dots: only the set dots of the first 12 rows and columns */
        fresh();
        npce_canvas_char(&canvas, 20, 30, g, 1, 9, 0, NPCE_CANVAS_NO_PAPER);
        n = 0;
        for (int cy = 0; cy < 12; cy++)
            for (int cx = 0; cx < 12; cx++)
                if ((g[2 * cy + cx / 8] >> (7 - cx % 8)) & 1) {
                    list[n][0] = (uint8_t)(20 + cx); list[n][1] = (uint8_t)(30 + cy); list[n][2] = 9; n++;
                }
        expect("a 12-dot character, ink only", 0, (const uint8_t (*)[3])list, n);
        /* enlarged: each dot 2 across, 3 down, from (0, 0); 16 x 16 dots make 32 x 48 */
        fresh();
        npce_canvas_char_dots(&canvas, 0, 0, g, 0, 6, 2, 0, 1, 2);
        {
            static uint8_t big[32 * 48][3];

            for (int i = 0, y = 0; y < 48; y++)
                for (int x = 0; x < 32; x++, i++) {
                    big[i][0] = (uint8_t)x; big[i][1] = (uint8_t)y;
                    big[i][2] = ((g[2 * (y / 3) + (x / 2) / 8] >> (7 - (x / 2) % 8)) & 1) ? 6 : 2;
                }
            expect("an enlarged character", 0, (const uint8_t (*)[3])big, 32 * 48);
        }
    }

    /* the tiles written, and a map of them */
    {
        npce_tiles t = { 1 };
        npce_map m = { 1 };

        fresh();
        npce_canvas_dot(&canvas, 9, 17, 11);         /* tile 32 x 2 + 1 = 65, texel (1, 1) */
        tiles_written = 0;
        memset(tile_texels, 0, sizeof tile_texels);
        npce_canvas_write(&canvas, t, 100);
        CHECK(tiles_written == 1024, "the first write writes all 1,024 tiles (%u)", tiles_written);
        CHECK(tile_texels[165][9] == 11, "the dot in tile 100 + 65 at texel (1, 1)");
        npce_canvas_dot(&canvas, 200, 250, 3);       /* tile 31 x 32 + 25 = 1017 */
        tiles_written = 0;
        npce_canvas_write(&canvas, t, 100);
        CHECK(tiles_written == 1 && tile_texels[1117][2 * 8 + 0] == 3, "a later write writes the one tile changed");
        npce_canvas_map(&canvas, m, 2, 3, 4, 2, 16, 8, 5, 100);    /* dot (16, 8): tile 32 + 2 */
        CHECK(map_entries[3][2].tile == 134 && map_entries[3][5].tile == 137 && map_entries[4][2].tile == 166 &&
              map_entries[4][5].tile == 169 && map_entries[4][5].palette == 5, "a map of the tiles, a row 32 on");
    }
}

/* ---- the canvas against the record ---- */

static uint32_t rng;

static uint32_t rnd(uint32_t n)
{
    rng = rng * 1103515245u + 12345u;
    return (rng >> 8) % n;
}

static uint8_t coord(void)
{
    /* near the edges and tile boundaries often, anywhere sometimes */
    static const uint8_t near[] = { 0, 1, 6, 7, 8, 9, 15, 16, 127, 128, 247, 248, 254, 255 };

    return rnd(4) == 0 ? near[rnd(sizeof near)] : (uint8_t)rnd(256);
}

static int same_bitmap(const char *what, uint32_t op)
{
    const uint16_t *v = rec_vram() + rec_canvas_base();

    for (uint32_t w = 0; w < 0x4000; w++) {
        uint16_t mine = (uint16_t)(canvas.bytes[2 * w] | (canvas.bytes[2 * w + 1] << 8));

        if (mine != v[w]) {
            CHECK(0, "op %u (%s): word %u of the bitmap %04X, the card's %04X", op, what, w, mine, v[w]);
            return 0;
        }
    }
    return 1;
}

static void canvas_record(uint32_t seeds, uint32_t ops)
{
    static const uint16_t codes[] = { 0x8140, 0x824F, 0x8260, 0x8281, 0x829F, 0x8340, 0x839F, 0x8440, 0x8470,
                                      0x889F, 0x8AA0, 0x9872, 0x8BE3, 0x84BE, 0x817F };
    uint32_t counts[13] = { 0 }, row0 = 0;

    for (uint32_t seed = 1; seed <= seeds; seed++) {
        rng = seed;
        rec_init(image);
        rec_canvas_start();
        memset(&canvas, 0, sizeof canvas);
        npce_canvas_forget(&canvas);
        for (uint32_t op = 0; op < ops; op++) {
            uint8_t x0 = coord(), y0 = coord(), x1 = coord(), y1 = coord(), c = (uint8_t)rnd(16);
            uint32_t kind = rnd(100);
            const char *what;

            if (kind < 2) {
                what = "clear"; counts[0]++;
                rec_canvas_clear(); npce_canvas_clear(&canvas);
            } else if (kind < 4) {
                what = "forget"; counts[1]++;
                rec_canvas_forget(); npce_canvas_forget(&canvas);
            } else if (kind < 20) {
                if (rnd(3) == 0 && canvas.held_row != 0xFF) {   /* in the held word, after whatever came between */
                    x0 = (uint8_t)(canvas.held_column + rnd(8));
                    y0 = canvas.held_row;
                }
                what = "dot"; counts[2]++;
                rec_canvas_dot(x0, y0, c); npce_canvas_dot(&canvas, x0, y0, c);
            } else if (kind < 30) {
                uint8_t a = rec_canvas_point(x0, y0), b = npce_canvas_point(&canvas, x0, y0);

                what = "point"; counts[3]++;
                CHECK(a == b, "seed %u op %u: point (%u, %u) %u, the card's %u", seed, op, x0, y0, b, a);
            } else if (kind < 50) {
                if (rnd(3) == 0) {  /* short lines, so the held word's planes are met often */
                    x1 = (uint8_t)(x0 + rnd(9) - 4);
                    y1 = (uint8_t)(y0 + rnd(9) - 4);
                }
                if (rnd(5) == 0)
                    x1 = x0;
                if (rnd(5) == 0)
                    y1 = y0;
                what = "line"; counts[4]++;
                rec_canvas_line(x0, y0, x1, y1, c); npce_canvas_line(&canvas, x0, y0, x1, y1, c);
            } else if (kind < 56) {
                what = "box"; counts[5]++;
                rec_canvas_box(x0, y0, x1, y1, c); npce_canvas_box(&canvas, x0, y0, x1, y1, c);
            } else if (kind < 62) {
                what = "fill box"; counts[6]++;
                rec_canvas_fill_box(x0, y0, x1, y1, c); npce_canvas_fill_box(&canvas, x0, y0, x1, y1, c);
            } else if (kind < 70) {
                int a = rec_canvas_paint(x0, y0, c), b = npce_canvas_paint(&canvas, x0, y0, c);

                what = "paint"; counts[7]++;
                row0 += (uint32_t)a;
                CHECK(a == b, "seed %u op %u: paint from (%u, %u): the card %s row 0, the module says %d", seed, op,
                      x0, y0, a ? "left its code at" : "did not reach", b);
            } else if (kind < 76) {
                uint16_t borders = (uint16_t)rnd(0x10000);

                what = "paint to borders"; counts[8]++;
                rec_canvas_paint_border(x0, y0, c, borders);
                npce_canvas_paint_border(&canvas, x0, y0, c, borders);
            } else if (kind < 92) {
                uint8_t flags = (uint8_t)((rnd(4) == 0 ? 0x80 : 0) | (rnd(4) == 0 ? 0x40 : 0) | rnd(16));
                int twelve = (int)rnd(2), dots = rnd(4) == 0;
                uint8_t across = (uint8_t)rnd(4), down = (uint8_t)rnd(4);
                uint8_t g[32];

                what = dots ? "enlarged character" : "character"; counts[dots ? 10 : 9]++;
                if (rnd(3) == 0) {          /* a glyph of this project's own */
                    for (int k = 0; k < 32; k++)
                        g[k] = (uint8_t)rnd(256);
                    rec_canvas_char(x0, y0, (uint8_t)(4 | twelve), 0, g, flags, c, dots, across, down);
                } else {                    /* a character of the card's font, as the routine fetched it */
                    uint16_t code = codes[rnd(sizeof codes / sizeof codes[0])];
                    uint8_t unused[32];
                    int r = rec_font(code, twelve, unused);     /* the card's own refusal, by its own routine */
                    int m = npce_font_glyph(twelve ? &card12 : &card16, code, g);

                    rec_canvas_char(x0, y0, (uint8_t)twelve, code, 0, flags, c, dots, across, down);
                    CHECK(r == m, "seed %u op %u: character %04X refused by one", seed, op, code);
                    if (!m)
                        goto compare;
                }
                if (dots)
                    npce_canvas_char_dots(&canvas, x0, y0, g, twelve, c, flags, flags & 0xC0, across, down);
                else
                    npce_canvas_char(&canvas, x0, y0, g, twelve, c, flags, flags & 0xC0);
            } else {
                uint8_t w = (uint8_t)(1 + rnd(16)), h = (uint8_t)(1 + rnd(8)), mx = (uint8_t)rnd(16),
                        my = (uint8_t)rnd(8), pal = (uint8_t)rnd(16);
                const uint16_t *v;
                npce_map m = { 1 };

                what = "map"; counts[11]++;
                memset(map_entries, 0, sizeof map_entries);
                rec_canvas_map(x0, y0, mx, my, w, h, pal, 1);      /* a map 64 wide */
                npce_canvas_map(&canvas, m, mx, my, w, h, x0, y0, pal, rec_canvas_base() >> 4);
                v = rec_vram();
                for (int j = 0; j < h; j++)
                    for (int i = 0; i < w; i++) {
                        uint16_t want = v[(my + j) * 64 + mx + i];
                        npce_map_entry e = map_entries[my + j][mx + i];

                        CHECK(want == (uint16_t)((e.palette << 12) | e.tile), "seed %u op %u: map (%d, %d) %u/%u, the "
                              "card's %04X", seed, op, mx + i, my + j, e.tile, e.palette, want);
                    }
            }
compare:
            if (getenv("MODULES_TRACE"))
                printf("seed %u op %u %s (%u,%u)-(%u,%u) c%u\n", seed, op, what, x0, y0, x1, y1, c);
            if (!same_bitmap(what, op)) {
                printf("     (seed %u)\n", seed);
                return;
            }
        }
    }
    printf("     canvas: %u seeds x %u calls: clear %u, forget %u, dot %u, point %u, line %u, box %u, fill box %u, "
           "paint %u (%u reached row 0), paint to borders %u, character %u, enlarged %u, map %u\n", seeds, ops,
           counts[0], counts[1], counts[2], counts[3], counts[4], counts[5], counts[6], counts[7], row0, counts[8],
           counts[9], counts[10], counts[11]);
}

int main(int argc, char **argv)
{
    const char *what = argc > 1 ? argv[1] : "";

    if (!strcmp(what, "font-own")) {
        font_own();
    } else if (!strcmp(what, "canvas-own")) {
        canvas_own();
    } else if (!strcmp(what, "songs-own")) {
        songs_own();
    } else if (!strcmp(what, "songs-record") && argc > 2) {
        load_image(argv[2]);
        songs_record(image, argc > 3 ? (uint32_t)atoi(argv[3]) : 40, argc > 4 ? (uint32_t)atoi(argv[4]) : 3000);
    } else if (!strcmp(what, "font-record") && argc > 2) {
        load_image(argv[2]);
        font_record();
    } else if (!strcmp(what, "canvas-record") && argc > 2) {
        load_image(argv[2]);
        canvas_record(argc > 3 ? (uint32_t)atoi(argv[3]) : 20, argc > 4 ? (uint32_t)atoi(argv[4]) : 400);
    } else {
        fprintf(stderr, "usage: modules_check font-own | canvas-own | songs-own | font-record IMAGE | canvas-record IMAGE [S N] | "
                        "songs-record IMAGE [S N]\n");
        return 2;
    }
    if (failures)
        printf("FAIL %s: %d failures\n", what, failures);
    else
        printf("ok   %s\n", what);
    return failures ? 1 : 0;
}
