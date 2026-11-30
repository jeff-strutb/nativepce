/* player.c: plays a scene file (tests/scenes/scenes.py) through the engine's API, docs/api.md 1.0. It names
 * nothing of the console's: each line of the file is one npce_ call, made in draw (the picture) or by the music code
 * (the PSG). Run headless with the picture at the console's own size, so that a window pixel is a picture pixel:
 * RR_SIZE=WxH (the oracle's shot's size) and SCENE_ASPECT=-1 (NPCE_ASPECT_FILL), with --shots DIR.
 *
 * Until stage 6 the engine has no sound (src/engine/stub.c): the scene's PSG calls are made only when the player is
 * built with PLAYER_SOUND, which the engine's sound will allow, and until then a scene's psg_ lines are said to be
 * left unplayed. The player makes no picture or sound of its own.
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
 *   windows RIGHT1 RIGHT2 R0 R1 R2 R3       npce_windows_set: each region (NPCE_REGION_* order) packed as
 *                                           NPCE_LINE_REGION's value, hide_first | hide_second << 1 | order << 2
 *   line LINE FIELD VALUE                   npce_line: FIELD as npce_line_field numbers it
 *   line_from LINE COLUMN FIELD VALUE       npce_line_from
 *   psg_balance L R | psg_wave V HEX | psg_period V P | psg_volume V LEVEL L R | psg_mode V MODE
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
static char *lines_of[MAX_LINES], *sound_of[MAX_LINES];
static int nlines, nsound;
static const char *scene_path;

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
    fprintf(stderr, "player: %s: %s\n", scene_path, what);
    exit(2);
}

/* the tile sets, maps and palette: made once, as a game makes its data in init */
static void init(void)
{
    FILE *f = fopen(scene_path, "r");
    size_t cap = 1 << 24, n;
    char *buf = (char *)malloc(cap);
    if (!f || !buf)
        fail("cannot read");
    while (fgets(buf, (int)cap, f)) {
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
        } else if (!strcmp(c, "palette")) {
            int first = atoi(strtok(NULL, " "));
            uint16_t *d = words(strtok(NULL, " \n"), &n);
            npce_palette_write((uint32_t)first, (uint32_t)n, d);
            free(d);
        } else {
            char *rest = strtok(NULL, "\n"), *line = (char *)malloc(strlen(c) + 2 + (rest ? strlen(rest) : 0));
            sprintf(line, "%s %s", c, rest ? rest : "");
            if (!strncmp(c, "psg_", 4)) {
                if (nsound < MAX_LINES)
                    sound_of[nsound++] = line;
            } else if (nlines < MAX_LINES)
                lines_of[nlines++] = line;
        }
    }
    fclose(f);
    free(buf);
}

static void update(const npce_input *in) { (void)in; }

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
        /* each set's sprite events (api.md 3.4), for a check by hand */
        int k;
        for (k = 0; k < 2; k++) {
            npce_sprite_events e = npce_sprites_events((uint8_t)k);
            printf("events set %d overflow %d hit %d\n", k, (int)e.overflow_line, (int)e.hit_line);
        }
    }
}

/* the music code: the scene's PSG calls, once, on the audio thread */
static void tick(void)
{
    static int done;
    int i;
    if (done)
        return;
    done = 1;
#ifndef PLAYER_SOUND
    (void)i;
    if (nsound)
        fprintf(stderr, "player: %s: %d PSG calls not played: the engine has no sound until stage 6\n", scene_path, nsound);
#else
    for (i = 0; i < nsound; i++) {
        char *sp = strchr(sound_of[i], ' ');
        int v[8];
        memset(v, 0, sizeof v);
        if (!strncmp(sound_of[i], "psg_wave ", 9)) {
            size_t n;
            uint8_t *d;
            char *data = strchr(sp + 1, ' ');
            d = hex(data + 1, &n);
            if (n == 32)
                npce_psg_wave((uint32_t)atoi(sp + 1), d);
            free(d);
            continue;
        }
        ints(sp + 1, v, 8);
        if (!strncmp(sound_of[i], "psg_balance ", 12))
            npce_psg_balance((uint8_t)v[0], (uint8_t)v[1]);
        else if (!strncmp(sound_of[i], "psg_period ", 11))
            npce_psg_period((uint32_t)v[0], (uint16_t)v[1]);
        else if (!strncmp(sound_of[i], "psg_volume ", 11))
            npce_psg_volume((uint32_t)v[0], (uint8_t)v[1], (uint8_t)v[2], (uint8_t)v[3]);
        else if (!strncmp(sound_of[i], "psg_mode ", 9))
            npce_psg_mode((uint32_t)v[0], (npce_psg_kind)v[1]);
    }
#endif
}

int main(int argc, char **argv)
{
    static npce_game game;
    int i;
    for (i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--scene"))
            scene_path = argv[i + 1];
    if (!scene_path) {
        fprintf(stderr, "usage: scene_player --scene FILE [--headless --updates N --shots DIR --sound FILE]\n");
        return 2;
    }
    game.title = "Scene";
    game.id = "scene";
    game.update_hz = 60;
    game.init = init;
    game.update = update;
    game.draw = draw;
    game.music.hz = 60;
    game.music.tick = tick;
    return npce_run(&game, argc, argv);
}
