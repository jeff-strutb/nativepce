/*
 * oracle.c: the reference a scene is held to (docs/native-engine-plan.md,
 * stage 2): a HuCard test ROM run on a libretro PC Engine core (Beetle PCE,
 * Mednafen's accurate core, not Beetle PCE Fast), headless. None of the
 * core's code, tables or logic is in NativePCE: this program only loads the
 * core the user names, runs it, and records what it shows and plays. It is a
 * check, outside the engine (tests/), never linked into it.
 *
 *   oracle --core DYLIB --rom ROM.pce --frames N --out DIR [--shot F,F...] [--sound FILE] [--ram FILE] [--sgx]
 *
 * The core is not committed and not downloaded: the user builds it from
 * source and passes its path (docs/checks.md section 2).
 *
 * Shots are DIR/frame_F.ppm (F counted from 1, the frames the core has run):
 * the picture exactly as the core hands it over, a pixel for a pixel, at its
 * own size (with the options below, 280 x 243 at the slowest pixel clock,
 * 375 at the middle one, 560 at the fastest), its own 8-bit levels. Nothing
 * is scaled or filtered. --sound: every sample the core gives, raw 16-bit
 * stereo, left first, at the core's rate (44,100 Hz). --ram: the work RAM
 * the core gives after the last frame, as many bytes as it says it has.
 *
 * --sgx: the ROM is a SuperGrafx card. The core takes a card named .sgx as one (and has no option for it here), so the
 * ROM's name must end in .sgx; without --sgx a ROM named .sgx is refused, so that no scene runs in a mode it did not
 * ask for. After the run the mode is checked from the ROM's own mark (tests/scenes/pcetest.s): $5A written at the start
 * of RAM bank $F9, which the core keeps apart from bank $F8 only in its SuperGrafx mode (its 32 KB there, 8 KB
 * mirrored on a PC Engine: pce.cpp), so the byte 8 KB into its work RAM is $5A then and 0 otherwise; the run fails if
 * the mark is not as asked. The core's work RAM size it reports is the same in both modes, so it says nothing. (The
 * core also takes the SuperGrafx's sound generator revision in that mode, which no picture depends on.)
 *
 * The options are fixed, so a run repeats exactly: the horizontal overscan
 * shown (the border on either side of a picture is in the shot), lines 0 to
 * 242 (all the lines the core can show), no sprite limit lifted, the core's
 * own RGB colours (not its composite palette), no blending of high-resolution
 * pixels, no overclock, the PSG revision the core picks for the console.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>

/* the parts of the libretro interface used here */
struct retro_game_info { const char *path; const void *data; size_t size; const char *meta; };
struct retro_variable { const char *key; const char *value; };
enum { ENV_GET_CAN_DUPE = 3, ENV_GET_SYSTEM_DIRECTORY = 9, ENV_SET_PIXEL_FORMAT = 10, ENV_GET_VARIABLE = 15,
       ENV_GET_VARIABLE_UPDATE = 17, ENV_GET_SAVE_DIRECTORY = 31 };
enum { PIX_0RGB1555 = 0, PIX_XRGB8888 = 1, PIX_RGB565 = 2 };
enum { MEMORY_SYSTEM_RAM = 2 };

static void (*p_init)(void);
static void (*p_set_environment)(bool (*)(unsigned, void *));
static void (*p_set_video_refresh)(void (*)(const void *, unsigned, unsigned, size_t));
static void (*p_set_audio_sample)(void (*)(int16_t, int16_t));
static void (*p_set_audio_sample_batch)(size_t (*)(const int16_t *, size_t));
static void (*p_set_input_poll)(void (*)(void));
static void (*p_set_input_state)(int16_t (*)(unsigned, unsigned, unsigned, unsigned));
static bool (*p_load_game)(const struct retro_game_info *);
static void (*p_run)(void);
static void *(*p_get_memory_data)(unsigned);
static size_t (*p_get_memory_size)(unsigned);
static void (*p_deinit)(void);

#define MAXW 2048
#define MAXH 264
static unsigned pixfmt = PIX_0RGB1555;
static char sysdir[4096] = ".";
static FILE *sound_f;
static uint32_t frame[MAXW * MAXH];
static unsigned fw, fh, frames_seen;

static void die(const char *m, const char *a)
{
    fprintf(stderr, "oracle: %s%s\n", m, a ? a : "");
    exit(1);
}

static bool env(unsigned cmd, void *data)
{
    switch (cmd) {
    case ENV_GET_SYSTEM_DIRECTORY:
    case ENV_GET_SAVE_DIRECTORY:
        *(const char **)data = sysdir;
        return true;
    case ENV_SET_PIXEL_FORMAT:
        pixfmt = *(const unsigned *)data;
        return true;
    case ENV_GET_CAN_DUPE:
        *(bool *)data = true;
        return true;
    case ENV_GET_VARIABLE_UPDATE:
        *(bool *)data = false;
        return true;
    case ENV_GET_VARIABLE: {
        struct retro_variable *v = (struct retro_variable *)data;
        static const char *fixed[][2] = {
            { "pce_palette", "RGB" },
            { "pce_aspect_ratio", "uncorrected" },
            { "pce_scaling", "auto" },
            { "pce_hires_blend", "disabled" },
            { "pce_h_overscan", "enabled" },
            { "pce_initial_scanline", "0" },
            { "pce_last_scanline", "242" },
            { "pce_psgrevision", "auto" },
            { "pce_resamp_quality", "3" },
            { "pce_nospritelimit", "disabled" },
            { "pce_ocmultiplier", "1" },
            { "pce_multitap", "disabled" },
            { "pce_disable_softreset", "enabled" },
            { "pce_up_down_allowed", "disabled" },
            { "pce_default_joypad_type_p1", "2 Buttons" },
            { "pce_show_advanced_input_settings", "disabled" },
            { "pce_cdimagecache", "disabled" },
            { "pce_arcadecard", "enabled" },
            { "pce_adpcmextraprec", "10-bit" },
        };
        unsigned i;
        for (i = 0; i < sizeof fixed / sizeof fixed[0]; i++)
            if (!strcmp(v->key, fixed[i][0])) {
                v->value = fixed[i][1];
                return true;
            }
        return false;
    }
    }
    return false;
}

static void video(const void *data, unsigned w, unsigned h, size_t pitch)
{
    unsigned x, y;
    frames_seen++;
    if (!data)
        return;
    if (w > MAXW || h > MAXH)
        die("the core gave a picture larger than expected", NULL);
    if (pixfmt != PIX_XRGB8888)
        die("the core chose a 16-bit picture: build it with NEED_BPP=32 (docs/checks.md section 2)", NULL);
    fw = w;
    fh = h;
    for (y = 0; y < h; y++) {
        const uint32_t *row = (const uint32_t *)(const void *)((const uint8_t *)data + y * pitch);
        for (x = 0; x < w; x++)
            frame[y * MAXW + x] = row[x] & 0xFFFFFF;
    }
}

static void sample(int16_t l, int16_t r)
{
    if (sound_f) {
        int16_t b[2] = { l, r };
        fwrite(b, 2, 2, sound_f);
    }
}

static size_t samples(const int16_t *d, size_t n)
{
    if (sound_f)
        fwrite(d, 4, n, sound_f);
    return n;
}

static void poll(void) {}
static int16_t input(unsigned port, unsigned dev, unsigned idx, unsigned id)
{
    (void)port; (void)dev; (void)idx; (void)id;
    return 0;                   /* no button is ever pressed */
}

static void shot(const char *dir, long n)
{
    char path[4200];
    FILE *f;
    unsigned x, y;
    snprintf(path, sizeof path, "%s/frame_%ld.ppm", dir, n);
    f = fopen(path, "wb");
    if (!f)
        die("cannot write ", path);
    fprintf(f, "P6\n%u %u\n255\n", fw, fh);
    for (y = 0; y < fh; y++)
        for (x = 0; x < fw; x++) {
            uint32_t c = frame[y * MAXW + x];
            uint8_t rgb[3] = { (uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c };
            fwrite(rgb, 1, 3, f);
        }
    fclose(f);
}

#define LOAD(p, name) do { *(void **)&(p) = dlsym(core, name); if (!(p)) die("the core has no ", name); } while (0)

int main(int argc, char **argv)
{
    const char *corepath = NULL, *rom = NULL, *out = ".", *shots = "", *ram_path = NULL;
    long frames = 0, n;
    int sgx = 0;
    size_t rl;
    struct retro_game_info gi;
    void *core;
    int i;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--core") && i + 1 < argc) corepath = argv[++i];
        else if (!strcmp(argv[i], "--rom") && i + 1 < argc) rom = argv[++i];
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atol(argv[++i]);
        else if (!strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(argv[i], "--shot") && i + 1 < argc) shots = argv[++i];
        else if (!strcmp(argv[i], "--ram") && i + 1 < argc) ram_path = argv[++i];
        else if (!strcmp(argv[i], "--sgx")) sgx = 1;
        else if (!strcmp(argv[i], "--sound") && i + 1 < argc) {
            if (!(sound_f = fopen(argv[++i], "wb")))
                die("cannot write ", argv[i]);
        } else
            die("usage: oracle --core DYLIB --rom ROM.pce --frames N --out DIR [--shot F,F...] [--sound FILE] [--ram FILE] "
                "[--sgx]", NULL);
    }
    if (!corepath || !rom || frames <= 0)
        die("--core, --rom and --frames are needed", NULL);
    rl = strlen(rom);
    if (sgx != (rl > 4 && !strcmp(rom + rl - 4, ".sgx")))
        die(sgx ? "--sgx needs a ROM named .sgx: " : "a ROM named .sgx is a SuperGrafx card: give --sgx for ", rom);
    snprintf(sysdir, sizeof sysdir, "%s", out);
    core = dlopen(corepath, RTLD_NOW | RTLD_LOCAL);
    if (!core)
        die("cannot load the core: ", dlerror());
    LOAD(p_init, "retro_init");
    LOAD(p_deinit, "retro_deinit");
    LOAD(p_set_environment, "retro_set_environment");
    LOAD(p_set_video_refresh, "retro_set_video_refresh");
    LOAD(p_set_audio_sample, "retro_set_audio_sample");
    LOAD(p_set_audio_sample_batch, "retro_set_audio_sample_batch");
    LOAD(p_set_input_poll, "retro_set_input_poll");
    LOAD(p_set_input_state, "retro_set_input_state");
    LOAD(p_load_game, "retro_load_game");
    LOAD(p_run, "retro_run");
    LOAD(p_get_memory_data, "retro_get_memory_data");
    LOAD(p_get_memory_size, "retro_get_memory_size");
    p_set_environment(env);
    p_init();
    p_set_video_refresh(video);
    p_set_audio_sample(sample);
    p_set_audio_sample_batch(samples);
    p_set_input_poll(poll);
    p_set_input_state(input);
    /* the core reads the card from its path (and takes .sgx for a SuperGrafx card) */
    memset(&gi, 0, sizeof gi);
    gi.path = rom;
    if (!p_load_game(&gi))
        die("the core did not load ", rom);

    for (n = 1; n <= frames; n++) {
        char key[32], buf[4096];
        p_run();
        snprintf(key, sizeof key, ",%ld,", n);
        snprintf(buf, sizeof buf, ",%s,", shots);
        if (strstr(buf, key))
            shot(out, n);
    }
    if ((long)frames_seen != frames)
        die("the core did not hand over one picture a frame", NULL);
    if (sound_f)
        fclose(sound_f);
    {
        uint8_t *m = (uint8_t *)p_get_memory_data(MEMORY_SYSTEM_RAM);
        size_t sz = p_get_memory_size(MEMORY_SYSTEM_RAM);
        int mark = m && sz > 0x2000 && m[0x2000] == 0x5A;
        if (mark != sgx) {
            fprintf(stderr, "oracle: the core %s in its SuperGrafx mode, where %s was asked for (RAM bank $F9's mark %s)\n",
                    mark ? "ran" : "did not run", sgx ? "it" : "the PC Engine", mark ? "kept" : "not kept");
            exit(1);
        }
    }
    if (ram_path) {
        uint8_t *m = (uint8_t *)p_get_memory_data(MEMORY_SYSTEM_RAM);
        size_t sz = p_get_memory_size(MEMORY_SYSTEM_RAM);
        FILE *f;
        if (!m || !sz)
            die("the core gives no work RAM", NULL);
        if (!(f = fopen(ram_path, "wb")))
            die("cannot write ", ram_path);
        fwrite(m, 1, sz, f);
        fclose(f);
    }
    p_deinit();
    return 0;
}
