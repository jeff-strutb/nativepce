/* feature.c: stage 8's feature check (docs/api.md 7, 8 and 10): input replayed by update, the picture under a window
 * pixel, typed text, saves and the game's packaged files, each held to values worked out by hand. One part a run,
 * chosen by --part; tests/feature/feature.py runs the parts, compares runs and looks at the files they leave.
 * Prints "ok ..." or "FAIL ..." for each check and exits 1 on any failure.
 *
 *   --part replay    with --input tests/feature/replay.txt: each update's devices and text as tabled below (text input
 *                    on from update 6's input to update 10's: 1.2, typed text kept only while on); --log FILE
 *                    writes each update's input and the game's state, for runs to be compared; --jitter sleeps a
 *                    random while in update, draw and jobs (thread timing varied); --plant-time puts real time into
 *                    the state (a game made to depend on timing, to show the comparison fails); --window: the
 *                    picture's place is checked at the window's centre, not by the headless values
 *   --part save1     saves written, one deleted, one written twice; --part save2 (a later process) reads them back
 *   --part limit     the size limit, the room left and the list, against a save folder feature.py has filled;
 *                    --part limit2 the folder at start
 *   --part names     saves with unusual names listed in byte order; --part names2 (a later process) the same list
 *   --part block     a save written to a FIFO feature.py made (--fifo PATH), then another (--after PATH): the game runs
 *                    on while the first waits, and the second is not written before it
 *   --part folder    one save, and npce_save_in_game_folder (--in-game asks for the game's folder; --expect 0 or 1;
 *                    --carried TEXT: what the save read before it is written, carried from the system's folder)
 *   --part asset     the packaged files read back, a missing one reported
 *   --part place     with --input tests/feature/place.txt (1.2): places given in the picture's pixels read back by
 *                    npce_window_to_picture as given, at any window size (--aspect W/H opens the window at another
 *                    shape); headless, their window pixels as worked out below; --log FILE writes what the game read
 *   --part pause     npce_pause (api.md 1): in a window, no update while it is on, pictures going on, and no updates
 *                    caught up after it is turned off from draw; headless, ignored
 *   --part calls     (after stage 16) the calls no other part holds, headless, with --input tests/feature/calls.txt and
 *                    --sound FILE: key names (the engine's table, api.md 7, 13); a replayed controller's name and
 *                    label "" and an absent one's (api.md 13); npce_cores at least 1, the same every time, and the
 *                    machine's online processors where POSIX gives them (host_posix.c's rule); full screen headless
 *                    (api.md 5: both read 0, and asking changes nothing); a group of jobs begun and waited for, two at
 *                    once waited in the other order, and none for no jobs (api.md 2); the profiler's zones (api.md 9:
 *                    named, nested, summed, at most NPCE_PROFILE_ZONES, a zone's time at least the time it was busy);
 *                    the music code's messages (api.md 6.1, 6.5: each update's number, received in order, each at the
 *                    first tick the sound after its update runs); and npce_sound_mute, which feature.py reads in the
 *                    sound file */
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "npce/npce.h"

static int failed, checks;
#define CHECK(c, ...)                                                                                                   \
    do {                                                                                                                \
        checks++;                                                                                                       \
        if (!(c)) {                                                                                                     \
            failed = 1;                                                                                                 \
            printf("FAIL %s:%d: ", part, __LINE__);                                                                     \
            printf(__VA_ARGS__);                                                                                        \
            printf("\n");                                                                                               \
        }                                                                                                               \
    } while (0)

static const char *part = "", *log_path, *fifo_path, *after_path, *carried;
static int jitter, plant_time, windowed, in_game, expect_folder = -1;
static float window_aspect;
static FILE *log_file;

/* ---- time and jitter (the test's own; never the game state's) ---- */
static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + ts.tv_nsec * 1e-9;
}

static unsigned jitter_state;
static void jitter_sleep(unsigned max_us)
{
    unsigned r;
    if (!jitter)
        return;
    r = __atomic_add_fetch(&jitter_state, 0x9E3779B9u, __ATOMIC_RELAXED);
    r ^= r >> 15;
    r *= 0x2C1B3C6Du;
    r ^= r >> 12;
    usleep(r % (max_us + 1));
}

/* ---- the replay: what each update must receive, worked out by hand from tests/feature/replay.txt ---- */
static void key(npce_input *w, int vk, int held, int pressed, int released)
{
    if (held)
        w->keys[vk >> 5] |= 1u << (vk & 31);
    if (pressed)
        w->keys_pressed[vk >> 5] |= 1u << (vk & 31);
    if (released)
        w->keys_released[vk >> 5] |= 1u << (vk & 31);
}

static void ctl(npce_input *w, int c, unsigned buttons, float lx, float ly, float rx, float ry, float lt, float rt, unsigned seq)
{
    w->controller[c].on = 1;
    w->controller[c].buttons = (uint16_t)buttons;
    w->controller[c].lx = lx;
    w->controller[c].ly = ly;
    w->controller[c].rx = rx;
    w->controller[c].ry = ry;
    w->controller[c].lt = lt;
    w->controller[c].rt = rt;
    w->controller[c].seq = seq;
}

static void pointer(npce_input *w, float x, float y, float dx, float dy, int buttons)
{
    w->pointer.x = x;
    w->pointer.y = y;
    w->pointer.dx = dx;
    w->pointer.dy = dy;
    w->pointer.buttons = (uint8_t)buttons;
    w->pointer.inside = 1;
}

static void finger(npce_input *w, int id, float x, float y)
{
    w->touch[w->touches].id = id;
    w->touch[w->touches].x = x;
    w->touch[w->touches].y = y;
    w->touches++;
}

/* update u's input, and the text typed for it */
static void want(uint64_t u, npce_input *w, const char **text)
{
    memset(w, 0, sizeof *w);
    *text = "";
    switch (u) {
    case 0: /* line 0: Z goes down; text input is off, so it types nothing, now or later */
        key(w, 0x5A, 1, 1, 0);
        break;
    case 1:
        key(w, 0x5A, 1, 0, 0);
        break;
    case 2: /* line 2: Right goes down; eight controllers come on, each its first connection (seq 1) */
        key(w, 0x5A, 1, 0, 0);
        key(w, 0x27, 1, 1, 0);
        ctl(w, 0, 0x0001, 0, 0, 0, 0, 0, 0, 1);
        ctl(w, 1, 0x0002, 0, 0, 0, 0, 0, 0, 1);
        ctl(w, 2, 0x0004, 0, 0, 0, 0, 0, 0, 1);
        ctl(w, 3, 0x0008, 0, 0, 0, 0, 0, 0, 1);
        ctl(w, 4, 0x0010, 0, 0, 0, 0, 0, 0, 1);
        ctl(w, 5, 0x0FF0, 0, 0, 0, 0, 0, 0, 1);
        ctl(w, 6, 0xF000, 0, 0, 0, 0, 0, 0, 1);
        ctl(w, 7, 0xFFFF, 0, 0, 0, 0, 0, 0, 1);
        break;
    case 3: /* line 3: Z goes up; five six-button pads (0-4 still connected, seq 1), 5-7 gone; the pointer
               appears at (100, 50) with the left button, no movement (it was not over the window) */
    case 4:
        key(w, 0x27, 1, 0, 0);
        if (u == 3)
            key(w, 0x5A, 0, 0, 1);
        ctl(w, 0, 0xF0FF, 0.5f, -0.25f, 1, -1, 0.75f, 0.125f, 1);
        ctl(w, 1, 0x1001, 0, 0, 0, 0, 0, 0, 1);
        ctl(w, 2, 0x2082, 0, 0, 0, 0, 0, 0, 1);
        ctl(w, 3, 0x40F0, 0, 0, 0, 0, 0, 0, 1);
        ctl(w, 4, 0x800C, 0, 0, 0, 0, 0, 0, 1);
        pointer(w, 100, 50, 0, 0, 1);
        break;
    case 5: /* line 5: Right goes up, every controller gone; the pointer moves (3.5, -4) with left and right; two
               fingers */
        key(w, 0x27, 0, 0, 1);
        pointer(w, 103.5f, 46, 3.5f, -4, 3);
        finger(w, 7, 10, 20);
        finger(w, 9, 30.25f, 40);
        break;
    case 6: /* line 6: the pointer still, no buttons; finger 7 lifted, 9 moved; controller 4 back (its second
               connection, seq 2) with a stick, 5 back (seq 2) with a trigger */
        pointer(w, 103.5f, 46, 0, 0, 0);
        finger(w, 9, 31, 41);
        ctl(w, 4, 0x0100, -1, 1, 0, 0, 0, 0, 2);
        ctl(w, 5, 0, 0, 0, 0, 0, 1, 0, 2);
        break;
    case 7: /* line 7: Return, H and I go down and type, in the order of their codes (text input on from update 6) */
    case 8:
        key(w, 0x0D, 1, u == 7, 0);
        key(w, 0x48, 1, u == 7, 0);
        key(w, 0x49, 1, u == 7, 0);
        if (u == 7)
            *text = "\rHI";
        break;
    case 9: /* line 9: nothing held; the three go up */
        key(w, 0x0D, 0, 0, 1);
        key(w, 0x48, 0, 0, 1);
        key(w, 0x49, 0, 0, 1);
        break;
    case 10:
    case 11:
        break;
    default: /* line 12, held to the end: Space, which types nothing (text input off from update 11), controller 2's
                second connection, the pointer still */
        key(w, 0x20, 1, u == 12, 0);
        ctl(w, 2, 0, 0.25f, 0.5f, 0, 0, 0, 0, 2);
        pointer(w, 10, 10, 0, 0, 4);
        break;
    }
}

static int same_input(const npce_input *a, const npce_input *b, char *why, size_t n)
{
    int k;
    for (k = 0; k < 8; k++)
        if (a->keys[k] != b->keys[k] || a->keys_pressed[k] != b->keys_pressed[k] || a->keys_released[k] != b->keys_released[k]) {
            snprintf(why, n, "keys word %d: held %08x pressed %08x released %08x, want %08x %08x %08x", k, a->keys[k],
                     a->keys_pressed[k], a->keys_released[k], b->keys[k], b->keys_pressed[k], b->keys_released[k]);
            return 0;
        }
    if (a->pointer.x != b->pointer.x || a->pointer.y != b->pointer.y || a->pointer.dx != b->pointer.dx ||
        a->pointer.dy != b->pointer.dy || a->pointer.wheel_x != b->pointer.wheel_x || a->pointer.wheel_y != b->pointer.wheel_y ||
        a->pointer.buttons != b->pointer.buttons || a->pointer.inside != b->pointer.inside) {
        snprintf(why, n, "pointer (%g, %g) moved (%g, %g) buttons %d inside %d, want (%g, %g) (%g, %g) %d %d", a->pointer.x,
                 a->pointer.y, a->pointer.dx, a->pointer.dy, a->pointer.buttons, a->pointer.inside, b->pointer.x, b->pointer.y,
                 b->pointer.dx, b->pointer.dy, b->pointer.buttons, b->pointer.inside);
        return 0;
    }
    if (a->touches != b->touches) {
        snprintf(why, n, "%d fingers, want %d", a->touches, b->touches);
        return 0;
    }
    for (k = 0; k < a->touches; k++)
        if (a->touch[k].id != b->touch[k].id || a->touch[k].x != b->touch[k].x || a->touch[k].y != b->touch[k].y) {
            snprintf(why, n, "finger %d: %d (%g, %g), want %d (%g, %g)", k, a->touch[k].id, a->touch[k].x, a->touch[k].y,
                     b->touch[k].id, b->touch[k].x, b->touch[k].y);
            return 0;
        }
    for (k = 0; k < 8; k++) {
        const __typeof__(a->controller[0]) *x = &a->controller[k], *y = &b->controller[k];
        if (x->on != y->on || x->style != y->style || x->buttons != y->buttons || x->lx != y->lx || x->ly != y->ly ||
            x->rx != y->rx || x->ry != y->ry || x->lt != y->lt || x->rt != y->rt || x->seq != y->seq || x->id != y->id) {
            snprintf(why, n, "controller %d: on %d style %d buttons %04x sticks (%g, %g) (%g, %g) triggers %g %g seq %u id %llu; "
                     "want %d %d %04x (%g, %g) (%g, %g) %g %g %u %llu", k, x->on, x->style, x->buttons, x->lx, x->ly, x->rx, x->ry,
                     x->lt, x->rt, x->seq, (unsigned long long)x->id, y->on, y->style, y->buttons, y->lx, y->ly, y->rx, y->ry,
                     y->lt, y->rt, y->seq, (unsigned long long)y->id);
            return 0;
        }
    }
    return 1;
}

/* the game's state: what a game makes of its input, update by update */
static uint64_t state = 1469598103934665603ull;
static double world_x, world_y;
static uint64_t job_sum;

static void fold(const void *p, size_t n)
{
    const unsigned char *c = (const unsigned char *)p;
    while (n--)
        state = (state ^ *c++) * 1099511628211ull;
}

static void job(void *context, uint32_t i)
{
    uint64_t *out = (uint64_t *)context;
    jitter_sleep(300);
    out[i] = (uint64_t)(i + 1) * 2654435761u;
}

static void replay_update(const npce_input *in)
{
    uint64_t u = npce_updates();
    npce_input w;
    const char *text;
    char got[64], why[512];
    uint32_t nt = npce_text_read(got, sizeof got - 1), c;
    uint64_t out[16];
    got[nt] = 0;
    jitter_sleep(2000);
    want(u, &w, &text);
    CHECK(same_input(in, &w, why, sizeof why), "update %llu: %s", (unsigned long long)u, why);
    CHECK(!strcmp(got, text), "update %llu: typed \"%s\", want \"%s\"", (unsigned long long)u, got, text);
    /* the game's world, moved by what it reads */
    for (c = 0; c < 8; c++)
        if (in->controller[c].on) {
            world_x += in->controller[c].lx * 3 + in->controller[c].rt;
            world_y += in->controller[c].ly * 3 - in->controller[c].lt;
        }
    world_x += in->pointer.dx;
    world_y += in->pointer.dy;
    npce_jobs(job, out, 16);
    for (c = 0; c < 16; c++)
        job_sum += out[c] * (u + 1);
    fold(in, sizeof *in);
    fold(got, nt);
    fold(&world_x, sizeof world_x);
    fold(&world_y, sizeof world_y);
    fold(&job_sum, sizeof job_sum);
    /* text input on in update 5 and off in update 10: kept from update 6's input to update 10's (api.md 7) */
    if (u == 5)
        npce_text_input(1);
    if (u == 10)
        npce_text_input(0);
    if (plant_time) {
        double t = npce_seconds();
        fold(&t, sizeof t);     /* PLANT (the game's, by --plant-time): real time in the game's state */
    }
    if (log_file) {
        int k;
        fprintf(log_file, "%llu keys", (unsigned long long)u);
        for (k = 0; k < 8; k++)
            fprintf(log_file, " %x/%x/%x", in->keys[k], in->keys_pressed[k], in->keys_released[k]);
        fprintf(log_file, " pointer %a %a %a %a %d %d touches %d", in->pointer.x, in->pointer.y, in->pointer.dx, in->pointer.dy,
                in->pointer.buttons, in->pointer.inside, in->touches);
        for (k = 0; k < in->touches; k++)
            fprintf(log_file, " %d:%a,%a", in->touch[k].id, in->touch[k].x, in->touch[k].y);
        for (k = 0; k < 8; k++)
            if (in->controller[k].on)
                fprintf(log_file, " c%d %x %a %a %a %a %a %a s%u", k, in->controller[k].buttons, in->controller[k].lx, in->controller[k].ly,
                        in->controller[k].rx, in->controller[k].ry, in->controller[k].lt, in->controller[k].rt, in->controller[k].seq);
        fprintf(log_file, " text %u world %a %a state %016llx\n", nt, world_x, world_y, (unsigned long long)state);
    }
}

/* the picture under a window pixel (api.md 7), headless: the screen is the window, a pixel for a pixel. The picture
   drawn (replay_draw): 256 x 224, borders 8 left, 8 right, 3 above, 13 below (a screen of 272 x 240), its pixels
   NPCE_PIXEL_256 (4 of the frame's units); from line 100, NPCE_PIXEL_512 (2 units), a left border of 16 and 512
   pixels a line. Worked out: a window x is 4 units a pixel, so column = floor(4x / units) - border, line = y - 3 */
static void picture_checks(void)
{
    static const struct { float x, y; int in; int32_t px, py; } at[] = {
        { 8.0f, 3.0f, 1, 0, 0 },          /* the picture's first pixel */
        { 7.99f, 3.0f, 0, 0, 0 },         /* the left border */
        { 263.5f, 50.0f, 1, 255, 47 },    /* the last pixel of line 47 */
        { 264.0f, 50.0f, 0, 0, 0 },       /* the right border */
        { 100.0f, 2.5f, 0, 0, 0 },        /* the border above */
        { 100.0f, 227.0f, 0, 0, 0 },      /* the border below: line 224 */
        { 100.0f, 226.99f, 1, 184, 223 }, /* the last line, NPCE_PIXEL_512: 400 units / 2 - 16 */
        { 8.0f, 103.0f, 1, 0, 100 },      /* line 100's first pixel: 32 units / 2 - 16 */
        { 135.75f, 103.0f, 1, 255, 100 }, /* 543 units: 271 - 16 */
        { 263.9f, 103.0f, 1, 511, 100 },  /* 1,055.6 units: 527 - 16, the line's last pixel */
        { 264.0f, 103.0f, 0, 0, 0 },      /* 1,056 units: column 512, past the line's width */
        { -0.5f, 50.0f, 0, 0, 0 },        /* outside the window */
        { 272.0f, 50.0f, 0, 0, 0 },
    };
    size_t i;
    for (i = 0; i < sizeof at / sizeof at[0]; i++) {
        int32_t px = -99, py = -99;
        int r = npce_window_to_picture(at[i].x, at[i].y, &px, &py);
        if (at[i].in)
            CHECK(r == 1 && px == at[i].px && py == at[i].py, "window (%g, %g): %d (%d, %d), want 1 (%d, %d)", at[i].x, at[i].y, r,
                  px, py, at[i].px, at[i].py);
        else
            CHECK(r == 0, "window (%g, %g): %d (%d, %d), want 0 (outside the picture)", at[i].x, at[i].y, r, px, py);
    }
}

static void replay_draw(void)
{
    npce_screen s;
    memset(&s, 0, sizeof s);
    s.width = 256;
    s.height = 224;
    s.border_left = 8;
    s.border_right = 8;
    s.border_top = 3;
    s.border_bottom = 13;
    npce_screen_set(&s);
    npce_line(100, NPCE_LINE_PIXEL_WIDTH, NPCE_PIXEL_512);
    npce_line(100, NPCE_LINE_BORDER_LEFT, 16);
    npce_line(100, NPCE_LINE_WIDTH, 512);
    jitter_sleep(2000);
}

/* ---- saves ---- */
static uint8_t pattern(uint32_t i, uint32_t seed) { return (uint8_t)((i * 131u + seed * 7u + (i >> 8)) & 255u); }

static void fill(uint8_t *b, uint32_t n, uint32_t seed)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        b[i] = pattern(i, seed);
}

static int is_pattern(const uint8_t *b, uint32_t n, uint32_t seed)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        if (b[i] != pattern(i, seed))
            return 0;
    return 1;
}

/* the list (api.md 8, 1.1) as "name=size,name=size", and whether it is want; the list printed for feature.py */
static const char *list_text(void)
{
    static char t[4096];
    char name[128];
    uint32_t i, n = npce_save_list(0, NULL, 0, NULL), size;
    size_t at = 0;
    t[0] = 0;
    for (i = 0; i < n && at < sizeof t - 200; i++) {
        npce_save_list(i, name, sizeof name, &size);
        at += (size_t)snprintf(t + at, sizeof t - at, "%s%s=%u", i ? "," : "", name, size);
    }
    return t;
}

#define LIST_IS(want, what) CHECK(!strcmp(list_text(), want), "%s: the list %s, want %s", what, list_text(), want)
#define SPACE_IS(want, what) CHECK(npce_save_space() == (uint32_t)(want), "%s: space %u, want %u", what, npce_save_space(), (uint32_t)(want))

static void save1(void)
{
    static uint8_t a[70000];
    uint8_t back[16];
    fill(a, sizeof a, 1);
    CHECK(npce_save_write("a.sav", a, sizeof a) == 0, "a.sav written");
    CHECK(npce_save_write("empty.sav", a, 0) == 0, "empty.sav written");
    CHECK(npce_save_write("order.sav", "first", 6) == 0, "order.sav written first");
    CHECK(npce_save_write("order.sav", "second", 7) == 0, "order.sav written second");
    CHECK(npce_save_write("gone.sav", "x", 1) == 0, "gone.sav written");
    npce_save_delete("gone.sav");
    CHECK(npce_save_read("gone.sav", back, sizeof back) == -1, "gone.sav reads as missing once deleted");
    CHECK(npce_save_read("never.sav", back, sizeof back) == -1, "a save never written reads as missing");
    CHECK(npce_save_in_game_folder() == 0, "headless: npce_save_in_game_folder is 0");
}

static void save2(void)
{
    static uint8_t a[70001];
    uint8_t back[16];
    int n;
    memset(a, 0, sizeof a);
    n = npce_save_read("a.sav", a, sizeof a);
    CHECK(n == 70000 && is_pattern(a, 70000, 1), "a.sav read back in a new run: %d bytes, %s", n,
          n == 70000 && is_pattern(a, 70000, 1) ? "the same" : "different");
    CHECK(npce_save_read("empty.sav", back, sizeof back) == 0, "empty.sav reads 0 bytes");
    memset(back, 0, sizeof back);
    n = npce_save_read("order.sav", back, sizeof back);
    CHECK(n == 7 && !strcmp((char *)back, "second"), "order.sav ends as the second write: %d \"%s\"", n, (char *)back);
    CHECK(npce_save_read("gone.sav", back, sizeof back) == -1, "gone.sav still missing in a new run");
    CHECK(npce_save_read("never.sav", back, sizeof back) == -1, "never.sav missing");
    n = npce_save_read("a.sav", a, 10);
    CHECK(n == 10 && is_pattern(a, 10, 1), "a.sav read into 10 bytes: %d", n);
}

/* the folder feature.py filled: old.sav 1,000 bytes, and .carried-over, log.txt and x.sav.new, which are not saves */
static void limit_part(void)
{
    static uint8_t b[200000];
    fill(b, sizeof b, 3);
    SPACE_IS(UINT32_MAX, "at start, no limit");
    LIST_IS("old.sav=1000", "at start (.carried-over, log.txt and x.sav.new are not saves)");
    npce_save_limit_set(2048);
    SPACE_IS(1048, "2,048 less old.sav's 1,000");
    CHECK(npce_save_write("a.sav", b, 1000) == 0, "1,000 + 1,000 = 2,000 of 2,048: written");
    SPACE_IS(48, "a.sav asked for");
    LIST_IS("a.sav=1000,old.sav=1000", "a.sav asked for");
    CHECK(npce_save_write("b.sav", b, 49) == -1, "+ 49 = 2,049: refused");
    SPACE_IS(48, "b.sav refused");
    LIST_IS("a.sav=1000,old.sav=1000", "b.sav refused");
    CHECK(npce_save_write("b.sav", b, 48) == 0, "+ 48 = 2,048: written");
    SPACE_IS(0, "the saves fill 2,048");
    CHECK(npce_save_write("a.sav", b, 1001) == -1, "a.sav as 1,001 = 2,049: refused");
    CHECK(npce_save_write("a.sav", b, 900) == 0, "a.sav as 900 = 1,948: written");
    SPACE_IS(100, "a.sav 900");
    LIST_IS("a.sav=900,b.sav=48,old.sav=1000", "a.sav written again as 900");
    npce_save_delete("old.sav");
    SPACE_IS(1100, "old.sav deleted");
    LIST_IS("a.sav=900,b.sav=48", "old.sav deleted");
    CHECK(npce_save_write("c.sav", b, 1100) == 0, "old.sav deleted, 948 + 1,100 = 2,048: written");
    CHECK(npce_save_write("d.sav", b, 1) == -1, "+ 1 = 2,049: refused");
    SPACE_IS(0, "c.sav 1,100");
    npce_save_limit_set(131072);
    SPACE_IS(129024, "131,072 less 2,048");
    CHECK(npce_save_write("big.sav", b, 129024) == 0, "a Memory Base 128's 131,072: 2,048 + 129,024: written");
    CHECK(npce_save_write("d.sav", b, 1) == -1, "+ 1 = 131,073: refused");
    SPACE_IS(0, "big.sav fills 131,072");
    LIST_IS("a.sav=900,b.sav=48,big.sav=129024,c.sav=1100", "big.sav (b.sav before it: '.' before 'i')");
    npce_save_limit_set(0);
    SPACE_IS(UINT32_MAX, "the limit taken off");
    CHECK(npce_save_write("huge.sav", b, 200000) == 0, "no limit: 200,000 more written");
    LIST_IS("a.sav=900,b.sav=48,big.sav=129024,c.sav=1100,huge.sav=200000", "huge.sav");
    {
        uint8_t back[1001];
        CHECK(npce_save_read("a.sav", back, sizeof back) == 900, "a.sav is the 900 written, not the 1,001 refused");
        CHECK(npce_save_read("d.sav", back, sizeof back) == -1, "d.sav, refused twice, was never written");
    }
}

/* a new run: the saves on disk are 900 + 48 + 1,100 + 129,024 + 200,000 = 331,072 bytes */
static void limit2_part(void)
{
    uint8_t b[4] = { 1, 2, 3, 4 };
    LIST_IS("a.sav=900,b.sav=48,big.sav=129024,c.sav=1100,huge.sav=200000", "a new run: the folder at start");
    npce_save_limit_set(331073);
    SPACE_IS(1, "331,073 less 331,072");
    CHECK(npce_save_write("e.sav", b, 1) == 0, "331,072 read at start + 1 = 331,073: written");
    CHECK(npce_save_write("f.sav", b, 1) == -1, "+ 1 more: refused");
    SPACE_IS(0, "e.sav fills it");
    LIST_IS("a.sav=900,b.sav=48,big.sav=129024,c.sav=1100,e.sav=1,huge.sav=200000", "e.sav written, f.sav refused");
    npce_save_limit_set(2048);
    SPACE_IS(0, "a limit under the saves already there: 0, not less");
}

/* names: unusual characters, none a Windows file name refuses, and a 127-byte name. In byte order: '#' 0x23, '1' 0x31,
   'U' 0x55, 'a' 0x61, 'n' 0x6E, 'w' 0x77, '~' 0x7E, then the UTF-8 of u-umlaut, 0xC3 0xBC */
static char long_name[128];
static const char *const odd[] = { "with space.sav", "Upper.sav", "\xC3\xBCmlaut-\xC3\x9F.sav", "100%.sav", "a,b;c=d'e",
                                   "#hash(1)[2]{3}", "~tilde&amp", long_name };
#define ODD_LIST "#hash(1)[2]{3}=6,100%%.sav=4,Upper.sav=2,a,b;c=d'e=5,%s=8,with space.sav=1,~tilde&amp=7,\xC3\xBCmlaut-\xC3\x9F.sav=3"

static void names_want(char *want, size_t n)
{
    memset(long_name, 'n', 123);
    memcpy(long_name + 123, ".sav", 5);
    snprintf(want, n, ODD_LIST, long_name);
}

static void names_part(void)
{
    char want[1024], back[16];
    uint32_t i;
    names_want(want, sizeof want);
    LIST_IS("", "a new folder");
    for (i = 0; i < sizeof odd / sizeof odd[0]; i++)
        CHECK(npce_save_write(odd[i], "12345678", i + 1) == 0, "%s written", odd[i]);
    CHECK(npce_save_write("x.sav", "x", 1) == 0, "x.sav written");
    npce_save_delete("x.sav");
    LIST_IS(want, "the names asked for, x.sav deleted");
    CHECK(npce_save_list(8, back, sizeof back, &i) == 8 && back[0] == 0 && i == 0, "past the last: \"\" and 0, 8 saves");
    printf("list %s\n", list_text());
}

static void names2_part(void)
{
    char want[1024], back[16];
    uint32_t i;
    names_want(want, sizeof want);
    LIST_IS(want, "a new run: the same list from the folder");
    for (i = 0; i < sizeof odd / sizeof odd[0]; i++)
        CHECK(npce_save_read(odd[i], back, sizeof back) == (int)i + 1 && !memcmp(back, "12345678", i + 1),
              "%s read back by its name", odd[i]);
    printf("list %s\n", list_text());
}

/* block: the writer is held on a FIFO until the reader thread opens it, 60 updates after the write is asked for */
static atomic_ullong updates_now;
static atomic_int reader_done;
static unsigned long long opened_at, written_at;
static double write_ms, reader_waited_s;
static size_t reader_got;
static int reader_same;
static uint8_t block_data[4096];

static void *reader(void *arg)
{
    double t0 = now_s();
    FILE *f;
    uint8_t buf[8192];
    (void)arg;
    while (atomic_load(&updates_now) < written_at + 60 && now_s() - t0 < 3.0)
        usleep(200);
    opened_at = atomic_load(&updates_now);
    reader_waited_s = now_s() - t0;
    if ((f = fopen(fifo_path, "rb"))) {
        size_t k;
        while (reader_got < sizeof buf && (k = fread(buf + reader_got, 1, sizeof buf - reader_got, f)) > 0)
            reader_got += k;
        fclose(f);
    }
    reader_same = reader_got == sizeof block_data && !memcmp(buf, block_data, sizeof block_data);
    atomic_store(&reader_done, 1);
    return NULL;
}

static pthread_t reader_t;
static int reader_started, after_seen_early = -1;

static void block_update(void)
{
    uint64_t u = npce_updates();
    atomic_store(&updates_now, u);
    if (u == 1) {
        double t0;
        fill(block_data, sizeof block_data, 5);
        written_at = u;
        pthread_create(&reader_t, NULL, reader, NULL);
        reader_started = 1;
        t0 = now_s();
        CHECK(npce_save_write("slow.sav", block_data, sizeof block_data) == 0, "slow.sav asked for");
        write_ms = (now_s() - t0) * 1e3;
        CHECK(npce_save_write("after.sav", "after", 6) == 0, "after.sav asked for");
        npce_save_limit_set(10000);
        SPACE_IS(5898, "both writes asked for: 10,000 less 4,096 and 6");
        LIST_IS("after.sav=6,slow.sav=4096", "both writes asked for (slow.sav.new, the FIFO, is not a save)");
    }
    if (u == 30) {
        /* the writer is still held on slow.sav: after.sav, asked for after it, must not be on disk yet */
        after_seen_early = access(after_path, F_OK) == 0;
        SPACE_IS(5898, "update 30, both writes still waiting");
        LIST_IS("after.sav=6,slow.sav=4096", "update 30, both writes still waiting");
    }
    if (reader_started && atomic_load(&reader_done) && u > written_at + 61)
        npce_quit();
}

static void block_end(void)
{
    if (reader_started)
        pthread_join(reader_t, NULL);
    printf("     npce_save_write returned in %.3f ms; the write waited %.3f s, through %llu updates the game ran meanwhile\n",
           write_ms, reader_waited_s, opened_at - written_at);
    CHECK(write_ms < 5.0, "npce_save_write returned in %.3f ms (under 5 ms)", write_ms);
    CHECK(opened_at - written_at >= 60, "the game ran %llu updates while the write waited (at least 60)", opened_at - written_at);
    CHECK(reader_done && reader_same, "the write was taken whole: %zu bytes, %s", reader_got, reader_same ? "the same" : "different");
    CHECK(after_seen_early == 0, "after.sav not written while slow.sav, asked for first, waited (seen: %d)", after_seen_early);
}

/* ---- the save folder ---- */
static void folder_part(void)
{
    char back[64];
    int n;
    CHECK(npce_save_in_game_folder() == expect_folder, "npce_save_in_game_folder %d, want %d", npce_save_in_game_folder(), expect_folder);
    memset(back, 0, sizeof back);
    n = npce_save_read("where.sav", back, sizeof back - 1);
    if (carried)
        CHECK(n >= 0 && !strcmp(back, carried), "where.sav before writing: %d \"%s\", want \"%s\"", n, back, carried);
    CHECK(npce_save_write("where.sav", in_game ? "game" : "system", in_game ? 4 : 6) == 0, "where.sav written");
}

/* ---- the game's packaged files: data.bin, byte i (i x 37 + 11) mod 256, 1,000 bytes; sub/nested.txt ---- */
static void asset_part(void)
{
    uint8_t b[400];
    uint32_t got[6], i, total = 0, ok = 1;
    npce_asset a = npce_asset_open("data.bin");
    CHECK(a.id != 0, "data.bin opened");
    for (i = 0; i < 6; i++) {
        uint32_t k;
        got[i] = npce_asset_read(a, b, 300);
        for (k = 0; k < got[i]; k++)
            if (b[k] != (uint8_t)(((total + k) * 37 + 11) & 255))
                ok = 0;
        total += got[i];
    }
    CHECK(got[0] == 300 && got[1] == 300 && got[2] == 300 && got[3] == 100 && got[4] == 0 && got[5] == 0,
          "data.bin read by 300: %u %u %u %u %u %u, want 300 300 300 100 0 0", got[0], got[1], got[2], got[3], got[4], got[5]);
    CHECK(ok && total == 1000, "data.bin byte for byte: %u bytes, %s", total, ok ? "the same" : "different");
    npce_asset_close(a);
    a = npce_asset_open("sub/nested.txt");
    memset(b, 0, sizeof b);
    i = npce_asset_read(a, b, sizeof b);
    CHECK(a.id != 0 && i == 13 && !memcmp(b, "nested asset\n", 13), "sub/nested.txt: id %u, %u bytes", a.id, i);
    npce_asset_close(a);
    a = npce_asset_open("missing.bin");
    CHECK(a.id == 0, "missing.bin: id %u, want 0 (not found)", a.id);
    CHECK(npce_asset_read(a, b, 10) == 0, "reading the missing file gives 0 bytes");
}

/* ---- places in the picture's pixels (api.md 7, 1.2), tests/feature/place.txt; the picture is replay_draw's ---- */
typedef struct { int set, inside, buttons; int32_t px, py; float hx, hy; } place_want;
typedef struct { int id, pic; int32_t px, py; float hx, hy; } finger_want;

/* update u's pointer and fingers, from place.txt. A picture place: its pixel, and headless (the screen the window, a
   pixel for a pixel: x = units / 4 of the screen's 1,088) the middle of the units it covers: lines 0-99 of the
   picture 4 units a pixel from a left border of 8 (8 x 4 = 32 units), from line 100 2 units a pixel from a border of 16
   (32 units); y the line's middle, 3 lines below the screen's top. A window place (pointer=, touch=): as given */
static int place_table(uint64_t u, place_want *p, finger_want *f)
{
    memset(p, 0, sizeof *p);
    if (u < 10)
        return 0;                                    /* nothing held before line 10 */
    if (u < 12) {                                    /* (0, 0): units 32-36, so x 34 / 4 = 8.5 */
        *p = (place_want){ 1, 1, 1, 0, 0, 8.5f, 3.5f };
        return 0;
    }
    if (u < 14) {                                    /* (255, 47): units 1,052-1,056: x 263.5 */
        *p = (place_want){ 1, 1, 0, 255, 47, 263.5f, 50.5f };
        return 0;
    }
    if (u < 16) {                                    /* (511, 100): 2 units a pixel, units 1,054-1,056: x 263.75 */
        *p = (place_want){ 1, 1, 2, 511, 100, 263.75f, 103.5f };
        return 0;
    }
    if (u < 18) {                                    /* (184, 223): units 400-402: x 100.25; fingers (0, 100): units
                                                        32-34, x 8.25; (128, 60): units 544-548, x 136.5 */
        *p = (place_want){ 1, 1, 0, 184, 223, 100.25f, 226.5f };
        f[0] = (finger_want){ 3, 1, 0, 100, 8.25f, 103.5f };
        f[1] = (finger_want){ 4, 1, 128, 60, 136.5f, 63.5f };
        return 2;
    }
    if (u < 20) {                                    /* (256, 10): past line 10's 256 pixels: not over the window */
        *p = (place_want){ 1, 0, 1, 0, 0, 0, 0 };
        return 0;
    }
    if (u < 22) {                                    /* window pixels, as given, at any window size */
        *p = (place_want){ 0, 1, 1, 0, 0, 100.0f, 50.0f };
        f[0] = (finger_want){ 5, 0, 0, 0, 10.0f, 20.0f };
        return 1;
    }
    if (u < 24) {                                    /* (37, 150): units 106-108, x 26.75; a window finger; (300, 150):
                                                        units 632-634, x 158.25 */
        *p = (place_want){ 1, 1, 0, 37, 150, 26.75f, 153.5f };
        f[0] = (finger_want){ 6, 0, 0, 0, 30.0f, 40.0f };
        f[1] = (finger_want){ 7, 1, 300, 150, 158.25f, 153.5f };
        return 2;
    }
    return 0;                                        /* line 24: nothing held */
}

static void place_update(const npce_input *in)
{
    const uint64_t u = npce_updates();
    place_want p;
    finger_want f[10];
    int nf = place_table(u, &p, f), k;
    int32_t px = -1, py = -1;
    const int r = npce_window_to_picture(in->pointer.x, in->pointer.y, &px, &py);
    CHECK(in->pointer.inside == p.inside && in->pointer.buttons == p.buttons, "update %llu: pointer inside %d buttons %d, want %d %d",
          (unsigned long long)u, in->pointer.inside, in->pointer.buttons, p.inside, p.buttons);
    if (p.set && p.inside) {
        CHECK(r == 1 && px == p.px && py == p.py, "update %llu: the pointer at window (%g, %g) is the picture's (%d, %d) (%d), want (%d, %d)",
              (unsigned long long)u, in->pointer.x, in->pointer.y, px, py, r, p.px, p.py);
        if (!windowed)
            CHECK(in->pointer.x == p.hx && in->pointer.y == p.hy, "update %llu: headless, the pointer at (%g, %g), want (%g, %g)",
                  (unsigned long long)u, in->pointer.x, in->pointer.y, p.hx, p.hy);
    } else if (!p.set && p.inside) {
        CHECK(in->pointer.x == p.hx && in->pointer.y == p.hy, "update %llu: the window pointer at (%g, %g), want (%g, %g) as given",
              (unsigned long long)u, in->pointer.x, in->pointer.y, p.hx, p.hy);
    }
    CHECK(in->touches == nf, "update %llu: %d fingers, want %d", (unsigned long long)u, in->touches, nf);
    for (k = 0; k < nf && k < in->touches; k++) {
        int32_t fx = -1, fy = -1;
        const int fr = npce_window_to_picture(in->touch[k].x, in->touch[k].y, &fx, &fy);
        CHECK(in->touch[k].id == f[k].id, "update %llu: finger %d id %d, want %d", (unsigned long long)u, k, in->touch[k].id, f[k].id);
        if (f[k].pic) {
            CHECK(fr == 1 && fx == f[k].px && fy == f[k].py, "update %llu: finger %d at (%g, %g) is the picture's (%d, %d), want (%d, %d)",
                  (unsigned long long)u, k, in->touch[k].x, in->touch[k].y, fx, fy, f[k].px, f[k].py);
            if (!windowed)
                CHECK(in->touch[k].x == f[k].hx && in->touch[k].y == f[k].hy, "update %llu: headless, finger %d at (%g, %g), want (%g, %g)",
                      (unsigned long long)u, k, in->touch[k].x, in->touch[k].y, f[k].hx, f[k].hy);
        } else {
            CHECK(in->touch[k].x == f[k].hx && in->touch[k].y == f[k].hy, "update %llu: window finger %d at (%g, %g), want (%g, %g) as given",
                  (unsigned long long)u, k, in->touch[k].x, in->touch[k].y, f[k].hx, f[k].hy);
        }
    }
    /* what the game reads, the same at any window size: the picture's places, and window places as given */
    if (log_file) {
        fprintf(log_file, "%llu inside %d buttons %d", (unsigned long long)u, in->pointer.inside, in->pointer.buttons);
        if (p.set && in->pointer.inside)
            fprintf(log_file, " picture %d %d (%d)", px, py, r);
        else if (in->pointer.inside)
            fprintf(log_file, " window %a %a", in->pointer.x, in->pointer.y);
        for (k = 0; k < in->touches; k++) {
            int32_t fx = -1, fy = -1;
            if (k < nf && f[k].pic) {
                const int fr = npce_window_to_picture(in->touch[k].x, in->touch[k].y, &fx, &fy);
                fprintf(log_file, " finger %d picture %d %d (%d)", in->touch[k].id, fx, fy, fr);
            } else {
                fprintf(log_file, " finger %d window %a %a", in->touch[k].id, in->touch[k].x, in->touch[k].y);
            }
        }
        fprintf(log_file, "\n");
    }
    /* where the window put them: differs with the window's size, as it must */
    if (u == 12 || u == 16 || u == 22)
        printf("at update %llu: the pointer at window (%.3f, %.3f) in a window of %d x %d\n", (unsigned long long)u, in->pointer.x,
               in->pointer.y, npce_display_info().width, npce_display_info().height);
}

/* ---- npce_pause (api.md 1): the system's suspension ---- */
#define PAUSE_AT 30u
static uint64_t pause_updates_seen;        /* the last update run */
static int pause_on, pause_done;
static uint32_t paused_pictures, burst, pictures_after;
static double paused_since;
static uint64_t updates_at_last_picture;

static void pause_update(void)
{
    const uint64_t u = npce_updates();
    CHECK(!pause_on || !windowed, "update %llu ran while npce_pause was on, in a window", (unsigned long long)u);
    pause_updates_seen = u;
    if (u == PAUSE_AT) {
        npce_pause(1);
        pause_on = 1;
        paused_since = now_s();
    }
}

static void pause_draw(void)
{
    const uint64_t n = npce_updates();
    if (pause_on && windowed) {
        /* no update runs: every picture while paused comes after update 30, so npce_updates() stays 31 */
        CHECK(n == PAUSE_AT + 1, "a picture while paused: %llu updates, want %u", (unsigned long long)n, PAUSE_AT + 1);
        paused_pictures++;
        /* turned off from draw, the only call the game still gets, once 30 pictures and half a second have passed */
        if (paused_pictures >= 30 && now_s() - paused_since >= 0.5) {
            npce_pause(0);
            pause_on = 0;
            pause_done = 1;
            updates_at_last_picture = n;
        }
    } else if (pause_done && pictures_after < 60) {
        /* after it: the game's time went on from where it stopped, so no more than a picture's worth of updates
           between two pictures (a clock that ran on while paused would catch up 0.25 s, 15 updates, at once) */
        if (n - updates_at_last_picture > burst)
            burst = (uint32_t)(n - updates_at_last_picture);
        updates_at_last_picture = n;
        pictures_after++;
    }
}

static void pause_end(void)
{
    if (!strcmp(part, "pause")) {
        if (windowed) {
            CHECK(pause_done && paused_pictures >= 30, "paused: %u pictures drawn while no update ran (want at least 30), %s",
                  paused_pictures, pause_done ? "turned off from draw" : "never turned off");
            CHECK(pictures_after >= 10 && burst <= 3, "after it: at most %u updates between two of %u pictures, want at most 3 "
                  "(nothing caught up)", burst, pictures_after);
            printf("paused for %u pictures; after it, at most %u updates between two pictures\n", paused_pictures, burst);
        } else {
            CHECK(pause_updates_seen == 89 && pause_on, "headless: updates ran to %llu with npce_pause on from update %u, want 89 "
                  "(a run with no real time ignores it)", (unsigned long long)pause_updates_seen, PAUSE_AT);
        }
    }
}

/* ---- the calls no other part holds (after stage 16) ---- */
#define CALLS_MESSAGES 40
static uint32_t calls_cores;
static uint32_t music_ticks, got_n, got[CALLS_MESSAGES + 8], got_at[CALLS_MESSAGES + 8];
static uint32_t results1[200], results2[50];
static char zone_names[NPCE_PROFILE_ZONES + 1][8];
static const char *const z_outer = "outer", *const z_inner = "inner", *const z_deep = "deep", *const z_after = "after";

static void busy(double ms)
{
    double end = now_s() + ms / 1000.0;
    while (now_s() < end)
        ;
}

static void job1(void *context, uint32_t i) { ((uint32_t *)context)[i] = i * i + 7; }
static void job2(void *context, uint32_t i) { ((uint32_t *)context)[i] = 3 * i + 1; }

/* the music code, at 240 ticks a second: a square wave on voice 0 from tick 0, muted from tick 120 (output sample
   24,000 at 48,000 Hz) to tick 240 (48,000); and each message taken, with the tick it was taken at. Nothing here
   waits, locks or prints (api.md 6.5): it writes only its own tables */
static void calls_tick(void)
{
    static const uint8_t square[32] = { 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31 };
    uint32_t now = music_ticks++, m;
    while (npce_music_receive(&m, sizeof m) == sizeof m) {
        if (got_n < CALLS_MESSAGES + 8) {
            got[got_n] = m;
            got_at[got_n] = now;
        }
        got_n++;
    }
    if (now == 0) {
        npce_psg_balance(15, 15);
        npce_psg_wave(0, square);
        npce_psg_period(0, 200);
        npce_psg_volume(0, 31, 15, 15);
        npce_psg_mode(0, NPCE_PSG_WAVE);
    } else if (now == 120) {
        npce_sound_mute(1);
    } else if (now == 240) {
        npce_sound_mute(0);
    }
}

static void calls_init(void)
{
    static const struct { npce_key k; const char *name; } names[] = {
        { 'A', "A" }, { 'Z', "Z" }, { '0', "0" }, { '9', "9" }, { 0x70, "F1" }, { 0x7B, "F12" }, { 0x08, "Backspace" },
        { 0x0D, "Return" }, { 0x10, "Shift" }, { 0x11, "Control" }, { 0x12, "Option" }, { 0x1B, "Escape" },
        { 0x20, "Space" }, { 0x25, "Left" }, { 0x28, "Down" }, { 0xBA, ";" }, { 0xBF, "/" },
        { 0x13, "" }, { 0x60, "" }, { 0x7C, "" }, { 0xFF, "" },  /* past the table: Pause, a pad's 0, F13, none */
    };
    size_t i;
    npce_display d;
    for (i = 0; i < sizeof names / sizeof names[0]; i++)
        CHECK(!strcmp(npce_key_name(names[i].k), names[i].name), "npce_key_name(0x%02x) is \"%s\", want \"%s\"",
              (unsigned)names[i].k, npce_key_name(names[i].k), names[i].name);
    calls_cores = npce_cores();
    CHECK(calls_cores >= 1, "npce_cores() %u, want at least 1", calls_cores);
#ifdef _SC_NPROCESSORS_ONLN
    {
        long n = sysconf(_SC_NPROCESSORS_ONLN);
        CHECK(calls_cores == (uint32_t)(n < 1 ? 1 : n), "npce_cores() %u, the machine's online processors %ld", calls_cores, n);
    }
#endif
    /* headless (api.md 5): no window, scale 1, no keyboard, not full screen, no switch; asking changes nothing */
    d = npce_display_info();
    CHECK(d.width == 0 && d.height == 0 && d.scale == 1.0f && !d.keyboard && !d.full_screen && !d.full_screen_switch,
          "headless display: %d x %d, scale %g, keyboard %d, full screen %d, switch %d; want 0 x 0, 1, 0, 0, 0", d.width,
          d.height, (double)d.scale, d.keyboard, d.full_screen, d.full_screen_switch);
    npce_full_screen(1);
    d = npce_display_info();
    CHECK(!d.full_screen && !d.full_screen_switch, "headless, npce_full_screen(1): full screen %d, switch %d; want 0, 0",
          d.full_screen, d.full_screen_switch);
    for (i = 0; i <= NPCE_PROFILE_ZONES; i++)
        snprintf(zone_names[i], sizeof zone_names[i], "z%02u", (unsigned)i);
}

static void calls_update(const npce_input *in)
{
    uint64_t u = npce_updates() + 1;    /* this update's number, the first 1 */
    npce_profile p;
    uint32_t i;
    /* calls.txt's controller 0: the south button down at the line of update 1 (a replay's controller may come with a press: the
       file says no more of it), the east one at 20, south up at 22, east up at 24; the replay's updates count from 0 */
    CHECK(in->controller[0].pressed == (u == 2 ? NPCE_CTL_SOUTH : u == 21 ? NPCE_CTL_EAST : 0) && in->controller[0].released == (u == 23 ? NPCE_CTL_SOUTH : u == 25 ? NPCE_CTL_EAST : 0),
          "update %u: controller 0 pressed %04x, released %04x", (unsigned)u, in->controller[0].pressed, in->controller[0].released);
    CHECK(!in->returned, "update %u: returned from the background, headless", (unsigned)u);
    if (u == 4) {
        /* nothing headless, and nothing said of it: no phone to knock, no background, no on-screen keyboard to type on */
        char typed[8] = "none";
        npce_knock(1.0f);
        npce_background_hold(1);
        npce_text_input(1);
        CHECK(npce_text_typed(typed, sizeof typed) == 0, "typed on no on-screen keyboard: \"%s\"", typed);
        npce_text_input(0);
        npce_background_hold(0);
    }
    if (u <= CALLS_MESSAGES) {
        uint32_t m = (uint32_t)u;
        npce_music_send(&m, sizeof m);
    }
    if (u == 2) {
        npce_display d;
        npce_full_screen(0);
        d = npce_display_info();
        CHECK(!d.full_screen, "headless, npce_full_screen(0): full screen %d, want 0", d.full_screen);
        CHECK(npce_cores() == calls_cores, "npce_cores() %u in update 2, %u in init", npce_cores(), calls_cores);
    }
    if (u == 3) {
        /* calls.txt's controller 0 is on from update 1; 5 never is; 8 is past the eight */
        CHECK(in->controller[0].on, "controller 0 not on from the replay");
        CHECK(!strcmp(npce_controller_name(0), "") && !strcmp(npce_controller_label(0, NPCE_CTL_SOUTH), ""),
              "a replayed controller: name \"%s\", label \"%s\"; want \"\" and \"\" (no device is there to name)",
              npce_controller_name(0), npce_controller_label(0, NPCE_CTL_SOUTH));
        CHECK(!in->controller[5].on && !strcmp(npce_controller_name(5), "") && !strcmp(npce_controller_label(5, NPCE_CTL_EAST), ""),
              "no controller 5: name \"%s\", label \"%s\"; want \"\" and \"\"", npce_controller_name(5),
              npce_controller_label(5, NPCE_CTL_EAST));
        CHECK(!strcmp(npce_controller_name(8), "") && !strcmp(npce_controller_label(8, NPCE_CTL_SOUTH), ""),
              "controller 8 (past the eight): name and label \"\"");
    }
    if (u == 5) {
        npce_job_group g1, g2, g0;
        memset(results1, 0, sizeof results1);
        memset(results2, 0, sizeof results2);
        g1 = npce_jobs_begin(job1, results1, 200);
        g2 = npce_jobs_begin(job2, results2, 50);
        g0 = npce_jobs_begin(job1, results1, 0);
        CHECK(g0.id == 0, "npce_jobs_begin of no jobs: group %u, want 0", g0.id);
        npce_jobs_wait(g0);                 /* nothing to wait for */
        npce_jobs_wait(g2);                 /* the second first */
        for (i = 0; i < 50; i++)
            CHECK(results2[i] == 3 * i + 1, "the second group's job %u: %u, want %u", i, results2[i], 3 * i + 1);
        npce_jobs_wait(g1);
        for (i = 0; i < 200; i++)
            CHECK(results1[i] == i * i + 7, "the first group's job %u: %u, want %u", i, results1[i], i * i + 7);
    }
    if (u == 10) {
        /* zones (api.md 9): outer 2 ms around inner 1 ms, then outer again 1 ms: summed, outer at least 4 ms, inner at
           least 1; an end with no zone begun is ignored. The zones are the last picture's and this update's: draw
           clears them, so they are this update's here */
        npce_profile_begin(z_outer);
        busy(2.0);
        npce_profile_begin(z_inner);
        busy(1.0);
        npce_profile_end();
        npce_profile_end();
        npce_profile_begin(z_outer);
        busy(1.0);
        npce_profile_end();
        npce_profile_end();
        p = npce_profile_frame();
        CHECK(p.zone_count == 2 && p.zones[0].name == z_outer && p.zones[1].name == z_inner,
              "zones: %u (%s, %s), want 2 (outer, inner)", p.zone_count, p.zone_count > 0 ? p.zones[0].name : "-",
              p.zone_count > 1 ? p.zones[1].name : "-");
        CHECK(p.zone_count == 2 && p.zones[0].ms >= 4.0 && p.zones[1].ms >= 1.0 && p.zones[0].ms >= p.zones[1].ms + 3.0,
              "zone times: outer %.3f ms (want at least 4: 2 + 1 + 1, summed), inner %.3f ms (at least 1)",
              p.zone_count > 0 ? p.zones[0].ms : -1.0, p.zone_count > 1 ? p.zones[1].ms : -1.0);
        CHECK(p.update_ms >= 0 && p.draw_ms >= 0 && p.engine_ms >= 0 && p.render_ms >= 0 && p.audio_ms == 0,
              "the frame: update %.3f, draw %.3f, engine %.3f, render %.3f, audio %.3f ms; want none below 0, and audio 0 "
              "headless (no audio thread)", p.update_ms, p.draw_ms, p.engine_ms, p.render_ms, p.audio_ms);
    }
    if (u == 11) {
        /* one more than NPCE_PROFILE_ZONES names: the last left out */
        for (i = 0; i <= NPCE_PROFILE_ZONES; i++) {
            npce_profile_begin(zone_names[i]);
            npce_profile_end();
        }
        p = npce_profile_frame();
        CHECK(p.zone_count == NPCE_PROFILE_ZONES && p.zones[0].name == zone_names[0] &&
              p.zones[NPCE_PROFILE_ZONES - 1].name == zone_names[NPCE_PROFILE_ZONES - 1],
              "%d names: %u zones, want %d, the first %d of them", NPCE_PROFILE_ZONES + 1, p.zone_count, NPCE_PROFILE_ZONES,
              NPCE_PROFILE_ZONES);
    }
    if (u == 12) {
        /* nested past the profiler's 16 levels and back: a zone after is still timed */
        for (i = 0; i < 20; i++)
            npce_profile_begin(z_deep);
        for (i = 0; i < 20; i++)
            npce_profile_end();
        npce_profile_begin(z_after);
        busy(1.0);
        npce_profile_end();
        p = npce_profile_frame();
        CHECK(p.zone_count == 2 && p.zones[1].name == z_after && p.zones[1].ms >= 1.0,
              "after 20 levels and back: %u zones, the second %s %.3f ms; want 2, after, at least 1", p.zone_count,
              p.zone_count > 1 ? p.zones[1].name : "-", p.zone_count > 1 ? p.zones[1].ms : -1.0);
    }
}

/* the messages: update u sends u (1 to 40); headless the sound up to update u is made after it, so u is taken at the
   first tick of that sound: tick 0 for update 1, and 4u - 3 after (ticks 4(u - 1) + 1 to 4u run with update u's
   sound: a tick is 200 output samples, an update 800, and a tick runs with the sound that reaches 17 samples past it,
   the band-limited steps' half and one, sound.c) */
static void calls_end(void)
{
    uint32_t i, bad = 0;
    if (strcmp(part, "calls"))
        return;
    CHECK(got_n == CALLS_MESSAGES, "the music code took %u messages, want %d", got_n, CALLS_MESSAGES);
    for (i = 0; i < got_n && i < CALLS_MESSAGES; i++)
        if (got[i] != i + 1 || got_at[i] != (i == 0 ? 0 : 4 * (i + 1) - 3)) {
            if (!bad++)
                printf("FAIL calls: message %u: %u at tick %u, want %u at tick %u\n", i, got[i], got_at[i], i + 1,
                       i == 0 ? 0 : 4 * (i + 1) - 3);
        }
    CHECK(!bad, "%u messages not as sent, in order, at the first tick after their update", bad);
    printf("messages: %u taken, in order, message u at tick 4u - 3 (the first at 0)%s\n", got_n, bad ? ": NOT" : "");
}

/* ---- the game ---- */
static void init(void)
{
    if (log_path && !(log_file = fopen(log_path, "w")))
        printf("FAIL cannot write %s\n", log_path);
    if (!strcmp(part, "save1"))
        save1();
    else if (!strcmp(part, "save2"))
        save2();
    else if (!strcmp(part, "limit"))
        limit_part();
    else if (!strcmp(part, "limit2"))
        limit2_part();
    else if (!strcmp(part, "folder"))
        folder_part();
    else if (!strcmp(part, "names"))
        names_part();
    else if (!strcmp(part, "names2"))
        names2_part();
    else if (!strcmp(part, "asset"))
        asset_part();
    else if (!strcmp(part, "calls"))
        calls_init();
}

static void update(const npce_input *in)
{
    if (!strcmp(part, "replay")) {
        replay_update(in);
        if (npce_updates() == 2) {
            if (!windowed) {
                picture_checks();
            } else {
                /* the window's centre is the screen's: 0.5 of 1,088 units is 544, on line 120 - 3 = 117, a line of
                   NPCE_PIXEL_512 from line 100: column 544 / 2 - 16 = 256 */
                npce_display d = npce_display_info();
                int32_t px = -1, py = -1;
                int r = npce_window_to_picture(d.width / 2.0f, d.height / 2.0f, &px, &py);
                CHECK(r == 1 && abs(px - 256) <= 1 && abs(py - 117) <= 1, "window %dx%d, its centre: %d (%d, %d), want (256, 117) within 1",
                      d.width, d.height, r, px, py);
                CHECK(npce_window_to_picture(-1, -1, NULL, NULL) == 0, "window (-1, -1) is outside the picture");
            }
        }
    } else if (!strcmp(part, "block")) {
        block_update();
    } else if (!strcmp(part, "place")) {
        place_update(in);
    } else if (!strcmp(part, "pause")) {
        pause_update();
    } else if (!strcmp(part, "calls")) {
        calls_update(in);
    }
}

static void draw(float between)
{
    (void)between;
    if (!strcmp(part, "replay") || !strcmp(part, "place"))
        replay_draw();
    else if (!strcmp(part, "pause"))
        pause_draw();
}

int main(int argc, char **argv)
{
    npce_game game = { "feature", "npce-feature", 60, init, update, draw, NULL, 0.0f, 0, { 0, NULL, 0, NULL }, 0, 0 };
    int i, r;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--part") && i + 1 < argc)
            part = argv[++i];
        else if (!strcmp(argv[i], "--log") && i + 1 < argc)
            log_path = argv[++i];
        else if (!strcmp(argv[i], "--fifo") && i + 1 < argc)
            fifo_path = argv[++i];
        else if (!strcmp(argv[i], "--after") && i + 1 < argc)
            after_path = argv[++i];
        else if (!strcmp(argv[i], "--carried") && i + 1 < argc)
            carried = argv[++i];
        else if (!strcmp(argv[i], "--expect") && i + 1 < argc)
            expect_folder = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--jitter"))
            jitter = 1;
        else if (!strcmp(argv[i], "--plant-time"))
            plant_time = 1;
        else if (!strcmp(argv[i], "--window"))
            windowed = 1;
        else if (!strcmp(argv[i], "--in-game"))
            in_game = 1;
        else if (!strcmp(argv[i], "--aspect") && i + 1 < argc)
            window_aspect = (float)atof(argv[++i]);
    }
    jitter_state = (unsigned)(now_s() * 1e6);
    game.save_in_game_folder = in_game;
    game.window_aspect = window_aspect;
    if (!strcmp(part, "calls")) {
        game.music.hz = 240;
        game.music.tick = calls_tick;
        game.music.queue_bytes = 256;
    }
    r = npce_run(&game, argc, argv);
    pause_end();
    calls_end();
    if (!strcmp(part, "block"))
        block_end();
    if (log_file)
        fclose(log_file);
    printf("%s %s: %d checks, npce_run %d\n", failed || r ? "FAIL" : "ok  ", part, checks, r);
    return failed || r ? 1 : 0;
}
