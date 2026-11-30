/*
 * driftwood.c: Driftwood, a small original tale in the manner of a CD-ROM game, on NativePCE.
 *
 * A lighthouse keeper finds a bottle on the shore. Each page is a picture drawn on the canvas with a few lines of text
 * in the game's own font, spoken by a voice; at its end the reader picks one of two replies, and the tale goes on by
 * the one picked. The keeper's log keeps up to four named saves, under the console's 2 KB of backup memory.
 *
 * What it uses of the engine (README.md lists each piece against docs/api.md): music from a FLAC file that loops back
 * into itself, paused and faded; ADPCM clips played as a voice, the game working out when each ends from its length and
 * rate; a looping wave on a second voice, faded; a tune in the PSG song player's format with the game's own instruments
 * (npce_songs); saves under a size limit, with the room left, the list of saves and a delete; typed names; text from the
 * game's own font (npce_font), as tiles and on the canvas (npce_canvas), which draws each page's picture; every file
 * opened with npce_asset_open; a letterbox and fades by line and by palette; a border; keys, controllers, the mouse and
 * touch; and on the title a draw list in the second layer's place: the title picture as an indexed image, through the
 * palette, and in front of it a ring of crystals, one mesh drawn five times by one call and turned by its view, faded by
 * the game's own shader.
 *
 *   driftwood                          real time, until the window closes
 *   driftwood --headless --updates N   N updates as fast as they run (--input, --shots, --sound: docs/api.md 10)
 *
 * At exit it prints a hash of its state: the same input gives the same state however the threads ran.
 */
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "npce/npce.h"
#include "npce/canvas.h"
#include "npce/font.h"
#include "npce/songs.h"

#define SCREEN_W 256
#define SCREEN_H 208
#define UPDATE_HZ 60
#define MUSIC_HZ 1000
#define NARRATION_RATE 12               /* the console's ADPCM rate n: its base / (16 - n), about 8,022 a second */
#define ADPCM_BASE_MHZ 32087500u        /* the base the engine plays adpcm_rate by (docs/api.md 6.4; OPEN, A-3) */
#define SURF_HZ 16000
#define SLOTS 4
#define PAGES 8
#define LOG_BYTES 560

/* ---- the game's data, read from its package --------------------------------------------------------------------- */

typedef struct { int picture, clip, choices, next[2]; char text[200], choice[2][40]; } Page;
typedef struct { uint32_t start, length; } Clip;

static Page pages[PAGES];
static int npages;
static Clip clips[8];
static int nclips;
static uint8_t font_bits[128 * 20];       /* 10 rows of two bytes a glyph (npce/font.h) */
static uint16_t font_codes[128];
static uint32_t font_glyph[128];
static npce_font font;
static uint8_t voice_bytes[65536], surf_bytes[160000], jingle_bytes[256];
static uint32_t voice_size, surf_size, jingle_size;
static uint64_t loop_from;              /* the music's frame its loop goes back to */
static npce_sample narration, surf;
static npce_track music;

static uint32_t read_asset(const char *path, void *to, uint32_t size)
{
    npce_asset a = npce_asset_open(path);
    uint32_t n;
    if (a.id == 0) {
        fprintf(stderr, "driftwood: %s is missing from the package\n", path);
        return 0;
    }
    n = npce_asset_read(a, to, size);
    npce_asset_close(a);
    return n;
}

/* the story's text file: P number picture clip, T text, C next words (docs in make_data.py) */
static void load_tale(void)
{
    static char text[4096];
    char *line, *rest;
    Page *p = NULL;
    text[read_asset("tale.txt", text, sizeof text - 1)] = 0;
    for (line = text; line && *line; line = rest) {
        rest = strchr(line, '\n');
        if (rest)
            *rest++ = 0;
        if (line[0] == 'P' && npages < PAGES) {
            int n, picture, clip;
            if (sscanf(line + 1, "%d %d %d", &n, &picture, &clip) == 3 && n == npages) {
                p = &pages[npages++];
                p->picture = picture;
                p->clip = clip;
            }
        } else if (line[0] == 'T' && p) {
            snprintf(p->text, sizeof p->text, "%s", line + 2);
        } else if (line[0] == 'C' && p && p->choices < 2) {
            int next, used = 0;
            if (sscanf(line + 1, "%d %n", &next, &used) == 1) {
                p->next[p->choices] = next;
                snprintf(p->choice[p->choices], sizeof p->choice[0], "%s", line + 1 + used);
                p->choices++;
            }
        }
    }
}

static void load_data(void)
{
    static uint8_t raw[2 + 128 * 2 + 128 * 20];
    static char text[256];
    char *line;
    uint32_t n = read_asset("font.bin", raw, sizeof raw), count, i;
    count = n >= 2 ? (uint32_t)(raw[0] | raw[1] << 8) : 0;
    if (count > 128 || n < 2 + count * 22)
        count = 0;
    for (i = 0; i < count; i++) {
        font_codes[i] = (uint16_t)(raw[2 + i * 2] | raw[3 + i * 2] << 8);
        font_glyph[i] = i;
    }
    memcpy(font_bits, raw + 2 + count * 2, count * 20);
    font = (npce_font){ 6, 10, count, font_bits, count, font_codes, font_glyph };

    load_tale();
    text[read_asset("voices.txt", text, sizeof text - 1)] = 0;
    for (line = text; line && *line && nclips < 8; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : NULL) {
        char name[32];
        if (sscanf(line, "%31s %u %u", name, &clips[nclips].start, &clips[nclips].length) == 3)
            nclips++;
    }
    voice_size = read_asset("voices.adpcm", voice_bytes, sizeof voice_bytes);
    narration = npce_sample_load(voice_bytes, voice_size, NPCE_SAMPLE_ADPCM);
    surf_size = read_asset("surf.pcm", surf_bytes, sizeof surf_bytes);
    surf = npce_sample_load(surf_bytes, surf_size, NPCE_SAMPLE_PCM16);
    jingle_size = read_asset("jingle.bin", jingle_bytes, sizeof jingle_bytes);
    text[read_asset("music.txt", text, sizeof text - 1)] = 0;
    loop_from = strtoull(text, NULL, 10);
    music = npce_track_open("music.flac");
}

/* ---- the music code: the audio thread's own, reached only by messages ------------------------------------------ */

enum { M_READY = 1, M_SAY, M_HUSH, M_SURF, M_JINGLE };
typedef struct { uint8_t kind, level; uint16_t ms; uint32_t start, length; } Message;

/* the song player's instruments, the game's own: a soft wave, a brighter one, and a plucked envelope */
static const uint8_t envelope_pluck[] = { 0xFC, 0x00, 0x7C, 60, 0x00, 0xFF, 0xFF };

static struct {
    Clip queue[4];
    uint32_t queued;
    int ready;
} mc;

static void music_ready(void)
{
    static const npce_songs_tables tables = { 0x8000, 0, 0, 0 };
    static npce_songs_region region;
    npce_voice v;
    uint8_t wave[32];
    int i;
    for (i = 0; i < 32; i++)
        wave[i] = (uint8_t)(i < 16 ? 8 + i : 39 - i);            /* soft: a triangle on a raised floor */
    npce_songs_wave(0, wave);
    for (i = 0; i < 32; i++)
        wave[i] = (uint8_t)(i < 12 ? 31 : 2);                     /* bright: a narrow pulse */
    npce_songs_wave(1, wave);
    npce_songs_envelope(0, envelope_pluck, sizeof envelope_pluck);
    region.origin = 0x8000;
    region.size = jingle_size;
    region.bytes = jingle_bytes;
    npce_songs_data(&region, 1);
    npce_songs_reset(0, 0, 120);
    npce_songs_set_tables(&tables);
    npce_songs_on(0);
    memset(&v, 0, sizeof v);                                      /* the sea, looping on the second voice */
    v.sample = surf;
    v.rate_mhz = SURF_HZ * 1000u;
    v.end = NPCE_END_LOOP;
    npce_voice_volume(1, 0, 0);
    npce_voice_play(1, &v);
    mc.ready = 1;
}

static void music_tick(void)
{
    Message m;
    while (npce_music_receive(&m, sizeof m) == sizeof m) {
        if (m.kind == M_READY) {
            music_ready();
        } else if (m.kind == M_SAY && mc.queued < 4) {
            mc.queue[mc.queued].start = m.start;
            mc.queue[mc.queued].length = m.length;
            mc.queued++;
        } else if (m.kind == M_HUSH) {
            mc.queued = 0;
            npce_voice_stop(0);
        } else if (m.kind == M_SURF) {
            npce_voice_fade(1, m.level, m.ms);
        } else if (m.kind == M_JINGLE && mc.ready) {
            npce_songs_play(0, 0);
        }
    }
    /* the next clip once the last has ended, as a game on the console kept its own list of plays; never over the tune */
    if (mc.queued && !npce_voice_read(0).playing && npce_songs_playing(0) == 0) {
        npce_voice v;
        memset(&v, 0, sizeof v);
        v.sample = narration;
        v.start = mc.queue[0].start;
        v.length = mc.queue[0].length;
        v.adpcm_rate = NARRATION_RATE;
        v.end = NPCE_END_STOP;
        npce_voice_play(0, &v);
        memmove(&mc.queue[0], &mc.queue[1], sizeof mc.queue[0] * --mc.queued);
    }
    if (mc.ready)
        npce_songs_tick(MUSIC_HZ);
}

static void send(uint8_t kind, uint8_t level, uint16_t ms, uint32_t start, uint32_t length)
{
    const Message m = { kind, level, ms, start, length };
    npce_music_send(&m, sizeof m);
}

/* updates a play of `codes` takes at the narration's rate, rounded up: the game's own count (system-card.md 4.3) */
static uint32_t clip_updates(uint32_t codes)
{
    const uint64_t rate_mhz = ADPCM_BASE_MHZ / (16 - NARRATION_RATE);
    return (uint32_t)(((uint64_t)codes * 1000u * UPDATE_HZ + rate_mhz - 1) / rate_mhz);
}

/* ---- the game's state: changed only in update ------------------------------------------------------------------- */

enum { TITLE, PAGE, SAVES, NAMING };
enum { UP = 1, DOWN = 2, OK = 4, BACK = 8, LOG = 16, PAUSE = 32, LOAD = 64, ERASE = 128, MUSIC = 256 };
enum { BY_KEYS, BY_CONTROLLER, BY_POINTER, BY_TOUCH };

typedef struct {                        /* a save: 600 bytes, so four do not fit in 2 KB and the fourth is refused */
    char name[12];
    uint8_t page, steps, path[16];
    uint16_t pad;
    char log[LOG_BYTES];
    uint32_t updates;
    uint8_t spare[4];
} Record;

static struct {
    int screen, next_screen, fade, fading, paused, page, choice, steps, slot, by, music_off;
    uint32_t page_t, spoken_until, shown, music_end;
    uint32_t updates, pointer_was, touches_was;
    uint8_t path[16];
    char log[LOG_BYTES];
    char name[12], message[40];
    int picked;                         /* the row the pointer or a finger picked, -1 none */
    struct { char name[12]; int page, kept; } slots[SLOTS];   /* what the log screen shows of each save */
} g;

static uint64_t pictures;

/* ---- what the picture is made from ------------------------------------------------------------------------------ */

static npce_canvas canvas;                    /* the page's picture and text, 256 x 256 dots (zeroed, as canvas.h asks) */
static npce_tiles canvas_set, ui_set;
static npce_map canvas_map, ui_map, words_map;
static uint32_t boxed;                   /* the font's second copy in ui_set, on its own ground */
static npce_image title_image;           /* the title picture: a byte a pixel, palette entries 16 to 31 */
static npce_draw_list title_list;        /* the title: the picture, and the crystals in front of it */
static npce_mesh crystal;
static npce_shader crystal_shader;
static uint32_t title_rgb[16], canvas_rgb[16];

static const uint32_t canvas_colours[16] = {
    0x000000, 0x0C1430, 0x6A4C78, 0x18345A, 0x3E6E9A, 0xD8C090, 0x2A2A30, 0xEEEAE0,
    0xB83030, 0xFFD860, 0x2E8A48, 0xF4ECD4, 0x302820, 0xE4D8B8, 0x7A5030, 0xFFFFFF };
enum { C_NIGHT = 1, C_DUSK, C_SEA, C_WAVE, C_SAND, C_ROCK, C_TOWER, C_RED, C_LAMP, C_BOTTLE, C_PAPER, C_INK, C_BOX,
       C_WOOD, C_WHITE };

static int glyph_index(int c)
{
    uint32_t i;
    for (i = 0; i < font.codes; i++)
        if (font_codes[i] == c)
            return (int)i;
    return -1;
}

/* text into a map of ui_set's font tiles (npce_font_tiles: four tiles a glyph, from 1 + 4 k, or from `boxed` + 1 + 4 k
   for the copy on its own ground; a 6-dot glyph needs only the left two, so a character takes a column of the map and two
   rows) */
static void text_at(npce_map map, uint32_t first, int x, int row, const char *s, uint8_t palette, int width)
{
    npce_map_entry top[32], bottom[32];
    const uint16_t space = (uint16_t)(first ? first + 1 + 4 * font.codes : 0);   /* boxed: a tile of the ground */
    int n = 0;
    for (; *s && x + n < width; s++, n++) {
        const int k = glyph_index((unsigned char)*s);
        top[n].tile = (uint16_t)(k < 0 || *s == ' ' ? space : first + 1 + 4 * (uint32_t)k);
        bottom[n].tile = (uint16_t)(k < 0 || *s == ' ' ? space : first + 3 + 4 * (uint32_t)k);
        top[n].palette = bottom[n].palette = palette;
    }
    if (n) {
        npce_map_write(map, (uint32_t)x, (uint32_t)row * 2, (uint32_t)n, 1, top);
        npce_map_write(map, (uint32_t)x, (uint32_t)row * 2 + 1, (uint32_t)n, 1, bottom);
    }
}

static void make_crystal(void);

static void font_into(npce_tiles tiles, uint32_t first, uint8_t paper)
{
    uint32_t k;
    for (k = 0; k < font.codes; k++) {
        uint8_t glyph[32];
        if (npce_font_glyph(&font, font_codes[k], glyph))
            npce_font_tiles(tiles, first + 1 + 4 * k, glyph, 15, paper);
    }
}

static void make_picture_sets(void)
{
    static uint8_t tiles[64], title[SCREEN_W * SCREEN_H];
    uint8_t pal[64];
    uint32_t i;
    read_asset("title.img", title, sizeof title);
    title_image = npce_image_create(SCREEN_W, SCREEN_H, NPCE_IMAGE_INDEXED);
    npce_image_write(title_image, title);
    read_asset("title.pal", pal, sizeof pal);
    make_crystal();
    for (i = 0; i < 16; i++)
        title_rgb[i] = (uint32_t)(pal[i * 4] | pal[i * 4 + 1] << 8 | pal[i * 4 + 2] << 16);
    memcpy(canvas_rgb, canvas_colours, sizeof canvas_rgb);

    canvas_set = npce_tiles_create(8, 1024, 1);
    canvas_map = npce_map_create(32, 32);
    npce_canvas_map(&canvas, canvas_map, 0, 0, 32, 32, 0, 0, 2, 0);
    boxed = 4 * font.codes;                       /* the font twice: on nothing (0), and on colour 1 */
    ui_set = npce_tiles_create(8, 2 + 8 * font.codes, 1);
    font_into(ui_set, 0, 0);
    font_into(ui_set, boxed, 1);
    memset(tiles, 1, 64);
    npce_tiles_write(ui_set, boxed + 1 + 4 * font.codes, tiles, 1, NPCE_TILES_PACKED);
    ui_map = npce_map_create(32, 32);
    words_map = npce_map_create(32, 32);
}

/* ---- the title's crystals -------------------------------------------------------------------------------------- */

/* a crystal: an octahedron, its points 1 apart from its centre and its top and foot 1.6, each face of its own shade,
   lit from the upper left (the moon's side) */
static void make_crystal(void)
{
    static const float pt[6][3] = { { 1, 0, 0 }, { 0, 0, 1 }, { -1, 0, 0 }, { 0, 0, -1 }, { 0, -1.6f, 0 }, { 0, 1.6f, 0 } };
    static const uint32_t shade[8] = { 0xFFE8F4FFu, 0xFFB8D8F0u, 0xFF8CB8E0u, 0xFFC8E4F8u,
                                       0xFF6C98C8u, 0xFF507CB0u, 0xFF3C6098u, 0xFF5888BCu };
    npce_mesh_vertex v[24];
    int f, k;
    memset(v, 0, sizeof v);
    for (f = 0; f < 8; f++) {
        const int a = f % 4, b = (f + 1) % 4, tip = f < 4 ? 4 : 5;
        const int idx[3] = { tip, a, b };
        for (k = 0; k < 3; k++) {
            v[f * 3 + k].x = pt[idx[k]][0];
            v[f * 3 + k].y = pt[idx[k]][1];
            v[f * 3 + k].z = pt[idx[k]][2];
            v[f * 3 + k].colour = shade[f];
        }
    }
    crystal = npce_mesh_create(24);
    npce_mesh_write(crystal, v, 24);
    crystal_shader = npce_shader_load("crystal");
    title_list = npce_draw_list_create();
}

/* the title's list: the picture as a quad textured with the title image at the list's far end (z 1), then five crystals
   in a ring about a point over the sea, the view going round them once in 20 seconds, so the ring turns; nearer than the
   picture at every point (z = 1 - 2 / Z, Z from 4 to 8: 0.5 to 0.75) */
static void draw_title_list(float between)
{
    static const npce_instance ring[5] = { { 0, -0.2f, 1.6f, 0.5f }, { 1.52f, 0.25f, 0.49f, 0.4f }, { 0.94f, -0.1f, -1.29f, 0.55f },
                                           { -0.94f, 0.3f, -1.29f, 0.35f }, { -1.52f, 0.05f, 0.49f, 0.45f } };
    npce_vertex q[6];
    npce_material m;
    npce_view view;
    const float a = ((float)g.updates + between) * 6.2831853f / (20.0f * UPDATE_HZ), c = cosf(a), sn = sinf(a), r = 6.0f;
    int k;
    npce_draw_list_clear(title_list, SCREEN_W, SCREEN_H);
    memset(q, 0, sizeof q);
    q[1].x = q[3].x = q[4].x = SCREEN_W;
    q[2].y = q[4].y = q[5].y = SCREEN_H;
    for (k = 0; k < 6; k++) {
        q[k].z = 1.0f;
        q[k].u = q[k].x;
        q[k].v = q[k].y;
    }
    memset(&m, 0, sizeof m);
    m.image = title_image;
    npce_draw_tris(title_list, q, 6, &m);
    /* the eye on a circle of radius 6 about the ring's centre, looking at it */
    memset(&view, 0, sizeof view);
    view.eye[0] = -r * sn;
    view.eye[2] = -r * c;
    view.rot[0] = c;  view.rot[2] = -sn;
    view.rot[4] = 1.0f;
    view.rot[6] = sn; view.rot[8] = c;
    view.f = 110.0f;
    view.cx = 112.0f;
    view.cy = 52.0f;
    view.near = 1.0f;
    view.depth_a = 1.0f;
    view.depth_b = 2.0f;
    view.depth_max = 0.99f;
    memset(&m, 0, sizeof m);
    m.shader = crystal_shader;
    m.inputs[0] = (float)g.fade / 16.0f;
    m.inputs[1] = a * 3.0f / 6.2831853f;             /* a glint crosses the ring three times a turn */
    npce_draw_mesh(title_list, crystal, &view, ring, 5, &m);
}

/* ---- the canvas: each page's picture --------------------------------------------------------------------------- */

static void draw_tower(int x, int top, int lit)
{
    int y;
    npce_canvas_fill_box(&canvas, (uint8_t)(x - 8), (uint8_t)top, (uint8_t)(x + 8), (uint8_t)(top + 60), C_TOWER);
    for (y = top + 12; y < top + 60; y += 16)
        npce_canvas_fill_box(&canvas, (uint8_t)(x - 8), (uint8_t)y, (uint8_t)(x + 8), (uint8_t)(y + 7), C_RED);
    npce_canvas_fill_box(&canvas, (uint8_t)(x - 6), (uint8_t)(top - 10), (uint8_t)(x + 6), (uint8_t)(top - 1),
                         lit ? C_LAMP : C_ROCK);
    npce_canvas_line(&canvas, (uint8_t)(x - 9), (uint8_t)(top - 11), (uint8_t)(x + 9), (uint8_t)(top - 11), C_ROCK);
    npce_canvas_line(&canvas, (uint8_t)(x - 6), (uint8_t)(top - 12), (uint8_t)x, (uint8_t)(top - 18), C_ROCK);
    npce_canvas_line(&canvas, (uint8_t)x, (uint8_t)(top - 18), (uint8_t)(x + 6), (uint8_t)(top - 12), C_ROCK);
}

static void draw_boat(int x, int y)
{
    npce_canvas_line(&canvas, (uint8_t)(x - 14), (uint8_t)y, (uint8_t)(x + 14), (uint8_t)y, C_WOOD);
    npce_canvas_line(&canvas, (uint8_t)(x - 14), (uint8_t)y, (uint8_t)(x - 9), (uint8_t)(y + 6), C_WOOD);
    npce_canvas_line(&canvas, (uint8_t)(x + 14), (uint8_t)y, (uint8_t)(x + 9), (uint8_t)(y + 6), C_WOOD);
    npce_canvas_line(&canvas, (uint8_t)(x - 9), (uint8_t)(y + 6), (uint8_t)(x + 9), (uint8_t)(y + 6), C_WOOD);
    npce_canvas_paint_border(&canvas, (uint8_t)x, (uint8_t)(y + 3), C_WOOD, 1u << C_WOOD);   /* the hull filled */
    npce_canvas_line(&canvas, (uint8_t)x, (uint8_t)(y - 1), (uint8_t)x, (uint8_t)(y - 22), C_WOOD);
    npce_canvas_line(&canvas, (uint8_t)(x + 1), (uint8_t)(y - 20), (uint8_t)(x + 12), (uint8_t)(y - 3), C_WHITE);
    npce_canvas_line(&canvas, (uint8_t)(x + 12), (uint8_t)(y - 3), (uint8_t)(x + 1), (uint8_t)(y - 3), C_WHITE);
}

/* a page's picture, rows 0 to 119 of the canvas */
static void draw_picture(int picture)
{
    static const uint8_t drop[32] = { 0 };
    uint8_t glyph[32];
    int i;
    const int night = picture >= 2;
    npce_canvas_clear(&canvas);
    npce_canvas_fill_box(&canvas, 0, 0, 255, 79, night ? C_NIGHT : C_DUSK);
    npce_canvas_fill_box(&canvas, 0, 80, 255, 119, C_SEA);
    for (i = 0; i < 24; i++)                      /* waves, and stars by night */
        npce_canvas_line(&canvas, (uint8_t)((i * 53) % 240), (uint8_t)(84 + (i * 7) % 34),
                         (uint8_t)((i * 53) % 240 + 10), (uint8_t)(84 + (i * 7) % 34), C_WAVE);
    for (i = 0; night && i < 30; i++)
        npce_canvas_dot(&canvas, (uint8_t)((i * 89 + 7) % 256), (uint8_t)((i * 37 + 3) % 70), C_WHITE);
    switch (picture) {
    case 0:                                       /* the shore at dusk, the bottle in the sand */
        npce_canvas_fill_box(&canvas, 0, 100, 255, 119, C_SAND);
        /* the slope of the beach, a column at a time: a flood fill under a sloped line leaks past it, as the card's
           routine did (canvas.h, npce_canvas_paint) */
        for (i = 0; i < 256; i += 1)
            npce_canvas_line(&canvas, (uint8_t)i, (uint8_t)(100 - i * 8 / 255), (uint8_t)i, 101, C_SAND);
        draw_tower(210, 30, 0);
        npce_canvas_box(&canvas, 92, 104, 114, 110, C_BOTTLE);         /* the bottle, its neck, its cork */
        npce_canvas_paint(&canvas, 100, 107, C_BOTTLE);
        npce_canvas_fill_box(&canvas, 115, 106, 121, 108, C_BOTTLE);
        npce_canvas_fill_box(&canvas, 122, 106, 124, 108, C_WOOD);
        npce_canvas_dot(&canvas, 96, 105, C_WHITE);
        break;
    case 1:                                       /* the letter */
        npce_canvas_fill_box(&canvas, 40, 8, 215, 115, C_PAPER);
        npce_canvas_box(&canvas, 40, 8, 215, 115, C_WOOD);
        for (i = 0; i < 7; i++) {                 /* lines of a hand the keeper cannot quite read */
            int x;
            for (x = 76; x < 200; x += 4)
                npce_canvas_line(&canvas, (uint8_t)x, (uint8_t)(30 + i * 11 + ((x / 4 + i) % 3) - 1), (uint8_t)(x + 3),
                                 (uint8_t)(30 + i * 11 + ((x / 4 + i + 1) % 3) - 1), C_INK);
        }
        if (npce_font_glyph(&font, 'W', glyph))   /* a large first letter: each dot a box of 4 x 4 */
            npce_canvas_char_dots(&canvas, 50, 20, glyph, 0, C_RED, C_PAPER, NPCE_CANVAS_NO_PAPER, 3, 3);
        else
            npce_canvas_char_dots(&canvas, 50, 20, drop, 0, C_RED, C_PAPER, NPCE_CANVAS_NO_PAPER, 3, 3);
        break;
    case 2:                                       /* fog on the night sea, a boat with its bell */
        for (i = 0; i < 120; i++)                 /* the fog: dots in drifting rows */
            npce_canvas_dot(&canvas, (uint8_t)((i * 97 + (i / 20) * 13) % 256), (uint8_t)(46 + (i / 20) * 9 + i % 3), C_TOWER);
        draw_boat(150, 92);
        npce_canvas_fill_box(&canvas, 147, 62, 153, 66, C_LAMP);
        break;
    case 3:                                       /* the beam, and the boat coming in */
        draw_tower(210, 30, 1);
        npce_canvas_line(&canvas, 202, 22, 0, 50, C_LAMP);
        npce_canvas_line(&canvas, 202, 26, 0, 90, C_LAMP);
        npce_canvas_line(&canvas, 0, 50, 0, 90, C_LAMP);
        npce_canvas_line(&canvas, 202, 22, 202, 27, C_LAMP);        /* the beam closed at the lamp, for the fill */
        npce_canvas_paint_border(&canvas, 60, 55, C_LAMP, 1u << C_LAMP | 1u << C_TOWER);
        draw_boat(70, 96);
        break;
    default:                                      /* the jetty and its lantern */
        npce_canvas_fill_box(&canvas, 120, 88, 255, 93, C_WOOD);
        for (i = 128; i < 256; i += 24)
            npce_canvas_fill_box(&canvas, (uint8_t)i, 94, (uint8_t)(i + 3), 119, C_WOOD);
        npce_canvas_line(&canvas, 150, 87, 150, 66, C_WOOD);
        npce_canvas_fill_box(&canvas, 146, 66, 154, 74, C_LAMP);
        for (i = 0; i < 12; i++)
            npce_canvas_dot(&canvas, (uint8_t)(150 + (i % 4) * 5 - 8), (uint8_t)(60 + (i / 4) * 9), C_LAMP);
        draw_boat(80, 100);
        break;
    }
    npce_canvas_forget(&canvas);                  /* the next drawing takes no planes held from this one */
    if (npce_canvas_point(&canvas, 0, 0) == 0)    /* every dot of the picture has its colour */
        npce_canvas_dot(&canvas, 0, 0, C_NIGHT);
    npce_canvas_fill_box(&canvas, 4, 122, 251, 205, C_BOX);    /* the text box */
    npce_canvas_box(&canvas, 4, 122, 251, 205, C_INK);
}

/* one character of the page's text at its place on the canvas */
static void canvas_char(int x, int y, int c, uint8_t ink)
{
    uint8_t glyph[32];
    if (npce_font_glyph(&font, (uint16_t)c, glyph))
        npce_canvas_char(&canvas, (uint8_t)x, (uint8_t)y, glyph, 0, ink, C_BOX, NPCE_CANVAS_NO_PAPER);
}

/* the page's text, broken at spaces into lines of 40: where its character `i` goes */
static void text_place(const char *text, uint32_t i, int *x, int *y)
{
    uint32_t k, line = 0, col = 0, word;
    for (k = 0; k < i; k++) {
        if (text[k] == ' ') {
            for (word = k + 1; text[word] && text[word] != ' '; word++)
                ;
            if (col + 1 + (word - k - 1) > 40) {
                line++;
                col = 0;
                continue;
            }
        }
        col++;
    }
    *x = 8 + 6 * (int)col;
    *y = 127 + 11 * (int)line;
}

static void draw_choices(void)
{
    const Page *p = &pages[g.page];
    int c, i;
    npce_canvas_fill_box(&canvas, 6, 180, 249, 204, C_BOX);
    for (c = 0; c < p->choices; c++) {
        canvas_char(8, 182 + 11 * c, c == g.choice ? '>' : ' ', C_RED);
        for (i = 0; p->choice[c][i]; i++)
            canvas_char(20 + 6 * i, 182 + 11 * c, p->choice[c][i], c == g.choice ? C_RED : C_INK);
    }
}

/* ---- saves ----------------------------------------------------------------------------------------------------- */

static void slot_name(int slot, char *out)
{
    snprintf(out, 16, "slot%d", slot + 1);
}

static int slot_read(int slot, Record *r)
{
    char name[16];
    slot_name(slot, name);
    return npce_save_read(name, r, sizeof *r) == (int)sizeof *r;
}

/* what the log screen shows, read again when it opens and after each write or erase */
static void slots_read(void)
{
    Record r;
    int i;
    for (i = 0; i < SLOTS; i++) {
        g.slots[i].kept = slot_read(i, &r);
        g.slots[i].page = g.slots[i].kept ? r.page : 0;
        snprintf(g.slots[i].name, sizeof g.slots[i].name, "%s", g.slots[i].kept ? r.name : "");
    }
}

static void say(const char *s)
{
    snprintf(g.message, sizeof g.message, "%s", s);
}

static void save_slot(void)
{
    Record r;
    char name[16];
    memset(&r, 0, sizeof r);
    snprintf(r.name, sizeof r.name, "%s", g.name);
    r.page = (uint8_t)g.page;
    r.steps = (uint8_t)g.steps;
    memcpy(r.path, g.path, sizeof r.path);
    memcpy(r.log, g.log, sizeof r.log);
    r.updates = g.updates;
    slot_name(g.slot, name);
    if (npce_save_write(name, &r, sizeof r) == 0) {
        say("Written in the log.");
        send(M_JINGLE, 0, 0, 0, 0);
    } else {
        say("No room: erase a save first.");
    }
    slots_read();
}

/* ---- update ------------------------------------------------------------------------------------------------------- */

static void go(int screen)
{
    g.next_screen = screen;
    g.fading = -1;
}

static void enter_page(int page)
{
    const Page *p = &pages[page];
    const Clip *c = &clips[p->clip], *chime = &clips[nclips - 1];
    size_t used = strlen(g.log);
    g.page = page;
    g.choice = 0;
    g.page_t = 0;
    g.shown = 0;
    draw_picture(p->picture);
    send(M_HUSH, 0, 0, 0, 0);
    send(M_SAY, 0, 0, c->start, c->length);                        /* the narration, then the page's chime */
    send(M_SAY, 0, 0, chime->start, chime->length);
    g.spoken_until = clip_updates(c->length + chime->length);      /* when both have ended, counted (system-card 4.3) */
    if (used + strlen(p->text) + 2 < LOG_BYTES)
        snprintf(g.log + used, LOG_BYTES - used, "%s\n", p->text);
    if (p->choices == 1) {                                         /* an ending: the music fades out, then stops */
        npce_track_fade(0, 4000);
        g.music_end = g.updates + 4 * UPDATE_HZ;
    }
}

static void start_tale(void)
{
    memset(g.path, 0, sizeof g.path);
    memset(g.log, 0, sizeof g.log);
    g.steps = 0;
    g.page = 0;
}

/* the music's volume at full, or none when the player has turned it off */
static uint8_t loud(uint8_t v)
{
    return g.music_off ? 0 : v;
}

static void switch_screen(void)
{
    if (g.screen == SAVES && g.next_screen != SAVES)
        npce_track_fade(loud(255), 600);
    g.screen = g.next_screen;
    if (g.screen == TITLE) {
        npce_track_volume(loud(255));
        if (!npce_track_read().playing)
            npce_track_play(music, 0, 1, loop_from);
        send(M_SURF, 110, 2000, 0, 0);
    } else if (g.screen == PAGE) {
        if (!npce_track_read().playing) {
            npce_track_volume(loud(255));
            npce_track_play(music, 0, 1, loop_from);
        }
        enter_page(g.page);
    } else if (g.screen == SAVES) {
        send(M_HUSH, 0, 0, 0, 0);
        npce_track_fade(loud(140), 600);
        g.message[0] = 0;
        slots_read();
    }
}

/* the devices as the game's controls (docs/api.md 7). Keys: up and down choose, Return or Z picks, Escape or X goes
   back, S opens the log, P pauses, L loads, Delete erases, M turns the music off and on. A controller: the d-pad, south
   picks, east back, north the log, menu pauses, west loads, back erases, the right shoulder the music. The mouse and touch: a row picked is chosen and taken (on the log, a slot is
   chosen; the bottom row's three words save, load and erase; the top row goes back). */
static int controls(const npce_input *in)
{
    int pad = 0, c;
    if (NPCE_KEY_PRESSED(in, 0x26)) pad |= UP;
    if (NPCE_KEY_PRESSED(in, 0x28)) pad |= DOWN;
    if (NPCE_KEY_PRESSED(in, 0x0D) || NPCE_KEY_PRESSED(in, 0x5A)) pad |= OK;
    if (NPCE_KEY_PRESSED(in, 0x1B) || NPCE_KEY_PRESSED(in, 0x58)) pad |= BACK;
    if (NPCE_KEY_PRESSED(in, 0x53)) pad |= LOG;
    if (NPCE_KEY_PRESSED(in, 0x50)) pad |= PAUSE;
    if (NPCE_KEY_PRESSED(in, 0x4C)) pad |= LOAD;
    if (NPCE_KEY_PRESSED(in, 0x2E)) pad |= ERASE;
    if (NPCE_KEY_PRESSED(in, 0x4D)) pad |= MUSIC;
    if (pad)
        g.by = BY_KEYS;
    for (c = 0; c < 8; c++) {
        static uint16_t was[8];
        const uint16_t b = in->controller[c].on ? in->controller[c].buttons : 0, down = (uint16_t)(b & ~was[c]);
        int p = 0;
        was[c] = b;
        if (down & NPCE_CTL_UP) p |= UP;
        if (down & NPCE_CTL_DOWN) p |= DOWN;
        if (down & NPCE_CTL_SOUTH) p |= OK;
        if (down & NPCE_CTL_EAST) p |= BACK;
        if (down & NPCE_CTL_NORTH) p |= LOG;
        if (down & NPCE_CTL_MENU) p |= PAUSE;
        if (down & NPCE_CTL_WEST) p |= LOAD;
        if (down & NPCE_CTL_BACK) p |= ERASE;
        if (down & NPCE_CTL_RB) p |= MUSIC;
        if (p)
            g.by = BY_CONTROLLER;
        pad |= p;
    }
    g.picked = -1;
    {
        int32_t x, y;
        float px = -1, py = -1;
        if ((in->pointer.buttons & 1) && !(g.pointer_was & 1) && in->pointer.inside) {
            px = in->pointer.x;
            py = in->pointer.y;
            g.by = BY_POINTER;
        } else if (in->touches > g.touches_was) {
            px = in->touch[in->touches - 1].x;
            py = in->touch[in->touches - 1].y;
            g.by = BY_TOUCH;
        }
        if ((in->pointer.buttons & 2) && !(g.pointer_was & 2))
            pad |= PAUSE;
        if (px >= 0 && npce_window_to_picture(px, py, &x, &y))
            g.picked = y * 32 + x / 8;                 /* the row of 8 lines and the column the game's screens use */
        g.pointer_was = in->pointer.buttons;
        g.touches_was = in->touches;
    }
    return pad;
}

static void update_page(int pad)
{
    const Page *p = &pages[g.page];
    const uint32_t len = (uint32_t)strlen(p->text);
    /* the text appears as the voice speaks it: as much of it as the narration's share of the time gone */
    if (g.shown < len) {
        const uint32_t narration = clip_updates(clips[p->clip].length);
        uint32_t want = narration ? g.page_t * len / narration : len;
        if (pad & OK)
            want = len;                                       /* a press shows it all, and hushes the voice */
        if (want > len)
            want = len;
        for (; g.shown < want; g.shown++) {
            int x, y;
            text_place(p->text, g.shown, &x, &y);
            canvas_char(x, y, p->text[g.shown], C_INK);
        }
        if (g.shown == len && (pad & OK)) {
            send(M_HUSH, 0, 0, 0, 0);
            g.spoken_until = g.page_t;
        }
        if (g.shown == len)
            draw_choices();
        return;
    }
    if (g.page_t < g.spoken_until)                           /* the choices wait for the voice to finish */
        return;
    if (g.picked >= 0 && g.picked / 32 >= 180 && g.picked / 32 < 180 + 11 * p->choices) {
        g.choice = (g.picked / 32 - 180) / 11;
        pad |= OK;
    }
    if ((pad & (UP | DOWN)) && p->choices > 1) {
        g.choice ^= 1;
        draw_choices();
    }
    if (pad & OK) {
        const int next = p->next[g.choice];
        if (g.steps < 16)
            g.path[g.steps++] = (uint8_t)g.choice;
        if (next == 0) {
            start_tale();
            npce_track_stop();
        }
        g.page = next;
        go(PAGE);
    }
}

static void update_saves(int pad)
{
    Record r;
    int row = g.picked >= 0 ? g.picked / 32 / 16 : -1, col = g.picked >= 0 ? g.picked % 32 : -1;
    if (row >= 2 && row < 2 + SLOTS)
        g.slot = row - 2;
    else if (row == 12)
        pad |= col < 10 ? OK : col < 20 ? LOAD : ERASE;
    else if (row == 0)
        pad |= BACK;
    if (pad & UP)
        g.slot = (g.slot + SLOTS - 1) % SLOTS;
    if (pad & DOWN)
        g.slot = (g.slot + 1) % SLOTS;
    if (pad & OK) {                                       /* save here: a new slot is named first */
        if (slot_read(g.slot, &r)) {
            snprintf(g.name, sizeof g.name, "%s", r.name);
            save_slot();
        } else {
            char drain[64];
            g.name[0] = 0;
            g.screen = NAMING;
            /* text typed while the game was not asking is still waiting: read it away first (README, findings) */
            while (npce_text_read(drain, sizeof drain))
                ;
            npce_text_input(1);
            say("Type a name, then Return.");
        }
    } else if (pad & LOAD) {
        if (slot_read(g.slot, &r)) {
            g.page = r.page;
            g.steps = r.steps;
            memcpy(g.path, r.path, sizeof g.path);
            memcpy(g.log, r.log, sizeof g.log);
            g.log[LOG_BYTES - 1] = 0;
            {                                                 /* the page's own line is logged again as it opens */
                const size_t len = strlen(g.log);
                char *last;
                if (len)
                    g.log[len - 1] = 0;
                last = strrchr(g.log, '\n');
                if (last)
                    last[1] = 0;
                else
                    g.log[0] = 0;
            }
            go(PAGE);
        } else {
            say("Nothing is written there.");
        }
    } else if (pad & ERASE) {
        char name[16];
        slot_name(g.slot, name);
        npce_save_delete(name);
        say("Erased.");
        slots_read();
    } else if (pad & BACK) {
        go(g.page_t ? PAGE : TITLE);
    }
}

static void update_naming(int pad)
{
    char typed[16];
    uint32_t n = npce_text_read(typed, sizeof typed), i;
    size_t len = strlen(g.name);
    (void)pad;
    for (i = 0; i < n; i++) {
        const char c = typed[i];
        if (c == 13 && len > 0) {
            npce_text_input(0);
            g.screen = SAVES;
            save_slot();
            return;
        } else if (c == 8 && len > 0) {
            g.name[--len] = 0;
        } else if (c >= ' ' && c != 13 && c != 8 && len < sizeof g.name - 1) {
            g.name[len] = (char)(c >= 'A' && c <= 'Z' && len > 0 ? c + 32 : c);   /* Typed Like A Name */
            g.name[++len] = 0;
        }
    }
}

static void update(const npce_input *in)
{
    const int pad = controls(in);
    g.updates++;
    if (pad & MUSIC) {                                      /* the music on or off, at once, even in a fade */
        g.music_off = !g.music_off;
        npce_track_volume(loud(g.screen == SAVES || g.screen == NAMING ? 140 : 255));
    }
    if (g.screen == PAGE && !g.paused)
        g.page_t++;                                          /* from the page's start, the voice's with it */
    if (g.fading) {                                         /* a fade out, the screen changed, a fade in */
        g.fade += g.fading * 2;
        if (g.fade <= 0) {
            g.fade = 0;
            g.fading = 1;
            switch_screen();
        } else if (g.fade >= 16) {
            g.fade = 16;
            g.fading = 0;
        }
        return;
    }
    if (g.music_end && g.updates >= g.music_end) {          /* the ending's fade has run its time */
        npce_track_stop();
        g.music_end = 0;
    }
    if ((pad & PAUSE) && g.screen == PAGE) {
        /* the game's own pause (npce_pause would stop update, and with it every way back: README, findings). The voice
           cannot be paused, so it is hushed and the page's text shown whole when the game goes on */
        g.paused = !g.paused;
        npce_track_pause(g.paused);
        send(M_SURF, g.paused ? 0 : 110, 400, 0, 0);
        if (g.paused)
            send(M_HUSH, 0, 0, 0, 0);
        return;
    }
    if (g.paused)
        return;
    if (g.screen == TITLE) {
        if (pad & (OK | LOG) || g.picked >= 0) {
            start_tale();
            go(pad & LOG ? SAVES : PAGE);
        }
    } else if (g.screen == PAGE) {
        if (pad & LOG)
            go(SAVES);
        else
            update_page(pad);
    } else if (g.screen == SAVES) {
        update_saves(pad);
    } else {
        if (NPCE_KEY_PRESSED(in, 0x1B)) {
            npce_text_input(0);
            g.screen = SAVES;
            say("Not written.");
        } else {
            update_naming(pad);
        }
    }
}

/* ---- draw --------------------------------------------------------------------------------------------------------- */

static void faded(uint32_t first, const uint32_t *rgb, int count)
{
    uint32_t out[16];
    int i;
    for (i = 0; i < count; i++) {
        const uint32_t c = rgb[i];
        out[i] = ((c >> 16 & 255) * (uint32_t)g.fade / 16) << 16 | ((c >> 8 & 255) * (uint32_t)g.fade / 16) << 8 |
                 (c & 255) * (uint32_t)g.fade / 16;
    }
    npce_palette_write_rgb(first, (uint32_t)count, out);
}

static void draw_saves(void)
{
    static const npce_map_entry blank[32 * 32];
    char line[40];
    uint32_t n, i, size;
    npce_map_write(ui_map, 0, 0, 32, 32, blank);
    text_at(ui_map, 0, 2, 0, "The keeper's log", 4, 32);
    for (i = 0; i < SLOTS; i++) {
        if (g.slots[i].kept)
            snprintf(line, sizeof line, "%u  %-10s page %d", i + 1, g.slots[i].name, g.slots[i].page + 1);
        else
            snprintf(line, sizeof line, "%u  (empty)", i + 1);
        text_at(ui_map, 0, 1, 2 + (int)i, (int)i == g.slot ? ">" : " ", 4, 32);
        text_at(ui_map, 0, 3, 2 + (int)i, line, (int)i == g.slot ? 4 : 3, 32);
    }
    snprintf(line, sizeof line, "Room left: %u of 2048", npce_save_space());
    text_at(ui_map, 0, 1, 7, line, 3, 32);
    n = npce_save_list(0, NULL, 0, NULL);
    snprintf(line, sizeof line, "Saves: %u", n);
    for (i = 0; i < n && strlen(line) < 26; i++) {
        char name[128];
        npce_save_list(i, name, sizeof name, &size);
        snprintf(line + strlen(line), sizeof line - strlen(line), " %.5s", name);
    }
    text_at(ui_map, 0, 1, 8, line, 3, 32);
    text_at(ui_map, 0, 1, 9, npce_save_in_game_folder() ? "Kept beside the game." : "Kept in the system's folder.", 3, 32);
    if (g.screen == NAMING) {
        snprintf(line, sizeof line, "Name: %s_", g.name);
        text_at(ui_map, 0, 1, 10, line, 4, 32);
    } else {
        text_at(ui_map, 0, 1, 10, g.message, 4, 32);
    }
    text_at(ui_map, 0, 1, 12, "Save      Load      Erase", 3, 32);
}

/* the words over a picture, on the first layer (in front), boxed on their own ground: the title's, or the pause's banner
   with where the music has got to (shown, never kept: docs/api.md 6.6) */
static void draw_words(void)
{
    static const npce_map_entry blank[32 * 32];
    char line[40];
    npce_map_write(words_map, 0, 0, 32, 32, blank);
    if (g.screen == TITLE) {
        const char *key = g.by == BY_CONTROLLER ? "South button" : g.by == BY_TOUCH ? "A tap" : g.by == BY_POINTER ? "A click"
                        : npce_key_name(0x0D);
        snprintf(line, sizeof line, " %.16s to begin ", key);
        text_at(words_map, boxed, 2, 10, " Driftwood ", 4, 32);
        text_at(words_map, boxed, 2, 11, line, 3, 32);
    } else if (g.paused) {
        const npce_track_state t = npce_track_read();
        const uint32_t sec = t.rate ? (uint32_t)(t.frame / t.rate) : 0;
        snprintf(line, sizeof line, " Paused   music %u:%02u ", sec / 60, sec % 60);
        text_at(words_map, boxed, 4, 3, line, 4, 32);
    }
}

static void draw(float between)
{
    npce_screen screen;
    npce_layer front, back;
    uint32_t border = 0x3A2A1A, backdrop;
    pictures++;
    memset(&screen, 0, sizeof screen);
    screen.width = SCREEN_W;
    screen.height = SCREEN_H;
    screen.border_top = screen.border_bottom = 8;          /* a frame, as a CD game's picture often had */
    screen.blank = g.fade == 0;                            /* the darkest moment of a fade shows only the border */
    npce_screen_set(&screen);
    backdrop = g.screen == TITLE ? 0x000000 : 0x101828;
    faded(0, &backdrop, 1);
    faded(256, &border, 1);
    faded(16, title_rgb, 16);
    faded(32, canvas_rgb, 16);
    {
        const uint32_t ink[4] = { 0x0E1424, 0xF0F0F0, 0x0E1424, 0xFFD860 };   /* ground and ink, white and gold */
        faded(48 + 1, &ink[0], 1);
        faded(48 + 15, &ink[1], 1);
        faded(64 + 1, &ink[2], 1);
        faded(64 + 15, &ink[3], 1);
    }
    /* the second layer behind (a picture), the first in front (words), as the console's two sets in their usual order */
    memset(&front, 0, sizeof front);
    memset(&back, 0, sizeof back);
    front.enabled = back.enabled = 1;
    front.tiles = ui_set;
    front.map = words_map;
    draw_words();
    if (g.screen == TITLE) {
        draw_title_list(g.paused ? 0.0f : between);
        back.draw_list = title_list;
    } else if (g.screen == PAGE) {
        npce_canvas_write(&canvas, canvas_set, 0);
        back.tiles = canvas_set;
        back.map = canvas_map;
    } else {
        draw_saves();
        front.map = ui_map;
        back.enabled = 0;
    }
    npce_layer_set(0, &front);
    npce_layer_set(1, &back);
    if (g.screen == PAGE && g.page_t < 32 && !g.fading) {   /* the letterbox opens as a page begins */
        const uint32_t bar = (32 - g.page_t) * 3;
        npce_line(0, NPCE_LINE_BLANK, 1);
        npce_line(bar, NPCE_LINE_BLANK, 0);
        npce_line(SCREEN_H - bar, NPCE_LINE_BLANK, 1);
    }
}

/* ---- start and end -------------------------------------------------------------------------------------------- */

static void init(void)
{
    /* the PSG's six voices, and two sample voices (the console's ADPCM, and the sea). Not the console's 64 KB: the limit
       counts every sample, the sea's PCM too, where the console's counted its ADPCM memory alone (README, findings);
       make_data.py holds the ADPCM to 64 KB itself */
    const npce_sound_limits sound = { 6, 2, 0 };
    npce_save_limit_set(2048);                          /* the console's backup memory */
    npce_sound_limits_set(&sound);
    load_data();
    make_picture_sets();
    send(M_READY, 0, 0, 0, 0);
    g.slot = 0;
    g.fade = 0;
    g.next_screen = TITLE;
    g.fading = 1;
    switch_screen();
}

static void shutdown(void)
{
    uint64_t hash = 14695981039346656037ull;
    const unsigned char *p = (const unsigned char *)&g;
    size_t i;
    for (i = 0; i < sizeof g; i++)
        hash = (hash ^ p[i]) * 1099511628211ull;
    for (i = 0; i < sizeof canvas.bytes; i++)
        hash = (hash ^ canvas.bytes[i]) * 1099511628211ull;
    printf("updates %" PRIu64 " pictures %" PRIu64 " page %d steps %d saves %u room %u state %016" PRIx64 "\n",
           npce_updates(), pictures, g.page, g.steps, npce_save_list(0, NULL, 0, NULL), npce_save_space(), hash);
    npce_track_close(music);
}

int main(int argc, char **argv)
{
    static npce_game game;
    game.title = "Driftwood";
    game.id = "driftwood";
    game.update_hz = UPDATE_HZ;
    game.init = init;
    game.update = update;
    game.draw = draw;
    game.shutdown = shutdown;
    game.save_in_game_folder = 1;
    game.music.hz = MUSIC_HZ;
    game.music.tick = music_tick;
    game.music.queue_bytes = 1024;
    return npce_run(&game, argc, argv);
}
