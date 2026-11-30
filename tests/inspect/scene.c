/* scene.c: stage 16's inspection check (tests/inspect/inspect.py). A game that sets a picture, a draw list, overlays,
 * PSG voices, a sample voice and a music track to values written here, the same every picture and tick, so an
 * inspection of it (--inspect FILE --inspect-at N) can be held to those values field by field. inspect.py states every
 * value it expects for itself; nothing is read from this file.
 *
 *   scene --headless --updates 40 --inspect FILE --inspect-at 30 [--plant NAME]
 *
 * PORT_RESDIR: a folder holding tone.wav (inspect.py writes it). --plant NAME sets one value other than the one stated,
 * for inspect.py --prove: each plant must fail the field it changes. --keys prints, each update, what the game is given
 * of the inspection key (F12) and of A: held, gone down, come up (inspect.py's part 3, the inspection key). */
#include <stdio.h>
#include <string.h>

#include "npce/npce.h"

static const char *plant = "";
static int keys;                /* --keys */
static unsigned long long updates;
static npce_tiles layer_tiles, sprite_tiles;
static npce_map map;
static npce_image indexed, rgba;
static npce_draw_list list;
static npce_mesh mesh;
static npce_sample steps, adpcm;
static npce_track track;

static int planted(const char *name) { return !strcmp(plant, name); }

static void init(void)
{
    uint8_t packed[3 * 64], planar[4 * 128], ix[4 * 2], code[64], st[16];
    uint32_t argb[4] = { 0xFF102030u, 0x80405060u, 0x00708090u, 0xFFA0B0C0u };
    npce_map_entry e[4 * 2];
    uint16_t words[4], grb[32];
    uint32_t rgb[2] = { 0x123456u, 0xABCDEFu };
    npce_mesh_vertex mv[3];
    int i;
    /* layer tiles: tile n's texel i is (i + n) % 16 */
    for (i = 0; i < 3 * 64; i++)
        packed[i] = (uint8_t)((i % 64 + i / 64) % 16);
    layer_tiles = npce_tiles_create(8, 3, 1);
    npce_tiles_write(layer_tiles, 0, packed, 3, NPCE_TILES_PACKED);
    /* sprite cells in the console's planar form: byte i of cell c is (i * 7 + c * 31) & 255 */
    for (i = 0; i < 4 * 128; i++)
        planar[i] = (uint8_t)((i % 128) * 7 + (i / 128) * 31);
    sprite_tiles = npce_tiles_create(16, 4, 1);
    npce_tiles_write(sprite_tiles, 0, planar, 4, NPCE_TILES_PLANAR);
    /* a 4 x 3 map: rows 0-1 by entries (tile (x + y) % 3, palette x * y), row 2 by the console's words */
    for (i = 0; i < 8; i++) {
        e[i].tile = (uint16_t)((i % 4 + i / 4) % 3);
        e[i].palette = (uint8_t)((i % 4) * (i / 4));
    }
    map = npce_map_create(4, 3);
    npce_map_write(map, 0, 0, 4, 2, e);
    for (i = 0; i < 4; i++)
        words[i] = (uint16_t)(0x1000 * (i + 5) + (planted("map") && i == 2 ? 1 : 2));
    npce_map_write_pce(map, 0, 2, 4, 1, words);
    /* the palette: entries 0-31 by 9 bits, 300-301 past them */
    for (i = 0; i < 32; i++)
        grb[i] = (uint16_t)((i * 13) & 0x1FF);
    if (planted("palette"))
        grb[7] ^= 1;
    npce_palette_write(0, 32, grb);
    npce_palette_write_rgb(300, 2, rgb);
    /* images: indexed 4 x 2, entries 1 to 8; full colour 2 x 2 */
    for (i = 0; i < 8; i++)
        ix[i] = (uint8_t)(i + 1);
    indexed = npce_image_create(4, 2, NPCE_IMAGE_INDEXED);
    npce_image_write(indexed, ix);
    rgba = npce_image_create(2, 2, NPCE_IMAGE_RGBA);
    npce_image_write(rgba, argb);
    list = npce_draw_list_create();
    npce_draw_samples(list, 4);
    npce_draw_depth_own(list, 1);
    npce_draw_depth_order(list, NPCE_DEPTH_NEAR_1);
    mesh = npce_mesh_create(6);
    memset(mv, 0, sizeof mv);
    for (i = 0; i < 3; i++) {
        mv[i].x = (float)i;
        mv[i].y = 0.5f * (float)i;
        mv[i].z = 2.0f;
        mv[i].u = 0.25f;
        mv[i].v = 0.75f;
        mv[i].colour = 0xFF000000u | (uint32_t)(0x111111 * (i + 1));
    }
    npce_mesh_write(mesh, mv, 3);
    /* samples: 16 steps 0-15; 32 bytes of ADPCM codes */
    for (i = 0; i < 16; i++)
        st[i] = (uint8_t)i;
    steps = npce_sample_load(st, 16, NPCE_SAMPLE_STEPS);
    for (i = 0; i < 64; i++)
        code[i] = (uint8_t)(i * 37);
    adpcm = npce_sample_load(code, 64, NPCE_SAMPLE_ADPCM);
    track = npce_track_open("tone.wav");
    npce_track_volume(planted("music") ? 199 : 200);
    npce_track_play(track, 100, 1, 50);
    npce_save_limit_set(2048);
}

static int bit(const uint32_t *k, int vk) { return (int)((k[vk >> 5] >> (vk & 31)) & 1u); }

static void update(const npce_input *in)
{
    static const int vk[2] = { 0x7B, 0x41 };
    int i;
    /* numbered as --input numbers them: the first update is 0 */
    for (i = 0; keys && i < 2; i++)
        if (bit(in->keys, vk[i]) || bit(in->keys_pressed, vk[i]) || bit(in->keys_released, vk[i]))
            printf("keys %llu %02X held %d down %d up %d\n", updates, vk[i], bit(in->keys, vk[i]),
                   bit(in->keys_pressed, vk[i]), bit(in->keys_released, vk[i]));
    updates++;
}

static void draw(float between)
{
    npce_screen s;
    npce_limits l;
    npce_layer a, b;
    npce_sprite sp[3], sq[2];
    npce_windows w;
    npce_vertex v[3], ln[2];
    npce_material m;
    npce_rect to = { 10, 12, 18, 16 };
    npce_view view;
    npce_instance inst[2] = { { 1, 2, 3, 1.5f }, { -4, 5, -6, 0.25f } };
    npce_draw_state ds;
    float corners[6] = { 10, 20, 110, 20, 10, 70 };
    int32_t wr[3] = { 1, 2, 3 };
    int i;
    (void)between;
    memset(&s, 0, sizeof s);
    s.width = 320;
    s.height = 200;
    s.pixel_width = NPCE_PIXEL_341;
    s.border_left = 4;
    s.border_right = 6;
    s.border_top = 8;
    s.border_bottom = planted("screen") ? 11 : 10;
    npce_screen_set(&s);
    memset(&l, 0, sizeof l);
    l.sprite_cells_per_line = 16;
    l.sprites_clip = 1;
    npce_limits_set(&l);
    memset(&a, 0, sizeof a);
    a.enabled = 1;
    a.tiles = layer_tiles;
    a.map = map;
    a.scroll_x = 5;
    a.scroll_y = -3;
    a.scroll_x_sub = 64;
    a.scroll_y_sub = -32;
    a.outside = 1;
    a.planes = NPCE_PLANES_01;
    npce_layer_set(0, &a);
    memset(&b, 0, sizeof b);
    b.enabled = 1;
    b.draw_list = list;
    npce_layer_set(1, &b);
    /* sprites: set 0 three, set 1 two, set 1 hidden */
    memset(sp, 0, sizeof sp);
    for (i = 0; i < 3; i++) {
        sp[i].x = 10 + 20 * i;
        sp[i].y = 30 - i;
        sp[i].width = (uint16_t)(16 * (i + 1));
        sp[i].height = 16;
        sp[i].tiles = sprite_tiles;
        sp[i].cell = (uint16_t)i;
        sp[i].palette = (uint8_t)(i + 2);
        sp[i].in_front = (uint8_t)(i & 1);
        sp[i].hflip = (uint8_t)(i == 2);
        sp[i].vflip = (uint8_t)(i == 1);
        sp[i].planes = (uint8_t)(i == 2 ? NPCE_PLANES_23 : 0);
        sp[i].x_sub = (int16_t)(i * 10);
        sp[i].y_sub = (int16_t)(-i);
    }
    if (planted("sprite"))
        sp[1].x++;
    npce_sprites_set(0, sp, 3);
    memset(sq, 0, sizeof sq);
    for (i = 0; i < 2; i++) {
        sq[i].x = -5 + i;
        sq[i].y = 100;
        sq[i].width = 16;
        sq[i].height = 32;
        sq[i].tiles = sprite_tiles;
        sq[i].cell = 2;
        sq[i].palette = 15;
    }
    npce_sprites_set(1, sq, 2);
    npce_sprites_show(1, 0);
    memset(&w, 0, sizeof w);
    w.right[0] = 100;
    w.right[1] = 50;
    w.region[1].hide_first = 1;
    w.region[2].hide_second = 1;
    w.region[2].order = NPCE_ORDER_SECOND_SPRITES_BETWEEN;
    w.region[3].order = planted("windows") ? NPCE_ORDER_FIRST_FRONT : NPCE_ORDER_FIRST_SPRITES_BEHIND;
    npce_windows_set(&w);
    /* changes by line */
    npce_line(10, (npce_line_field)(NPCE_LINE_SCROLL_X + 0), planted("lines") ? 8 : 7);
    npce_line_from(20, 30, (npce_line_field)(NPCE_LINE_PALETTE + 5), 0x1FF);
    npce_lines(40, 3, (npce_line_field)(NPCE_LINE_WINDOW_RIGHT + 1), wr);
    npce_line(60, (npce_line_field)(NPCE_LINE_REGION + 2), 5);
    npce_line(70, (npce_line_field)(NPCE_LINE_SCROLL_Y + 1), 33);
    /* the draw list: a triangle (smooth), a line and an image (exact), a mesh under a state */
    npce_draw_list_clear(list, 64, 48);
    memset(v, 0, sizeof v);
    for (i = 0; i < 3; i++) {
        v[i].x = 1.3f + (float)(10 * i);
        v[i].y = 2.6f + (float)(5 * i);
        v[i].z = 0.125f * (float)i;
        v[i].w = 1.0f;
        v[i].u = 0.5f;
        v[i].v = 1.5f;
        v[i].colour = 0xFF00FF00u + (uint32_t)i;
    }
    if (planted("draw_list"))
        v[2].colour ^= 0x100;
    memset(&m, 0, sizeof m);
    m.inputs[0] = 0.5f;
    m.inputs[7] = -2.0f;
    npce_draw_tris(list, v, 3, &m);
    npce_draw_rule(list, NPCE_FILL_EXACT);
    memset(ln, 0, sizeof ln);
    ln[0].x = 1.4f;
    ln[0].y = 2.5f;
    ln[1].x = 40.6f;
    ln[1].y = 30.49f;
    ln[0].colour = ln[1].colour = 0xFFFFFFFFu;
    npce_draw_lines(list, ln, 2, NULL);
    npce_draw_image(list, indexed, &to, NULL);
    memset(&ds, 0, sizeof ds);
    ds.cull = NPCE_CULL_BACK;
    ds.front_ccw = 1;
    ds.depth_bias = 2;
    ds.depth_slope = 0.5f;
    npce_draw_state_set(list, &ds);
    memset(&view, 0, sizeof view);
    view.rot[0] = view.rot[4] = view.rot[8] = 1;
    view.eye[2] = -10;
    view.f = 64;
    view.cx = 32;
    view.cy = 24;
    view.near = 1;
    view.depth_a = 0;
    view.depth_b = -1;
    view.depth_max = 1;
    npce_draw_mesh(list, mesh, &view, inst, 2, NULL);
    npce_overlay_set(3, rgba, corners, planted("overlay") ? 0.25f : 0.5f);
}

/* the music code: the voices set once, at its first tick */
static void tick(void)
{
    static int done;
    static const uint8_t wave[32] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
                                      31, 30, 29, 28, 27, 26, 25, 24, 23, 22, 21, 20, 19, 18, 17, 16 };
    npce_voice vo;
    if (keys)
        npce_sound_mute(1);     /* the key's check in a window plays nothing aloud (an audio-thread call) */
    if (done)
        return;
    done = 1;
    npce_psg_balance(14, 13);
    npce_psg_wave(0, wave);
    npce_psg_period(0, planted("psg") ? 301 : 300);
    npce_psg_volume(0, 31, 15, 12);
    npce_psg_mode(0, NPCE_PSG_WAVE);
    npce_psg_wave(1, wave);
    npce_psg_period(1, 1000);
    npce_psg_mode(1, NPCE_PSG_WAVE);
    npce_psg_lfo(2, 7, 0);
    npce_psg_mode(4, NPCE_PSG_WAVE);
    npce_psg_noise(4, 1, 29);
    npce_psg_volume(4, 20, 9, 8);
    npce_psg_mode(2, NPCE_PSG_DIRECT);
    npce_psg_play(2, steps, 1000);          /* a value a second: the 16 steps outlast the run */
    memset(&vo, 0, sizeof vo);
    vo.sample = adpcm;
    vo.start = 4;
    vo.length = 100;
    vo.adpcm_rate = 12;
    vo.end = NPCE_END_LOOP;
    npce_voice_play(0, &vo);
    npce_voice_volume(0, planted("voice") ? 101 : 100, 200);
}

int main(int argc, char **argv)
{
    static npce_game game;
    int i;
    for (i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--plant"))
            plant = argv[i + 1];
    for (i = 1; i < argc; i++)
        if (!strcmp(argv[i], "--keys")) {
            keys = 1;
            setvbuf(stdout, NULL, _IOLBF, 0);
        }
    game.title = "inspect";
    game.id = "npce-inspect";
    game.update_hz = 60;
    game.init = init;
    game.update = update;
    game.draw = draw;
    game.music.hz = 60;
    game.music.tick = tick;
    game.music.queue_bytes = 64;
    return npce_run(&game, argc, argv);
}
