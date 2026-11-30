/* scenes.c: stage 16's speed scenes (tests/speed/speed.py), each a picture or a sound held still while the engine's
 * profiler is read (bench.c). Not a game: the same picture every time, so its cost is the engine's for that picture.
 *
 *   speed_scenes --headless --updates N --part NAME
 *
 *   idle      the default screen, nothing set: the backdrop
 *   tiles     the console's picture: layer 0 a 64 x 32 map of mixed tiles, scrolling, 64 sprites
 *   heavy     both sets: layer 0 tiles and layer 1 a draw list (2,000 triangles and a mesh of 500 instances), 256 sprites
 *             in each set of the console's sizes, both windows, a change of both scrolls and a palette entry every line
 *   heavy_nopal   heavy without its change of a palette entry every line (to tell that change's cost apart)
 *   order0, order1, order2   both layers tiles, 128 sprites in each set, both windows, every region in the order
 *             NPCE_ORDER_FIRST_FRONT, _SECOND_SPRITES_BETWEEN or _FIRST_SPRITES_BEHIND
 *   sound     six PSG voices (four waves, two noise, modulation on), a seventh playing a 16-bit sample directly, and an
 *             ADPCM sample voice looping; the picture idle
 *   sound_music   the same, and a track playing from the music player (PORT_RESDIR holds track.flac)
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "npce/npce.h"

static const char *scene = "idle";
static npce_tiles bg, cells;
static npce_map map;
static npce_draw_list list;
static npce_mesh mesh;
static npce_sprite spr[2][256];
static npce_vertex tris[6000];
static npce_sample pcm, adpcm;
static npce_track track;

static int is(const char *s) { return !strcmp(scene, s); }

static void init(void)
{
    static uint8_t t8[64 * 64], t16[64 * 256];
    static npce_map_entry e[64 * 32];
    static int16_t pcm16[48000];
    static uint8_t codes[16384];
    uint16_t pal[512];
    npce_mesh_vertex mv[36];
    int i, k;
    /* 64 layer tiles and 64 sprite cells, each with see-through and solid texels */
    for (i = 0; i < 64 * 64; i++)
        t8[i] = (uint8_t)((i * 7 + i / 64) % 16 * ((i % 5) != 0));
    for (i = 0; i < 64 * 256; i++)
        t16[i] = (uint8_t)((i * 3 + i / 256) % 16 * ((i % 7) != 0));
    bg = npce_tiles_create(8, 64, 1);
    npce_tiles_write(bg, 0, t8, 64, NPCE_TILES_PACKED);
    cells = npce_tiles_create(16, 64, 1);
    npce_tiles_write(cells, 0, t16, 64, NPCE_TILES_PACKED);
    for (i = 0; i < 64 * 32; i++) {
        e[i].tile = (uint16_t)(i % 64);
        e[i].palette = (uint8_t)(i % 16);
    }
    map = npce_map_create(64, 32);
    npce_map_write(map, 0, 0, 64, 32, e);
    for (i = 0; i < 512; i++)
        pal[i] = (uint16_t)((i * 37) & 0x1FF);
    npce_palette_write(0, 512, pal);
    /* sprites of the console's sizes, spread over the picture */
    for (k = 0; k < 2; k++)
        for (i = 0; i < 256; i++) {
            npce_sprite *s = &spr[k][i];
            memset(s, 0, sizeof *s);
            s->width = (uint16_t)(16 << (i & 1));
            s->height = (uint16_t)(16 << (i % 3));
            s->x = (i * 37 + k * 11) % 300 - 20;
            s->y = (i * 53 + k * 7) % 260 - 20;
            s->tiles = cells;
            s->cell = (uint16_t)((i * 4) % 64);
            s->palette = (uint8_t)(i % 16);
            s->in_front = (uint8_t)(i & 1);
            s->hflip = (uint8_t)((i >> 1) & 1);
        }
    /* the draw list's triangles: 2,000, coloured, over the list */
    for (i = 0; i < 6000; i++) {
        npce_vertex *v = &tris[i];
        int t = i / 3, c = i % 3;
        memset(v, 0, sizeof *v);
        v->x = (float)((t * 13) % 240) + (c == 1 ? 12.0f : 0.0f);
        v->y = (float)((t * 7) % 200) + (c == 2 ? 10.0f : 0.0f);
        v->z = (float)(t % 100) / 100.0f;
        v->w = 1;
        v->colour = 0xFF000000u | (uint32_t)(t * 2654435761u >> 8);
    }
    list = npce_draw_list_create();
    mesh = npce_mesh_create(36);
    for (i = 0; i < 36; i++) {
        static const float cube[8][3] = { { -1, -1, -1 }, { 1, -1, -1 }, { 1, 1, -1 }, { -1, 1, -1 },
                                          { -1, -1, 1 }, { 1, -1, 1 }, { 1, 1, 1 }, { -1, 1, 1 } };
        static const int idx[36] = { 0, 1, 2, 0, 2, 3, 4, 6, 5, 4, 7, 6, 0, 4, 5, 0, 5, 1,
                                     3, 2, 6, 3, 6, 7, 0, 3, 7, 0, 7, 4, 1, 5, 6, 1, 6, 2 };
        memset(&mv[i], 0, sizeof mv[i]);
        mv[i].x = cube[idx[i]][0];
        mv[i].y = cube[idx[i]][1];
        mv[i].z = cube[idx[i]][2];
        mv[i].colour = 0xFF000000u | (uint32_t)(0x203040 * (i / 6 + 1));
    }
    npce_mesh_write(mesh, mv, 36);
    if (is("sound") || is("sound_music")) {
        for (i = 0; i < 48000; i++)
            pcm16[i] = (int16_t)(8000.0 * sin(i * 0.05));
        pcm = npce_sample_load(pcm16, sizeof pcm16, NPCE_SAMPLE_PCM16);
        for (i = 0; i < (int)sizeof codes; i++)
            codes[i] = (uint8_t)(i * 29 + (i >> 3));
        adpcm = npce_sample_load(codes, sizeof codes, NPCE_SAMPLE_ADPCM);
    }
    if (is("sound_music")) {
        track = npce_track_open("track.flac");
        npce_track_play(track, 0, 1, 0);
    }
}

static void update(const npce_input *in) { (void)in; }

static void layer_tiles(int k, uint64_t n)
{
    npce_layer l;
    memset(&l, 0, sizeof l);
    l.enabled = 1;
    l.tiles = bg;
    l.map = map;
    l.scroll_x = (int32_t)(n * (k + 1));
    l.scroll_y = (int32_t)(n / 2);
    npce_layer_set((uint8_t)k, &l);
}

static void windows(int order)
{
    npce_windows w;
    int r;
    memset(&w, 0, sizeof w);
    w.right[0] = 200;
    w.right[1] = 120;
    for (r = 0; r < 4; r++)
        w.region[r].order = (uint8_t)order;
    w.region[1].hide_second = 1;
    npce_windows_set(&w);
}

static void draw(float between)
{
    uint64_t n = npce_updates();
    (void)between;
    if (is("idle") || is("sound") || is("sound_music"))
        return;
    if (is("tiles")) {
        layer_tiles(0, n);
        npce_sprites_set(0, spr[0], 64);
        return;
    }
    if (is("heavy") || is("heavy_nopal")) {
        static int32_t sx[240], sy[240], pe[240];
        npce_layer l;
        npce_view view;
        npce_instance inst[500];
        int i;
        layer_tiles(0, n);
        memset(&l, 0, sizeof l);
        l.enabled = 1;
        l.draw_list = list;
        npce_layer_set(1, &l);
        npce_draw_list_clear(list, 256, 240);
        npce_draw_tris(list, tris, 6000, NULL);
        memset(&view, 0, sizeof view);
        view.rot[0] = view.rot[4] = view.rot[8] = 1;
        view.f = 200;
        view.cx = 128;
        view.cy = 120;
        view.near = 1;
        view.depth_a = 0.998f;
        view.depth_b = 1.0f;
        view.depth_max = 1;
        for (i = 0; i < 500; i++) {
            inst[i].x = (float)(i % 25 - 12) * 3.0f;
            inst[i].y = (float)(i / 25 - 10) * 3.0f;
            inst[i].z = 40.0f + (float)(i % 7);
            inst[i].size = 1;
        }
        npce_draw_mesh(list, mesh, &view, inst, 500, NULL);
        npce_sprites_set(0, spr[0], 256);
        npce_sprites_set(1, spr[1], 256);
        windows(NPCE_ORDER_FIRST_FRONT);
        for (i = 0; i < 240; i++) {
            sx[i] = (int32_t)(n + (uint64_t)i / 4);
            sy[i] = (int32_t)(i + 1);
            pe[i] = (i * 5) & 0x1FF;
        }
        npce_lines(0, 240, NPCE_LINE_SCROLL_X, sx);
        npce_lines(0, 240, (npce_line_field)(NPCE_LINE_SCROLL_X + 1), sy);
        if (is("heavy"))
            npce_lines(0, 240, (npce_line_field)(NPCE_LINE_PALETTE + 1), pe);
        return;
    }
    if (!strncmp(scene, "order", 5)) {
        layer_tiles(0, n);
        layer_tiles(1, n);
        npce_sprites_set(0, spr[0], 128);
        npce_sprites_set(1, spr[1], 128);
        windows(scene[5] - '0');
    }
}

/* the music code: every voice set once */
static void tick(void)
{
    static int done;
    uint8_t wave[32];
    npce_voice vo;
    int v, k;
    if (done || !(is("sound") || is("sound_music")))
        return;
    done = 1;
    npce_psg_balance(15, 15);
    for (v = 0; v < 6; v++) {
        for (k = 0; k < 32; k++)
            wave[k] = (uint8_t)((k * (v + 1)) & 31);
        npce_psg_wave((uint32_t)v, wave);
        npce_psg_period((uint32_t)v, (uint16_t)(200 + 150 * v));
        npce_psg_volume((uint32_t)v, 28, 15, 15);
        npce_psg_mode((uint32_t)v, NPCE_PSG_WAVE);
    }
    npce_psg_noise(4, 1, 20);
    npce_psg_noise(5, 1, 28);
    npce_psg_lfo(1, 4, 0);
    npce_psg_volume(6, 28, 15, 15);
    npce_psg_mode(6, NPCE_PSG_DIRECT);
    npce_psg_play(6, pcm, 22050000);
    memset(&vo, 0, sizeof vo);
    vo.sample = adpcm;
    vo.adpcm_rate = 14;
    vo.end = NPCE_END_LOOP;
    npce_voice_play(0, &vo);
}

int main(int argc, char **argv)
{
    static npce_game game;
    int i;
    for (i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--part"))
            scene = argv[i + 1];
    game.title = "speed";
    game.id = "npce-speed";
    game.update_hz = 60;
    game.init = init;
    game.update = update;
    game.draw = draw;
    game.music.hz = 60;
    game.music.tick = tick;
    return npce_run(&game, argc, argv);
}
