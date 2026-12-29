/* shade.c: a backdrop that goes down the picture in the console's steps, under Cathode, as it is and asked for smooth
 * (npce_shades_smooth). Headless, at any size with about four rows or more to a line:
 *
 *   RR_SIZE=1300x1300 cathode_shade --headless --updates 24
 *
 * The backdrop (entry 0) goes from step 7 down to 0, a step each 28 lines. Scenarios: 0 Cathode, the game's own steps, each
 * seven eighths of them flat and a line from one step to the next; 1 asked for smooth: a line is never more than half a step
 * from its own, and never a quarter of one from the line above; 2 as 0 again, to the light. A line is measured by its light,
 * the beam's gaps and all. Prints FAIL and exits 1 on any difference. After nativeshvc's crt_shade.c (same owner and
 * licence). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "npce/npce.h"
#include "steady.h"

#define W 256
#define H 224
#define SCENARIOS 3
#define EACH 8                  /* pictures of each, so nothing of the one before is left in the phosphor */

static int failed, pics, read_so_far;
static double steps[H];

#define CHECK(c, ...) do { if (!(c)) { failed = 1; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int level(int l) { return 7 - l / 28; }

static void draw(float between)
{
    npce_screen s = { .width = W, .height = H, .aspect = NPCE_ASPECT_FILL };
    int l;

    (void)between;
    npce_picture_shader_set(NPCE_SHADER_CATHODE);
    npce_shades_smooth(pics / EACH == 1);
    npce_screen_set(&s);
    for (l = 0; l < H; l++)
        npce_line((uint32_t)l, NPCE_LINE_PALETTE, level(l) * 0x49);
    pics++;
}

/* a line's light, as the steps of 7 it stands for */
static double line_of(const uint32_t *p, int w, int h, int l)
{
    double a = (double)l * h / H, z = (double)(l + 1) * h / H, sum = 0, rows = 0;
    int x, y;
    for (y = (int)a; y < h && y < z; y++) {
        /* a row that two lines share counts for each by what it has of it */
        double part = fmin(y + 1, z) - fmax(y, a);
        for (x = w / 4; x < w * 3 / 4; x++)
            sum += part * pow((p[y * w + x] >> 8 & 255) / 255.0, 2.2);
        rows += part * (w * 3 / 4 - w / 4);
    }
    return pow(sum / rows, 1 / 2.2) * 7;
}

static void check(int sc, const uint32_t *p, int w, int h)
{
    double v[H], off = 0, most = 0, was = 0;
    int l;
    if (!p || h < 4 * H - 4) {
        CHECK(0, "scenario %d: a picture of %d x %d", sc, w, h);
        return;
    }
    for (l = 0; l < H; l++)
        v[l] = line_of(p, w, h, l);
    if (sc == 0)
        memcpy(steps, v, sizeof v);
    for (l = 8; l < H - 8; l++) {
        /* against the steps' own lines in their middles, where no other step's light reaches */
        off = fmax(off, fabs(v[l] - steps[l / 28 * 28 + 14]));
        most = fmax(most, fabs(v[l] - v[l - 1]));
        was = fmax(was, fabs(v[l] - steps[l]));
    }
    if (getenv("RR_SAY"))
        printf("scenario %d: off its step by %.3f, line to line %.3f, from the first %.3f\n", sc, off, most, was);
    if (sc == 1) {
        CHECK(off < 0.65 && off > 0.35, "smooth: a line is %.2f steps from its own", off);
        CHECK(most < 0.25, "smooth: %.2f of a step from line to line", most);
    } else
        CHECK(most > 0.6, "the game's steps: only %.2f of a step from line to line", most);
    if (sc == 2)
        CHECK(was < 0.02, "the steps again: %.2f of a step from the first time", was);
}

static void update(const npce_input *in)
{
    (void)in;
    if (pics == read_so_far)
        return;
    if (++read_so_far % EACH == 0) {
        int w = 0, h = 0;
        const uint32_t *p = npce_picture_read(&w, &h);
        check(read_so_far / EACH - 1, p, w, h);
        if (read_so_far / EACH == SCENARIOS) {
            printf("cathode_shade: %dx%d %s\n", w, h, failed ? "FAILED" : "ok");
            fflush(stdout);
            exit(failed);
        }
    }
}

static void shutdown(void) { update(NULL); }

int main(int argc, char **argv)
{
    static const npce_game g = { .id = "cathode-shade", .update_hz = 60, .update = update, .draw = draw, .shutdown = shutdown };
    steady(1);
    return npce_run(&g, argc, argv);
}
