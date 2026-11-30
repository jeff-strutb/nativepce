/* features.c: draw lists, the exact fill, lines, images (full colour and indexed), a game's shader and an overlay
 * (docs/api.md 4 and 5), each checked against values worked out by hand. Brought across from nativeshvc's
 * tests/scenes/feature.c (same owner and licence), its draw-list, shader, image and overlay parts; its input, saves and
 * jobs are this engine's tests/feature. Headless, the picture is the screen's size, a pixel for a pixel:
 *
 *   PORT_RESDIR=OUT features --headless --updates 2       (OUT holding shaders/tint.<backend>: tools/npce-shaders)
 *
 * Prints FAIL and exits 1 on any difference. The screen is 256 x 224 and the list 256 x 224, so a list pixel is a
 * picture pixel; the backdrop (entry 0) is black. What each place shows, worked out:
 *   the triangle (10, 10), (60, 10), (10, 60), red, its vertices on whole pixels by the exact rule (given at 10.4 and
 *   59.6, they move to 10 and 60): (20, 20) is inside it, red; (10, 30), its left column, wholly inside (given at 10.4
 *   it would cover 0.6 of that pixel and mix with the backdrop), red; (55, 55) is past its long side (x + y = 110 > 70) and
 *   (9, 20) left of it, black.
 *   a 4 x 4 green image over (100, 10) to (120, 30): (110, 20) green.
 *   the same image with the shader tint, its input 0.5: green 255 x 0.5 = 127.5, stored by an 8-bit target as 128: 0x008000.
 *   an indexed 4 x 4 image over (170, 10) to (190, 30), its first row 0 and the rest 5: a texel 5 pixels square; entry 5
 *   is red (0x038), so (180, 25) is red, and (180, 12), in the first row of texels, 0 see-through: the backdrop, black.
 *   a line from (20, 100.5) to (200, 100.5), white: a list pixel wide, so row 100 covered whole: (100, 100) white, and
 *   (100, 102) black.
 *   an overlay, a 2 x 2 blue image at window corners (200, 200), (216, 200), (200, 216), alpha 1: (208, 208) blue, and
 *   (198, 208) left of it the backdrop, black. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "npce/npce.h"

static int failed;
#define CHECK(c, ...) do { if (!(c)) { failed = 1; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static npce_draw_list list0;
static npce_image img, idx, over;
static npce_shader tint;
static int pics;

static void init(void)
{
    static uint32_t tex[16], ov[4];
    static uint8_t ix[16];
    uint16_t pal[512];
    int i;
    memset(pal, 0, sizeof pal);
    pal[5] = 0x038;                     /* red: red in bits 3-5 */
    npce_palette_write(0, 512, pal);
    list0 = npce_draw_list_create();
    img = npce_image_create(4, 4, NPCE_IMAGE_RGBA);
    for (i = 0; i < 16; i++)
        tex[i] = 0xFF00FF00u;           /* green */
    npce_image_write(img, tex);
    idx = npce_image_create(4, 4, NPCE_IMAGE_INDEXED);
    for (i = 0; i < 16; i++)
        ix[i] = i < 4 ? 0 : 5;
    npce_image_write(idx, ix);
    over = npce_image_create(2, 2, NPCE_IMAGE_RGBA);
    for (i = 0; i < 4; i++)
        ov[i] = 0xFF0000FFu;
    npce_image_write(over, ov);
    tint = npce_shader_load("tint");
    CHECK(tint.id != 0, "shader not loaded");
}

static void update(const npce_input *in) { (void)in; }

static void draw(float between)
{
    static const float corners[6] = { 200, 200, 216, 200, 200, 216 };
    npce_layer a;
    npce_vertex v[3], ln[2];
    npce_material m;
    npce_rect r = { 100, 10, 120, 30 };
    npce_screen s;
    (void)between;
    pics++;
    memset(v, 0, sizeof v);
    memset(ln, 0, sizeof ln);
    memset(&m, 0, sizeof m);
    memset(&a, 0, sizeof a);
    npce_draw_list_clear(list0, 256, 224);
    /* a right triangle in red, on whole pixels */
    npce_draw_rule(list0, NPCE_FILL_EXACT);
    v[0].x = 10.4f; v[0].y = 10; v[0].colour = 0xFFFF0000u;
    v[1].x = 59.6f; v[1].y = 10; v[1].colour = 0xFFFF0000u;
    v[2].x = 10; v[2].y = 59.6f; v[2].colour = 0xFFFF0000u;
    npce_draw_tris(list0, v, 3, NULL);
    npce_draw_rule(list0, NPCE_FILL_SMOOTH);
    npce_draw_image(list0, img, &r, NULL);
    /* the shader halves green over a rectangle */
    m.shader = tint;
    m.image = img;
    m.inputs[0] = 0.5f;
    r.x0 = 140; r.x1 = 160; r.y0 = 10; r.y1 = 30;
    npce_draw_image(list0, img, &r, &m);
    r.x0 = 170; r.x1 = 190; r.y0 = 10; r.y1 = 30;
    npce_draw_image(list0, idx, &r, NULL);
    ln[0].x = 20; ln[0].y = 100.5f; ln[0].colour = 0xFFFFFFFFu;
    ln[1].x = 200; ln[1].y = 100.5f; ln[1].colour = 0xFFFFFFFFu;
    npce_draw_lines(list0, ln, 2, NULL);
    a.enabled = 1;
    a.draw_list = list0;
    npce_layer_set(0, &a);
    memset(&s, 0, sizeof s);
    s.width = 256;
    s.height = 224;
    npce_screen_set(&s);
    npce_overlay_set(0, over, corners, 1.0f);
}

static void shutdown(void)
{
    int w = 0, h = 0;
    const uint32_t *p = npce_picture_read(&w, &h);
#define AT(x, y) (p[(y) * w + (x)] & 0xFFFFFFu)
    if (!p) {
        CHECK(0, "no picture");
    } else {
        CHECK(w == 256 && h == 224, "size %d %d", w, h);
        CHECK(AT(20, 20) == 0xFF0000u, "triangle inside: %06x", AT(20, 20));
        CHECK(AT(10, 30) == 0xFF0000u, "the exact rule's left column: %06x", AT(10, 30));
        CHECK(AT(55, 55) == 0x000000u, "outside the hypotenuse: %06x", AT(55, 55));
        CHECK(AT(9, 20) == 0x000000u, "left of the triangle: %06x", AT(9, 20));
        CHECK(AT(110, 20) == 0x00FF00u, "image: %06x", AT(110, 20));
        CHECK(AT(150, 20) == 0x008000u, "shader: %06x", AT(150, 20));
        CHECK(AT(180, 25) == 0xFF0000u, "indexed image: %06x", AT(180, 25));
        CHECK(AT(180, 12) == 0x000000u, "indexed image's texel 0: %06x", AT(180, 12));
        CHECK(AT(100, 100) == 0xFFFFFFu, "line: %06x", AT(100, 100));
        CHECK(AT(100, 102) == 0x000000u, "beside the line: %06x", AT(100, 102));
        CHECK(AT(208, 208) == 0x0000FFu, "overlay: %06x", AT(208, 208));
        CHECK(AT(198, 208) == 0x000000u, "beside the overlay: %06x", AT(198, 208));
    }
    CHECK(pics >= 1, "no picture drawn");
    printf(failed ? "features: FAILED\n" : "features: ok\n");
    fflush(stdout);
    if (failed)
        exit(1);
}

int main(int argc, char **argv)
{
    static npce_game g;
    g.id = "features";
    g.update_hz = 60;
    g.init = init;
    g.update = update;
    g.draw = draw;
    g.shutdown = shutdown;
    return npce_run(&g, argc, argv);
}
