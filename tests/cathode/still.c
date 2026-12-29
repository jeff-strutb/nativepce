/* Cathode on scenes that stand still for some updates (cathode.c scene_still): the scene is then not drawn again, and the
   picture has to be the one it would be if it were, its phosphor and its glass going on in time. To the bit.
     RR_SIZE=1191x893 cathode_still --headless --updates 460
     RR_SIZE=1191x893 RR_SCAN=2 RR_DRAWS=2 cathode_still --headless --updates 460
   The same pictures twice over. In the first round each new one stands for a few updates, and one for longer than the scene is
   kept; in the second something that is not seen is drawn elsewhere every update, a sprite of no colour or an image past the
   window's edge, so that every one is drawn whole whatever the engine makes of its textures. Tiles, tiles
   between dots, a sprite, what is written into textures as it stands, and a list with an image that fills the window, as a
   movie is.
   Adapted from nativeshvc's crt_still.c (same owner and licence): the tiles between dots are the console's layer, the ground
   the SuperGrafx's, and lines of 512 dots come and go among those of 256. */
#include "npce/npce.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ROUND = 220, OFF = 4 };      /* updates of a round that are looked at, and before each, with the shader off */
static npce_layer ground, block;
static npce_tiles tiles, cells;
static npce_image film;
static npce_draw_list list;
static int updates, drawn, failed, looked;
static uint32_t *seen[ROUND];       /* the first round's, a row in every APART */
enum { APART = 37 };
static uint32_t texels[64 * 56];

static void init(void)
{
    static npce_map_entry e[1024];
    npce_map a = npce_map_create(32, 32), b = npce_map_create(32, 32);
    int k;
    uint8_t t[64];
    tiles = npce_tiles_create(8, 6, 1);
    for (k = 0; k < 6; k++) {
        memset(t, k < 4 ? k : 0, 64);
        npce_tiles_write(tiles, (uint32_t)k, t, 1, NPCE_TILES_PACKED);
    }
    {
        uint8_t c[2 * 256] = { 0 };     /* the second of no colour */
        cells = npce_tiles_create(16, 2, 1);
        memset(c, 3, 256);
        npce_tiles_write(cells, 0, c, 2, NPCE_TILES_PACKED);
    }
    for (k = 0; k < 1024; k++)
        e[k].tile = (uint16_t)(1 + (k + k / 32) % 2);
    npce_map_write(a, 0, 0, 32, 32, e);
    for (k = 0; k < 1024; k++)
        e[k].tile = (uint16_t)(k % 32 / 6 % 2 && k / 32 / 5 % 2 ? 3 : 0);
    npce_map_write(b, 0, 0, 32, 32, e);
    ground = (npce_layer){ .enabled = 1, .tiles = tiles, .map = a };
    block = ground;
    block.map = b;
    film = npce_image_create(64, 56, NPCE_IMAGE_RGBA);
    list = npce_draw_list_create();
}

/* the picture read is the one before the draw this is called from: that of `at`, updates into round `which` */
static void look(int which, int at)
{
    int w, h;
    int y, k, n, most = 0;
    const uint32_t *p = npce_picture_read(&w, &h);
    if (!p)
        return;
    if (!which)
        seen[at] = malloc((size_t)w * (size_t)(h / APART + 1) * 4);
    for (y = 0; y < h; y += APART) {
        uint32_t *was = seen[at] + (size_t)w * (size_t)(y / APART);
        const uint32_t *now = p + (size_t)w * (size_t)y;
        if (!which)
            memcpy(was, now, (size_t)w * 4);
        for (k = 0; k < w; k++)
            for (n = 0; n < 24; n += 8) {
                const int d = abs((int)(was[k] >> n & 255) - (int)(now[k] >> n & 255));
                most = d > most ? d : most;
            }
    }
    if (which)
        free(seen[at]);
    if (most) {
        printf("cathode_still: %dx%d: picture %d is not what it is drawn whole, by %d steps of 255\n", w, h, at, most);
        failed = 1;
    }
    looked++;
}

static void draw(float between)
{
    npce_screen s = { .width = 256, .height = 224, .aspect = 4.0f / 3.0f };
    const int now = updates - 1, which = now / (ROUND + OFF), at = now % (ROUND + OFF) - OFF;
    /* the picture that stands: a new one every 4 updates, then one for 130, then every 3 */
    const int n = at < 0 ? 0 : at < 60 ? at / 4 : at < 190 ? 15 : 16 + (at - 190) / 3, movie = n % 5 > 2 || n == 15;
    const uint32_t p[4] = { 0, 0x101820u + 0x030201u * (unsigned)(n % 9), 0x203018, n % 4 < 2 ? 0xffffff : 0xf0c040 };
    npce_sprite one[2] = { { .x = 40 + 9 * n, .y = 60 + 5 * n, .width = 16, .height = 16, .tiles = cells, .in_front = 1, .x_sub = (int16_t)(n % 3 == 1 ? 77 : 0) } };
    uint8_t t[64];
    int k;
    (void)between;
    /* once an update, however many times each is drawn (RR_DRAWS) */
    if (drawn != updates && (at > 0 || (which && at == -OFF)))
        look(at > 0 ? which : which - 1, at > 0 ? at - 1 : ROUND - 1);
    drawn = updates;
    if (which == 2) {
        if (!failed && looked != 2 * ROUND) {
            printf("cathode_still: %d pictures looked at\n", looked);
            failed = 1;
        }
        if (!failed)
            printf("cathode_still: ok: %d pictures the same\n", ROUND);
        fflush(stdout);
        exit(failed);
    }
    npce_palette_write_rgb(0, 4, p);
    npce_palette_write_rgb(256, 4, p);
    one[1] = (npce_sprite){ .x = updates % 200, .y = 20, .width = 16, .height = 16, .tiles = cells, .cell = 2, .in_front = 1 };
    /* a tile that is seen, written while all else stands */
    memset(t, 3, 64);
    if (at % 8 == 5 && n != 15)
        memset(t, 1, 32);
    npce_tiles_write(tiles, 3, t, 1, NPCE_TILES_PACKED);
    npce_picture_shader_set(at < 0 ? NPCE_SHADER_NONE : NPCE_SHADER_CATHODE);
    if (movie) {
        const npce_rect all = { 0, 0, 1191, 893 };
        if (at < 0 || at % 7 != 3) {        /* and an image, written as it was or, now and then, not at all */
            for (k = 0; k < 64 * 56; k++)
                texels[k] = 0xff000000u | (uint32_t)((k * 2654435761u >> 8 & 0x3f3f3f) + 0x050301u * (unsigned)(n + k / 64));
            npce_image_write(film, texels);
        }
        s.aspect = NPCE_ASPECT_FILL;
        npce_screen_set(&s);
        npce_draw_list_clear(list, 1191, 893);
        npce_draw_image(list, film, &all, NULL);
        if (which) {
            const float x = (float)(1300 + updates % 50);
            const npce_rect past = { x, 0, x + 8, 8 };
            npce_draw_image(list, film, &past, NULL);
        }
        npce_picture_lists(&list, 1, (uint32_t)(at > 200 ? 4 * (at - 200) : 0) << 24);
        return;
    }
    block.scroll_x = 5 * n;
    block.scroll_y = 3 * n;
    block.scroll_x_sub = (int16_t)(n % 4 == 2 ? 100 : 0);
    npce_screen_set(&s);
    npce_layer_set(0, &block);
    npce_layer_set(1, &ground);
    npce_sprites_set(0, one, which ? 2 : 1);
    if (n % 5 == 1)
        npce_line(100, NPCE_LINE_PIXEL_WIDTH, NPCE_PIXEL_512);
}

static void update(const npce_input *input)
{
    (void)input;
    updates++;
}

int main(int argc, char **argv)
{
    static const npce_game game = { .id = "cathode-still", .update_hz = 60, .init = init, .update = update, .draw = draw };
    return npce_run(&game, argc, argv);
}
