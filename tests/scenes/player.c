/* player.c: plays a scene file (tests/scenes/scenes.py) through the engine's API (docs/api.md). It names
 * nothing of the console's: each line of the file is one npce_ call, made in draw (the picture) or by the music code
 * (the PSG). Run headless with the picture at the console's own size, so that a window pixel is a picture pixel:
 * RR_SIZE=WxH (the oracle's shot's size) and SCENE_ASPECT=-1 (NPCE_ASPECT_FILL), with --shots DIR.
 *
 * The PSG calls are made by the player's music code, on the audio thread, at the rate the file's `music` line names
 * (60 a second if none), each at the tick its `@T` prefix names (tick 0 if none). The player makes no picture or
 * sound of its own.
 *
 * Packaged (tests/scenes/package, built with PLAYER_PACKAGED) and run with no --scene, it plays the game's asset
 * scene.txt, read through npce_asset_*, its music code at 60 ticks a second: a test game for every platform.
 *
 * The file, a line a call (numbers in decimal, data in hex, words little-endian):
 *   screen W H PIXEL_WIDTH GREY BLANK BORDER_LEFT BORDER_RIGHT BORDER_TOP BORDER_BOTTOM
 *   limits CELLS_PER_LINE CLIP
 *   palette FIRST HEX                       9-bit colours
 *   tiles ID SIZE COUNT FIRST N HEX         a set of COUNT tiles, N of them written from FIRST, planar
 *   map ID W H HEX                          the console's map words
 *   layer N ENABLED TILES MAP SX SY OUTSIDE PLANES [SX_SUB SY_SUB]
 *   sprite SET X Y W H TILES CELL PALETTE IN_FRONT HFLIP VFLIP PLANES [X_SUB Y_SUB]
 *   sprites_show SET ON
 *   image ID W H FORMAT HEX                 an image (npce_image_format: 0 indexed, a byte a texel; 1 full colour,
 *                                           0xAARRGGBB words), made in init
 *   layer_image N ID                        layer N shows image ID, enabled, scroll 0
 *   layer_list N W H X0 Y0 X1 Y1 X2 Y2 COLOUR   layer N shows a draw list W x H, one triangle of that colour
 *                                           (0xAARRGGBB, hex), filled each picture
 *   windows RIGHT1 RIGHT2 R0 R1 R2 R3       npce_windows_set: each region (NPCE_REGION_* order) packed as
 *                                           NPCE_LINE_REGION's value, hide_first | hide_second << 1 | order << 2
 *   line LINE FIELD VALUE                   npce_line: FIELD as npce_line_field numbers it
 *   line_from LINE COLUMN FIELD VALUE       npce_line_from
 *   music HZ                                the music code's rate (docs/api.md 6.2)
 *   sound_limits PSG_VOICES                 npce_sound_limits_set
 *   sample ID FORMAT HEX                    npce_sample_load in init: FORMAT as npce_sample_format numbers it
 *   [@T] psg_balance L R | psg_wave V HEX | psg_period V P | psg_volume V LEVEL L R | psg_mode V MODE |
 *        psg_direct V STEP | psg_play V SAMPLE RATE_MHZ | psg_noise V ON RATE | psg_lfo DEPTH RATE HOLD | mute ON |
 *        read V                             a PSG call at tick T; `read` prints npce_psg_read's step and output
 *                                           (tests/scenes/own.py holds them, and SCENE_EVENTS=1's sprite events)
 *
 * Checks by hand: SCENE_MESSAGES=1 sends the update's number to the music code every update (npce_music_send) and
 * prints at the end what it received and whether in order; SCENE_AUDIO_CALL=NAME makes the music code's first tick
 * call a game-thread call that waits, allocates or reads a file (npce_picture_read, npce_sample_load,
 * npce_asset_open), which the engine must report.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "npce/npce.h"

#define MAX_SETS 8
#define MAX_LINES 4096
#define MAX_SPRITES 1024
static npce_tiles tiles[MAX_SETS];
static npce_map maps[MAX_SETS];
static npce_image images[MAX_SETS];
static npce_draw_list lists[2];
static char *lines_of[MAX_LINES], *sound_of[MAX_LINES];
static uint32_t sound_tick[MAX_LINES];
static int nlines, nsound;
#define MAX_SAMPLES_ 256
static npce_sample sample_of[MAX_SAMPLES_];
static uint32_t received, received_bad, sent;
static const char *scene_path;
static char *scene_text;   /* the whole file (or, packaged, the game's asset scene.txt) */

/* the next line of the text at *p into buf (with its newline), 0 at the end */
static int next_line(const char **p, char *buf, size_t cap)
{
    size_t n = 0;
    if (!**p)
        return 0;
    while (**p && n + 1 < cap) {
        char c = *(*p)++;
        buf[n++] = c;
        if (c == '\n')
            break;
    }
    buf[n] = 0;
    return 1;
}

static uint8_t *hex(const char *s, size_t *n)
{
    size_t l = strlen(s), i;
    uint8_t *o = (uint8_t *)malloc(l / 2 + 1);
    static const char h[] = "0123456789abcdef";
    for (i = 0; i + 1 < l; i += 2)
        o[i / 2] = (uint8_t)((strchr(h, s[i]) - h) << 4 | (strchr(h, s[i + 1]) - h));
    *n = l / 2;
    return o;
}

static uint16_t *words(const char *s, size_t *n)
{
    size_t b, i;
    uint8_t *d = hex(s, &b);
    uint16_t *w = (uint16_t *)malloc(b + 2);
    for (i = 0; i + 1 < b; i += 2)
        w[i / 2] = (uint16_t)(d[i] | d[i + 1] << 8);
    free(d);
    *n = b / 2;
    return w;
}

static int ints(const char *s, int *v, int max)
{
    int n = 0;
    char *e;
    while (n < max) {
        long x = strtol(s, &e, 10);
        if (e == s)
            break;
        v[n++] = (int)x;
        s = e;
    }
    return n;
}

static void fail(const char *what)
{
    fprintf(stderr, "player: %s: %s\n", scene_path ? scene_path : "scene.txt", what);
    exit(2);
}

/* the tile sets, maps and palette: made once, as a game makes its data in init */
static void init(void)
{
    size_t cap = 1 << 24, n;
    char *buf = (char *)malloc(cap);
    const char *p = scene_text;
    if (!buf)
        fail("cannot read");
    if (!p) {
        /* packaged (PLAYER_PACKAGED): the scene is the game's asset scene.txt, read through the engine as a game's data is */
        npce_asset a = npce_asset_open("scene.txt");
        size_t have = 0, got;
        if (!a.id)
            fail("no asset scene.txt");
        while ((got = npce_asset_read(a, buf + have, (uint32_t)(cap - 1 - have))) > 0 && have + got < cap - 1)
            have += got;
        npce_asset_close(a);
        buf[have] = 0;
        p = scene_text = strdup(buf);
    }
    while (next_line(&p, buf, cap)) {
        char *c = strtok(buf, " \n");
        if (!c || c[0] == '#')
            continue;
        if (!strcmp(c, "tiles")) {
            int id = atoi(strtok(NULL, " ")), size = atoi(strtok(NULL, " ")), count = atoi(strtok(NULL, " "));
            int first = atoi(strtok(NULL, " ")), m = atoi(strtok(NULL, " "));
            uint8_t *d = hex(strtok(NULL, " \n"), &n);
            if (id < 0 || id >= MAX_SETS)
                fail("tile set id");
            tiles[id] = npce_tiles_create((uint8_t)size, (uint32_t)count, 1);
            npce_tiles_write(tiles[id], (uint32_t)first, d, (uint32_t)m, NPCE_TILES_PLANAR);
            free(d);
        } else if (!strcmp(c, "map")) {
            int id = atoi(strtok(NULL, " ")), w = atoi(strtok(NULL, " ")), h = atoi(strtok(NULL, " "));
            uint16_t *d = words(strtok(NULL, " \n"), &n);
            if (id < 0 || id >= MAX_SETS || n != (size_t)w * (size_t)h)
                fail("map");
            maps[id] = npce_map_create((uint32_t)w, (uint32_t)h);
            npce_map_write_pce(maps[id], 0, 0, (uint32_t)w, (uint32_t)h, d);
            free(d);
        } else if (!strcmp(c, "image")) {
            int id = atoi(strtok(NULL, " ")), w = atoi(strtok(NULL, " ")), h = atoi(strtok(NULL, " "));
            int f = atoi(strtok(NULL, " "));
            uint8_t *d = hex(strtok(NULL, " \n"), &n);
            if (id < 0 || id >= MAX_SETS || n != (size_t)w * (size_t)h * (f ? 4u : 1u))
                fail("image");
            images[id] = npce_image_create((uint32_t)w, (uint32_t)h, (npce_image_format)f);
            npce_image_write(images[id], d);
            free(d);
        } else if (!strcmp(c, "sample")) {
            int id = atoi(strtok(NULL, " ")), fmt = atoi(strtok(NULL, " "));
            uint8_t *d = hex(strtok(NULL, " \n"), &n);
            if (id <= 0 || id >= MAX_SAMPLES_)
                fail("sample id");
            sample_of[id] = npce_sample_load(d, (uint32_t)n, (npce_sample_format)fmt);
            free(d);
        } else if (!strcmp(c, "sound_limits")) {
            npce_sound_limits l;
            memset(&l, 0, sizeof l);
            l.psg_voices = (uint16_t)atoi(strtok(NULL, " \n"));
            npce_sound_limits_set(&l);
        } else if (!strcmp(c, "music")) {
            continue;                   /* read in main */
        } else if (!strcmp(c, "palette")) {
            int first = atoi(strtok(NULL, " "));
            uint16_t *d = words(strtok(NULL, " \n"), &n);
            npce_palette_write((uint32_t)first, (uint32_t)n, d);
            free(d);
        } else {
            char *rest = strtok(NULL, "\n"), *line = (char *)malloc(strlen(c) + 2 + (rest ? strlen(rest) : 0));
            sprintf(line, "%s %s", c, rest ? rest : "");
            uint32_t at = 0;
            if (c[0] == '@') {          /* @T: the call at tick T */
                char *call;
                at = (uint32_t)strtoul(c + 1, NULL, 10);
                call = strchr(line, ' ') + 1;
                memmove(line, call, strlen(call) + 1);
                c = line;
            }
            if (!strncmp(c, "psg_", 4) || !strncmp(c, "mute", 4) || !strncmp(c, "read", 4)) {
                if (nsound < MAX_LINES) {
                    sound_tick[nsound] = at;
                    sound_of[nsound++] = line;
                }
            } else if (nlines < MAX_LINES)
                lines_of[nlines++] = line;
        }
    }
    free(buf);
}

static void update(const npce_input *in)
{
    (void)in;
    if (getenv("SCENE_MESSAGES")) {
        uint32_t k = sent++;
        npce_music_send(&k, sizeof k);
    }
}

static void shutdown(void)
{
    if (getenv("SCENE_MESSAGES"))
        printf("messages: %u sent, %u received by the music code, %u out of order\n", sent, received, received_bad);
}

/* the whole picture, set in draw as a game sets it */
static void draw(float between)
{
    static npce_sprite spr[2][MAX_SPRITES];
    int nspr[2] = { 0, 0 }, i;
    (void)between;
    for (i = 0; i < nlines; i++) {
        char *sp = strchr(lines_of[i], ' '), cmd[16];
        int v[16];
        size_t l = (size_t)(sp - lines_of[i]);
        if (l >= sizeof cmd)
            fail("a command too long");
        memset(v, 0, sizeof v);
        memcpy(cmd, lines_of[i], l);
        cmd[l] = 0;
        ints(sp + 1, v, 16);
        if (!strcmp(cmd, "screen")) {
            npce_screen s;
            memset(&s, 0, sizeof s);
            s.width = v[0];
            s.height = v[1];
            s.pixel_width = (uint8_t)v[2];
            s.grey = (uint8_t)v[3];
            s.blank = (uint8_t)v[4];
            s.border_left = v[5];
            s.border_right = v[6];
            s.border_top = v[7];
            s.border_bottom = v[8];
            if (getenv("SCENE_ASPECT"))
                s.aspect = (float)atof(getenv("SCENE_ASPECT"));
            npce_screen_set(&s);
        } else if (!strcmp(cmd, "limits")) {
            npce_limits lim;
            memset(&lim, 0, sizeof lim);
            lim.sprite_cells_per_line = (uint16_t)v[0];
            lim.sprites_clip = (uint8_t)v[1];
            npce_limits_set(&lim);
        } else if (!strcmp(cmd, "layer")) {
            npce_layer a;
            memset(&a, 0, sizeof a);
            a.enabled = (uint8_t)v[1];
            a.tiles = tiles[v[2] & (MAX_SETS - 1)];
            a.map = maps[v[3] & (MAX_SETS - 1)];
            a.scroll_x = v[4];
            a.scroll_y = v[5];
            a.outside = (uint8_t)v[6];
            a.planes = (uint8_t)v[7];
            a.scroll_x_sub = (int16_t)v[8];
            a.scroll_y_sub = (int16_t)v[9];
            npce_layer_set((uint8_t)v[0], &a);
        } else if (!strcmp(cmd, "sprite")) {
            npce_sprite *s;
            int set = v[0] & 1;
            if (v[0] < 0 || v[0] > 1)
                fail("sprite set");
            if (nspr[set] == MAX_SPRITES)
                fail("too many sprites");
            s = &spr[set][nspr[set]++];
            memset(s, 0, sizeof *s);
            s->x = v[1];
            s->y = v[2];
            s->width = (uint16_t)v[3];
            s->height = (uint16_t)v[4];
            s->tiles = tiles[v[5] & (MAX_SETS - 1)];
            s->cell = (uint16_t)v[6];
            s->palette = (uint8_t)v[7];
            s->in_front = (uint8_t)v[8];
            s->hflip = (uint8_t)v[9];
            s->vflip = (uint8_t)v[10];
            s->planes = (uint8_t)v[11];
            s->x_sub = (int16_t)v[12];
            s->y_sub = (int16_t)v[13];
        } else if (!strcmp(cmd, "layer_image")) {
            npce_layer a;
            memset(&a, 0, sizeof a);
            a.enabled = 1;
            a.image = images[v[1] & (MAX_SETS - 1)];
            npce_layer_set((uint8_t)v[0], &a);
        } else if (!strcmp(cmd, "layer_list")) {
            npce_layer a;
            npce_vertex t[3];
            int k = v[0] & 1, j;
            uint32_t colour = (uint32_t)strtoul(strrchr(lines_of[i], ' ') + 1, NULL, 16);
            memset(&a, 0, sizeof a);
            memset(t, 0, sizeof t);
            if (!lists[k].id)
                lists[k] = npce_draw_list_create();
            npce_draw_list_clear(lists[k], (uint32_t)v[1], (uint32_t)v[2]);
            for (j = 0; j < 3; j++) {
                t[j].x = (float)v[3 + 2 * j];
                t[j].y = (float)v[4 + 2 * j];
                t[j].colour = colour;
            }
            npce_draw_tris(lists[k], t, 3, NULL);
            a.enabled = 1;
            a.draw_list = lists[k];
            npce_layer_set((uint8_t)v[0], &a);
        } else if (!strcmp(cmd, "sprites_show")) {
            npce_sprites_show((uint8_t)v[0], (uint8_t)v[1]);
        } else if (!strcmp(cmd, "windows")) {
            npce_windows w;
            int k;
            memset(&w, 0, sizeof w);
            w.right[0] = v[0];
            w.right[1] = v[1];
            for (k = 0; k < 4; k++) {
                w.region[k].hide_first = (uint8_t)(v[2 + k] & 1);
                w.region[k].hide_second = (uint8_t)(v[2 + k] >> 1 & 1);
                w.region[k].order = (uint8_t)(v[2 + k] >> 2);
            }
            npce_windows_set(&w);
        } else if (!strcmp(cmd, "line")) {
            npce_line((uint32_t)v[0], (npce_line_field)v[1], v[2]);
        } else if (!strcmp(cmd, "line_from")) {
            npce_line_from((uint32_t)v[0], v[1], (npce_line_field)v[2], v[3]);
        } else
            fail(cmd);
    }
    npce_sprites_set(0, spr[0], (uint32_t)nspr[0]);
    if (nspr[1])
        npce_sprites_set(1, spr[1], (uint32_t)nspr[1]);
    if (getenv("SCENE_EVENTS")) {
        /* each set's sprite events (api.md 3.4), which tests/scenes/own.py holds */
        int k;
        for (k = 0; k < 2; k++) {
            npce_sprite_events e = npce_sprites_events((uint8_t)k);
            printf("events set %d overflow %d hit %d\n", k, (int)e.overflow_line, (int)e.hit_line);
        }
    }
}

/* the music code: the scene's PSG calls, each at its tick, on the audio thread */
static void tick(void)
{
    static uint32_t ticks;
    static int next;
    uint32_t now = ticks++, msg;
    const char *odd = getenv("SCENE_AUDIO_CALL");
    while (npce_music_receive(&msg, sizeof msg) == sizeof msg) {
        if (msg != received)
            received_bad++;
        received++;
    }
    if (odd && now == 0) {
        int w, h;
        if (!strcmp(odd, "npce_picture_read"))
            npce_picture_read(&w, &h);
        else if (!strcmp(odd, "npce_sample_load"))
            npce_sample_load("\0", 1, NPCE_SAMPLE_STEPS);
        else if (!strcmp(odd, "npce_asset_open"))
            npce_asset_open("scene");
    }
    /* the lines are in the file's order; each is made at its tick (lines for a tick passed are made now) */
    while (next < nsound && sound_tick[next] <= now) {
        char *line = sound_of[next++], *sp = strchr(line, ' ');
        int v[8];
        memset(v, 0, sizeof v);
        if (!strncmp(line, "psg_wave ", 9)) {
            size_t n;
            uint8_t *d;
            char *data = strchr(sp + 1, ' ');
            d = hex(data + 1, &n);
            if (n != 32)
                fail("psg_wave: not 32 steps");
            npce_psg_wave((uint32_t)atoi(sp + 1), d);
            free(d);
            continue;
        }
        if (sp)
            ints(sp + 1, v, 8);
        if (!strncmp(line, "psg_balance ", 12))
            npce_psg_balance((uint8_t)v[0], (uint8_t)v[1]);
        else if (!strncmp(line, "psg_period ", 11))
            npce_psg_period((uint32_t)v[0], (uint16_t)v[1]);
        else if (!strncmp(line, "psg_volume ", 11))
            npce_psg_volume((uint32_t)v[0], (uint8_t)v[1], (uint8_t)v[2], (uint8_t)v[3]);
        else if (!strncmp(line, "psg_mode ", 9))
            npce_psg_mode((uint32_t)v[0], (npce_psg_kind)v[1]);
        else if (!strncmp(line, "psg_direct ", 11))
            npce_psg_direct((uint32_t)v[0], (uint8_t)v[1]);
        else if (!strncmp(line, "psg_play ", 9)) {
            if (v[1] <= 0 || v[1] >= MAX_SAMPLES_)
                fail("psg_play: sample id");
            npce_psg_play((uint32_t)v[0], sample_of[v[1]], (uint32_t)strtoul(strrchr(line, ' ') + 1, NULL, 10));
        } else if (!strncmp(line, "psg_noise ", 10))
            npce_psg_noise((uint32_t)v[0], (uint8_t)v[1], (uint8_t)v[2]);
        else if (!strncmp(line, "psg_lfo ", 8))
            npce_psg_lfo((uint8_t)v[0], (uint8_t)v[1], (uint8_t)v[2]);
        else if (!strncmp(line, "mute ", 5))
            npce_sound_mute(v[0]);
        else if (!strncmp(line, "read ", 5)) {
            npce_psg_state st = npce_psg_read((uint32_t)v[0]);
            printf("read tick %u voice %d step %u output %u\n", now, v[0], st.step, st.output);
            fflush(stdout);
        } else
            fail(line);
    }
}

/* the music code's rate: the file's `music` line, before the run */
static uint32_t music_hz(void)
{
    FILE *f = fopen(scene_path, "rb");
    size_t cap = 1 << 16, n = 0, got;
    const char *p;
    uint32_t hz = 60;
    if (!f || !(scene_text = (char *)malloc(cap)))
        fail("cannot read");
    while ((got = fread(scene_text + n, 1, cap - 1 - n, f)) > 0) {
        n += got;
        if (n == cap - 1 && !(scene_text = (char *)realloc(scene_text, cap *= 2)))
            fail("cannot read");
    }
    fclose(f);
    scene_text[n] = 0;
    for (p = scene_text; *p; p++)
        if ((p == scene_text || p[-1] == '\n') && !strncmp(p, "music ", 6))
            hz = (uint32_t)strtoul(p + 6, NULL, 10);
    return hz;
}

int main(int argc, char **argv)
{
    static npce_game game;
    int i;
    for (i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--scene"))
            scene_path = argv[i + 1];
#ifndef PLAYER_PACKAGED
    if (!scene_path) {
        fprintf(stderr, "usage: scene_player --scene FILE [--headless --updates N --shots DIR --sound FILE]\n");
        return 2;
    }
#endif
    game.title = "Scene";
    game.id = "npce-scene";
    game.update_hz = 60;
    game.init = init;
    game.update = update;
    game.draw = draw;
    game.shutdown = shutdown;
    game.music.hz = scene_path ? music_hz() : 60;     /* packaged: the asset is read in init, its music at 60 a second */
    game.music.tick = tick;
    game.music.queue_bytes = 4096;
    return npce_run(&game, argc, argv);
}
