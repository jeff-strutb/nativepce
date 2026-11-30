/* bench.c: stage 16's speed measure (tests/speed/speed.py). speed_run stands in for npce_run: a game compiled with
 * -Dnpce_run=speed_run (an example, unchanged, or tests/speed/scenes.c) runs as it would, and each picture the engine's
 * own profiler (npce_profile_frame, docs/api.md 9) is read and kept. At the end one line, SPEED followed by a JSON
 * object, gives each measure's count, median, mean, 95th percentile and largest, in milliseconds:
 *   engine    the game thread in the engine, building each picture (npce_profile.engine_ms)
 *   render    the render thread drawing each picture (npce_profile.render_ms): what the CPU spends handing the picture
 *             to the GPU, and any wait for a frame in flight; not the GPU's own time
 *   update, draw   the game's own code
 *   between   headless only: from the end of one update to the start of the next draw, which is the sound's work up to
 *             that update (in order on the game thread, sound.c) and the picture's start; the game's own code is outside it
 *   audio     with an audio device: the audio thread's time per second of sound, read every 60 pictures
 * The first 10 pictures are not counted (the GPU's programs made, the first uploads). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "npce/npce.h"

#undef npce_run
int npce_run(const npce_game *game, int argc, char **argv);

#define SKIP 10
typedef struct { double *v; size_t n, cap; } Series;
static Series s_engine, s_render, s_update, s_draw, s_between, s_audio;
static npce_game inner;
static uint64_t pictures;
static double update_end = -1;
static int headless;

static void add(Series *s, double v)
{
    if (s->n == s->cap) {
        s->cap = s->cap ? s->cap * 2 : 4096;
        if (!(s->v = (double *)realloc(s->v, s->cap * sizeof *s->v)))
            exit(70);
    }
    s->v[s->n++] = v;
}

static int cmp(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

static void put(const char *name, Series *s, int last)
{
    double sum = 0;
    size_t i;
    if (!s->n) {
        printf("\"%s\": null%s", name, last ? "" : ", ");
        return;
    }
    qsort(s->v, s->n, sizeof *s->v, cmp);
    for (i = 0; i < s->n; i++)
        sum += s->v[i];
    printf("\"%s\": {\"n\": %zu, \"median\": %.6f, \"mean\": %.6f, \"p95\": %.6f, \"max\": %.6f}%s", name, s->n,
           s->v[s->n / 2], sum / (double)s->n, s->v[(size_t)((double)(s->n - 1) * 0.95)], s->v[s->n - 1],
           last ? "" : ", ");
}

static void b_update(const npce_input *in)
{
    double t0 = npce_seconds(), t1;
    inner.update(in);
    t1 = npce_seconds();
    if (npce_updates() > SKIP)
        add(&s_update, (t1 - t0) * 1e3);
    update_end = t1;
}

static void b_draw(float between)
{
    double t0 = npce_seconds(), t1;
    npce_profile p = npce_profile_frame();      /* the last picture's engine and render times */
    if (headless && update_end >= 0 && pictures > SKIP)
        add(&s_between, (t0 - update_end) * 1e3);
    update_end = -1;
    if (pictures > SKIP + 1) {
        add(&s_engine, p.engine_ms);
        add(&s_render, p.render_ms);
    }
    if (!headless && pictures % 60 == 0 && pictures > SKIP && p.audio_ms > 0)
        add(&s_audio, p.audio_ms);
    inner.draw(between);
    t1 = npce_seconds();
    if (pictures > SKIP)
        add(&s_draw, (t1 - t0) * 1e3);
    pictures++;
}

static void b_shutdown(void)
{
    if (inner.shutdown)
        inner.shutdown();
    printf("SPEED {\"pictures\": %llu, \"updates\": %llu, ", (unsigned long long)pictures,
           (unsigned long long)npce_updates());
    put("engine", &s_engine, 0);
    put("render", &s_render, 0);
    put("update", &s_update, 0);
    put("draw", &s_draw, 0);
    put("between", &s_between, 0);
    put("audio", &s_audio, 1);
    printf("}\n");
    fflush(stdout);
}

int speed_run(const npce_game *game, int argc, char **argv)
{
    npce_game g = *game;
    int i;
    for (i = 1; i < argc; i++)
        if (!strcmp(argv[i], "--headless"))
            headless = 1;
    inner = *game;
    g.update = b_update;
    g.draw = b_draw;
    g.shutdown = b_shutdown;
    return npce_run(&g, argc, argv);
}
