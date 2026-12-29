/* lists.c: a picture of draw lists alone (npce_picture_lists, docs/api.md section 4), checked against values worked out by
 * hand. Headless, the picture read back is the screen's size, a pixel for a pixel, its border included:
 *
 *   lists --headless --updates 6
 *
 * The screen is 256 x 224 with a border of 16 left and right and 8 above and below; and every picture also sets what must not
 * be read: a layer of WHITE tiles, a border and backdrop of WHITE, blank and grey on, a sprite limit, a line's palette change.
 * Quads are in the list's pixels. Prints FAIL and exits 1 on any difference.
 *
 *   0 two lists, each over the ones before whatever their depths: A GREEN over all at z 0 (its nearest), and B BLUE over
 *     (64, 56) to (192, 168) at z 1 (its farthest). In B, RED at z 0.5 over (100, 90) to (120, 110) is nearer than BLUE.
 *     (10, 10) GREEN; (70, 60) BLUE; (110, 100) RED; the border black.
 *   1 the same, and `over` 0x80FFFFFF, white at 128 / 255: GREEN is (128, 255, 128), BLUE (128, 128, 255), to within 1 of the
 *     half; the border stays black.
 *   2 each list's own order: A NEAR_0 with GREEN at 0.2 over RED at 0.8 on the left half; B NEAR_1 with RED at 0.2 and GREEN at
 *     0.8 on the right half, the nearer drawn first in both. (60, 100) GREEN; (200, 100) GREEN.
 *   3 a list of another size covers the picture: 512 x 448, RED over (0, 0) to (256, 224), its upper left quarter. (60, 60)
 *     RED; (200, 60), (60, 200) black. And over it an indexed image through entry 3 as draw left it, GREEN, over (256, 224)
 *     to (512, 448): (200, 200) GREEN on every line, though from line 100 entry 3 is set BLUE.
 *   4 what a list draws past its picture does not reach the border: GREEN over (-100, -100) to (400, 400). An overlay, an
 *     image of RED laid over the window's (0, 0) to (40, 40): (0, 0) RED; the border elsewhere black.
 *   5 no lists: black, everywhere. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "npce/npce.h"

#define SCENARIOS 6
#define W 288
#define H 240
#define BL 16
#define BT 8
#define BLACK 0x000000u
#define RED 0xFF0000u
#define GREEN 0x00FF00u
#define BLUE 0x0000FFu

static int failed, pics, checked;
#define CHECK(c, ...) do { if (!(c)) { failed = 1; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static npce_draw_list a, b;
static npce_image index3, red;
static npce_tiles tiles;
static npce_map map;

static void init(void)
{
    static uint8_t t[64], i3[16];
    static uint32_t px[16];
    int k;
    a = npce_draw_list_create();
    b = npce_draw_list_create();
    memset(t, 1, sizeof t);
    tiles = npce_tiles_create(8, 1, 1);
    npce_tiles_write(tiles, 0, t, 1, NPCE_TILES_PACKED);
    map = npce_map_create(32, 32);
    memset(i3, 3, sizeof i3);
    index3 = npce_image_create(4, 4, NPCE_IMAGE_INDEXED);
    npce_image_write(index3, i3);
    for (k = 0; k < 16; k++)
        px[k] = 0xFFFF0000u;
    red = npce_image_create(4, 4, NPCE_IMAGE_RGBA);
    npce_image_write(red, px);
}

static void quad(npce_draw_list d, float x0, float y0, float x1, float y1, float z, uint32_t c)
{
    const float at[6][2] = { { x0, y0 }, { x1, y0 }, { x0, y1 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
    npce_vertex v[6];
    int k;
    memset(v, 0, sizeof v);
    for (k = 0; k < 6; k++) {
        v[k].x = at[k][0];
        v[k].y = at[k][1];
        v[k].z = z;
        v[k].colour = 0xFF000000u | c;
    }
    npce_draw_tris(d, v, 6, NULL);
}

static void not_read(void)
{
    static const uint16_t white[4] = { 0x1FF, 0x1FF, 0x1FF, 0x1C0 };
    const npce_limits lim = { 1, 1 };
    npce_layer l;
    memset(&l, 0, sizeof l);
    l.enabled = 1;
    l.tiles = tiles;
    l.map = map;
    npce_layer_set(0, &l);
    npce_limits_set(&lim);
    npce_palette_write(0, 4, white);
    npce_palette_write(256, 1, white);
    npce_line(100, (npce_line_field)(NPCE_LINE_PALETTE + 3), 0x007);
}

static void draw(float between)
{
    npce_screen s = { .width = 256, .height = 224, .grey = 1, .blank = 1, .border_left = BL, .border_right = BL, .border_top = BT, .border_bottom = BT };
    npce_draw_list both[2];
    const npce_rect r = { 256, 224, 512, 448 };
    float at[6] = { 0, 0, 40, 0, 0, 40 };
    int sc = pics++;
    (void)between;
    both[0] = a;
    both[1] = b;
    not_read();
    npce_screen_set(&s);
    npce_overlay_set(0, sc == 4 ? red : (npce_image){ 0 }, sc == 4 ? at : NULL, 1.0f);
    npce_draw_list_clear(a, sc == 3 ? 512 : 256, sc == 3 ? 448 : 224);
    npce_draw_list_clear(b, 256, 224);
    npce_draw_depth_order(b, sc == 2 ? NPCE_DEPTH_NEAR_1 : NPCE_DEPTH_NEAR_0);
    switch (sc) {
    case 0: case 1:
        quad(a, 0, 0, 256, 224, 0, GREEN);
        quad(b, 64, 56, 192, 168, 1, BLUE);
        quad(b, 100, 90, 120, 110, 0.5f, RED);
        quad(b, 100, 90, 120, 110, 0.75f, BLUE);
        break;
    case 2:
        quad(a, 0, 0, 128, 224, 0.2f, GREEN);
        quad(a, 0, 0, 128, 224, 0.8f, RED);
        quad(b, 128, 0, 256, 224, 0.8f, GREEN);
        quad(b, 128, 0, 256, 224, 0.2f, RED);
        break;
    case 3:
        quad(a, 0, 0, 256, 224, 0, RED);
        npce_draw_image(a, index3, &r, NULL);
        break;
    case 4:
        quad(a, -100, -100, 400, 400, 0, GREEN);
        break;
    default:
        break;
    }
    npce_picture_lists(both, sc == 5 ? 0 : 2, sc == 1 ? 0x80FFFFFFu : 0);
}

static const uint32_t *P;
static int SC;
static int off(uint32_t c, uint32_t want, int shift) { return abs((int)(c >> shift & 255) - (int)(want >> shift & 255)); }
static void at(int x, int y, uint32_t want, int within, const char *what)
{
    uint32_t c = P[(BT + y) * W + BL + x] & 0xFFFFFFu;
    CHECK(off(c, want, 16) <= within && off(c, want, 8) <= within && off(c, want, 0) <= within, "scenario %d: (%d, %d) %s: %06x, expected %06x", SC, x, y, what,
          c, want);
}

static void check(int sc, const uint32_t *p, int w, int h)
{
    P = p;
    SC = sc;
    if (!p || w != W || h != H) {
        CHECK(0, "scenario %d: a picture of %d x %d", sc, w, h);
        return;
    }
    if (sc != 4) {
        at(-8, 100, BLACK, 0, "the border at the left");
        at(100, -4, BLACK, 0, "the border above");
    }
    at(260, 100, BLACK, 0, "the border at the right");
    at(100, 228, BLACK, 0, "the border below");
    switch (sc) {
    case 0:
        at(10, 10, GREEN, 0, "the first list");
        at(70, 60, BLUE, 0, "the second over it, whatever its depth");
        at(110, 100, RED, 0, "the second's own depth");
        break;
    case 1:
        at(10, 10, 0x80FF80u, 1, "the first list, half white");
        at(70, 60, 0x8080FFu, 1, "the second, half white");
        break;
    case 2:
        at(60, 100, GREEN, 0, "NEAR_0");
        at(200, 100, GREEN, 0, "NEAR_1");
        break;
    case 3:
        at(60, 60, RED, 0, "the list's upper left quarter");
        at(200, 60, BLACK, 0, "nothing drawn");
        at(60, 200, BLACK, 0, "nothing drawn");
        at(200, 200, GREEN, 0, "the indexed image, entry 3 as draw left it");
        break;
    case 4:
        CHECK((p[0] & 0xFFFFFFu) == RED, "scenario 4: the overlay: %06x", p[0] & 0xFFFFFFu);
        at(100, 100, GREEN, 0, "the list");
        at(-8, 100, BLACK, 0, "the border at the left, a list drawn past it");
        break;
    default:
        at(100, 100, BLACK, 0, "no lists");
        break;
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
    printf(failed ? "lists: FAILED\n" : "lists: ok\n");
    fflush(stdout);
    if (failed)
        exit(1);
}

int main(int argc, char **argv)
{
    static const npce_game g = { .id = "lists", .update_hz = 60, .init = init, .update = update, .draw = draw, .shutdown = shutdown };
    return npce_run(&g, argc, argv);
}
