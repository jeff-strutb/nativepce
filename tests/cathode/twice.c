/* Cathode on a display that asks for more pictures than the game has updates (cathode.c same_picture): a picture asked for
   again is the one that is there, to the bit, whatever moves from update to update.
     RR_SIZE=1191x893 cathode_twice --headless --updates 60
   A bright block runs over a ground that changes colour, and its tile is written anew in every draw, as games do. The shader
   is off for a while and comes back. Then the second draw of an update writes another tile, or moves the block: that is a new
   picture, and has to be seen.
   Adapted from nativeshvc's crt_twice.c (same owner and licence): the block is the console's layer, the ground the SuperGrafx's. */
#include "npce/npce.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { DRAWS = 3, OFF = 20, ON = 26, WRITES = 40, MOVES = 50, END = 58 };       /* updates */
static npce_layer ground, block;
static npce_tiles tiles;
static int updates, draws, failed, held, changed;
static uint32_t *was;
static size_t was_size;

static void fill(uint8_t *t, int colour) { memset(t, colour, 64); }

static void init(void)
{
    static npce_map_entry e[1024];
    npce_map a = npce_map_create(32, 32), b = npce_map_create(32, 32);
    int k;
    uint8_t t[64];
    tiles = npce_tiles_create(8, 4, 1);
    for (k = 0; k < 4; k++) {
        fill(t, k);
        npce_tiles_write(tiles, (uint32_t)k, t, 1, NPCE_TILES_PACKED);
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
}

/* the picture read is the one before the draw this is called from */
static void look(int update, int nth)
{
    int w, h;
    const uint32_t *p = npce_picture_read(&w, &h);
    size_t size = (size_t)w * (size_t)h * 4;
    if (!p)
        return;
    if (nth > 0 && was_size == size) {
        const int same = !memcmp(was, p, size), wanted = update < WRITES || nth > 1;
        if (same != wanted) {
            printf("cathode_twice: %dx%d update %d: its picture %d is %s\n", w, h, update, nth + 1, same ? "the one before, and should not be" : "not the one before");
            failed = 1;
        }
        held += same;
        changed += !same;
    }
    if (was_size != size)
        was = realloc(was, size);
    memcpy(was, p, size);
    was_size = size;
}

static void draw(float between)
{
    npce_screen s = { .width = 256, .height = 224, .aspect = 4.0f / 3.0f };
    const int n = draws % DRAWS, u = updates;
    const uint32_t p[4] = { 0, 0x101820u + 0x030201u * (unsigned)(u % 9), 0x203018, u % 4 < 2 ? 0xffffff : 0xf0c040 };
    uint8_t t[64];
    (void)between;
    if (draws)
        look(n ? u : u - 1, n ? n - 1 : DRAWS - 1);
    if (u == END && n == DRAWS - 1) {
        if (!failed && (held < 2 * (WRITES - 2) || changed < END - WRITES - 2)) {
            printf("cathode_twice: %d held and %d changed: RR_DRAWS did not take\n", held, changed);
            failed = 1;
        }
        if (!failed)
            printf("cathode_twice: ok: %d pictures held, %d new\n", held, changed);
        fflush(stdout);
        exit(failed);
    }
    draws++;
    npce_palette_write_rgb(0, 4, p);
    fill(t, 1);                             /* the block's tile, written twice over: the last is what counts */
    npce_tiles_write(tiles, 3, t, 1, NPCE_TILES_PACKED);
    fill(t, 3);
    if (u >= WRITES && u < MOVES && n)
        memset(t, 2, 32);
    npce_tiles_write(tiles, 3, t, 1, NPCE_TILES_PACKED);
    block.scroll_x = 5 * u + (u >= MOVES && n);
    block.scroll_y = 3 * u;
    npce_screen_set(&s);
    npce_picture_shader_set(u >= OFF && u < ON ? NPCE_SHADER_NONE : NPCE_SHADER_CATHODE);
    npce_layer_set(0, &block);
    npce_layer_set(1, &ground);
}

static void update(const npce_input *input)
{
    (void)input;
    updates++;
}

int main(int argc, char **argv)
{
    static const npce_game game = { .id = "cathode-twice", .update_hz = 60, .init = init, .update = update, .draw = draw };
#ifdef _WIN32
    _putenv_s("RR_DRAWS", "3");
#else
    setenv("RR_DRAWS", "3", 1);
#endif
    return npce_run(&game, argc, argv);
}
