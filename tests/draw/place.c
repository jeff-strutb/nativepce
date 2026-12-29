/* place.c: a draw list or an image in a layer's place in this engine's picture (docs/api.md 3.3, 3.5, 3.6 and 4),
 * checked against values worked out by hand from api.md's rules. Headless, the picture read back is the screen's size,
 * a pixel of the screen's pixel width for a pixel, its border included; one scenario a picture:
 *
 *   place --headless --updates 15
 *
 * Prints FAIL and exits 1 on any difference. The palette (9-bit: blue bits 0-2, red 3-5, green 6-8; each 3-bit step n
 * shown as n x 255 / 7): 0 the backdrop black; 1 BLUE (0x007), the second layer's tiles; 3 GREEN (0x1C0), a list's
 * indexed image; 17 CYAN (0x1C7), the first layer's tiles (palette 1); 256 the border MAGENTA (0x03F); 257 RED (0x038),
 * 258 YELLOW (0x1F8) and 259 WHITE (0x1FF), the sprites' colours 1 to 3 (cells 0-3, 4-7 and 8-11 all of one colour).
 * Places are the picture's pixel (x, y); with a border, the screen's pixel (border_left + x, border_top + y).
 *
 * The list in a layer's place, between its set's sprites and the other set (scenarios 0-6, 12 to 14). Layer 0 is a list
 * of 256 x 240 (the picture's size) with an indexed 4 x 4 image of entry 3 over (40, 40) to (216, 200); layer 1 is BLUE
 * tiles everywhere. Set 0: a RED sprite in front of its layer, 32 x 32 at (16, 48); a YELLOW one behind it at (176, 184).
 * Set 1: a WHITE sprite in front of its layer at (60, 140). Window 1 ends at column 161, window 2 at 100; the region in
 * window 1 only (columns 100 to 160) hides set 0 down to line 79 and, from line 80 (a change by line of the region),
 * hides nothing. By line: entry 3 GREEN, from line 120 CYAN; layer 0 off on lines 150 to 169; each line's width 128 from
 * line 185. Every region has the scenario's order. What each place shows, by order (FIRST_FRONT; SECOND_SPRITES_BETWEEN:
 * set 1's sprites in front of set 0's layer, behind set 0's sprites; FIRST_SPRITES_BEHIND: set 0's sprites behind set
 * 1's layer):
 *   (30, 60)   RED, RED, BLUE    set 0's sprite in front of the list; under the third, behind set 1's layer
 *   (80, 60)   GREEN             the list, over set 1's layer
 *   (130, 60)  BLUE              the region hides set 0, the list with it
 *   (130, 90)  GREEN             from line 80 the region hides nothing
 *   (80, 130)  CYAN              the list's indexed image through entry 3 as line 130 has it: one draw, read by row
 *   (70, 145)  CYAN, WHITE, CYAN set 1's sprite: behind the list, but in front of set 0's layer in the second order
 *   (70, 160)  WHITE             layer 0 off on this line: set 1's sprite
 *   (110, 160) BLUE              layer 0 off: set 1's layer
 *   (100, 190) CYAN              the list on a line of width 128
 *   (150, 190) MAGENTA           past the line's width: the border
 *   (190, 190) YELLOW            set 0's sprite behind its layer, seen past the line's width (sprites_clip 0, the
 *                                default: api.md 3.1), where no layer is
 *   (120, 205) BLUE              below the list: set 1's layer through the list's see-through
 *   (180, 184) CYAN              the list in front of set 0's sprite behind it (line 184, before the width changes)
 *   scenario   0, 1, 2: the three orders, NPCE_PIXEL_256, no border; 3, 4, 5, 6: FIRST_FRONT at 341, SECOND at 512, BEHIND
 *   at 341 and FIRST_FRONT at 512, with a border of 16 pixels left and right and 8 lines above and below; 12: as 0 with
 *   the list at one sample a pixel; 13: as 0 with a depth of its own (both drawn into a side target and placed);
 *   14: as 13 with z = 1 nearest, which is drawn in the picture's own pass: its image at z 0.02, almost its farthest, and
 *   a RED quad over the same place drawn after it at 0.01, hidden. Its samples then stand at its layer's depth among the
 *   sprites and the other layer.
 *
 * 7: a list on layer 1, between the two sets. Layer 0: CYAN tiles in its first 8 columns of tiles (x 0 to 63), tile 0
 *   (see-through) elsewhere; layer 1 a list, a GREEN quad over all of it. Set 0: RED sprites behind layer 0 at (70, 60)
 *   and (20, 100). Set 1: a WHITE sprite in front at (150, 60), a YELLOW one behind at (150, 120). (30, 30) CYAN; (100, 30)
 *   GREEN; (155, 65) WHITE; (155, 125) GREEN (set 1's sprite behind its own list); (80, 70) RED (set 0's sprite where its
 *   layer's texel is 0, in front of all of set 1); (30, 110) CYAN (set 0's sprite under its layer's texel).
 * 8: an image as layer 0, scrolled and split by line: 512 x 480 indexed, texel (tx, ty) entry 1 + tx / 64 + 8 (ty / 240),
 *   entries 1 to 16 each its own colour (9-bit value 37 e mod 512, shown by the rule above). Over the 256 x 240 picture it
 *   is 2 texels a pixel, so the layer pixel (lx, ly) shows entry 1 + (lx mod 256) / 32 + 8 ((ly mod 240) / 120), repeating.
 *   Scroll x 32, and 64 from line 120; scroll y 0, and from line 180 NPCE_LINE_SCROLL_Y 0, so line y shows row y - 179
 *   (V-5, value + 1). (10, 10): lx 42, ly 10: entry 2; (250, 10): lx 282 = 26: entry 1; (10, 130): lx 74, ly 130: entry 11;
 *   (100, 175): lx 164, ly 175: entry 14; (100, 185): lx 164, ly 6: entry 6.
 * 9: two lists, the plain order. Layer 0 a list with a GREEN quad (40, 40) to (120, 200); layer 1 a list, BLUE over all;
 *   set 1's WHITE sprites in front of its layer at (150, 60) and (60, 100); the region in window 1 only (100 to 160) hides
 *   set 0. (80, 100) GREEN; (160, 100) BLUE; (155, 65) WHITE; (65, 105) GREEN (set 0's list in front of set 1); (110, 100)
 *   BLUE (the region cuts the first list: it is kept to its strips).
 * 10: two lists, SECOND_SPRITES_BETWEEN everywhere (both drawn apart and placed). Lists as 9, no window; set 1's WHITE
 *   sprite at (100, 60), set 0's RED sprite in front at (104, 80). (80, 100) GREEN; (160, 100) BLUE; (110, 70) WHITE (set
 *   1's sprite in front of set 0's layer); (125, 70) WHITE; (110, 85) RED (set 0's sprite in front of set 1's); (60, 150)
 *   GREEN.
 * 11: a line of another pixel width cuts a list by its own picture. The screen NPCE_PIXEL_341 with a border of 16 pixels
 *   left and right and 8 lines above and below; layer 0 a list of 256 x 240, GREEN over all of it and RED over (64, 60) to
 *   (192, 180); from line 200 each line NPCE_PIXEL_512. The list lies over the picture as the screen gives it, frame units
 *   48 to 816 (a 341 pixel is 3 units); a line of 512 pixels has its picture from unit 32 to 544, the screen's pixels
 *   10.67 to 181.33. Screen pixels: on line 100 (row 108): (12, 108) MAGENTA (the border), (100, 108) RED (list pixel 84,
 *   100), (250, 108) GREEN (list pixel 234); on line 202 (row 210): (5, 210) MAGENTA, (12, 210) black (the line's picture, left of the
 *   list: the backdrop), (100, 210) GREEN, (190, 210) MAGENTA (past the line's picture). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "npce/npce.h"

#define SCENARIOS 15
static int failed;
#define CHECK(c, ...) do { if (!(c)) { failed = 1; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define BLACK 0x000000u
#define BLUE 0x0000FFu
#define GREEN 0x00FF00u
#define CYAN 0x00FFFFu
#define MAGENTA 0xFF00FFu
#define RED 0xFF0000u
#define YELLOW 0xFFFF00u
#define WHITE 0xFFFFFFu

static npce_draw_list la, lb;
static npce_image idx3, band;
static npce_tiles bg, cells;
static npce_map blue_map, cyan_map;
static int pics, checked;

/* scenario 0-6, 12 to 14's order, pixel width and border */
typedef struct { int order, pw, border, samples, own; } S2;
static const S2 s2_of[SCENARIOS] = {
    [0] = { NPCE_ORDER_FIRST_FRONT, NPCE_PIXEL_256, 0, 8, 0 },
    [1] = { NPCE_ORDER_SECOND_SPRITES_BETWEEN, NPCE_PIXEL_256, 0, 8, 0 },
    [2] = { NPCE_ORDER_FIRST_SPRITES_BEHIND, NPCE_PIXEL_256, 0, 8, 0 },
    [3] = { NPCE_ORDER_FIRST_FRONT, NPCE_PIXEL_341, 1, 8, 0 },
    [4] = { NPCE_ORDER_SECOND_SPRITES_BETWEEN, NPCE_PIXEL_512, 1, 8, 0 },
    [5] = { NPCE_ORDER_FIRST_SPRITES_BEHIND, NPCE_PIXEL_341, 1, 8, 0 },
    [6] = { NPCE_ORDER_FIRST_FRONT, NPCE_PIXEL_512, 1, 8, 0 },
    [12] = { NPCE_ORDER_FIRST_FRONT, NPCE_PIXEL_256, 0, 1, 0 },
    [13] = { NPCE_ORDER_FIRST_FRONT, NPCE_PIXEL_256, 0, 8, 1 },
    [14] = { NPCE_ORDER_FIRST_FRONT, NPCE_PIXEL_256, 0, 8, 1 },
};
static int is_s2(int sc) { return sc <= 6 || (sc >= 12 && sc <= 14); }

/* entry e's 9-bit colour as the window shows it: each 3-bit step n as n x 255 / 7, rounded to the nearest */
static uint32_t shown(uint32_t e)
{
    uint32_t b = e & 7, r = (e >> 3) & 7, g = (e >> 6) & 7;
#define L(n) ((n) * 255 / 7 + ((n) * 255 % 7 >= 4))
    return L(r) << 16 | L(g) << 8 | L(b);
#undef L
}

static void palette(int sc)
{
    uint16_t pal[512];
    int e;
    memset(pal, 0, sizeof pal);
    pal[1] = 0x007;
    pal[3] = 0x1C0;
    pal[17] = 0x1C7;
    pal[256] = 0x03F;
    pal[257] = 0x038;
    pal[258] = 0x1F8;
    pal[259] = 0x1FF;
    if (sc == 8)
        for (e = 1; e <= 16; e++)
            pal[e] = (uint16_t)((37 * e) % 512);
    npce_palette_write(0, 512, pal);
}

static void init(void)
{
    static uint8_t px[12 * 256], im[512 * 480];
    uint16_t words[32 * 32];
    uint8_t ix[16];
    int i, x, y;
    la = npce_draw_list_create();
    lb = npce_draw_list_create();
    memset(ix, 3, sizeof ix);
    idx3 = npce_image_create(4, 4, NPCE_IMAGE_INDEXED);
    npce_image_write(idx3, ix);
    band = npce_image_create(512, 480, NPCE_IMAGE_INDEXED);
    for (y = 0; y < 480; y++)
        for (x = 0; x < 512; x++)
            im[y * 512 + x] = (uint8_t)(1 + x / 64 + 8 * (y / 240));
    npce_image_write(band, im);
    bg = npce_tiles_create(8, 2, 1);
    {
        uint8_t t[128];
        memset(t, 0, 64);
        memset(t + 64, 1, 64);
        npce_tiles_write(bg, 0, t, 2, NPCE_TILES_PACKED);
    }
    cells = npce_tiles_create(16, 12, 1);
    memset(px, 1, 4 * 256);
    memset(px + 4 * 256, 2, 4 * 256);
    memset(px + 8 * 256, 3, 4 * 256);
    npce_tiles_write(cells, 0, px, 12, NPCE_TILES_PACKED);
    blue_map = npce_map_create(32, 32);
    for (i = 0; i < 32 * 32; i++)
        words[i] = 1;                               /* tile 1, palette 0: entry 1 */
    npce_map_write_pce(blue_map, 0, 0, 32, 32, words);
    cyan_map = npce_map_create(32, 32);
    for (i = 0; i < 32 * 32; i++)
        words[i] = (i % 32) < 8 ? (uint16_t)(1 | 1 << 12) : 0;     /* tile 1, palette 1 (entry 17), the first 8 columns */
    npce_map_write_pce(cyan_map, 0, 0, 32, 32, words);
}

static npce_sprite sprite(int x, int y, int cell, int in_front)
{
    npce_sprite s;
    memset(&s, 0, sizeof s);
    s.x = x; s.y = y; s.width = 32; s.height = 32; s.tiles = cells; s.cell = (uint16_t)cell; s.in_front = (uint8_t)in_front;
    return s;
}

static void quad_at(npce_draw_list d, float x0, float y0, float x1, float y1, float z, uint32_t c, const npce_material *m)
{
    npce_vertex v[6];
    int k;
    memset(v, 0, sizeof v);
    for (k = 0; k < 6; k++) {
        v[k].colour = c;
        v[k].z = z;
    }
    v[0].x = x0; v[0].y = y0; v[1].x = x1; v[1].y = y0; v[2].x = x0; v[2].y = y1;
    v[3].x = x1; v[3].y = y0; v[4].x = x1; v[4].y = y1; v[5].x = x0; v[5].y = y1;
    npce_draw_tris(d, v, 6, m);
}
static void quad(npce_draw_list d, float x0, float y0, float x1, float y1, uint32_t c) { quad_at(d, x0, y0, x1, y1, 0, c, NULL); }

static void layer_list(int n, npce_draw_list d)
{
    npce_layer l;
    memset(&l, 0, sizeof l);
    l.enabled = 1;
    l.draw_list = d;
    npce_layer_set((uint8_t)n, &l);
}

static void layer_tiles(int n, npce_map m)
{
    npce_layer l;
    memset(&l, 0, sizeof l);
    l.enabled = 1;
    l.tiles = bg;
    l.map = m;
    npce_layer_set((uint8_t)n, &l);
}

static void draw(float between)
{
    npce_screen s;
    npce_windows w;
    npce_sprite sp[4];
    int sc = pics++, k;
    (void)between;
    if (sc >= SCENARIOS)
        return;
    palette(sc);
    memset(&s, 0, sizeof s);
    memset(&w, 0, sizeof w);
    s.width = 256;
    s.height = 240;
    if (is_s2(sc)) {
        const S2 *q = &s2_of[sc];
        npce_rect r = { 40, 40, 216, 200 };
        npce_draw_list_clear(la, 256, 240);
        npce_draw_samples(la, (uint32_t)q->samples);
        npce_draw_depth_own(la, (uint32_t)q->own);
        npce_draw_depth_order(la, sc == 14 ? NPCE_DEPTH_NEAR_1 : NPCE_DEPTH_NEAR_0);
        if (sc == 14) {
            npce_material m = { idx3, { 0 }, { 0 } };
            quad_at(la, r.x0, r.y0, r.x1, r.y1, 0.02f, 0, &m);
            quad_at(la, r.x0, r.y0, r.x1, r.y1, 0.01f, 0xFFFF0000u, NULL);
        } else
            npce_draw_image(la, idx3, &r, NULL);
        layer_list(0, la);
        layer_tiles(1, blue_map);
        sp[0] = sprite(16, 48, 0, 1);
        sp[1] = sprite(176, 184, 4, 0);
        npce_sprites_set(0, sp, 2);
        sp[2] = sprite(60, 140, 8, 1);
        npce_sprites_set(1, &sp[2], 1);
        w.right[0] = 161;
        w.right[1] = 100;
        for (k = 0; k < 4; k++)
            w.region[k].order = (uint8_t)q->order;
        w.region[NPCE_REGION_IN_1].hide_first = 1;
        npce_windows_set(&w);
        npce_line(80, (npce_line_field)(NPCE_LINE_REGION + NPCE_REGION_IN_1), q->order << 2);
        npce_line(120, (npce_line_field)(NPCE_LINE_PALETTE + 3), 0x1C7);
        npce_line(150, NPCE_LINE_LAYER_ON, 0);
        npce_line(170, NPCE_LINE_LAYER_ON, 1);
        npce_line(185, NPCE_LINE_WIDTH, 128);
        s.pixel_width = (uint8_t)q->pw;
        if (q->border) {
            s.border_left = s.border_right = 16;
            s.border_top = s.border_bottom = 8;
        }
    } else if (sc == 7) {
        npce_draw_list_clear(lb, 256, 240);
        quad(lb, 0, 0, 256, 240, 0xFF00FF00u);
        layer_tiles(0, cyan_map);
        layer_list(1, lb);
        sp[0] = sprite(70, 60, 0, 0);
        sp[1] = sprite(20, 100, 0, 0);
        npce_sprites_set(0, sp, 2);
        sp[2] = sprite(150, 60, 8, 1);
        sp[3] = sprite(150, 120, 4, 0);
        npce_sprites_set(1, &sp[2], 2);
    } else if (sc == 8) {
        npce_layer l;
        memset(&l, 0, sizeof l);
        l.enabled = 1;
        l.image = band;
        l.scroll_x = 32;
        npce_layer_set(0, &l);
        npce_line(120, NPCE_LINE_SCROLL_X, 64);
        npce_line(180, NPCE_LINE_SCROLL_Y, 0);
    } else if (sc == 9 || sc == 10) {
        npce_draw_list_clear(la, 256, 240);
        quad(la, 40, 40, 120, 200, 0xFF00FF00u);
        npce_draw_list_clear(lb, 256, 240);
        quad(lb, 0, 0, 256, 240, 0xFF0000FFu);
        layer_list(0, la);
        layer_list(1, lb);
        if (sc == 9) {
            sp[2] = sprite(150, 60, 8, 1);
            sp[3] = sprite(60, 100, 8, 1);
            npce_sprites_set(1, &sp[2], 2);
            w.right[0] = 161;
            w.right[1] = 100;
            w.region[NPCE_REGION_IN_1].hide_first = 1;
        } else {
            sp[2] = sprite(100, 60, 8, 1);
            npce_sprites_set(1, &sp[2], 1);
            sp[0] = sprite(104, 80, 0, 1);
            npce_sprites_set(0, sp, 1);
            for (k = 0; k < 4; k++)
                w.region[k].order = NPCE_ORDER_SECOND_SPRITES_BETWEEN;
        }
        npce_windows_set(&w);
    } else {
        npce_draw_list_clear(la, 256, 240);
        quad(la, 0, 0, 256, 240, 0xFF00FF00u);
        quad(la, 64, 60, 192, 180, 0xFFFF0000u);
        layer_list(0, la);
        s.pixel_width = NPCE_PIXEL_341;
        s.border_left = s.border_right = 16;
        s.border_top = s.border_bottom = 8;
        npce_line(200, NPCE_LINE_PIXEL_WIDTH, NPCE_PIXEL_512);
    }
    npce_screen_set(&s);
}

static const uint32_t *P;
static int W, BL, BT, SC;

static void at(int x, int y, uint32_t want, const char *what)
{
    uint32_t c = P[(BT + y) * W + BL + x] & 0xFFFFFFu;
    CHECK(c == want, "scenario %d: (%d, %d) %s: %06x, expected %06x", SC, x, y, what, c, want);
}

static void check(int sc, const uint32_t *p, int w, int h)
{
    P = p;
    W = w;
    SC = sc;
    BL = BT = 0;
    if (!p) {
        CHECK(0, "scenario %d: no picture", sc);
        return;
    }
    if (is_s2(sc)) {
        const S2 *q = &s2_of[sc];
        int o = q->order, sw = 256 + (q->border ? 32 : 0);
        CHECK(w == sw && h == 240 + (q->border ? 16 : 0), "scenario %d: a picture of %d x %d", sc, w, h);
        if (q->border) {
            BL = 16;
            BT = 8;
            CHECK((p[4 * w + 4] & 0xFFFFFFu) == MAGENTA, "scenario %d: the border above: %06x", sc, p[4 * w + 4] & 0xFFFFFFu);
            CHECK((p[100 * w + 8] & 0xFFFFFFu) == MAGENTA, "scenario %d: the border at the left: %06x", sc, p[100 * w + 8] & 0xFFFFFFu);
        }
        at(30, 60, o == NPCE_ORDER_FIRST_SPRITES_BEHIND ? BLUE : RED, "set 0's sprite in front of the list");
        at(80, 60, GREEN, "the list over set 1's layer");
        at(130, 60, BLUE, "the region hides set 0 and the list");
        at(130, 90, GREEN, "the region by line hides nothing");
        at(80, 130, CYAN, "the list's image through entry 3 by line");
        at(70, 145, o == NPCE_ORDER_SECOND_SPRITES_BETWEEN ? WHITE : CYAN, "set 1's sprite and the list");
        at(70, 160, WHITE, "layer 0 off by line: set 1's sprite");
        at(110, 160, BLUE, "layer 0 off by line: set 1's layer");
        at(100, 190, CYAN, "the list on a line of width 128");
        at(150, 190, MAGENTA, "past the line's width");
        at(190, 190, YELLOW, "set 0's sprite seen past the line's width");
        at(120, 205, BLUE, "below the list");
        at(180, 184, CYAN, "the list in front of set 0's sprite behind it");
    } else if (sc == 7) {
        at(30, 30, CYAN, "layer 0's tiles");
        at(100, 30, GREEN, "the list on layer 1");
        at(155, 65, WHITE, "set 1's sprite in front of its list");
        at(155, 125, GREEN, "set 1's sprite behind its list");
        at(80, 70, RED, "set 0's sprite where its layer's texel is 0");
        at(30, 110, CYAN, "set 0's sprite under its layer's texel");
    } else if (sc == 8) {
        at(10, 10, shown(37 * 2 % 512), "the image: entry 2");
        at(250, 10, shown(37 * 1 % 512), "the image repeating: entry 1");
        at(10, 130, shown(37 * 11 % 512), "scroll x 64 from line 120: entry 11");
        at(100, 175, shown(37 * 14 % 512), "entry 14");
        at(100, 185, shown(37 * 6 % 512), "scroll y by line, value + 1: entry 6");
    } else if (sc == 9) {
        at(80, 100, GREEN, "the first list");
        at(160, 100, BLUE, "the second list");
        at(155, 65, WHITE, "set 1's sprite over its list");
        at(65, 105, GREEN, "set 0's list in front of set 1's sprite");
        at(110, 100, BLUE, "the region cuts the first list");
    } else if (sc == 10) {
        at(80, 100, GREEN, "the first list");
        at(160, 100, BLUE, "the second list");
        at(110, 70, WHITE, "set 1's sprite in front of set 0's list");
        at(125, 70, WHITE, "set 1's sprite over its list");
        at(110, 85, RED, "set 0's sprite in front of set 1's");
        at(60, 150, GREEN, "the first list again");
    } else {
        CHECK(w == 288 && h == 256, "scenario %d: a picture of %d x %d", sc, w, h);
        BL = BT = 0;
        at(12, 108, MAGENTA, "the border");
        at(100, 108, RED, "the list's red quad");
        at(250, 108, GREEN, "the list");
        at(5, 210, MAGENTA, "the border, a line of 512");
        at(12, 210, BLACK, "the line's picture left of the list: the backdrop");
        at(100, 210, GREEN, "the list on a line of 512");
        at(190, 210, MAGENTA, "past the line's picture");
    }
}

static void update(const npce_input *in)
{
    (void)in;
    if (pics > checked && checked < SCENARIOS) {
        int w = 0, h = 0;
        const uint32_t *p = npce_picture_read(&w, &h);
        check(checked++, p, w, h);
    }
}

static void shutdown(void)
{
    update(NULL);
    CHECK(checked == SCENARIOS, "%d of %d scenarios checked: run with --updates %d", checked, SCENARIOS, SCENARIOS);
    printf(failed ? "place: FAILED\n" : "place: ok\n");
    fflush(stdout);
    if (failed)
        exit(1);
}

int main(int argc, char **argv)
{
    static npce_game g;
    g.id = "place";
    g.update_hz = 60;
    g.init = init;
    g.update = update;
    g.draw = draw;
    g.shutdown = shutdown;
    return npce_run(&g, argc, argv);
}
