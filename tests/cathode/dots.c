/* Run with --headless --updates 150, at any RR_SIZE >= 512x448. What Cathode does with the scene's own layers: one
   drawn on every other dot is see-through and what lies behind it stays as sharp as with nothing before it, whether the layer is
   of tiles or of sprites, hidden in a window's region, in a picture with a border at its sides, or between dots.
   RR_SAY=1 prints every number. Adapted from nativeshvc's crt_dots.c (same owner and licence). */
#include "npce/npce.h"
#include "steady.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

enum { BARE, TILES, SPRITES, BEHIND, WINDOW, CROPPED, COLUMNS, LETTERS, SHADOWED, SHADOWED_BETWEEN, BETWEEN,
       ZEROS, ZEROS_CLEAR, ZEROS_BETWEEN, ZEROS_CLEAR_BETWEEN, PATCH, PATCH_CLEAR,
       STRIP, STRIP_CLEAR, STRIP_BETWEEN, SLASH, SLASH_CLEAR, SLASH_BETWEEN, CARDS };
static const char *const names[CARDS] = { "bare", "tiles", "sprites", "sprites, layers in another order", "window", "bordered", "columns", "letters", "shadowed", "shadowed, between", "between",
    "zeros", "zeros, clear", "zeros, between", "zeros, clear, between", "patch", "patch, clear",
    "strip", "strip, clear", "strip, between", "slash", "slash, clear", "slash, between" };
enum { HELD = 6 };
static npce_tiles tiles, cells;
static npce_map behind, veil, columns, letters, shadowed, plain, zeros[2], plate, patch[2], leaning[4];
static int drawn, read_so_far, w, h, say, failed;

static void require(int ok, const char *card, const char *what, double got)
{
    if (say)
        printf("%-9s %-40s %.4f\n", card, what, got);
    if (!ok) {
        fprintf(stderr, "cathode_dots: %dx%d: %s: %s (%.4f)\n", w, h, card, what, got);
        failed = 1;
    }
}

static npce_map all_of(uint16_t tile)
{
    static npce_map_entry e[32 * 32];
    npce_map m = npce_map_create(32, 32);
    for (int k = 0; k < 32 * 32; ++k)
        e[k].tile = tile;
    npce_map_write(m, 0, 0, 32, 32, e);
    return m;
}

static void init(void)
{
    static uint8_t t[16][64];
    static uint8_t cell[256];
    const uint32_t colours[5] = { 0, 0xffffff, 0, 0x525252, 0xadadad };
    say = getenv("RR_SAY") != NULL;
    for (int k = 0; k < 64; ++k) {
        int x = k & 7, y = k >> 3;
        t[1][k] = x < 4 ? 1 : 2;            /* bars four dots wide, white and black */
        t[2][k] = (x + y) & 1 ? 2 : 0;      /* a black shadow on every other dot */
        t[3][k] = x & 1 ? 2 : 0;            /* and in columns */
        t[4][k] = x == 3 ? 1 : 0;           /* a letter's stroke */
        t[10][k] = (x + y) & 1 ? 2 : 4;     /* a dither of one layer's own two colours */
        t[11][k] = 4;
        /* what leans with the lines: a strip of dither five dots wide, all edge, and one slanted stroke; and both with nothing between */
        t[12][k] = ((x - y) & 7) < 5 && !((x - y) & 1) ? 2 : 4;
        t[13][k] = ((x - y) & 7) < 5 && !((x - y) & 1) ? 2 : 0;
        t[14][k] = ((x - y) & 7) == 2 ? 2 : 4;
        t[15][k] = ((x - y) & 7) == 2 ? 2 : 0;
        t[5][k] = (x & 3) < 2 ? 1 : (x & 3) == 2 ? 2 : 0;       /* strokes two dots wide, each with its shadow, and a clear dot */
        /* noughts three dots wide and four apart, square and round: their strokes are on every other dot, along a whole row
           of them. Dark on their own layer's plate, or white on a clear one */
        for (int round_ = 0; round_ < 2; ++round_) {
            int ends = y == 1 || y == 6, on = (x & 3) == 3 || y == 0 || y == 7 ? 0 : ends ? !round_ || (x & 3) == 1 : (x & 1) == 0;
            t[6 + round_][k] = on ? 2 : 4;
            t[8 + round_][k] = on ? 1 : 0;
        }
    }
    for (int k = 0; k < 256; ++k)
        cell[k] = ((k & 15) + (k >> 4)) & 1 ? 2 : 0;
    cells = npce_tiles_create(16, 1, 1);
    npce_tiles_write(cells, 0, cell, 1, NPCE_TILES_PACKED);
    tiles = npce_tiles_create(8, 16, 1);
    npce_tiles_write(tiles, 0, t, 16, NPCE_TILES_PACKED);
    behind = all_of(1), veil = all_of(2), columns = all_of(3), letters = all_of(4), shadowed = all_of(5), plain = all_of(0), plate = all_of(11);
    for (int k = 0; k < 4; ++k)
        leaning[k] = all_of((uint16_t)(12 + k));
    for (int clear = 0; clear < 2; ++clear) {
        static npce_map_entry e[32 * 32];
        for (int k = 0; k < 32 * 32; ++k)
            e[k].tile = (uint16_t)(6 + 2 * clear + (k % 32 >= 16));
        zeros[clear] = npce_map_create(32, 32);
        npce_map_write(zeros[clear], 0, 0, 32, 32, e);
        /* a dither as small as a shadow under somebody: 16 dots by 8 lines */
        for (int k = 0; k < 32 * 32; ++k)
            e[k].tile = (uint16_t)(k == 14 * 32 + 15 || k == 14 * 32 + 16 ? (clear ? 2 : 10) : clear ? 0 : 11);
        patch[clear] = npce_map_create(32, 32);
        npce_map_write(patch[clear], 0, 0, 32, 32, e);
    }
    npce_palette_write_rgb(0, 5, colours);
    npce_palette_write_rgb(256, 4, colours);
}

static void draw(float between)
{
    int c = drawn / HELD, n = 0;
    npce_screen screen = { .width = 256, .height = 224, .aspect = NPCE_ASPECT_FILL };
    npce_layer l = { .enabled = 1, .tiles = tiles };
    npce_windows win = { 0 };
    static npce_sprite s[32];
    (void)between;
    if (c >= CARDS)
        return;
    npce_picture_shader_set(NPCE_SHADER_CATHODE);
    if (c == CROPPED)
        screen.width = 192, screen.border_left = screen.border_right = 32, l.scroll_x = 32;
    npce_screen_set(&screen);
    l.map = (c >= LETTERS && c <= SHADOWED_BETWEEN) || c >= ZEROS ? c == PATCH_CLEAR || c == STRIP_CLEAR || c == SLASH_CLEAR ? plate : plain : behind;
    npce_layer_set(1, &l);
    l.map = c == BARE || c == SPRITES || c == BEHIND ? plain : c == COLUMNS ? columns : c == LETTERS ? letters :
            c == SHADOWED || c == SHADOWED_BETWEEN ? shadowed : c >= STRIP ? leaning[(c >= SLASH) * 2 + (c == STRIP_CLEAR || c == SLASH_CLEAR)] : c >= PATCH ? patch[c - PATCH] :
            c >= ZEROS ? zeros[(c - ZEROS) & 1] : veil;
    if (c == BETWEEN || c == SHADOWED_BETWEEN || c == ZEROS_BETWEEN || c == ZEROS_CLEAR_BETWEEN || c == STRIP_BETWEEN || c == SLASH_BETWEEN)
        l.scroll_x_sub = 1;
    npce_layer_set(0, &l);
    if (c == WINDOW) {
        win.right[0] = 128;                             /* no veil on the left */
        win.region[NPCE_REGION_IN_1].hide_first = 1;
    }
    if (c == BEHIND)                                    /* the second set's sprites in front of the first's layer */
        for (int k = 0; k < 4; ++k)
            win.region[k].order = NPCE_ORDER_SECOND_SPRITES_BETWEEN;
    npce_windows_set(&win);
    for (int k = 0; (c == SPRITES || c == BEHIND) && k < 32; ++k, ++n)
        s[k] = (npce_sprite){ .x = 64 + k % 8 * 16, .y = 80 + k / 8 * 16, .width = 16, .height = 16, .tiles = cells, .in_front = 1 };
    npce_limits_set(&(npce_limits){ 0 });
    npce_sprites_set(0, s, c == BEHIND ? 0 : (uint32_t)n);
    npce_sprites_set(1, s, c == BEHIND ? (uint32_t)n : 0);
    ++drawn;
}

/* green light in a part of the picture, in dots: its mean, all of it, and how strong its wave of `every` dots is along the
   middles of the lines, of the mean there. shift: how far on each next line's wave starts */
static double wave(const uint32_t *p, int x0, int x1, double every, double shift, double *mean)
{
    double sum = 0, a = 0, b = 0;
    int n;
    for (int line = 88; line < 136; ++line) {
        int y = (int)((line + 0.5) * h / 224);
        for (int x = x0 * w / 256; x < x1 * w / 256; ++x) {
            double t = 6.28318530717959 * ((x + 0.5) * 256 / w + (line & 1) * shift) / every;
            double v = pow((p[y * w + x] >> 8 & 255) / 255.0, 2.2);
            sum += v, a += v * cos(t), b += v * sin(t);
        }
    }
    *mean = 0, n = 0;
    for (int y = 88 * h / 224; y < 136 * h / 224; ++y)
        for (int x = x0 * w / 256; x < x1 * w / 256; ++x, ++n)
            *mean += pow((p[y * w + x] >> 8 & 255) / 255.0, 2.2);
    *mean /= n;
    return 2 * sqrt(a * a + b * b) / sum;
}

static void update(const npce_input *in)
{
    static double b[2], own;       /* own: what the bars, dimmed by half, have of a wave of two dots themselves */
    int c = read_so_far / HELD, last = read_so_far % HELD == HELD - 1;
    const uint32_t *p;
    double bars, left, mean, unused;
    (void)in;
    if (drawn == read_so_far)
        return;
    ++read_so_far;
    if (!last)
        return;
    p = npce_picture_read(&w, &h);
    if (!p || w < 512 || h < 448) {
        fprintf(stderr, "cathode_dots: no picture, or one too small\n");
        exit(1);
    }
    bars = wave(p, c == WINDOW ? 136 : 72, c == WINDOW ? 184 : 184, 8, 0, &mean);
    left = wave(p, c == WINDOW ? 136 : 72, 184, 2, c == COLUMNS ? 0 : 1, &unused);
    if (c == BARE) {
        b[0] = bars, b[1] = mean;
        require(mean > 0.05, names[c], "its light", mean);
    } else if (c == LETTERS) {
        double most = 0;
        for (int x = w / 4; x < w * 3 / 4; ++x)
            most = fmax(most, pow((p[(int)(112.5 * h / 224) * w + x] >> 8 & 255) / 255.0, 2.2));
        require(most > 0.45, names[c], "a letter's stroke, of white", most);
    } else if (c == SHADOWED || c == SHADOWED_BETWEEN) {
        /* the clear dot between a shadow and the next stroke stays as dark as the shadow: it is no gap in a dither. What the
           strokes beside it leave there is under 0.2; taken for a gap it has 0.27 and more */
        double at[4] = { 0 };
        for (int k = 64; k < 192; ++k)
            for (int side = -1; side < 2; side += 2)        /* either side of the dot's middle, so that a dot of two pixels counts whole */
                at[k & 3] += pow((p[(int)(112.5 * h / 224) * w + (int)((k + 0.5 + side * 0.1) * w / 256)] >> 8 & 255) / 255.0, 2.2) / 64;
        require(fabs(at[3] - at[2]) < 0.05, names[c], "light of a clear dot, less its shadow's", at[3] - at[2]);
        require(at[3] < 0.21, names[c], "light of a clear dot between strokes", at[3]);
    } else if (c >= STRIP) {
        /* at[n]: the light of the dots n along from the strip's first ; the stroke is the third */
        double at[8] = { 0 };
        for (int x = 96; x < 160; ++x)
            for (int line = 96; line < 128; ++line)
                for (int side = -1; side < 2; side += 2)
                    at[(x - line) & 7] += pow((p[(int)((line + 0.5) * h / 224) * w + (int)((x + 0.5 + side * 0.1) * w / 256)] >> 8 & 255) / 255.0, 2.2) / 512;
        if (say)
            printf("%s: %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f\n", names[c], at[0], at[1], at[2], at[3], at[4], at[5], at[6], at[7]);
        double beside = (at[1] + at[3]) / 2, over = at[6];
        if (c < SLASH) {
            /* the strip is one tone from edge to edge, but for the light its edges have from beside it */
            require((beside - at[2]) / over < 0.08, names[c], "a thin dither's own dots left, in the middle", (beside - at[2]) / over);
            require((at[1] - at[0]) / over < 0.08 && (at[3] - at[4]) / over < 0.08, names[c], "a thin dither's own dots left, at its edges", fmax(at[1] - at[0], at[3] - at[4]) / over);
        } else {
            require((beside - at[2]) / over > 0.15, names[c], "a slanted stroke, from what is beside it", (beside - at[2]) / over);
        }
    } else if (c >= PATCH) {
        double at[2] = { 0 };
        for (int x = 124; x < 132; ++x)
            for (int line = 112; line < 120; ++line)
                for (int side = -1; side < 2; side += 2)
                    at[(x + line) & 1] += pow((p[(int)((line + 0.5) * h / 224) * w + (int)((x + 0.5 + side * 0.1) * w / 256)] >> 8 & 255) / 255.0, 2.2);
        require(fabs(at[0] - at[1]) / (at[0] + at[1]) < 0.12, names[c], "a small dither's own dots left", fabs(at[0] - at[1]) / (at[0] + at[1]));
    } else if (c >= ZEROS) {
        /* the two rows in the middle of a nought: its strokes, and the hole between them */
        for (int round_ = 0; round_ < 2; ++round_) {
            double at[4] = { 0 };
            for (int k = 0; k < 40; ++k)
                for (int line = 0; line < 2; ++line)
                    for (int side = -1; side < 2; side += 2)
                        at[k & 3] += pow((p[(int)((107.5 + line) * h / 224) * w + (int)((k + 40 + 128 * round_ + 0.5 + side * 0.1) * w / 256)] >> 8 & 255) / 255.0, 2.2);
            double stroke = at[0] + at[2], hole = 2 * at[1];
            require(fabs(hole - stroke) / (hole + stroke) > 0.15, names[c], round_ ? "round, the hole from the strokes" : "square, the hole from the strokes", fabs(hole - stroke) / (hole + stroke));
        }
    } else {
        if (c == TILES)
            own = wave(p, 72, 184, 2, 0, &unused);
        require(left < (c == COLUMNS ? own : 0) + 0.02, names[c], "the veil's own dots left", left);
        /* a little over: the bare one, twice as bright, pays for the gaps in white (screen.frag one_share) and
           flares more (cathode.glsl), the covered one less */
        require(bars / b[0] > 0.97 && bars / b[0] < 1.09, names[c], "sharpness of what lies behind, kept", bars / b[0]);
        require(fabs(mean / b[1] - 0.5) < 0.04, names[c], "light let through", mean / b[1]);
        if (c == WINDOW) {
            wave(p, 72, 120, 8, 0, &mean);
            require(fabs(mean / b[1] - 1) < 0.02, names[c], "light where a window keeps the veil out", mean / b[1]);
        }
        if (c == CROPPED)
            /* but for what the glass brings there of the light beside it */
            require((p[h / 2 * w + w / 16] >> 8 & 0xff) < 8, names[c], "black in the border", p[h / 2 * w + w / 16] >> 8 & 0xff);
    }
    if (c == CARDS - 1) {
        if (!failed)
            printf("cathode_dots: %dx%d ok\n", w, h);
        exit(failed);
    }
}

int main(int argc, char **argv)
{
    npce_game game = { .id = "cathode-dots", .update_hz = 60, .init = init, .update = update, .draw = draw };
    steady(1);
    return npce_run(&game, argc, argv);
}
