/* over.c: what a game lays over the picture, and a scene between lines, under Cathode, each against a picture that has to be the
   same. Run with --headless --updates 100, at any RR_SIZE >= 512x448. RR_SAY=1 prints every number.
   - an overlay with nothing in it leaves the picture as it is without one, to a level or so: the scene under it is still
     sent to the beam by its dots
   - an opaque one covers what is under it, all of it, and well away from it the picture stays
   - a layer half a dot down and sprites a fifth of one: the lines then have three stretches, 0.2, 0.3 and 0.5 of each, and the
     scene is drawn once for each. With sprites out of sight at more heights than that it is drawn at ten rows to a line, in
     which those three are 2, 3 and 5 rows: the same picture
   - every other dot lit along a part of one line of 256 dots is small writing, and stays, whatever the two lines of 512 above and
     below it show at other places: the trap's comb holds a dot against what is above and below it, not against the dot of
     the same number */
#include "npce/npce.h"
#include "steady.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PLAIN, NOTHING, COVER, STRETCHES, ROWS, ALONE, AMONG, CARDS };
enum { HELD = 14 };         /* pictures each is held, a 240th of a second apart at the least: the glow of the one before is gone */
static npce_tiles tiles, cells, lines;
static npce_map map, strokes[2];
static npce_image nothing, cover;
static uint32_t *was[CARDS];
static int drawn, seen, w, h, failed;

static void init(void)
{
    static uint8_t t[8][64], cell[256];
    static npce_map_entry e[32 * 32];
    static uint32_t clear[16], grey[16];
    static const uint16_t colours[8] = { 0, 0x1ff, 0x038, 0x1c0, 0x007, 0x092, 0x16d, 0x0ff };
    uint32_t r = 1;
    int k, n;
    /* blocks, stripes, a dither and small strokes: what the trap takes and what it leaves */
    for (n = 0; n < 8; ++n)
        for (k = 0; k < 64; ++k) {
            int x = k & 7, y = k >> 3;
            r = r * 1103515245u + 12345u;
            t[n][k] = (uint8_t)(n < 3 ? n + 2 : n == 3 ? (x + y) & 1 : n == 4 ? (x & 1) * 5 : n == 5 ? (y & 2) * 3 : r >> 16 & 7);
        }
    tiles = npce_tiles_create(8, 8, 1);
    npce_tiles_write(tiles, 0, t, 8, NPCE_TILES_PACKED);
    for (k = 0; k < 32 * 32; ++k)
        e[k].tile = (uint16_t)((k / 32 / 3 * 5 + k % 32 / 4) & 7);
    map = npce_map_create(32, 32);
    npce_map_write(map, 0, 0, 32, 32, e);
    /* a row of tiles for the line of 256, and one of the same dots, of the other phase, for the lines of 512 */
    for (n = 0; n < 2; ++n) {
        static uint8_t s[2][64];
        static npce_map_entry f[64 * 32];
        for (k = 0; k < 64; ++k)
            s[0][k] = (uint8_t)!(k & 1), s[1][k] = (uint8_t)(k & 1);
        if (!n)
            lines = npce_tiles_create(8, 3, 1), npce_tiles_write(lines, 1, s, 2, NPCE_TILES_PACKED);
        for (k = 0; k < 64 * 32; ++k)
            f[k].tile = (uint16_t)(k % 64 >= 20 && k % 64 < 25 ? k / 64 == 0 ? 1 : k / 64 == 1 && n ? 2 : 0 : 0);
        strokes[n] = npce_map_create(64, 32);
        npce_map_write(strokes[n], 0, 0, 64, 32, f);
    }
    for (k = 0; k < 256; ++k)
        cell[k] = (uint8_t)((k >> 4) + (k & 15) < 16 ? 1 + (k >> 6) : 0);
    cells = npce_tiles_create(16, 1, 1);
    npce_tiles_write(cells, 0, cell, 1, NPCE_TILES_PACKED);
    for (k = 0; k < 16; ++k)
        grey[k] = 0xff606060u;
    nothing = npce_image_create(4, 4, NPCE_IMAGE_RGBA);
    npce_image_write(nothing, clear);
    cover = npce_image_create(4, 4, NPCE_IMAGE_RGBA);
    npce_image_write(cover, grey);
    npce_palette_write(0, 8, colours);
    npce_palette_write(256, 8, colours);
}

static void draw(float between)
{
    const npce_screen screen = { .width = 256, .height = 224, .aspect = NPCE_ASPECT_FILL };
    int c = drawn / HELD, between_lines = c == STRETCHES || c == ROWS, k;
    npce_layer l = { .enabled = 1, .tiles = tiles, .map = map };
    npce_sprite s[16];
    float at[6];
    (void)between;
    if (c >= CARDS)
        return;
    npce_picture_shader_set(NPCE_SHADER_CATHODE);
    npce_screen_set(&screen);
    npce_limits_set(&(npce_limits){ 0 });
    if (between_lines)
        l.scroll_y_sub = 128;
    if (c == ALONE || c == AMONG) {
        l.tiles = lines;
        l.map = strokes[c == AMONG];
        for (k = 0; k < 224; ++k) {
            npce_line(k, NPCE_LINE_PIXEL_WIDTH, k == 100 ? NPCE_PIXEL_256 : NPCE_PIXEL_512);
            npce_line(k, NPCE_LINE_WIDTH, k == 100 ? 256 : 512);
            npce_line(k, NPCE_LINE_SCROLL_Y, k == 100 ? 1 : k >= 98 && k <= 102 ? 9 : 17);      /* the map's row 2, 10 or 18 */
        }
    }
    npce_layer_set(0, &l);
    memset(s, 0, sizeof s);
    for (k = 0; k < 16; ++k) {
        s[k] = (npce_sprite){ .x = 8 + 40 * (k % 6), .y = 20 + 60 * (k / 6), .width = 16, .height = 16, .tiles = cells, .in_front = 1 };
        if (between_lines)
            s[k].y_sub = 51;
        if (k >= 12) {      /* out of sight */
            s[k].x = -100;
            if (c == ROWS)
                s[k].y_sub = (int16_t)(10 + 30 * (k - 12));
        }
    }
    npce_sprites_set(0, s, c == ALONE || c == AMONG ? 0 : 16);
    /* the middle quarter of the window, each way */
    at[0] = at[4] = (float)(w * 3 / 8), at[2] = (float)(w * 5 / 8);
    at[1] = at[3] = (float)(h * 3 / 8), at[5] = (float)(h * 5 / 8);
    npce_overlay_set(0, c == NOTHING ? nothing : c == COVER ? cover : (npce_image){ 0 }, at, 1.0f);
    ++drawn;
}

/* how far card a is from card b, outside the overlay's place by `margin` of the height or all over (margin < 0): the root of the mean square, in levels, and the most */
static double apart(int a, int b, double margin, int *most)
{
    double sum = 0;
    long n = 0;
    *most = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (margin >= 0 && x > w * 3 / 8 - margin * h && x < w * 5 / 8 + margin * h && y > h * 3 / 8 - margin * h && y < h * 5 / 8 + margin * h)
                continue;
            for (int k = 0; k < 24; k += 8) {
                int d = abs((int)(was[a][y * w + x] >> k & 255) - (int)(was[b][y * w + x] >> k & 255));
                sum += d * d, ++n;
                if (d > *most)
                    *most = d;
            }
        }
    return sqrt(sum / (double)n);
}

/* the most two cards are apart anywhere as light, white 1, but for a level or two: 51/256 is not quite a fifth, which near black is
   some levels and no light, and at white a level is light enough */
static double light_apart(int a, int b)
{
    double most = 0;
    for (int n = 0; n < w * h; ++n)
        for (int k = 0; k < 24; k += 8) {
            int one = was[a][n] >> k & 255, other = was[b][n] >> k & 255;
            if (abs(one - other) > 2)
                most = fmax(most, fabs(pow(one / 255.0, 2.2) - pow(other / 255.0, 2.2)));
        }
    return most;
}

static void hold(const char *what, double got, double least, double at_most)
{
    if (getenv("RR_SAY"))
        printf("%-58s %.3f\n", what, got);
    if (!(got >= least && got <= at_most)) {
        fprintf(stderr, "cathode_over: %dx%d: %s: %.3f, not in %.3f to %.3f\n", w, h, what, got, least, at_most);
        failed = 1;
    }
}

static void check(void)
{
    int most;
    double off = apart(NOTHING, PLAIN, -1, &most), light[3] = { 0 }, contrast[2];
    long n = 0;
    hold("an empty overlay: apart from none", off, 0, 0.5);
    hold("an empty overlay: the most", most, 0, 4);
    off = apart(COVER, PLAIN, 0.1, &most);
    hold("away from an opaque one: apart from none", off, 0, 1.0);
    hold("away from an opaque one: the most", most, 0, 8);
    for (int y = h * 27 / 64; y < h * 37 / 64; ++y)
        for (int x = w * 27 / 64; x < w * 37 / 64; ++x, ++n)
            for (int k = 0; k < 3; ++k)
                light[k] += pow((was[COVER][y * w + x] >> (16 - 8 * k) & 255) / 255.0, 2.2);
    for (int k = 0; k < 3; ++k)
        hold(k == 0 ? "its red light, of what it was given" : k == 1 ? "its green light" : "its blue light", light[k] / (double)n / pow(0x60 / 255.0, 2.2), 0.93, 1.07);
    hold("three stretches: the most light apart from ten rows", light_apart(STRETCHES, ROWS), 0, 0.004);
    off = apart(STRETCHES, PLAIN, -1, &most);
    hold("and from the scene on whole lines", off, 3, 255);      /* the scene did move */
    /* the strokes: dots 160 to 200 of line 100 */
    for (int c = ALONE; c <= AMONG; ++c) {
        int y = (int)((100.5 / 224) * h), least = 255, high = 0;
        for (int x = w * 172 / 256; x < w * 188 / 256; ++x) {
            int v = was[c][y * w + x] >> 8 & 255;
            least = v < least ? v : least, high = v > high ? v : high;
        }
        contrast[c - ALONE] = (pow(high / 255.0, 2.2) - pow(least / 255.0, 2.2));
    }
    hold("strokes on a line of 256 among lines of 512: their depth", contrast[0], 0.3, 1);
    hold("with dots of the same numbers above and below: as deep", contrast[1] / contrast[0], 0.97, 1.03);
}

static void update(const npce_input *in)
{
    const uint32_t *p;
    (void)in;
    if (drawn == seen)
        return;
    if (seen++ % HELD != HELD - 1)
        return;
    p = npce_picture_read(&w, &h);
    if (!p || w < 512 || h < 448) {
        fprintf(stderr, "cathode_over: no picture, or one too small\n");
        exit(1);
    }
    was[seen / HELD - 1] = malloc((size_t)w * (size_t)h * 4);
    memcpy(was[seen / HELD - 1], p, (size_t)w * (size_t)h * 4);
    if (seen == CARDS * HELD) {
        check();
        if (!failed)
            printf("cathode_over: %dx%d ok\n", w, h);
        exit(failed);
    }
}

int main(int argc, char **argv)
{
    npce_game game = { .id = "cathode-over", .update_hz = 60, .init = init, .update = update, .draw = draw };
    steady(1);
    return npce_run(&game, argc, argv);
}
