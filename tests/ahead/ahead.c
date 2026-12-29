/* ahead.c: run-ahead (docs/api.md 1.1), a made-up world that changes every kind of thing the engine keeps for a game, a part at a
 * time, so that anything a step ahead left behind stays to be seen: tiles, maps, images, meshes, the palette (past entry
 * 255 too), overlays, draw lists emptied and draw lists added to, and objects made while it runs. It sends messages to its
 * music code, loads samples, opens a track and writes saves. tests/ahead/ahead.py runs it with and without steps ahead and holds the
 * runs against each other.
 *
 *   AHEAD_STOP=N     every step ahead N ends with npce_ahead_stop: the picture is the real update's
 *   AHEAD_LEAK=1     one variable is left out of the kept memory, which the checks must catch
 *   AHEAD_DRAW=1      draw makes an image of its own, just after a step ahead made some, and goes on showing it
 *   AHEAD_SET=1      the game sets its steps itself (npce_ahead_set): 2 from update 100 on, none from 200, 3 from 250
 *   AHEAD_MUSIC=FILE each message the music code is given
 *
 * Adapted from nativeshvc's (same owner and licence). Exits 1 if a step ahead gets what it must not (typed text, new presses) or the update count is not the world's. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "npce/npce.h"

#define SIDE 32
#define MOST 3
#define MADE 6

static struct {
    uint64_t n;                         /* updates run */
    uint32_t random;
    int32_t x, y, presses;
    npce_tiles tiles, cells;
    npce_map map;
    npce_image picture, badge;
    npce_mesh mesh;
    npce_draw_list list, built;
    uint32_t objects;                   /* sets of them made */
    uint32_t last_sample, last_track;
} w;
static uint32_t leak = 1;               /* kept but with AHEAD_LEAK */
static npce_map_entry cells[SIDE * SIDE];      /* noted before each write, not kept whole */
static uint32_t *grown;                 /* memory that moves as it grows */
static uint32_t grown_n;
static uint32_t outside, outside_saved; /* the game's own save and restore */
static uint32_t stop_at;
static int draw_makes, sets;
static npce_image drawn;               /* draw's own: not kept */
static FILE *music_file;
static int failed;

#define CHECK(c, ...) do { if (!(c)) { failed = 1; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint32_t rnd(void)
{
    w.random ^= w.random << 13;
    w.random ^= w.random >> 17;
    w.random ^= w.random << 5;
    return w.random;
}

static void write_tile(uint32_t t)
{
    uint8_t d[64];
    int i;
    for (i = 0; i < 64; i++)
        d[i] = (uint8_t)(rnd() & 15);
    npce_tiles_write(w.tiles, t, d, 1, NPCE_TILES_PACKED);
}

static void write_sprite_cell(uint32_t t)
{
    uint8_t d[256];
    int i;
    for (i = 0; i < 256; i++)
        d[i] = (uint8_t)(rnd() & 15);
    npce_tiles_write(w.cells, t, d, 1, NPCE_TILES_PACKED);
}

static void write_cell(uint32_t at)
{
    npce_ahead_log(&cells[at], sizeof cells[at]);
    cells[at].tile = (uint16_t)(rnd() % 16);
    cells[at].palette = (uint8_t)(rnd() % 4);
    npce_map_write(w.map, at % SIDE, at / SIDE, 1, 1, &cells[at]);
}

static void write_image(npce_image i, int side)
{
    static uint32_t px[32 * 32];
    int k;
    for (k = 0; k < side * side; k++)
        px[k] = 0xFF000000u | (rnd() & 0xFFFFFF);
    npce_image_write(i, px);
}

static void write_mesh(uint32_t tris)
{
    npce_mesh_vertex v[3 * 8];
    uint32_t i;
    memset(v, 0, sizeof v);
    for (i = 0; i < tris * 3; i++) {
        v[i].x = (float)(rnd() % 100) - 50;
        v[i].y = (float)(rnd() % 100) - 50;
        v[i].colour = 0xFF000000u | (rnd() & 0xFFFFFF);
    }
    npce_mesh_write(w.mesh, v, tris * 3);
}

static void add_tri(void)
{
    npce_vertex v[3];
    int i;
    memset(v, 0, sizeof v);
    for (i = 0; i < 3; i++) {
        v[i].x = (float)(rnd() % 256);
        v[i].y = (float)(rnd() % 224);
        v[i].colour = 0xFF000000u | (rnd() & 0xFFFFFF);
    }
    npce_draw_tris(w.built, v, 3, NULL);
}

static void colours(uint32_t first, uint32_t n)
{
    uint16_t c[64];
    uint32_t i;
    for (i = 0; i < n; i++)
        c[i] = (uint16_t)(rnd() & 0x1FF);
    npce_palette_write(first, n, c);
}

/* a set of objects, written whole */
static void make(void)
{
    uint32_t i;
    w.tiles = npce_tiles_create(8, 16, 1);
    w.cells = npce_tiles_create(16, 4, 1);
    w.map = npce_map_create(SIDE, SIDE);
    w.picture = npce_image_create(32, 32, NPCE_IMAGE_RGBA);
    w.badge = npce_image_create(16, 16, NPCE_IMAGE_RGBA);
    w.mesh = npce_mesh_create(24);
    w.built = npce_draw_list_create();
    w.objects++;
    for (i = 1; i < 8; i++)             /* the rest left as made: empty */
        write_tile(i);
    for (i = 0; i < SIDE * SIDE; i += 3)
        write_cell(i);
    npce_draw_list_clear(w.built, 256, 224);
    if (w.objects & 1)
        write_mesh(4);
}

static void save_outside(void) { outside_saved = outside; }
static void restore_outside(void) { outside = outside_saved; }

static void init(void)
{
    const char *e = getenv("AHEAD_STOP");
    stop_at = e ? (uint32_t)atoi(e) : 0;
    draw_makes = getenv("AHEAD_DRAW") != NULL;
    sets = getenv("AHEAD_SET") != NULL;
    if ((e = getenv("AHEAD_MUSIC")))
        music_file = fopen(e, "wb");
    w.random = 0x1234567;
    grown = (uint32_t *)calloc(16, sizeof *grown);
    grown_n = 16;
    npce_ahead_keep(&w, sizeof w, "w");
    npce_ahead_keep(grown, grown_n * sizeof *grown, "grown");
    if (!getenv("AHEAD_LEAK"))
        npce_ahead_keep(&leak, sizeof leak, "leak");
    npce_ahead_keep_calls(save_outside, restore_outside);
    w.list = npce_draw_list_create();
    make();
    colours(0, 64);
}

static void update(const npce_input *in)
{
    uint32_t i;
    CHECK(npce_updates() == w.n, "update %llu is counted %llu", (unsigned long long)w.n, (unsigned long long)npce_updates());
    if (npce_ahead()) {
        char text[8];
        for (i = 0; i < 8; i++)
            CHECK(!in->keys_pressed[i] && !in->keys_released[i], "a key newly pressed in a step ahead");
        CHECK(!npce_text_read(text, sizeof text), "typed text in a step ahead");
        CHECK(!npce_text_typed(text, sizeof text), "typed characters in a step ahead");
        CHECK(!in->controller[0].pressed && !in->controller[0].released, "a button newly pressed in a step ahead");
    } else if (w.n == 200) {
        /* memory that moves as it grows, in a real update */
        npce_ahead_keep(grown, 0, NULL);
        grown = (uint32_t *)realloc(grown, 64 * sizeof *grown);
        memset(grown + 16, 0, 48 * sizeof *grown);
        grown_n = 64;
        npce_ahead_keep(grown, 64 * sizeof *grown, "grown");
    }
    if (sets && (w.n == 100 || w.n == 200 || w.n == 250))      /* a step ahead comes here first: not its to set */
        npce_ahead_set(w.n == 100 ? 2 : w.n == 200 ? 0 : 3);
    if (in->keys[0x27 >> 5] & 1u << (0x27 & 31))
        w.x += 3;
    if (in->keys[0x28 >> 5] & 1u << (0x28 & 31))
        w.y += 2;
    if (in->keys_pressed[0x5A >> 5] & 1u << (0x5A & 31)) {
        w.presses++;
        write_image(w.picture, 32);
    }
    leak = leak * 69069 + 1;
    outside += 7;
    w.random ^= leak ^ outside ^ (uint32_t)w.x;
    if (!w.random)
        w.random = 1;
    grown[rnd() % 16] += w.random;
    write_cell(rnd() % (SIDE * SIDE));
    write_cell(rnd() % (SIDE * SIDE));
    if (w.n % 3 == 0)
        write_tile(rnd() % 16);
    if (w.n % 9 == 0)
        write_sprite_cell(rnd() % 4);
    if (w.n % 5 == 0)
        colours(rnd() % 60, 3);
    if (w.n % 7 == 0)
        colours(256 + rnd() % 200, 16);
    if (w.n % 11 == 0)
        write_mesh(rnd() % 8);
    if (w.n % 13 == 0)
        write_image(w.badge, 16);
    if (w.n % 17 == 0) {
        float at[6] = { 0 };
        at[0] = at[4] = (float)(rnd() % 100);
        at[1] = at[3] = (float)(rnd() % 100);
        at[2] = at[0] + 20;
        at[5] = at[1] + 20;
        npce_overlay_set(rnd() % 3, w.badge, at, 0.5f);
    }
    if (w.n % 19 == 0)
        npce_draw_list_clear(w.built, 256, 224);
    add_tri();
    if (w.n % 60 == 59 && w.objects < MADE)
        make();
    if (w.n % 40 == 20) {
        uint8_t codes[8];
        for (i = 0; i < 8; i++)
            codes[i] = (uint8_t)rnd();
        w.last_sample = npce_sample_load(codes, 8, NPCE_SAMPLE_ADPCM).id;
        CHECK(w.last_sample == w.n / 40 + 1, "sample %u, at update %llu", w.last_sample, (unsigned long long)w.n);
    }
    if (w.n % 90 == 70) {
        /* a track opened while it runs has the same id the real update gives it, and is opened once */
        npce_track t = npce_track_open("tone.wav");
        CHECK(t.id == w.last_track + 1, "track %u, after %u", t.id, w.last_track);
        w.last_track = t.id;
    }
    if (w.n % 4 == 0) {
        uint32_t m[3] = { (uint32_t)w.n, w.random, w.last_sample };
        npce_music_send(m, sizeof m);
    }
    if (w.n % 50 == 10)
        npce_save_write("ahead.sav", &w.random, sizeof w.random);
    if (npce_ahead()) {
        npce_quit();                   /* a step ahead ends nothing */
        npce_pause(1);
    }
    w.n++;
    if (npce_ahead() && npce_ahead() == stop_at)
        CHECK(npce_ahead_stop() == 1, "npce_ahead_stop in a step ahead");
    else if (!npce_ahead())
        CHECK(npce_ahead_stop() == 0, "npce_ahead_stop in a real update");
}

static void draw(float between)
{
    npce_screen s;
    npce_layer l;
    npce_sprite sp;
    npce_view view;
    npce_instance at = { 0, 0, 200, 1 };
    npce_rect to = { 4, 180, 36, 212 };

    (void)between;
    CHECK(npce_updates() == w.n && !npce_ahead(), "draw: the world is at %llu, counted %llu", (unsigned long long)w.n,
          (unsigned long long)npce_updates());
    memset(&s, 0, sizeof s);
    npce_screen_set(&s);
    memset(&l, 0, sizeof l);
    l.enabled = 1;
    l.tiles = w.tiles;
    l.map = w.map;
    l.scroll_x = w.x;
    l.scroll_y = w.y;
    npce_layer_set(1, &l);
    memset(&l, 0, sizeof l);
    l.enabled = 1;
    /* what update builds up, then this picture's own */
    l.draw_list = (w.n / 8) % 2 ? w.built : w.list;
    npce_layer_set(0, &l);
    memset(&view, 0, sizeof view);
    view.rot[0] = view.rot[4] = view.rot[8] = 1;
    view.f = 200;
    view.cx = 128;
    view.cy = 112;
    view.near = 1;
    view.depth_a = 0.998f;
    view.depth_b = 1;
    view.depth_max = 1;
    npce_draw_list_clear(w.list, 256, 224);
    npce_draw_mesh(w.list, w.mesh, &view, &at, 1, NULL);
    npce_draw_image(w.list, w.picture, &to, NULL);
    if (draw_makes && w.n >= 60) {
        npce_rect corner = { 200, 8, 232, 40 };
        if (!drawn.id) {
            static uint32_t px[32 * 32];
            int i;
            for (i = 0; i < 32 * 32; i++)
                px[i] = 0xFF00FF00u + (uint32_t)i;
            drawn = npce_image_create(32, 32, NPCE_IMAGE_RGBA);
            npce_image_write(drawn, px);
        }
        npce_draw_image(w.list, drawn, &corner, NULL);
    }
    memset(&sp, 0, sizeof sp);
    sp.x = 100;
    sp.y = 60;
    sp.width = sp.height = 32;
    sp.tiles = w.cells;
    sp.palette = (uint8_t)(w.n / 30 % 16);
    sp.in_front = 1;
    npce_sprites_set(0, &sp, 1);
}

static void music(void)
{
    uint32_t m[3];
    while (npce_music_receive(m, sizeof m))
        if (music_file)
            fprintf(music_file, "%u %08x %u\n", m[0], m[1], m[2]);
}

static void shutdown(void)
{
    uint32_t saved = 0;
    CHECK(npce_updates() == w.n, "shutdown: the world is at %llu, counted %llu", (unsigned long long)w.n,
          (unsigned long long)npce_updates());
    npce_save_read("ahead.sav", &saved, sizeof saved);
    printf("end %llu random %08x presses %d outside %u saved %08x objects %u\n", (unsigned long long)w.n, w.random, w.presses, outside,
           saved, w.objects);
    if (music_file)
        fclose(music_file);
    fflush(stdout);
    if (failed)
        exit(1);
}

int main(int argc, char **argv)
{
    static npce_game g;

    g.id = "ahead";
    g.update_hz = 60;
    g.init = init;
    g.update = update;
    g.draw = draw;
    g.shutdown = shutdown;
    g.music.hz = 1000;
    g.music.tick = music;
    g.music.queue_bytes = 4096;
    g.run_ahead = MOST;
    return npce_run(&g, argc, argv);
}
