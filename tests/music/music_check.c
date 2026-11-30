/* music_check.c: plays a script of the music player's and the sample voices' calls through the engine's API
 * (docs/api.md 6.4 and 6.6), for tests/music/music.py. It names nothing of the console's and makes no sound of its own.
 *
 * The script, a line a call (numbers in decimal, data in hex):
 *   music HZ                                   the music code's rate (60 if none)
 *   limits PSG_VOICES SAMPLE_VOICES SAMPLE_BYTES
 *   sample ID FORMAT HEX                       npce_sample_load in init (FORMAT as npce_sample_format numbers it)
 *   track K ASSET                              npce_track_open in init; K numbers it for the lines below
 *   U N track_play K FROM LOOP LOOP_FROM | track_stop | track_pause ON | track_volume V | track_fade TO MS |
 *       track_close K                          a game-thread call in update N (the first update is 1)
 *   T N voice_play V SAMPLE START LENGTH RATE_MHZ ADPCM_RATE END | voice_stop V | voice_volume V L R |
 *       voice_fade V TO MS | voice_read V      a call by the music code at its tick N (the first tick is 0)
 *
 * It prints, at the end: for every update N, "R N id playing paused ended frame rate" (npce_track_read in that
 * update, before its calls); for every voice_read, "V tick v playing ended half left"; and "open K id rate"
 * for each track, and "adpcm_base N": NPCE_ADPCM_BASE_MHZ as this program was built with it (npce.h, 1.2). Run
 * headless: --headless --updates N --sound FILE.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "npce/npce.h"

#define MAX_LINES 65536
#define MAX_LOG 200000
static const char *script_path;
static char *game_line[MAX_LINES], *music_line[MAX_LINES];
static uint32_t game_at[MAX_LINES], music_at[MAX_LINES];
static int ngame, nmusic;
static npce_sample samples[256];
static npce_track tracks[64];
static char *assets[64];
static uint32_t music_hz = 60;
static npce_sound_limits limits;
static int have_limits;
static char (*log_r)[96], (*log_v)[96];
static int nr, nv;

static void fail(const char *what)
{
    fprintf(stderr, "music_check: %s\n", what);
    exit(1);
}

static uint8_t *hex(const char *s, size_t *n)
{
    size_t l = strlen(s), i;
    uint8_t *o = (uint8_t *)malloc(l / 2 + 1);
    static const char h[] = "0123456789abcdef";
    for (i = 0; i + 1 < l; i += 2) {
        const char *a = strchr(h, s[i]), *b = strchr(h, s[i + 1]);
        if (!a || !b)
            fail("bad hex");
        o[i / 2] = (uint8_t)((a - h) << 4 | (b - h));
    }
    *n = l / 2;
    return o;
}

static void read_script(void)
{
    FILE *f = fopen(script_path, "r");
    static char buf[1 << 22];
    if (!f)
        fail("cannot read the script");
    while (fgets(buf, sizeof buf, f)) {
        size_t n = strlen(buf);
        char *l;
        while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
            buf[--n] = 0;
        if (!n || buf[0] == '#')
            continue;
        l = strdup(buf);
        if (!strncmp(l, "U ", 2) || !strncmp(l, "T ", 2)) {
            char *sp = strchr(l + 2, ' ');
            uint32_t at = (uint32_t)strtoul(l + 2, NULL, 10);
            if (!sp)
                fail(l);
            if (l[0] == 'U') {
                if (ngame == MAX_LINES)
                    fail("too many lines");
                game_at[ngame] = at;
                game_line[ngame++] = sp + 1;
            } else {
                if (nmusic == MAX_LINES)
                    fail("too many lines");
                music_at[nmusic] = at;
                music_line[nmusic++] = sp + 1;
            }
        } else if (!strncmp(l, "music ", 6))
            music_hz = (uint32_t)strtoul(l + 6, NULL, 10);
        else if (!strncmp(l, "limits ", 7)) {
            unsigned a, b, c;
            if (sscanf(l + 7, "%u %u %u", &a, &b, &c) != 3)
                fail(l);
            limits.psg_voices = (uint16_t)a;
            limits.sample_voices = (uint16_t)b;
            limits.sample_bytes = c;
            have_limits = 1;
        } else if (!strncmp(l, "track ", 6)) {
            int k = atoi(l + 6);
            char *sp = strchr(l + 6, ' ');
            if (k < 0 || k >= 64 || !sp)
                fail(l);
            assets[k] = sp + 1;
        } else if (strncmp(l, "sample ", 7))
            fail(l);
        else {
            /* samples are loaded in init, from a second read */
            free(l);
        }
    }
    fclose(f);
}

static void init(void)
{
    FILE *f = fopen(script_path, "r");
    static char buf[1 << 22];
    int k;
    if (have_limits)
        npce_sound_limits_set(&limits);
    while (f && fgets(buf, sizeof buf, f)) {
        int id, fmt, at;
        size_t n;
        uint8_t *d;
        char *p;
        if (strncmp(buf, "sample ", 7))
            continue;
        if (sscanf(buf + 7, "%d %d %n", &id, &fmt, &at) != 2 || id <= 0 || id >= 256)
            fail(buf);
        p = buf + 7 + at;
        p[strcspn(p, "\r\n")] = 0;
        d = hex(p, &n);
        samples[id] = npce_sample_load(d, (uint32_t)n, (npce_sample_format)fmt);
        if (!samples[id].id)
            fail("a sample did not load");
        free(d);
    }
    if (f)
        fclose(f);
    for (k = 0; k < 64; k++)
        if (assets[k]) {
            tracks[k] = npce_track_open(assets[k]);
            printf("open %d %u\n", k, tracks[k].id);
        }
}

static void update(const npce_input *in)
{
    static int next;
    uint32_t u = (uint32_t)npce_updates() + 1;      /* this update's number, from 1 */
    npce_track_state s = npce_track_read();
    (void)in;
    if (nr < MAX_LOG)
        snprintf(log_r[nr++], 96, "R %u %u %u %u %u %llu %u", u, s.track.id, s.playing, s.paused, s.ended,
                 (unsigned long long)s.frame, s.rate);
    while (next < ngame && game_at[next] <= u) {
        const char *l = game_line[next++];
        unsigned a = 0, b = 0, c = 0;
        unsigned long long from = 0, lf = 0;
        if (sscanf(l, "track_play %u %llu %u %llu", &a, &from, &b, &lf) == 4)
            npce_track_play(tracks[a], from, (int)b, lf);
        else if (!strcmp(l, "track_stop"))
            npce_track_stop();
        else if (sscanf(l, "track_pause %u", &a) == 1)
            npce_track_pause((int)a);
        else if (sscanf(l, "track_volume %u", &a) == 1)
            npce_track_volume((uint8_t)a);
        else if (sscanf(l, "track_fade %u %u", &a, &c) == 2)
            npce_track_fade((uint8_t)a, c);
        else if (sscanf(l, "track_close %u", &a) == 1)
            npce_track_close(tracks[a]);
        else
            fail(l);
    }
}

static void tick(void)
{
    static uint32_t ticks;
    static int next;
    uint32_t now = ticks++;
    while (next < nmusic && music_at[next] <= now) {
        const char *l = music_line[next++];
        unsigned v, s, st, len, rate, ar, end, a, b;
        if (sscanf(l, "voice_play %u %u %u %u %u %u %u", &v, &s, &st, &len, &rate, &ar, &end) == 7) {
            npce_voice p;
            memset(&p, 0, sizeof p);
            p.sample = samples[s & 255];
            p.start = st;
            p.length = len;
            p.rate_mhz = rate;
            p.adpcm_rate = (uint8_t)ar;
            p.end = (uint8_t)end;
            npce_voice_play(v, &p);
        } else if (sscanf(l, "voice_stop %u", &v) == 1)
            npce_voice_stop(v);
        else if (sscanf(l, "voice_volume %u %u %u", &v, &a, &b) == 3)
            npce_voice_volume(v, (uint8_t)a, (uint8_t)b);
        else if (sscanf(l, "voice_fade %u %u %u", &v, &a, &b) == 3)
            npce_voice_fade(v, (uint8_t)a, b);
        else if (sscanf(l, "voice_read %u", &v) == 1) {
            npce_voice_state r = npce_voice_read(v);
            if (nv < MAX_LOG)                       /* kept, printed at the end (no file work here) */
                snprintf(log_v[nv++], 96, "V %u %u %u %u %u %u", now, v, r.playing, r.ended, r.half, r.left);
        } else
            fail(l);
    }
}

static void draw(float between) { (void)between; }

static void shutdown(void)
{
    int k;
    for (k = 0; k < nr; k++)
        puts(log_r[k]);
    for (k = 0; k < nv; k++)
        puts(log_v[k]);
    printf("adpcm_base %u\n", (unsigned)NPCE_ADPCM_BASE_MHZ);
}

int main(int argc, char **argv)
{
    static npce_game game;
    int i;
    for (i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--script"))
            script_path = argv[i + 1];
    if (!script_path) {
        fprintf(stderr, "usage: music_check --script FILE --headless --updates N --sound FILE\n");
        return 2;
    }
    log_r = calloc(MAX_LOG, sizeof *log_r);
    log_v = calloc(MAX_LOG, sizeof *log_v);
    if (!log_r || !log_v)
        fail("out of memory");
    read_script();
    game.title = "Music check";
    game.id = "npce-music-check";
    game.update_hz = 60;
    game.init = init;
    game.update = update;
    game.draw = draw;
    game.shutdown = shutdown;
    game.music.hz = music_hz;
    game.music.tick = tick;
    return npce_run(&game, argc, argv);
}
