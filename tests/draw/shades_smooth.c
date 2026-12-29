/* shades_smooth.c: npce_shades_smooth (docs/api.md 3.6): a backdrop and a border that go down the picture in the console's
 * steps of 7, drawn smooth at the window's own pixels. Headless, at four rows to a line:
 *
 *   RR_SIZE=1024x896 shades_smooth --headless --updates 5
 *
 * The border (entry 256, 32 pixels each side) goes from 7 to 0, a step each 28 lines. The backdrop (entry 0) is 3, but in a
 * box of lines 20 to 109: from 7 down to 0 and up to 7 again, a step each two lines, then the same each four. Scenarios: 0 not
 * asked for, every row is the game's own step; 1 asked for with single steps, 2 with four; 3 as 1 with the picture grey, which
 * is the same as they are greys; 4 as 1 with the colour of every line changed part way along, which is no one shade: steps.
 * Where asked for: a row is within half a step from the game's (half of what two lines beside each other are apart, where that
 * is one shade), and no further from the row above than such a slope goes; what is further apart stays an edge.
 *
 * Prints FAIL and exits 1 on any difference. After nativeshvc's (same owner and licence). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "npce/npce.h"

#define W 256
#define H 224
#define ZOOM 4
#define SCENARIOS 5

enum { BOX_1 = 20, BOX_2 = 50, BOX_END = 110 };     /* 15 runs of 2 lines, 15 of 4 */

static int failed, pics;
static const uint8_t most_of[SCENARIOS] = { 0, 1, 4, 1, 1 };

#define CHECK(c, ...) do { if (!(c)) { failed = 1; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int level(int border, int l)
{
    if (border)
        return 7 - l / 28;
    return l >= BOX_1 && l < BOX_2 ? abs(7 - (l - BOX_1) / 2) : l >= BOX_2 && l < BOX_END ? abs(7 - (l - BOX_2) / 4) : 3;
}

static void draw(float between)
{
    int sc = pics % SCENARIOS, l, border;
    npce_screen s = { .width = W - 64, .height = H, .aspect = NPCE_ASPECT_FILL, .border_left = 32, .border_right = 32, .grey = sc == 3 };

    (void)between;
    npce_shades_smooth(most_of[sc]);
    npce_screen_set(&s);
    for (l = 0; l < H; l++)
        for (border = 0; border < 2; border++) {
            npce_line((uint32_t)l, (npce_line_field)(NPCE_LINE_PALETTE + 256 * border), level(border, l) * 0x49);
            if (sc == 4)
                npce_line_from((uint32_t)l, 180, (npce_line_field)(NPCE_LINE_PALETTE + 256 * border), 0x1C0);
        }
    pics++;
}

/* the changes the shade at line l goes by, the nearest up and down: how far apart their two lines are, in one shade; *run how
   long the shorter of the runs each side of one is */
static int near(int border, int l, int most, int *run)
{
    int way, apart = 0;
    *run = H;
    for (way = -1; way < 2; way += 2) {
        int k = l, n, m, d;
        while (k > 0 && k < H && (way < 0 ? level(border, k - 1) : level(border, k)) == level(border, l))
            k += way;
        if (k <= 0 || k >= H || (d = abs(level(border, k) - level(border, k - 1))) > most)
            continue;
        for (n = 1; k - n > 0 && level(border, k - n - 1) == level(border, k - 1); n++)
            ;
        for (m = 1; k + m < H && level(border, k + m) == level(border, k); m++)
            ;
        if (d > apart)
            apart = d;
        if ((n < m ? n : m) < *run)
            *run = n < m ? n : m;
    }
    return apart;
}

static void check(int sc, const uint32_t *p, int w, int h)
{
    const double step = 255.0 / 7;
    int border, y, before = 0, most = sc == 4 ? 0 : most_of[sc];

    if (!p || w != W * ZOOM || h != H * ZOOM) {
        CHECK(0, "scenario %d: a picture of %d x %d: run with RR_SIZE=%dx%d", sc, w, h, W * ZOOM, H * ZOOM);
        return;
    }
    for (border = 0; border < 2; border++) {
        int between_steps = 0;
        for (y = 0; y < h; y++) {
            int l = y / ZOOM, v = level(border, l), run, d = near(border, l, most, &run);
            uint32_t c = p[y * w + (border ? w / 16 : w / 2)];
            int got = (int)(c >> 8 & 255), apart = abs(got - before), was = l && y % ZOOM == 0 ? abs(v - level(border, l - 1)) : 0;

            CHECK((c >> 16 & 255) == (c & 255) && abs((int)(c & 255) - got) <= (sc == 3), "scenario %d, row %d: not a grey: %06x", sc, y, c & 0xFFFFFF);
            before = got;
            between_steps += fabs(got - v * step) > 2;
            if (!most) {
                CHECK(abs(got - (int)(v * step + 0.5)) <= 0, "scenario %d, row %d: %d, not the step's %d", sc, y, got, (int)(v * step + 0.5));
                continue;
            }
            CHECK(fabs(got - v * step) <= d * step / 2 + 1, "scenario %d, %s, row %d: %d, the game's %.0f", sc, border ? "border" : "backdrop", y, got,
                  v * step);
            if (y == 0)
                continue;
            if (was > most)
                CHECK(apart > (was - 1) * step - 2, "scenario %d, %s, row %d: an edge of %d levels", sc, border ? "border" : "backdrop", y, apart);
            else        /* half the way between two steps over half a run */
                CHECK(apart <= d * step / run / ZOOM + 2, "scenario %d, %s, row %d: %d levels from the row above", sc, border ? "border" : "backdrop", y, apart);
        }
        CHECK(!most || between_steps > 100, "scenario %d, %s: only %d rows between the game's steps", sc, border ? "border" : "backdrop", between_steps);
    }
}

static void update(const npce_input *in)
{
    static int checked;
    (void)in;
    if (pics > checked) {
        int w = 0, h = 0;
        const uint32_t *p = npce_picture_read(&w, &h);
        check(checked++, p, w, h);
    }
    if (checked == SCENARIOS) {
        printf("shades_smooth: %s\n", failed ? "FAILED" : "ok");
        fflush(stdout);
        exit(failed);
    }
}

static void shutdown(void) { update(NULL); }

int main(int argc, char **argv)
{
    static const npce_game g = { .id = "shades-smooth", .update_hz = 60, .update = update, .draw = draw, .shutdown = shutdown };
    return npce_run(&g, argc, argv);
}
