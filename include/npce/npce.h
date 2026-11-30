/*
 * npce.h: NativePCE, a native engine for decompiled PC Engine games.
 *
 * PROVISIONAL (stage 0 of docs/native-engine-plan.md). This is not the API.
 * It holds only what the parts copied from nativepce (loop, jobs, input,
 * saves and game data, profiling, the display) define or use, as nativepce's
 * header has them at c024932, renamed, with nothing added. Stage 1 writes the
 * API (docs/api.md) and replaces this header whole.
 */
#ifndef NPCE_H
#define NPCE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- input ------------------------------------------------------------------- */

/* Each device as the device has it (5.0). The engine maps nothing to a
   game's controls: the game decides what every key, button, stick, pointer
   and finger does. */

/* a controller's buttons as itself, as bits of npce_input.controller[].buttons,
   named by their place on an Xbox controller (south, east, west, north...) */
enum {
    NPCE_CTL_SOUTH = 1u << 0, NPCE_CTL_EAST = 1u << 1, NPCE_CTL_WEST = 1u << 2, NPCE_CTL_NORTH = 1u << 3,
    NPCE_CTL_LB = 1u << 4, NPCE_CTL_RB = 1u << 5, NPCE_CTL_BACK = 1u << 6, NPCE_CTL_MENU = 1u << 7,
    NPCE_CTL_LS = 1u << 8, NPCE_CTL_RS = 1u << 9, NPCE_CTL_LT = 1u << 10, NPCE_CTL_RT = 1u << 11,
    NPCE_CTL_UP = 1u << 12, NPCE_CTL_RIGHT = 1u << 13, NPCE_CTL_DOWN = 1u << 14, NPCE_CTL_LEFT = 1u << 15
};
enum { NPCE_STYLE_GENERIC, NPCE_STYLE_XBOX, NPCE_STYLE_PLAYSTATION, NPCE_STYLE_NINTENDO };
typedef int npce_key;          /* a Windows virtual key code, on every host */

typedef struct npce_input {
    /* every key, one bit a key by npce_key: held now; gone down since the
       last update (set even when already let go); gone up since the last update */
    uint32_t keys[8], keys_pressed[8], keys_released[8];
    /* the pointer, in window pixels from the top left; dx, dy how far the
       mouse moved since the last update (it moves on at the window's edge);
       buttons bit 0 left, 1 right, 2 middle; the wheel turned since the last
       update, in lines, positive up and right; inside: over the window */
    struct { float x, y, dx, dy, wheel_x, wheel_y; uint8_t buttons, inside; } pointer;
    /* every finger on a touch screen, in window pixels; an id lasts while
       its finger is down */
    struct { int32_t id; float x, y; } touch[10];
    uint8_t touches;
    /* each controller: on when connected; style NPCE_STYLE_*; buttons
       NPCE_CTL_*; sticks -1..1, y positive downward; triggers 0..1;
       (6.11) id: the device's identity, the same whenever that device is
       connected (0 when the host cannot tell devices apart); seq: counts up
       each time a different device or a connection takes this index, so a
       game that keeps a player's controller by id (or by seq between two
       updates) knows when the index is no longer theirs */
    struct { uint8_t on, style; uint16_t buttons; float lx, ly, rx, ry, lt, rt; uint32_t seq; uint64_t id; } controller[8];
} npce_input;

#define NPCE_KEY_HELD(in, k)     (((in)->keys[(k) >> 5] >> ((k) & 31)) & 1u)
#define NPCE_KEY_PRESSED(in, k)  (((in)->keys_pressed[(k) >> 5] >> ((k) & 31)) & 1u)
#define NPCE_KEY_RELEASED(in, k) (((in)->keys_released[(k) >> 5] >> ((k) & 31)) & 1u)

/* a key's name as a keyboard shows it ("Z", "Return", "F1"...); "" unknown */
const char *npce_key_name(npce_key key);
/* controller c's product name; "" when none is connected there */
const char *npce_controller_name(uint32_t c);
/* button ctl (one NPCE_CTL_* bit) as controller c shows it ("A", "Cross",
   "L1"...); "" when none is connected there */
const char *npce_controller_label(uint32_t c, uint32_t ctl);
/* window pixel (x, y), as the pointer and touches give it, as the picture's
   pixel; 0 when it is outside the picture */
int npce_window_to_picture(float x, float y, int32_t *picture_x, int32_t *picture_y);
/* what has been typed since the last read: 'A'-'Z', digits, space, 8, 13 */
uint32_t npce_text_read(char *buffer, uint32_t max);

/* ---- saves and game data ------------------------------------------------------------- */

int  npce_save_write(const char *name, const void *data, uint32_t size);
int  npce_save_read(const char *name, void *data, uint32_t size);      /* bytes read, or -1 */
void npce_save_delete(const char *name);
int  npce_save_in_game_folder(void);   /* (6.12) 1 when saves are in the game's folder now, 0 when in the system's */

typedef struct npce_asset { uint32_t id; } npce_asset;
npce_asset npce_asset_open(const char *path);                         /* id 0: not found */
uint32_t    npce_asset_read(npce_asset a, void *data, uint32_t size);
void        npce_asset_close(npce_asset a);


/* ---- the game and the loop ---------------------------------------------------- */

typedef struct npce_game {
    const char *title;          /* window and app name */
    const char *id;             /* save folder name: letters, digits, dashes */
    uint32_t    update_hz;      /* the fixed rate of update(), e.g. 60 */
    void (*init)(void);                         /* once, before the first update */
    void (*update)(const npce_input *input);   /* game thread, update_hz times a second */
    void (*draw)(float between);                /* game thread, once per picture */
    void (*shutdown)(void);                     /* once, at exit */
    float window_aspect;        /* the window's shape when it opens, width over height; 0: 4:3 */
    int   save_in_game_folder;  /* (6.12) 1: keep saves in the game's own folder where the host can (docs/api.md section 8); 0: the system's */
} npce_game;

/* Runs the game; returns at exit with the process's status.
 *   --headless       no window and no real time: one update, then one draw
 *   --updates N      end after N updates
 *   --input FILE     the devices by update number (docs/api.md section 4)
 *   --shots DIR      each picture, as DIR/NNNNNN.ppm
 *   --inspect FILE   what the game feeds the engine, each time F12 is pressed */
int npce_run(const npce_game *game, int argc, char **argv);

uint64_t npce_updates(void);   /* updates since init */
double   npce_seconds(void);   /* real time since init */
void     npce_quit(void);      /* end the run after the current call returns */
void     npce_pause(int on);   /* the engine stops calling update; draw goes on */

/* ---- profiling and pictures ---------------------------------------------------------- */

#define NPCE_PROFILE_ZONES 32
typedef struct npce_profile {
    double update_ms, draw_ms;      /* the game thread, in the game's own code */
    double engine_ms;               /* the game thread, in the engine: building the picture */
    double render_ms;               /* the render thread, drawing the last picture */
    double audio_ms;                /* the audio thread over the last second, per second of sound */
    struct { const char *name; double ms; } zones[NPCE_PROFILE_ZONES];
    uint32_t zone_count;
} npce_profile;
void npce_profile_begin(const char *zone);
void npce_profile_end(void);
npce_profile npce_profile_frame(void);

/* the last finished picture as the renderer drew it, at the window's size
   (with no window, the screen's, a pixel for a pixel) with the overlays:
   0xFFRRGGBB, top row first, read back from the GPU (a stall: call it when
   needed); from update, draw or shutdown; NULL when this renderer keeps none.
   Valid until the next call. */
const uint32_t *npce_picture_read(int *width, int *height);

/* ---- jobs --------------------------------------------------------------------- */

typedef void (*npce_job_fn)(void *context, uint32_t index);
typedef struct npce_job_group { uint32_t id; } npce_job_group;

/* runs fn for 0..count-1; returns when all are done */
void npce_jobs(npce_job_fn fn, void *context, uint32_t count);
npce_job_group npce_jobs_begin(npce_job_fn fn, void *context, uint32_t count);
void npce_jobs_wait(npce_job_group group);
uint32_t npce_cores(void);


/* ---- display and the window ------------------------------------------------------- */

typedef struct npce_display {
    int32_t width, height;          /* the window's pixels */
    float   safe_left, safe_top, safe_right, safe_bottom;   /* in pixels */
    float   refresh_hz;             /* 0: not known */
    float   scale;                  /* (6.9) the window's pixels per system point on the display it is on now: 2 on a Retina Mac;
                                       1 where the system has no such idea. Changes when the window moves to a display of
                                       another scale or the player changes the setting; the window's pixels, the picture and
                                       the safe area keep their meaning */
    uint8_t keyboard;               /* the player has a hardware keyboard */
    uint8_t full_screen;            /* (6.5) the window fills its display, or is going to */
    uint8_t full_screen_switch;     /* (6.5) npce_full_screen can switch it (the desktop hosts) */
} npce_display;
npce_display npce_display_info(void);
/* (6.5) the window full screen (on) or a window (off), as the player's own
   switch does it (macOS's View menu, F11 and Alt+Enter on Windows and Linux).
   It reads in npce_display_info at once; the system may take a moment to
   finish it. Nothing where full_screen_switch is 0. The window is shown once
   init returns: called in init, the game opens full screen (macOS shows the
   window, then moves it to full screen, its own way). */
void npce_full_screen(int on);
/* the game takes text: the system's on-screen keyboard where there is no
   keyboard; what is typed reads with npce_text_read */
void npce_text_input(int on);

#ifdef __cplusplus
}
#endif
#endif
