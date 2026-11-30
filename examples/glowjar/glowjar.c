/*
 * glowjar.c: Glowjar, a small original game in the manner of a HuCard, on NativePCE.
 *
 * A lamplighter walks a night lane catching fireflies in a jar. Bats swoop: a hop onto one knocks it down, and three
 * hits from them end the run. A golden jar is worth five fireflies. The best score is kept.
 *
 * What it uses of the engine (README.md lists each piece against docs/api.md): a picture 336 pixels wide at the
 * console's middle pixel width; tile sets, a map written as the camera reaches it and a scrolling layer; sprites of four
 * sizes with flips and priority against the layer; the palette; changes by line (a status bar held still by a split
 * scroll, a sky graded by the backdrop's colour line by line, a pond that mirrors the lane by its vertical scroll on each
 * line and is tinted by the palette, a second colour of status text from a column on); the SuperGrafx's second layer
 * as a draw list (the far sky: hills of the game's own triangles, stars, and a moon drawn by the game's own shader,
 * filled by a job each picture), its second sprite set (clouds), a window that wipes the picture open, and regions that
 * keep the far sky out of the status bar; the line limit as a setting; the PSG through the game's own music code; keys, controllers, the
 * mouse and touch with buttons drawn on the screen; full screen; a pause; a save; a snapshot of the picture; jobs;
 * profiling.
 *
 *   glowjar                          real time, until the window closes
 *   glowjar --headless --updates N   N updates as fast as they run (--input, --shots, --sound: docs/api.md 10)
 *
 * At exit it prints a hash of its state: the same input gives the same state however the threads ran.
 */
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "npce/npce.h"

/* ---- the picture's shape ------------------------------------------------------------------------------------------ */

#define SCREEN_W 336            /* 42 columns at NPCE_PIXEL_341 */
#define SCREEN_H 224
#define STATUS_LINES 16         /* the status bar: map rows 0 and 1, never scrolled */
#define POND_LINE 184           /* from here the pond mirrors the lane above it */
#define GROUND_Y 160            /* the lane's surface, a picture line */
#define MAP_W 64                /* the maps repeat across: the lane's columns are written as the camera reaches them */
#define MAP_H 32

/* ---- the game's state: changed only in update ------------------------------------------------------------------- */

enum { TITLE, PLAY, OVER };
enum { GO_LEFT = 1, GO_RIGHT = 2, HOP = 4, START = 8, PAUSE = 16, FULL = 32, MUTE = 64, SNAP = 128, QUIT = 256 };
enum { BY_KEYBOARD, BY_CONTROLLER, BY_POINTER, BY_TOUCH };
enum { FLY, BAT, JAR };
enum { SND_CATCH = 1, SND_HURT, SND_HOP, SND_STOMP, SND_JAR, SND_OVER, SND_START, SND_PAUSE, SND_MUTE };
#define THINGS 24
#define LIVES 3
#define FIX 8                   /* positions in 256ths of a pixel */

typedef struct { int32_t x, y, vx, vy, phase; uint8_t live, kind, stunned, frame; } Thing;
typedef struct { uint32_t best; uint8_t full_screen, muted, pad[2]; } Save;

static struct {
    int mode, paused, lives, hurt, wipe, facing, walking, on_ground;
    uint32_t score, seed, ticks, spawn_in, spawned;
    int32_t x, y, vy, last_x, last_y;     /* the lamplighter, world pixels in 256ths; y the top of its sprite */
    int32_t camera, last_camera;          /* the world's pixel at the lane's left edge, in 256ths */
    uint16_t last_pad;
    int by, by_controller, had_touch;
    Thing thing[THINGS];
    Save save;
} g;

static uint32_t rnd(uint32_t n)
{
    g.seed = g.seed * 1664525u + 1013904223u;
    return (g.seed >> 8) % n;
}

/* ---- the art, drawn here as data: a hex digit a texel, the colour in its palette; '.' is 0 -------------------- */

/* sprite palette 0: the lamplighter, two steps of its walk */
static const char *const walker[2][32] = { {
    "................", "......1111......", ".....144441.....", ".....144441.....", "...1111111111...",
    "....13333331....", "....13133131....", "....13333331....", ".....133331.....", "....12222221....",
    "...1222222221...", "..122222222221..", "..12212222122155", "..13112222113565", "...1122222211565",
    "....12222221.55.", "....12222221....", "....12211221....", "....1221.1221...", "...1221...1221..",
    "...1221...1221..", "...122.....122..", "..1221.....1221.", "..121.......121.", "..121.......121.",
    "..121.......121.", "..121.......121.", "..171.......171.", ".1777.......1777", ".17771.....17771",
    ".11111.....11111", "................" }, {
    "................", "......1111......", ".....144441.....", ".....144441.....", "...1111111111...",
    "....13333331....", "....13133131....", "....13333331....", ".....133331.....", "....12222221....",
    "...1222222221...", "..122222222221..", "..12212222122155", "..13112222113565", "...1122222211565",
    "....12222221.55.", "....12222221....", "....12222221....", ".....122221.....", ".....122221.....",
    "......1221......", "......1221......", "......1221......", "......1221......", "......1221......",
    "......1221......", "......1221......", "......1771......", ".....177771.....", ".....177771.....",
    ".....111111.....", "................" } };

/* sprite palette 1: a firefly, its glow bright and dim */
static const char *const firefly[2][16] = { {
    "................", "................", "....4......4....", "....44....44....", ".....441144.....",
    "......4114......", ".......11.......", "......2222......", ".....233332.....", "....23333332....",
    "....23333332....", ".....233332.....", "......2222......", "................", "................",
    "................" }, {
    "................", "................", "................", ".....4....4.....", ".....441144.....",
    "......4114......", ".......11.......", ".......22.......", "......2332......", "......2332......",
    ".......22.......", "................", "................", "................", "................",
    "................" } };

/* sprite palette 2: a bat, 32 x 16, wings up and down */
static const char *const bat[2][16] = { {
    "1...........11..11...........1..", "11..........12112.1.........11..", "121.........122222.1.......121..",
    "1221........1232321........1221.", "12221......122222221......12221.", "122221....12224442221....122221.",
    ".1222211112222222222111122221...", "..12222222222222222222222221....", "...122222222222222222222221.....",
    "....1111222211111222211111......", "........1111.....1111...........", "................................",
    "................................", "................................", "................................",
    "................................" }, {
    "................................", "................................", "............11..11..............",
    "............12112.1.............", "............122222.1.............", "............1232321..............",
    "...........122222221............", "..........12224442221...........", "....111112222222222221111.......",
    "..11222222222222222222222211....", ".122222211122211122222122221....", "1222211...1111...111..1112221...",
    "12221...................12221...", "1221......................121...", "121........................1....",
    "11.............................." } };

/* sprite palette 3: the golden jar, 32 x 32 */
static const char *const jar[32] = {
    "................................", "..........4444444444............", ".........444444444444...........",
    ".........411111111114...........", "..........1........1............", "..........1........1............",
    ".........11........11...........", "........1............1..........", ".......1..............1.........",
    "......1.....3....3.....1........", "......1.5..333..333.....1.......", ".....1..5..333..333......1......",
    ".....1..5...3....3.......1......", ".....1..5..........3.....1......", ".....1..5.........333....1......",
    ".....1..5..3.......3.....1......", ".....1..5.333............1......", ".....1..5..3.......3.....1......",
    ".....1..5.........333....1......", ".....1..5....3......3....1......", ".....1..5...333..........1......",
    ".....1..5....3...........1......", ".....1..5................1......", ".....1........3..........1......",
    ".....1.......333.........1......", ".....1........3..........1......", "......1.................1.......",
    "......1.................1.......", ".......1...............1........", "........111111111111111.........",
    "................................", "................................" };

/* sprite palette 4: a cloud, 32 x 16 (the second sprite set) */
static const char *const cloud[16] = {
    "................................", "..........1111..................", "........11222211....111.........",
    ".......1222222221..12221........", "......122222222221122222111.....", "...1111222222222222222222221....",
    "..122222222222222222222222221...", ".12222222222222222222222222221..", "1222222222222222222222222222221.",
    "1111222222222222222222222222221.", "...11111111111111111111111111...", "................................",
    "................................", "................................", "................................",
    "................................" };

/* the lane's tiles, 8 x 8: palette 2 the lane, palette 3 the lamps, palette 1 the status bar */
enum { T_BLANK, T_GRASS, T_DIRT, T_STONES, T_HEDGE_TOP, T_HEDGE, T_HEDGE_L, T_HEDGE_R, T_LAMP_TL, T_LAMP_TR,
       T_LAMP_BL, T_LAMP_BR, T_POLE, T_BASE, T_STATUS, T_FONT };
static const char *const lane_tiles[T_STATUS][8] = {
    { "........", "........", "........", "........", "........", "........", "........", "........" },
    { "1.1..1.1", "11111111", "12121212", "22222222", "23232323", "33333333", "33333333", "33333333" },
    { "33333333", "33343333", "33333333", "33333343", "34333333", "33333333", "33333433", "33333333" },
    { "33333333", "38833333", "88883333", "38833388", "33333888", "33333388", "33833333", "33333333" },
    { "..6..6..", ".676676.", "67766776", "66766676", "65666566", "66566656", "56665665", "66566566" },
    { "66566566", "65656656", "56665665", "66566566", "65666566", "56656656", "66565665", "65666566" },
    { "......66", "....6676", "...67766", "..667666", ".6566566", ".6656656", "66665665", "66566566" },
    { "66......", "6766....", "66776...", "666766..", "6656566.", "6566566.", "56656666", "66566566" },
    { "......55", ".....533", "....5334", "....5344", "....5344", "....5344", "....5334", ".....533" },
    { "55......", "335.....", "4335....", "4435....", "4435....", "4435....", "4335....", "335....." },
    { "......55", ".......5", "........", "........", "........", "........", "........", "........" },
    { "55......", "5.......", "...12...", "...12...", "...12...", "...12...", "...12...", "...12..." },
    { "...12...", "...12...", "...12...", "...12...", "...12...", "...12...", "...12...", "...12..." },
    { "...12...", "...12...", "..1122..", "..1122..", ".111222.", ".111222.", "11112222", "11112222" } };

/* the game's own font: 4 x 5 dots, a row of four bits a hex digit, top row first; digits, then A to Z */
static const uint32_t font[36] = {
    0x69996, 0x4C44E, 0xE168F, 0xE161E, 0x99F11, 0xF8E1E, 0x68E96, 0xF1244, 0x69696, 0x69716,
    0x69F99, 0xE9E9E, 0x78887, 0xE999E, 0xF8E8F, 0xF8E88, 0x78B97, 0x99F99, 0xE444E, 0x31196,
    0x9ACA9, 0x8888F, 0x9FF99, 0x9DB99, 0x69996, 0xE9E88, 0x699A5, 0xE9EA9, 0x7861E, 0xE4444,
    0x99996, 0x99966, 0x99FF9, 0x99699, 0x99644, 0xF168F };

static int glyph_of(int c)
{
    if (c >= 'a' && c <= 'z')
        c -= 32;
    return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'Z' ? c - 'A' + 10 : -1;
}

/* ---- what the picture is made from ------------------------------------------------------------------------------ */

static npce_tiles lane_set, sprite_set;
static npce_map lane_map;
static npce_draw_list sky;
static npce_shader moon_shader;
static int32_t written_from = -1000;        /* the first world column the lane's map holds */
static uint64_t pictures;

/* sprite cells: a sprite 32 wide takes cell and cell + 1, 32 high cell and cell + 2 (docs/api.md 3.4), so each large
   picture has a block of four; the lamplighter's two steps (16 x 32) share one, at cells 0, 2 and 1, 3 */
enum { C_WALKER = 0, C_FLY = 4, C_BAT = 8, C_JAR = 12, C_CLOUD = 16, C_ARROW = 20, C_UP = 24, C_BARS = 28, CELLS = 32 };
/* the touch buttons: picture places of left, right, hop and pause, each 32 x 32 */
static const int32_t button_x[4] = { 8, 48, SCREEN_W - 40, SCREEN_W - 40 }, button_y[4] = { 186, 186, 186, 20 };

static void cell_from(uint8_t *cell, const char *const *rows, int x0, int y0)
{
    int x, y;
    for (y = 0; y < 16; y++)
        for (x = 0; x < 16; x++) {
            char c = rows[y0 + y][x0 + x];
            cell[y * 16 + x] = (uint8_t)(c == '.' ? 0 : c <= '9' ? c - '0' : c - 'a' + 10);
        }
}

/* a touch button, 32 x 32 in four cells: a dark disc (colour 1) and its sign (colour 2) */
static void button_cells(uint8_t (*cells)[256], int which)
{
    int x, y;
    for (y = 0; y < 32; y++)
        for (x = 0; x < 32; x++) {
            const int ax = x - 16, ay = y - 16;
            int ink;
            if (ax * ax + ay * ay > 15 * 15) {
                cells[(y / 16) * 2 + x / 16][(y % 16) * 16 + x % 16] = 0;
                continue;
            }
            if (which == 0)                      /* an arrow to the left (to the right is its flip) */
                ink = ax > -8 && ax < 6 && abs(ay) <= (ax + 8) * 2 / 3;
            else if (which == 1)                 /* up */
                ink = ay > -8 && ay < 6 && abs(ax) <= (ay + 8) * 2 / 3;
            else                                 /* two bars */
                ink = (ax > -7 && ax < -2 && abs(ay) < 8) || (ax > 2 && ax < 7 && abs(ay) < 8);
            cells[(y / 16) * 2 + x / 16][(y % 16) * 16 + x % 16] = (uint8_t)(ink ? 2 : 1);
        }
}

static void make_sprites(void)
{
    static uint8_t cells[CELLS][256];
    int f;
    for (f = 0; f < 2; f++) {
        cell_from(cells[C_WALKER + f], walker[f], 0, 0);
        cell_from(cells[C_WALKER + f + 2], walker[f], 0, 16);
        cell_from(cells[C_FLY + f], firefly[f], 0, 0);
        cell_from(cells[C_BAT + 2 * f], bat[f], 0, 0);
        cell_from(cells[C_BAT + 2 * f + 1], bat[f], 16, 0);
    }
    cell_from(cells[C_JAR], jar, 0, 0);
    cell_from(cells[C_JAR + 1], jar, 16, 0);
    cell_from(cells[C_JAR + 2], jar, 0, 16);
    cell_from(cells[C_JAR + 3], jar, 16, 16);
    cell_from(cells[C_CLOUD], cloud, 0, 0);
    cell_from(cells[C_CLOUD + 1], cloud, 16, 0);
    button_cells(cells + C_ARROW, 0);
    button_cells(cells + C_UP, 1);
    button_cells(cells + C_BARS, 2);
    sprite_set = npce_tiles_create(16, CELLS, 1);
    npce_tiles_write(sprite_set, 0, cells, CELLS, NPCE_TILES_PACKED);
}

static void make_lane(void)
{
    static uint8_t tiles[T_FONT + 36][64];
    int t, c, x, y;
    for (t = 0; t < T_STATUS; t++)
        for (y = 0; y < 8; y++)
            for (x = 0; x < 8; x++) {
                char ch = lane_tiles[t][y][x];
                tiles[t][y * 8 + x] = (uint8_t)(ch == '.' ? 0 : ch - '0');
            }
    for (t = T_STATUS; t < T_FONT + 36; t++)
        memset(tiles[t], 1, 64);                /* the status bar's ground, colour 1 */
    for (c = 0; c < 36; c++)
        for (y = 0; y < 5; y++)
            for (x = 0; x < 4; x++)
                if (font[c] >> (19 - (y * 4 + x)) & 1)
                    tiles[T_FONT + c][(y + 2) * 8 + x + 2] = 2;
    lane_set = npce_tiles_create(8, T_FONT + 36, 1);
    npce_tiles_write(lane_set, 0, tiles, T_FONT + 36, NPCE_TILES_PACKED);
    lane_map = npce_map_create(MAP_W, MAP_H);
}

/* the console's 9-bit colours: green, red and blue, 0-7 each */
#define GRB(r, g, b) (uint16_t)((g) << 6 | (r) << 3 | (b))

/* the far sky, the SuperGrafx's second layer, as a draw list of the picture's size: the game's own drawing, placed among
   the layers and sprites where layer 1 is, its colours given in full. A sky pixel repeats every SKY_W across; it is
   scrolled here, at a quarter of the lane's speed */
#define SKY_W 512
#define HILL_FOOT 184           /* the hills reach down to the pond */

static int hill_top(int x)        /* the hills' top line at a pixel of the sky, repeating */
{
    const float a = (float)x * 6.2831853f / SKY_W;
    return 112 - (int)(14.0f * sinf(2.0f * a) + 8.0f * sinf(5.0f * a + 1.0f));
}

/* a 9-bit colour as 0xAARRGGBB, each 3-bit step n as n x 255 / 7 rounded to the nearest (as the engine shows the
   palette) */
#define LEVEL(n) (((uint32_t)(n) * 510 + 7) / 14)
static uint32_t argb_of(uint16_t c)
{
    const uint32_t r = LEVEL(c >> 3 & 7), gr = LEVEL(c >> 6 & 7), b = LEVEL(c & 7);
    return 0xFF000000u | r << 16 | gr << 8 | b;
}

static void make_sky(void)
{
    sky = npce_draw_list_create();
    moon_shader = npce_shader_load("moon");
}

/* what the job that fills the sky is given */
static struct { float offset; uint32_t ticks; } sky_job;

static void quad_at(npce_vertex *v, float x0, float y0, float x1, float y1, uint32_t c)
{
    int k;
    memset(v, 0, 6 * sizeof *v);
    v[0].x = x0; v[0].y = y0; v[1].x = x1; v[1].y = y0; v[2].x = x0; v[2].y = y1;
    v[3].x = x1; v[3].y = y0; v[4].x = x1; v[4].y = y1; v[5].x = x0; v[5].y = y1;
    for (k = 0; k < 6; k++)
        v[k].colour = c;
}

/* the sky's drawing for this picture, from the far side in: stars, the moon, the hills, each later one in front */
static void fill_sky(void *context, uint32_t index)
{
    static npce_vertex v[(SCREEN_W + 2) * 12 + 64 * 30 * 6];
    const float o = sky_job.offset;
    const uint32_t t = sky_job.ticks;
    const uint32_t star = argb_of((t / 16) % 3 ? GRB(5, 5, 6) : GRB(2, 2, 4)),
                   star2 = argb_of((t / 16) % 3 == 1 ? GRB(7, 7, 7) : GRB(4, 4, 5)),
                   rim = argb_of(GRB(2, 2, 3)), hill = argb_of(GRB(1, 1, 2));
    const uint16_t lit = GRB(7, 7, 6), body = t % 120 < 60 ? GRB(6, 6, 4) : GRB(5, 5, 4);
    npce_material m;
    uint32_t n = 0;
    int c, r, x, wrap;
    (void)context;
    (void)index;
    npce_draw_list_clear(sky, SCREEN_W, SCREEN_H);
    /* the stars: in the sky's 8-pixel cells of rows 2 to 10, a small one or a cross, by a hash of the cell */
    for (wrap = -SKY_W; wrap <= SKY_W; wrap += SKY_W)
        for (c = 0; c < SKY_W / 8; c++) {
            const float cx = (float)(c * 8 + wrap) - o;
            if (cx < -8.0f || cx > (float)SCREEN_W)
                continue;
            for (r = 2; r < 11; r++) {
                const uint32_t h = (uint32_t)(c * 31 + r * 17) * 2654435761u >> 24;
                const float cy = (float)(r * 8);
                if (h < 18) {
                    quad_at(&v[n], cx + 4, cy + 3, cx + 5, cy + 4, star);
                    n += 6;
                } else if (h < 26) {
                    quad_at(&v[n], cx + 1, cy + 2, cx + 4, cy + 3, star);
                    quad_at(&v[n + 6], cx + 2, cy + 1, cx + 3, cy + 4, star);
                    quad_at(&v[n + 12], cx + 2, cy + 2, cx + 3, cy + 3, star2);
                    n += 18;
                }
            }
        }
    npce_draw_tris(sky, v, n, NULL);
    /* the moon: a quad of 32 x 32 the moon's own shader draws, its colours its inputs */
    memset(&m, 0, sizeof m);
    m.shader = moon_shader;
    m.inputs[0] = (float)(lit >> 3 & 7) / 7.0f; m.inputs[1] = (float)(lit >> 6 & 7) / 7.0f; m.inputs[2] = (float)(lit & 7) / 7.0f;
    m.inputs[3] = (float)(body >> 3 & 7) / 7.0f; m.inputs[4] = (float)(body >> 6 & 7) / 7.0f; m.inputs[5] = (float)(body & 7) / 7.0f;
    for (wrap = -SKY_W; wrap <= SKY_W; wrap += SKY_W) {
        const float mx = (float)(240 + wrap) - o;
        npce_vertex q[6];
        int k;
        if (mx < -32.0f || mx > (float)SCREEN_W)
            continue;
        quad_at(q, mx, 32, mx + 32, 64, 0xFFFFFFFFu);
        for (k = 0; k < 6; k++) {
            q[k].u = q[k].x - mx;
            q[k].v = q[k].y - 32;
        }
        npce_draw_tris(sky, q, 6, &m);
    }
    /* the hills: for each pixel across, a rim two lines deep under the curve and the hill below it, as triangles
       between the curve's heights at the pixel's two edges */
    n = 0;
    for (x = -1; x <= SCREEN_W; x++) {
        const int sx = (int)floorf((float)x + o);
        const float f = (float)x + o - (float)sx;
        const float x0 = (float)x - f, x1 = x0 + 1.0f;
        const float t0 = (float)hill_top(((sx % SKY_W) + SKY_W) % SKY_W), t1 = (float)hill_top((((sx + 1) % SKY_W) + SKY_W) % SKY_W);
        npce_vertex *q = &v[n];
        memset(q, 0, 12 * sizeof *q);
        q[0].x = x0; q[0].y = t0; q[1].x = x1; q[1].y = t1; q[2].x = x0; q[2].y = t0 + 2;
        q[3].x = x1; q[3].y = t1; q[4].x = x1; q[4].y = t1 + 2; q[5].x = x0; q[5].y = t0 + 2;
        q[6].x = x0; q[6].y = t0 + 2; q[7].x = x1; q[7].y = t1 + 2; q[8].x = x0; q[8].y = HILL_FOOT;
        q[9].x = x1; q[9].y = t1 + 2; q[10].x = x1; q[10].y = HILL_FOOT; q[11].x = x0; q[11].y = HILL_FOOT;
        for (c = 0; c < 12; c++)
            q[c].colour = c < 6 ? rim : hill;
        n += 12;
    }
    npce_draw_tris(sky, v, n, NULL);
}


static const uint16_t lane_colours[16] = { 0, GRB(2, 5, 1), GRB(1, 4, 1), GRB(3, 2, 1), GRB(2, 1, 0),
                                           GRB(0, 2, 1), GRB(1, 3, 1), GRB(2, 5, 2), GRB(4, 4, 4) };
static const uint16_t lamp_colours[16] = { 0, GRB(1, 1, 2), GRB(3, 3, 4), GRB(7, 6, 2), GRB(7, 7, 5), GRB(2, 2, 3) };
static uint16_t pond_lane[16], pond_lamp[16];

/* a colour as the pond shows it: half its red, a step less green, a step more blue */
static uint16_t darker_bluer(uint16_t c)
{
    const int g = (c >> 6 & 7) - 1, b = (c & 7) + 1;
    return GRB((c >> 3 & 7) / 2, g < 0 ? 0 : g, b > 7 ? 7 : b);
}

static void make_palette(void)
{
    static uint16_t p[512];
    int i;
    p[16 + 1] = GRB(0, 0, 2);                  /* the status bar: its ground and its text (two colours, by line) */
    p[16 + 2] = GRB(7, 7, 7);
    memcpy(&p[32], lane_colours, sizeof lane_colours);
    memcpy(&p[48], lamp_colours, sizeof lamp_colours);
    p[256 + 1] = GRB(0, 0, 1); p[256 + 2] = GRB(1, 2, 5); p[256 + 3] = GRB(7, 5, 4); p[256 + 4] = GRB(3, 1, 1);
    p[256 + 5] = GRB(7, 6, 1); p[256 + 6] = GRB(7, 7, 5); p[256 + 7] = GRB(2, 1, 1);
    p[272 + 1] = GRB(1, 2, 0); p[272 + 2] = GRB(5, 7, 1); p[272 + 3] = GRB(7, 7, 5); p[272 + 4] = GRB(4, 5, 6);
    p[288 + 1] = GRB(1, 0, 2); p[288 + 2] = GRB(3, 1, 4); p[288 + 3] = GRB(7, 1, 1); p[288 + 4] = GRB(7, 7, 7);
    p[304 + 1] = GRB(5, 6, 7); p[304 + 3] = GRB(7, 6, 0); p[304 + 4] = GRB(3, 2, 0); p[304 + 5] = GRB(7, 7, 7);
    p[320 + 1] = GRB(2, 2, 4); p[320 + 2] = GRB(3, 3, 5);
    p[336 + 1] = GRB(1, 1, 3); p[336 + 2] = GRB(7, 7, 7);    /* the touch buttons */
    npce_palette_write(0, 512, p);
    for (i = 1; i < 16; i++) {
        pond_lane[i] = darker_bluer(lane_colours[i]);
        pond_lamp[i] = darker_bluer(lamp_colours[i]);
    }
}

/* ---- the music: the audio thread's own state, reached only by messages ---------------------------------------- */

#define MUSIC_HZ 240
#define STEP_TICKS 30           /* a sixteenth at 120 beats a minute */
enum { LEAD = 0, LFO = 1, BASS = 2, SFX = 3, HAT = 4, KICK = 5 };
enum { R = 0, H = 1 };          /* a rest, a held note; any other number a note (MIDI's: 69 the A above middle C) */
static const uint8_t lead_line[64] = {
    69, H, 72, H, 76, H, H, 74, 72, H, 69, H, H, H, 67, H,
    69, H, 72, H, 74, H, 76, H, 79, H, 76, H, 74, H, H, H,
    76, H, 74, H, 72, H, 69, H, 72, H, 74, H, H, H, 72, 69,
    67, H, 69, H, H, H, H, H, R, H, H, H, R, H, H, H };
static const uint8_t bass_root[4] = { 45, 41, 48, 43 };     /* A, F, C, G */
static uint16_t period_of[128];         /* the PSG's period of each note: 111,861 / its pitch (docs/api.md 6.3) */
static npce_sample kick;

static struct {
    uint32_t tick, step;
    int lead_level, bass_level, hat_level, sfx_kind, sfx_t;
} m;

static void music_start(void)
{
    uint8_t wave[32];
    int i;
    npce_psg_balance(15, 15);
    for (i = 0; i < 32; i++)                     /* the lead: a square with its edges softened */
        wave[i] = (uint8_t)(i < 2 ? 16 : i < 15 ? 28 : i < 18 ? 16 : 4);
    npce_psg_wave(LEAD, wave);
    for (i = 0; i < 32; i++)                     /* the modulator: a small sine, steps 14 to 18 */
        wave[i] = (uint8_t)(16 + (int)lroundf(2.0f * sinf((float)i * 0.19635f)));
    npce_psg_wave(LFO, wave);
    npce_psg_period(LFO, 175);                   /* with rate 128: 111,861 / (175 x 128), 5 Hz of vibrato on the lead */
    npce_psg_volume(LFO, 0, 0, 0);
    npce_psg_mode(LFO, NPCE_PSG_WAVE);
    npce_psg_lfo(1, 128, 0);
    for (i = 0; i < 32; i++)                     /* the bass: a triangle */
        wave[i] = (uint8_t)(i < 16 ? i * 2 : 62 - i * 2);
    npce_psg_wave(BASS, wave);
    for (i = 0; i < 32; i++)                     /* effects: a saw */
        wave[i] = (uint8_t)i;
    npce_psg_wave(SFX, wave);
    npce_psg_noise(HAT, 1, 29);
    npce_psg_mode(KICK, NPCE_PSG_DIRECT);
    npce_psg_volume(KICK, 31, 15, 15);
    npce_psg_mode(LEAD, NPCE_PSG_WAVE);
    npce_psg_mode(BASS, NPCE_PSG_WAVE);
    npce_psg_mode(SFX, NPCE_PSG_WAVE);
    npce_psg_mode(HAT, NPCE_PSG_WAVE);
}

/* an effect: a few notes, a frame of the music code at a time */
static void effect_tick(void)
{
    const int t = m.sfx_t++;
    int level = 0;
    uint16_t period = 0;
    switch (m.sfx_kind) {
    case SND_CATCH: if (t < 24) { period = period_of[t < 8 ? 88 : t < 16 ? 93 : 97]; level = 26 - t / 3; } break;
    case SND_JAR: if (t < 48) { period = period_of[84 + (t / 6) * 2 % 14]; level = 28 - t / 4; } break;
    case SND_HOP: if (t < 12) { period = (uint16_t)(period_of[72] - t * 8); level = 22 - t; } break;
    case SND_STOMP: if (t < 16) { period = period_of[t < 6 ? 60 : 55]; level = 26 - t; } break;
    case SND_HURT: if (t < 40) { period = (uint16_t)(period_of[57] + t * 12); level = 28 - t / 2; } break;
    case SND_OVER: if (t < 120) { period = period_of[69 - (t / 30) * 3]; level = 24 - (t % 30) / 3; } break;
    case SND_START: if (t < 32) { period = period_of[69 + (t / 8) * 5 % 17]; level = 24; } break;
    default: break;
    }
    npce_psg_period(SFX, period);
    npce_psg_volume(SFX, (uint8_t)(level > 0 ? level : 0), 15, 15);
}

static void music_tick(void)
{
    uint8_t msg[4];
    if (m.tick == 0)
        music_start();
    while (npce_music_receive(msg, sizeof msg) != 0) {
        if (msg[0] == SND_PAUSE) {               /* quieter while paused */
            npce_psg_balance(msg[1] ? 9 : 15, msg[1] ? 9 : 15);
        } else if (msg[0] == SND_MUTE) {
            npce_sound_mute(msg[1]);
        } else {
            m.sfx_kind = msg[0];
            m.sfx_t = 0;
        }
    }
    if (m.tick % STEP_TICKS == 0) {
        const uint32_t s = m.step % 64, bar = s / 16;
        const uint8_t note = lead_line[s];
        if (note > H) {
            npce_psg_period(LEAD, period_of[note]);
            m.lead_level = 30;
        } else if (note == R) {
            m.lead_level = 0;
        }
        if (s % 2 == 0) {                        /* the bass in eighths: the root and its octave */
            npce_psg_period(BASS, period_of[bass_root[bar] + (s % 4 ? 12 : 0)]);
            m.bass_level = 28;
        }
        if (s % 8 == 0)                          /* the kick on each half bar, played from its steps */
            npce_psg_play(KICK, kick, 12000000u);
        if (s % 4 == 2)
            m.hat_level = 20;
        m.step++;
    }
    if (m.tick % 6 == 0) {                       /* each note fades, a level at a time, as the console's drivers did */
        if (m.lead_level > 20) m.lead_level--;
        if (m.bass_level > 14) m.bass_level--;
        if (m.hat_level > 0) m.hat_level -= 4;
    }
    npce_psg_volume(LEAD, (uint8_t)m.lead_level, 13, 15);
    npce_psg_volume(BASS, (uint8_t)m.bass_level, 15, 13);
    npce_psg_volume(HAT, (uint8_t)(m.hat_level > 0 ? m.hat_level : 0), 12, 12);
    effect_tick();
    m.tick++;
}

/* the notes' periods, and the kick: 600 steps of a falling sine at 12,000 a second, made here */
static void make_sound(void)
{
    static uint8_t steps[600];
    float phase = 0;
    int i;
    for (i = 0; i < 128; i++)
        period_of[i] = (uint16_t)lroundf(111861.0f / (440.0f * powf(2.0f, ((float)i - 69.0f) / 12.0f)));
    for (i = 0; i < 600; i++) {
        const float t = (float)i / 12000.0f, amp = expf(-t * 30.0f);
        phase += 2.0f * 3.14159265f * (55.0f + 120.0f * expf(-t * 40.0f)) / 12000.0f;
        steps[i] = (uint8_t)lroundf(15.5f + 15.0f * amp * sinf(phase));
    }
    kick = npce_sample_load(steps, sizeof steps, NPCE_SAMPLE_STEPS);
}

static void send_sound(uint8_t what, uint8_t value)
{
    const uint8_t msg[2] = { what, value };
    npce_music_send(msg, 2);
}

/* ---- saves -------------------------------------------------------------------------------------------------------- */

static void save_now(void)
{
    npce_save_write("glowjar.sav", &g.save, sizeof g.save);
}

/* the window's picture as it is now, kept among the saves as a PPM */
static void snapshot(void)
{
    int w, h, i, n;
    const uint32_t *px = npce_picture_read(&w, &h);
    char head[32];
    uint8_t *out;
    if (!px)
        return;
    n = snprintf(head, sizeof head, "P6\n%d %d\n255\n", w, h);
    out = (uint8_t *)malloc((size_t)n + (size_t)w * (size_t)h * 3);
    if (!out)
        return;
    memcpy(out, head, (size_t)n);
    for (i = 0; i < w * h; i++) {
        out[n + i * 3] = (uint8_t)(px[i] >> 16);
        out[n + i * 3 + 1] = (uint8_t)(px[i] >> 8);
        out[n + i * 3 + 2] = (uint8_t)px[i];
    }
    npce_save_write("snapshot.ppm", out, (uint32_t)(n + w * h * 3));
    free(out);
}

static void init(void)
{
    const npce_limits limits = { 16, 1 };             /* the console's sixteen cells a line; sprites kept to the picture */
    const npce_sound_limits sound = { 6, 1, 65536 };  /* the console's six voices */
    g.seed = 0x51A7E5u;
    g.x = g.last_x = 120 << FIX;
    g.y = g.last_y = (GROUND_Y - 32) << FIX;
    g.on_ground = 1;
    g.facing = 1;
    if (npce_save_read("glowjar.sav", &g.save, sizeof g.save) != (int)sizeof g.save)
        memset(&g.save, 0, sizeof g.save);
    npce_limits_set(&limits);
    npce_sound_limits_set(&sound);
    make_lane();
    make_sky();
    make_sprites();
    make_palette();
    make_sound();
    if (g.save.full_screen)
        npce_full_screen(1);
    if (g.save.muted)
        send_sound(SND_MUTE, 1);
}

/* ---- update ------------------------------------------------------------------------------------------------------- */

static void start_run(void)
{
    g.mode = PLAY;
    g.score = 0;
    g.lives = LIVES;
    g.hurt = 0;
    g.wipe = 0;
    g.paused = 0;
    g.spawn_in = 40;
    g.spawned = 0;
    g.x = g.last_x = g.camera + (120 << FIX);
    memset(g.thing, 0, sizeof g.thing);
    send_sound(SND_START, 0);
}

static void spawn(void)
{
    uint32_t i, r;
    if (g.spawn_in-- > 0)
        return;
    g.spawn_in = 30 + rnd(50) - (g.spawned > 60 ? 20 : g.spawned / 3);
    for (i = 0; i < THINGS; i++)
        if (!g.thing[i].live) {
            Thing *t = &g.thing[i];
            memset(t, 0, sizeof *t);
            r = rnd(16);
            t->live = 1;
            t->kind = (uint8_t)(r < 10 ? FLY : r < 15 ? BAT : JAR);
            t->x = g.camera + ((SCREEN_W + 8 + (int32_t)rnd(64)) << FIX);
            t->y = (t->kind == BAT ? 40 + (int32_t)rnd(60) : 36 + (int32_t)rnd(100)) << FIX;
            t->vx = t->kind == BAT ? -(int32_t)(300 + rnd(200)) : -(int32_t)(60 + rnd(90));
            t->phase = (int32_t)rnd(256);
            g.spawned++;
            return;
        }
}

/* each thing's flight, a job each: each writes only its own (docs/api.md 2) */
static void move_thing(void *context, uint32_t i)
{
    Thing *t = &g.thing[i];
    (void)context;
    if (!t->live)
        return;
    t->phase += t->kind == BAT ? 5 : 3;
    t->x += t->vx;
    if (t->stunned) {
        t->vy += 48;
        t->y += t->vy;
    } else if (t->kind == BAT) {
        t->y += (int32_t)(sinf((float)t->phase * 0.0245f) * 420.0f);   /* a swoop */
    } else {
        t->y += (int32_t)(sinf((float)t->phase * 0.0491f) * 90.0f);    /* a firefly's drift */
    }
    t->frame = (uint8_t)((t->phase >> 4) & 1);
}

static int overlap(int32_t ax, int32_t ay, int aw, int ah, int32_t bx, int32_t by, int bw, int bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static void hurt(void)
{
    g.hurt = 90;
    send_sound(SND_HURT, 0);
    if (--g.lives > 0)
        return;
    g.mode = OVER;
    send_sound(SND_OVER, 0);
    if (g.score > g.save.best) {
        g.save.best = g.score;
        save_now();
    }
}

static void play(uint16_t pad, uint16_t pressed)
{
    int i;
    int32_t px, py;
    g.last_x = g.x;
    g.last_y = g.y;
    g.last_camera = g.camera;
    g.walking = 0;
    if (pad & GO_LEFT) { g.x -= 2 << FIX; g.facing = -1; g.walking = 1; }
    if (pad & GO_RIGHT) { g.x += 2 << FIX; g.facing = 1; g.walking = 1; }
    if ((pressed & HOP) && g.on_ground) {
        g.vy = -(5 << FIX);
        g.on_ground = 0;
        send_sound(SND_HOP, 0);
    }
    if (!g.on_ground) {
        g.vy += 64;
        g.y += g.vy;
        if (g.y >= (GROUND_Y - 32) << FIX) {
            g.y = (GROUND_Y - 32) << FIX;
            g.vy = 0;
            g.on_ground = 1;
        }
    }
    if (g.x < g.camera + (8 << FIX))
        g.x = g.camera + (8 << FIX);
    if (g.x > g.camera + (150 << FIX))      /* the lane moves on as the lamplighter does */
        g.camera = g.x - (150 << FIX);
    if (g.wipe < SCREEN_W)
        g.wipe += 12;
    if (g.hurt > 0)
        g.hurt--;
    spawn();
    npce_jobs(move_thing, NULL, THINGS);
    px = g.x >> FIX;
    py = g.y >> FIX;
    for (i = 0; i < THINGS && g.mode == PLAY; i++) {
        Thing *t = &g.thing[i];
        const int32_t tx = t->x >> FIX, ty = t->y >> FIX;
        if (!t->live)
            continue;
        if (tx < (g.camera >> FIX) - 40 || ty > SCREEN_H) {
            t->live = 0;
            continue;
        }
        if (t->stunned || !overlap(px + 3, py + 4, 10, 28, tx + 4, ty + 3, t->kind == BAT ? 24 : t->kind == JAR ? 24 : 8,
                                   t->kind == JAR ? 26 : 9))
            continue;
        if (t->kind != BAT) {
            t->live = 0;
            g.score += t->kind == JAR ? 50 : 10;
            send_sound(t->kind == JAR ? SND_JAR : SND_CATCH, 0);
        } else if (g.vy > 0 && py + 24 < ty + 4) {   /* landing on a bat knocks it down */
            t->stunned = 1;
            t->vy = -(2 << FIX);
            g.vy = -(4 << FIX);
            g.score += 20;
            send_sound(SND_STOMP, 0);
        } else if (g.hurt == 0) {
            hurt();
        }
    }
}

/* the devices as the game's controls (docs/api.md 7: the engine maps nothing).
   Keys: arrows or A and D walk; Z, space or up hop; Return starts; P or Escape pauses (Escape on the title quits);
   F full screen; M sound; F2 a snapshot. A controller: the d-pad or left stick walks, south hops (and starts), menu
   starts and pauses, back full screen, north sound. The mouse: the left button walks toward the pointer and hops when
   pressed above the lamplighter's head; the right pauses. Touch: the buttons drawn on the screen; on the title a new
   finger anywhere starts. */
static uint16_t controls(const npce_input *in)
{
    uint16_t pad = 0;
    int c, t, b;
    if (NPCE_KEY_HELD(in, 0x25) || NPCE_KEY_HELD(in, 0x41)) pad |= GO_LEFT;
    if (NPCE_KEY_HELD(in, 0x27) || NPCE_KEY_HELD(in, 0x44)) pad |= GO_RIGHT;
    if (NPCE_KEY_HELD(in, 0x5A) || NPCE_KEY_HELD(in, 0x20) || NPCE_KEY_HELD(in, 0x26)) pad |= HOP;
    if (NPCE_KEY_HELD(in, 0x0D)) pad |= START;
    if (NPCE_KEY_HELD(in, 0x50)) pad |= PAUSE;
    if (NPCE_KEY_HELD(in, 0x1B)) pad |= g.mode == TITLE ? QUIT : PAUSE;
    if (NPCE_KEY_HELD(in, 0x46)) pad |= FULL;
    if (NPCE_KEY_HELD(in, 0x4D)) pad |= MUTE;
    if (NPCE_KEY_HELD(in, 0x71)) pad |= SNAP;
    if (pad)
        g.by = BY_KEYBOARD;
    for (c = 0; c < 8; c++) {
        const uint16_t bits = in->controller[c].buttons;
        uint16_t p = 0;
        if (!in->controller[c].on)
            continue;
        if ((bits & NPCE_CTL_LEFT) || in->controller[c].lx < -0.5f) p |= GO_LEFT;
        if ((bits & NPCE_CTL_RIGHT) || in->controller[c].lx > 0.5f) p |= GO_RIGHT;
        if (bits & NPCE_CTL_SOUTH) p |= g.mode == PLAY ? HOP : START;
        if (bits & NPCE_CTL_MENU) p |= g.mode == PLAY ? PAUSE : START;
        if (bits & NPCE_CTL_BACK) p |= FULL;
        if (bits & NPCE_CTL_NORTH) p |= MUTE;
        if (p) {
            g.by = BY_CONTROLLER;
            g.by_controller = c;
        }
        pad |= p;
    }
    if (in->pointer.inside && (in->pointer.buttons & 3)) {
        int32_t x, y;
        g.by = BY_POINTER;
        if (in->pointer.buttons & 2)
            pad |= PAUSE;
        else if (g.mode != PLAY)
            pad |= START;
        else if (npce_window_to_picture(in->pointer.x, in->pointer.y, &x, &y)) {
            const int32_t px = ((g.x - g.camera) >> FIX) + 8;
            if (x < px - 6) pad |= GO_LEFT;
            if (x > px + 6) pad |= GO_RIGHT;
            if (y < (g.y >> FIX)) pad |= HOP;
        }
    }
    for (t = 0; t < in->touches; t++) {
        int32_t x, y;
        g.by = BY_TOUCH;
        if (g.mode != PLAY) {
            if (in->touches > g.had_touch)
                pad |= START;
            continue;
        }
        if (!npce_window_to_picture(in->touch[t].x, in->touch[t].y, &x, &y))
            continue;
        for (b = 0; b < 4; b++)                  /* a finger on a button, or near it */
            if (x >= button_x[b] - 4 && x < button_x[b] + 36 && y >= button_y[b] - 4 && y < button_y[b] + 36)
                pad |= b == 0 ? GO_LEFT : b == 1 ? GO_RIGHT : b == 2 ? HOP : PAUSE;
    }
    g.had_touch = in->touches;
    return pad;
}

static void update(const npce_input *in)
{
    const uint16_t pad = controls(in), pressed = (uint16_t)(pad & ~g.last_pad);
    npce_profile_begin("update");
    g.last_pad = pad;
    g.ticks++;
    if ((pressed & FULL) && npce_display_info().full_screen_switch) {
        g.save.full_screen = (uint8_t)!npce_display_info().full_screen;
        npce_full_screen(g.save.full_screen);
        save_now();
    }
    if (pressed & MUTE) {
        g.save.muted = (uint8_t)!g.save.muted;
        send_sound(SND_MUTE, g.save.muted);
        save_now();
    }
    if (pressed & SNAP)
        snapshot();
    if (pressed & QUIT)
        npce_quit();
    if (g.mode == PLAY && (pressed & PAUSE)) {
        /* the game's own pause, in its state, update running on so the same key ends it (npce_pause is the system's
           suspension: no update, so no key, while it is on) */
        g.paused = !g.paused;
        send_sound(SND_PAUSE, (uint8_t)g.paused);
    }
    if (g.mode == TITLE) {
        if (pressed & START)
            start_run();
    } else if (g.mode == PLAY) {
        if (!g.paused)
            play(pad, pressed);
    } else if (pressed & START) {
        g.mode = TITLE;
    }
    npce_profile_end();
}

/* ---- draw --------------------------------------------------------------------------------------------------------- */

/* a world column's decoration: the same for a column each time it is written */
static uint32_t column_hash(int32_t c)
{
    const uint32_t h = (uint32_t)c * 2654435761u;
    return h ^ h >> 15;
}

static void write_column(int32_t c)
{
    npce_map_entry e[MAP_H - 12];
    const int32_t group = c >> 2, lamp = ((c % 28) + 28) % 28;
    const int hedge = (column_hash(group) & 3) != 0;
    const int ends_left = !(column_hash(group - 1) & 3), ends_right = !(column_hash(group + 1) & 3);
    int r;
    memset(e, 0, sizeof e);
    for (r = 0; r < MAP_H - 12; r++)
        e[r].palette = 2;
    if (hedge) {                                 /* rows 16-19: a hedge, rounded where it ends */
        e[4].tile = (uint16_t)((c & 3) == 0 && ends_left ? T_HEDGE_L : (c & 3) == 3 && ends_right ? T_HEDGE_R : T_HEDGE_TOP);
        e[5].tile = e[6].tile = e[7].tile = T_HEDGE;
    }
    if (lamp == 6 || lamp == 7) {                /* a lamp post across two columns, its lamp at rows 12 and 13 */
        const int left = lamp == 6;
        for (r = 0; r < 8; r++) {
            e[r].palette = 3;
            e[r].tile = T_BLANK;
        }
        e[0].tile = (uint16_t)(left ? T_LAMP_TL : T_LAMP_TR);
        e[1].tile = (uint16_t)(left ? T_LAMP_BL : T_LAMP_BR);
        for (r = 2; r < 7 && !left; r++)
            e[r].tile = T_POLE;
        if (!left)
            e[7].tile = T_BASE;
    }
    e[8].tile = T_GRASS;                         /* rows 20-22: the lane itself */
    e[9].tile = (uint16_t)((column_hash(c) >> 4) % 5 == 0 ? T_STONES : T_DIRT);
    e[10].tile = T_DIRT;
    npce_map_write(lane_map, (uint32_t)(((c % MAP_W) + MAP_W) % MAP_W), 12, 1, MAP_H - 12, e);
}

/* the lane's columns from the camera's on, each written as it comes into view, as a console game streamed them */
static void write_lane(int32_t camera_px)
{
    const int32_t first = camera_px >> 3;
    int32_t c;
    for (c = first; c < first + 44; c++)
        if (c < written_from || c >= written_from + 44)
            write_column(c);
    written_from = first;
}

/* text into a row of the console's 16-bit map words: the tile, and the palette in the top four bits */
static void put_text(uint16_t *row, int x, const char *s)
{
    for (; *s && x < SCREEN_W / 8; s++, x++) {
        const int c = glyph_of(*s);
        row[x] = (uint16_t)(1 << 12 | (c < 0 ? T_STATUS : T_FONT + c));
    }
}

static void draw_status(void)
{
    static uint16_t row[2][SCREEN_W / 8];
    char text[48];
    int i;
    for (i = 0; i < SCREEN_W / 8; i++)
        row[0][i] = row[1][i] = 1 << 12 | T_STATUS;
    snprintf(text, sizeof text, "SCORE %05u", g.score);
    put_text(row[1], 1, text);
    for (i = 0; i < g.lives && g.mode == PLAY; i++)
        put_text(row[1], 15 + i * 2, "I");
    snprintf(text, sizeof text, "BEST %05u", g.save.best);
    put_text(row[1], 24, text);
    if (g.paused)
        put_text(row[0], 18, "PAUSED");
    npce_map_write_pce(lane_map, 0, 0, SCREEN_W / 8, 2, &row[0][0]);
}

/* a message across the sky at map row 7, following the camera */
static void draw_message(int32_t camera_px)
{
    static npce_map_entry row[MAP_W];
    char text[48] = "";
    const int first = camera_px >> 3;
    int i, len;
    if (g.mode == TITLE) {
        const char *key = g.by == BY_CONTROLLER ? npce_controller_label((uint32_t)g.by_controller, NPCE_CTL_SOUTH)
                        : g.by == BY_TOUCH ? "TAP" : g.by == BY_POINTER ? "CLICK" : npce_key_name(0x0D);
        snprintf(text, sizeof text, " GLOWJAR   %.10s TO START ", *key ? key : "RETURN");
    } else if (g.mode == OVER) {
        snprintf(text, sizeof text, " THE JAR IS FULL   %u ", g.score);
    }
    memset(row, 0, sizeof row);
    len = (int)strlen(text);
    for (i = 0; i < len; i++) {
        const int c = glyph_of(text[i]);
        npce_map_entry *e = &row[((first + (SCREEN_W / 8 - len) / 2 + i) % MAP_W + MAP_W) % MAP_W];
        e->tile = (uint16_t)(c < 0 ? T_STATUS : T_FONT + c);
        e->palette = 1;
    }
    npce_map_write(lane_map, 0, 7, MAP_W, 1, row);
}

/* the tables by line, worked out by a job while the game thread sets the rest of the picture */
static struct { int32_t camera_px; uint32_t ticks; } line_job;
static int32_t backdrop[SCREEN_H], mirror[SCREEN_H - POND_LINE], ripple[SCREEN_H - POND_LINE];

static void work_out_lines(void *context, uint32_t index)
{
    int i;
    (void)context;
    (void)index;
    for (i = 0; i < SCREEN_H; i++) {             /* the sky's colour line by line, then the pond's */
        if (i < STATUS_LINES)
            backdrop[i] = 0;
        else if (i < POND_LINE) {
            /* three steps of the 9-bit colour down the sky, each edge mixed by alternate lines (an ordered dither) */
            const int f = (i - STATUS_LINES) * 3 * 4 / (POND_LINE - STATUS_LINES), level = f / 4 + ((f % 4) * 2 > ((i & 1) ? 4 : 2));
            backdrop[i] = GRB(level, 0, 1 + level);
        }
        else
            backdrop[i] = GRB(0, 1 - (i - POND_LINE) / 20, 3 - (i - POND_LINE) / 14);
    }
    /* the console's rule (V-5): a line given scroll value v shows the map's row v + 1. Line L of the pond shows the row
       line 367 - L showed, so it is given 366 - L */
    for (i = 0; i < SCREEN_H - POND_LINE; i++) {
        mirror[i] = 366 - (POND_LINE + i);
        ripple[i] = line_job.camera_px +
                    (int32_t)lroundf(2.0f * sinf((float)(i * 3 + (int)line_job.ticks) * 0.21f) * (float)(i + 8) / 24.0f);
    }
}

static void draw_lines(int32_t camera_px, int16_t sub)
{
    int i;
    npce_lines(0, SCREEN_H, NPCE_LINE_PALETTE + 0, backdrop);
    for (i = 0; i < STATUS_LINES; i++) {         /* the status text white, and gold from column 192 */
        npce_line((uint32_t)i, (npce_line_field)(NPCE_LINE_PALETTE + 18), GRB(7, 7, 7));
        npce_line_from((uint32_t)i, 24 * 8, (npce_line_field)(NPCE_LINE_PALETTE + 18), GRB(7, 6, 1));
    }
    npce_line(STATUS_LINES, (npce_line_field)(NPCE_LINE_SCROLL_X + 0), camera_px);       /* the split */
    npce_line(STATUS_LINES, (npce_line_field)(NPCE_LINE_SCROLL_X_SUB + 0), sub);
    npce_lines(POND_LINE, SCREEN_H - POND_LINE, (npce_line_field)(NPCE_LINE_SCROLL_Y + 0), mirror);
    npce_lines(POND_LINE, SCREEN_H - POND_LINE, (npce_line_field)(NPCE_LINE_SCROLL_X + 0), ripple);
    npce_line(POND_LINE, (npce_line_field)(NPCE_LINE_LAYER_ON + 1), 0);                  /* no far sky in the pond */
    for (i = 1; i < 9; i++)
        npce_line(POND_LINE, (npce_line_field)(NPCE_LINE_PALETTE + 32 + i), pond_lane[i]);
    for (i = 1; i < 6; i++)
        npce_line(POND_LINE, (npce_line_field)(NPCE_LINE_PALETTE + 48 + i), pond_lamp[i]);
    /* the regions: the status bar shows the first set only; below it, while the wipe runs, both sets show only in
       window 1 (columns 0 to the wipe) */
    npce_line(0, (npce_line_field)(NPCE_LINE_REGION + NPCE_REGION_OUTSIDE), 2);
    npce_line(0, (npce_line_field)(NPCE_LINE_REGION + NPCE_REGION_IN_1), 2);
    npce_line(STATUS_LINES, (npce_line_field)(NPCE_LINE_REGION + NPCE_REGION_OUTSIDE),
              g.mode == PLAY && g.wipe < SCREEN_W ? 3 : 0);
    npce_line(STATUS_LINES, (npce_line_field)(NPCE_LINE_REGION + NPCE_REGION_IN_1), 0);
}

static void draw_sprites(float between, int32_t camera_px)
{
    static npce_sprite s[THINGS + 5], clouds[4];
    uint32_t n = 0;
    int i;
    memset(s, 0, sizeof s);
    memset(clouds, 0, sizeof clouds);
    if (g.by == BY_TOUCH && g.mode == PLAY) {    /* the touch buttons, first in the list: in front of everything */
        for (i = 0; i < 4; i++) {
            s[n].x = button_x[i];
            s[n].y = button_y[i];
            s[n].width = s[n].height = 32;
            s[n].tiles = sprite_set;
            s[n].cell = (uint16_t)(i < 2 ? C_ARROW : i == 2 ? C_UP : C_BARS);
            s[n].hflip = i == 1;                 /* right is left mirrored */
            s[n].palette = 5;
            s[n].in_front = 1;
            n++;
        }
    }
    if (g.mode == PLAY && !(g.hurt & 4)) {
        const float x = (float)g.last_x + (float)(g.x - g.last_x) * between, y = (float)g.last_y + (float)(g.y - g.last_y) * between;
        const int32_t sx = (int32_t)x - (camera_px << FIX);
        s[n].x = sx >> FIX;
        s[n].x_sub = (int16_t)(sx & 255);
        s[n].y = (int32_t)y >> FIX;
        s[n].width = 16;
        s[n].height = 32;
        s[n].tiles = sprite_set;
        s[n].cell = (uint16_t)(C_WALKER + (g.walking && g.on_ground ? (g.ticks >> 3) & 1 : 0));
        s[n].hflip = g.facing < 0;
        s[n].in_front = 1;
        n++;
    }
    for (i = 0; i < THINGS && g.mode != TITLE; i++) {
        const Thing *t = &g.thing[i];
        if (!t->live)
            continue;
        s[n].x = (t->x >> FIX) - camera_px;
        s[n].y = t->y >> FIX;
        s[n].tiles = sprite_set;
        if (t->kind == FLY) {                    /* fireflies pass behind the hedges: shown only where the lane is 0 */
            s[n].width = s[n].height = 16;
            s[n].cell = (uint16_t)(C_FLY + t->frame);
            s[n].palette = 1;
        } else if (t->kind == BAT) {
            s[n].width = 32;
            s[n].height = 16;
            s[n].cell = (uint16_t)(C_BAT + 2 * t->frame);
            s[n].palette = 2;
            s[n].in_front = 1;
            s[n].hflip = t->vx > 0;
            s[n].vflip = t->stunned;             /* knocked over */
        } else {
            s[n].width = s[n].height = 32;
            s[n].cell = C_JAR;
            s[n].palette = 3;
            s[n].in_front = 1;
        }
        n++;
    }
    npce_sprites_set(0, s, n);
    for (i = 0; i < 4; i++) {                    /* the clouds: the second set, drifting, half the lane's speed */
        const int32_t span = SCREEN_W + 64;
        clouds[i].x = ((i * 101 + 40 - camera_px / 2 - (int32_t)g.ticks / 6) % span + span) % span - 32;
        clouds[i].y = 24 + i * 22;
        clouds[i].width = 32;
        clouds[i].height = 16;
        clouds[i].tiles = sprite_set;
        clouds[i].cell = C_CLOUD;
        clouds[i].palette = 4;
        clouds[i].in_front = 1;
        clouds[i].hflip = (uint8_t)(i & 1);
    }
    npce_sprites_set(1, clouds, 4);
    npce_sprites_show(1, g.mode != OVER);        /* the clouds clear when the run ends */
}

static void draw(float between)
{
    npce_screen screen;
    npce_layer layer;
    npce_windows windows;
    npce_job_group job;
    const float b = g.paused ? 1.0f : between;
    const float cam = (float)g.last_camera + (float)(g.camera - g.last_camera) * b;
    const int32_t camera_px = (int32_t)cam >> FIX;
    npce_job_group sky_fill;
    npce_profile_begin("draw");
    pictures++;
    line_job.camera_px = camera_px;
    line_job.ticks = g.ticks;
    job = npce_jobs_begin(work_out_lines, NULL, 1);
    /* the far sky, a quarter of the lane's scroll, its fraction kept */
    sky_job.offset = cam / (float)(4 << FIX);
    sky_job.ticks = g.ticks;
    sky_fill = npce_jobs_begin(fill_sky, NULL, 1);

    memset(&screen, 0, sizeof screen);
    screen.width = SCREEN_W;
    screen.height = SCREEN_H;
    screen.pixel_width = NPCE_PIXEL_341;
    npce_screen_set(&screen);

    write_lane(camera_px);
    draw_status();
    draw_message(camera_px);
    memset(&layer, 0, sizeof layer);
    layer.enabled = 1;
    layer.tiles = lane_set;
    layer.map = lane_map;
    npce_layer_set(0, &layer);                   /* scrolled 0 for the status bar; the lane's from line 16 */
    memset(&layer, 0, sizeof layer);
    layer.enabled = 1;
    layer.draw_list = sky;                       /* the far sky: the stars twinkle and the moon's light rises and falls */
    npce_layer_set(1, &layer);

    memset(&windows, 0, sizeof windows);
    windows.right[0] = g.mode == PLAY && g.wipe < SCREEN_W ? g.wipe : 0;
    npce_windows_set(&windows);
    draw_sprites(b, camera_px);
    npce_jobs_wait(job);
    npce_jobs_wait(sky_fill);
    draw_lines(camera_px, (int16_t)((int32_t)cam & 255));
    npce_profile_end();
}

/* ---- the end ------------------------------------------------------------------------------------------------------ */

static void shutdown(void)
{
    uint64_t hash = 14695981039346656037ull;
    const unsigned char *p = (const unsigned char *)&g;
    const npce_profile f = npce_profile_frame();
    size_t i;
    for (i = 0; i < sizeof g; i++)
        hash = (hash ^ p[i]) * 1099511628211ull;
    printf("updates %" PRIu64 " pictures %" PRIu64 " score %u best %u state %016" PRIx64 "\n",
           npce_updates(), pictures, g.score, g.save.best, hash);
    printf("update %.3f ms, draw %.3f ms, engine %.3f ms, render %.3f ms, audio %.3f ms, %u cores, %.1f s\n",
           f.update_ms, f.draw_ms, f.engine_ms, f.render_ms, f.audio_ms, npce_cores(), npce_seconds());
}

int main(int argc, char **argv)
{
    static npce_game game;
    game.title = "Glowjar";
    game.id = "glowjar";
    game.update_hz = 60;
    game.init = init;
    game.update = update;
    game.draw = draw;
    game.shutdown = shutdown;
    game.music.hz = MUSIC_HZ;
    game.music.tick = music_tick;
    game.music.queue_bytes = 64;
    return npce_run(&game, argc, argv);
}
