/* rewrite.c: a map and a tile written more than once between two pictures: the last write is the one shown. Headless, the
 * screen 256 x 224 at square pixels, a window pixel for a picture pixel:
 *
 *   RR_SIZE=256x224 rewrite --headless --updates 4
 *
 * Every picture clears the whole map to a red tile, then writes its first 29 rows green, as a game's title does that clears its
 * map and puts a screen up in the same update; then one field blue, over the green. The blue tile itself is written red first.
 *
 * A GPU may do the copies in any order unless the renderer orders them, and most do them in order all the same: that the
 * picture is right here does not show that they are ordered. For that run it on Vulkan under the validation layer with its
 * synchronization checks (VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation VK_LAYER_VALIDATE_SYNC=1), which must say nothing.
 *
 * Prints FAIL and exits 1 on any difference. Adapted from nativeshvc's (same owner and licence). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "npce/npce.h"

#define PICTURES 4
#define W 256
#define H 224
#define SIDE 32
#define ROWS 29
enum { RED = 1, GREEN, BLUE, TILES };

static int failed, pics, checked;
#define CHECK(c, ...) do { if (!(c)) { failed = 1; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static npce_tiles tiles;
static npce_map map;

static void init(void)
{
    static const uint16_t colours[4] = { 0, 0x038, 0x1C0, 0x007 };

    tiles = npce_tiles_create(8, TILES, 1);
    map = npce_map_create(SIDE, SIDE);
    npce_palette_write(0, 4, colours);
}

static void fill(uint16_t *words, int count, uint16_t word)
{
    int i;

    for (i = 0; i < count; i++)
        words[i] = word;
}

static void write_all(void)
{
    static uint16_t words[SIDE * SIDE];
    uint8_t dots[TILES * 64];
    uint16_t field = BLUE;
    int k;

    for (k = 0; k < TILES; k++)
        memset(dots + k * 64, k == BLUE ? RED : k, 64);
    npce_tiles_write(tiles, 0, dots, TILES, NPCE_TILES_PACKED);
    memset(dots, BLUE, 64);
    npce_tiles_write(tiles, BLUE, dots, 1, NPCE_TILES_PACKED);

    fill(words, SIDE * SIDE, RED);
    npce_map_write_pce(map, 0, 0, SIDE, SIDE, words);
    fill(words, SIDE * ROWS, GREEN);
    npce_map_write_pce(map, 0, 0, SIDE, ROWS, words);
    npce_map_write_pce(map, (uint32_t)pics, 3, 1, 1, &field);
}

static void draw(float between)
{
    npce_screen s;
    npce_layer l;

    (void)between;
    write_all();
    memset(&s, 0, sizeof s);
    s.width = W;
    s.height = H;
    s.aspect = (float)W / H;
    npce_screen_set(&s);
    memset(&l, 0, sizeof l);
    l.enabled = 1;
    l.tiles = tiles;
    l.map = map;
    npce_layer_set(0, &l);
    pics++;
}

static void check(int k, const uint32_t *p, int w, int h)
{
    int x, y, wrong = 0;

    if (!p || w != W || h != H) {
        CHECK(0, "picture %d: none of %d x %d (%d x %d): run with RR_SIZE=%dx%d", k, W, H, w, h, W, H);
        return;
    }
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++) {
            int blue = x / 8 == k && y / 8 == 3;

            wrong += (p[y * W + x] & 0xFFFFFFu) != (blue ? 0x0000FFu : 0x00FF00u);
        }
    CHECK(!wrong, "picture %d: %d pixels show an earlier write", k, wrong);
}

static void update(const npce_input *in)
{
    (void)in;
    if (pics > checked && checked < PICTURES) {
        int w = 0, h = 0;
        const uint32_t *p = npce_picture_read(&w, &h);

        check(checked++, p, w, h);
    }
}

static void shutdown(void)
{
    update(NULL);
    CHECK(checked == PICTURES, "%d of %d pictures checked: run with --updates %d", checked, PICTURES, PICTURES);
    printf(failed ? "rewrite: FAILED\n" : "rewrite: ok\n");
    fflush(stdout);
    if (failed)
        exit(1);
}

int main(int argc, char **argv)
{
    static npce_game g;

    g.id = "rewrite";
    g.update_hz = 60;
    g.init = init;
    g.update = update;
    g.draw = draw;
    g.shutdown = shutdown;
    return npce_run(&g, argc, argv);
}
