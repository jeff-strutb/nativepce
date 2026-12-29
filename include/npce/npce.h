/*
 * npce.h: NativePCE, a native engine for decompiled PC Engine games.
 *
 * The engine owns the loop and calls the game at set points. The game says
 * what it means through plain calls. docs/api.md is the contract, and
 * docs/hardware-rules.md the console's rules each call carries; this header
 * declares the whole of version 1.3, built or not (docs/api.md says which).
 */
#ifndef NPCE_H
#define NPCE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NPCE_VERSION_MAJOR 1
#define NPCE_VERSION_MINOR 3
#define NPCE_VERSION_PATCH 0

/* ---- input: docs/api.md section 7 ---------------------------------------------- */

/* Each device as the device has it. The engine maps nothing to a game's
   controls: the game decides what every key, button, stick, pointer and
   finger does, and which of them are its players' pads, six-button pads,
   multitap or mouse. */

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
       its finger is down; (1.3) one lifted again before an update saw it is
       in the next update all the same, and gone in the one after */
    struct { int32_t id; float x, y; } touch[10];
    uint8_t touches;
    /* each controller: on when connected; style NPCE_STYLE_*; buttons
       NPCE_CTL_*; sticks -1..1, y positive downward; triggers 0..1;
       id: the device's identity, the same whenever that device is
       connected (0 when the host cannot tell devices apart); seq: counts up
       each time a different device or a connection takes this index, so a
       game that keeps a player's controller by id (or by seq between two
       updates) knows when the index is no longer theirs; (1.3) pressed,
       released: the buttons gone down and gone up since the last update, as
       keys_pressed and keys_released: a tap that began and ended between two
       updates is in both and not in buttons. What a controller holds as it
       connects is not pressed (in a replay, where a
       controller is there only on the lines that name it, it is) */
    struct { uint8_t on, style; uint16_t buttons; float lx, ly, rx, ry, lt, rt; uint32_t seq; uint64_t id; uint16_t pressed, released; } controller[8];
    /* (1.3) 1 in the first update after the game was held in the background (npce_background_hold) */
    uint8_t returned;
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
/* what has been typed since the last read: 'A'-'Z', digits, space, 8, 13. Typed text is kept only while
   npce_text_input is on (keys typed while it is off never appear); what was kept and not yet read stays until read */
uint32_t npce_text_read(char *buffer, uint32_t max);
/* (1.3) what has been typed on the system's on-screen keyboard (npce_text_input) since the last read of this, as it
   was typed: small and capital letters, digits, signs and space (' ' to '~'), 8, 13. npce_text_read has its letters
   and digits too, and each is read on its own. A keyboard of the player's own gives nothing here */
uint32_t npce_text_typed(char *buffer, uint32_t max);

/* ---- saves and game data: docs/api.md section 8 ------------------------------------ */

int  npce_save_write(const char *name, const void *data, uint32_t size);   /* 0 taken, written off the game thread; -1 refused */
int  npce_save_read(const char *name, void *data, uint32_t size);      /* bytes read, or -1 */
void npce_save_delete(const char *name);
int  npce_save_in_game_folder(void);   /* 1 when saves are in the game's folder now, 0 when in the system's */
/* the most bytes the game's saves may hold together: 2,048 the console's backup memory,
   131,072 a Memory Base 128's; 0, the default, none. A write past it is refused (returns -1) */
void npce_save_limit_set(uint32_t bytes);
/* 1.1. Both answer for the saves as they will be once every write and delete the game has asked for is done, a write
   still being made counted as made, a refused one not: the same at the same update on every run */
/* the bytes a save not yet there may hold under the limit (a save written again may hold these and its own size);
   0 when the saves fill it; UINT32_MAX with no limit */
uint32_t npce_save_space(void);
/* the saves there are, in the order of their names' bytes: the index-th's (0 first) name into name (a name is at most
   127 bytes, so 128 holds any) and its size into size; "" and 0 past the last. Returns how many there are;
   name NULL: only that */
uint32_t npce_save_list(uint32_t index, char *name, uint32_t max, uint32_t *size);

typedef struct npce_asset { uint32_t id; } npce_asset;
npce_asset npce_asset_open(const char *path);                         /* id 0: not found */
uint32_t   npce_asset_read(npce_asset a, void *data, uint32_t size);
void       npce_asset_close(npce_asset a);

/* ---- the local network (1.3): docs/api.md section 8.1 ------------------------------ */

/* packets over UDP and IPv4: a packet may be lost, come twice or late. Addresses are numbers, the first part highest: 0x7F000001 is this machine.
   From the game thread; in a step ahead none of these does anything */
#define NPCE_NET_PACKET 1200   /* the most bytes of one */
typedef struct npce_net_address { uint32_t ip; uint16_t port; } npce_net_address;
int      npce_net_open(uint16_t port);         /* the game's one socket; port 0: any free one. 0 when the port is taken */
void     npce_net_close(void);
int      npce_net_send(npce_net_address to, const void *data, uint32_t size);    /* ip 0xFFFFFFFF: all on the network. 1 when it left */
uint32_t npce_net_receive(npce_net_address *from, void *data, uint32_t max);     /* the next packet's size; 0: none has come */
int      npce_net_network(uint32_t i, uint32_t *ip, uint32_t *mask);  /* this machine's address on network i; 0: there are no more */

/* ---- the game's music code: docs/api.md section 6.2 ------------------------------- */

typedef struct npce_music {
    uint32_t hz;                /* how often tick() runs on the audio thread */
    void (*tick)(void);         /* the game's music code */
    uint32_t queue_bytes;       /* room for messages from the game */
    /* (1.3) the game's own sound, plain PCM: called on the audio thread to fill `frames` frames of stereo (left, right,
       left...) in -1 to 1 at `rate` frames a second, the rate the engine mixes at (docs/api.md section 6.5), mixed
       with the voices' and the music player's output; NULL for none */
    void (*mix)(float *lr, uint32_t frames, uint32_t rate);
} npce_music;

/* ---- the game and the loop: docs/api.md section 1 --------------------------------- */

typedef struct npce_game {
    const char *title;          /* window and app name */
    const char *id;             /* save folder name: letters, digits, dashes */
    uint32_t    update_hz;      /* the fixed rate of update(), e.g. 60 */
    void (*init)(void);                         /* once, before the first update */
    void (*update)(const npce_input *input);    /* game thread, update_hz times a second */
    void (*draw)(float between);                /* game thread, once per picture */
    void (*shutdown)(void);                     /* once, at exit */
    float window_aspect;        /* the window's shape when it opens, width over height; 0: 4:3 */
    int   save_in_game_folder;  /* 1: keep saves in the game's own folder where the host can (docs/api.md section 8); 0: the system's */
    npce_music music;           /* the game's music code (docs/api.md section 6.2); zeroed if none */
    /* (1.3) run-ahead (docs/api.md section 1.1): the most updates the game may be stepped past the real one for the
       picture (NPCE_AHEAD_MOST at most), and what it starts with; 0: never. Every state its updates change is then
       kept (npce_ahead_keep) */
    uint32_t run_ahead;
    void (*ahead)(const npce_input *input);    /* (1.3) a step ahead; NULL: update */
} npce_game;
#define NPCE_AHEAD_MOST 8

/* Runs the game; returns at exit with the process's status.
 *   --headless       no window and no real time: one update, then one draw
 *   --updates N      end after N updates
 *   --input FILE     the devices by update number (docs/api.md section 7); the pointer and fingers in window pixels,
 *                    or (1.2) in the picture's pixels, so a replay presses the same place at any window size
 *   --shots DIR      each picture, as DIR/NNNNNN.ppm
 *   --sound FILE     the sound, 16-bit stereo, at the mixing rate (docs/api.md section 6.5; headless)
 *   --ahead N        (1.3) N steps ahead to start with, no more than the game's run_ahead
 *   --state FILE     (1.3) a hash of the kept memory after each real update
 *   --ahead-check    (1.3) each real update held against the step ahead that guessed it; exits 1 if any differ
 *   --real-time      (1.3) with --headless: the updates at their own rate, for games that play with each other
 *   --net-lag MS[,JITTER[,LOSS]]  (1.3) what comes from the network arrives that much later, up to JITTER ms more,
 *                    and LOSS of a hundred packets never
 *   --inspect FILE   an inspection of the engine's state (docs/api.md section 10) at the end of the picture after F12 is
 *                    pressed, and (stage 16) at each update --inspect-at gives
 *   --inspect-at N   update numbers to inspect at: N, N-M and lists of them by commas */
int npce_run(const npce_game *game, int argc, char **argv);

uint64_t npce_updates(void);   /* updates since init */
double   npce_seconds(void);   /* real time since init */
void     npce_quit(void);      /* end the run after the current call returns */
/* the system's suspension of the game: while on, the engine calls no update (so no input reaches the game, and the
   player cannot end it through the game's controls) and the game's clock stops, nothing being caught up after; draw
   goes on, and is where the game turns it off. A headless run, which has no real time, ignores it. A game's own pause
   (a screen the player leaves with a button) is the game's own state, its update running on (docs/api.md section 1) */
void     npce_pause(int on);
/* (1.3) while the app is in the background on Android, the device asleep or another app in front, there is no update, no
   draw and no sound, and npce_input.returned tells of it after; off until turned on. Elsewhere nothing */
void     npce_background_hold(int on);
/* (1.3) a short knock that the player feels in the phone in their hand, from 0 to 1 how hard; nothing where the device has
   no such thing or its owner has turned it off, and nothing elsewhere */
void     npce_knock(float strength);

/* ---- run-ahead (1.3): docs/api.md section 1.1 --------------------------------------- */

/* memory the game's updates change: saved before the steps ahead and put back before the next real update. Once for each,
   from init or before npce_run; again with another size when it has grown; 0 bytes: no longer kept. `name` (kept, not
   copied; or NULL) is for --ahead-check */
void npce_ahead_keep(void *p, size_t bytes, const char *name);
/* state the game saves and puts back itself, after the kept memory in both */
void npce_ahead_keep_calls(void (*save)(void), void (*restore)(void));
/* before a step ahead writes memory too large to keep whole: these bytes are put back; nothing in a real update */
void npce_ahead_log(void *p, size_t bytes);
/* the steps ahead from the picture of this update on, up to npce_game.run_ahead; 0: none */
void npce_ahead_set(uint32_t steps);
/* the step ahead that is running, from 1; 0 in a real update, and in draw */
uint32_t npce_ahead(void);
/* for what must not be run ahead (a level's load): in a step ahead, 1, and the picture is of the real update instead; the
   game returns at once. 0 in a real update */
int npce_ahead_stop(void);

/* ---- profiling and pictures: docs/api.md sections 9 and 10 ------------------------- */

#define NPCE_PROFILE_ZONES 32
typedef struct npce_profile {
    double update_ms, draw_ms;      /* the game thread, in the game's own code */
    double engine_ms;               /* the game thread, in the engine: building the picture */
    double render_ms;               /* the render thread, drawing the last picture */
    double audio_ms;                /* the audio thread over the last second, per second of sound */
    struct { const char *name; double ms; } zones[NPCE_PROFILE_ZONES];
    uint32_t zone_count;
    double ahead_ms;                /* (1.3) the game thread, running ahead: the save and the steps */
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

/* ---- jobs: docs/api.md section 2 ----------------------------------------------------- */

typedef void (*npce_job_fn)(void *context, uint32_t index);
typedef struct npce_job_group { uint32_t id; } npce_job_group;

/* runs fn for 0..count-1; returns when all are done */
void npce_jobs(npce_job_fn fn, void *context, uint32_t count);
npce_job_group npce_jobs_begin(npce_job_fn fn, void *context, uint32_t count);
void npce_jobs_wait(npce_job_group group);
uint32_t npce_cores(void);

/* ---- the picture: set in draw; docs/api.md section 3 -------------------------------- */

typedef struct npce_tiles { uint32_t id; } npce_tiles;
typedef struct npce_map { uint32_t id; } npce_map;
typedef struct npce_image { uint32_t id; } npce_image;
typedef struct npce_draw_list { uint32_t id; } npce_draw_list;

/* how wide one of the screen's pixels is: as one of 256, 341 or 512 across the
   same width of the television (the console's three pixel widths). 256 is the default */
typedef enum { NPCE_PIXEL_256 = 0, NPCE_PIXEL_341 = 1, NPCE_PIXEL_512 = 2 } npce_pixel_width;

typedef struct npce_screen {
    int32_t width, height;      /* the picture, in its pixels and lines: any size; 0: 256 x 240 */
    uint8_t pixel_width;        /* npce_pixel_width: the shape of a pixel */
    uint8_t grey;               /* the picture in shades of grey, as the console's with its colour burst off, by the
                                   engine's provisional rule (hardware-rules.md C-8 has no source): BT.601's brightness */
    uint8_t blank;              /* the whole picture the border colour, as the console's with both its layer and
                                   its sprites off when a picture begins */
    int32_t border_left, border_right, border_top, border_bottom;
                                /* how much of the border colour (palette entry 256) is shown around the picture,
                                   in its pixels and lines: the console's display start and end; 0 none */
    float   aspect;             /* the shape the screen is shown at, width over height, whatever the window's:
                                   0 the console's pixels by pixel_width; NPCE_ASPECT_FILL fills the window */
} npce_screen;
#define NPCE_ASPECT_FILL (-1.0f)
void npce_screen_set(const npce_screen *s);

/* (1.3) Game thread. The picture shader the finished picture is shown through, overlays included, from the next
   picture on; none by default, and a game may change it at any time. A picture shader has the game's own dots and
   layers to work from, not the finished window. What lies round the screen's shape stays as it is, and the game's
   coordinate space does not change. docs/api.md section 5.1 */
typedef enum npce_picture_shader {
    NPCE_SHADER_NONE,          /* the plain picture */
    NPCE_SHADER_CATHODE,       /* Cathode: a slot-mask television, at any window size. On a display that can go brighter than
                                  its white (HDR) it uses that by itself, and on one of 120 Hz or more it draws the
                                  picture as a beam does, for sharper motion */
    NPCE_SHADERS               /* how many there are */
} npce_picture_shader;
void npce_picture_shader_set(npce_picture_shader shader);
/* its name, for a game that lists them: "None", "Cathode"; NULL past the last. Any thread */
const char *npce_picture_shader_name(npce_picture_shader shader);

typedef struct npce_limits {
    uint16_t sprite_cells_per_line;  /* 16 the console's: sixteen pixels of sprite a line, a 32-wide sprite two;
                                        the sprites first in the list keep their place; 0 none */
    uint8_t  sprites_clip;           /* sprites kept to the picture's width, as the console's (they never wrap) */
} npce_limits;
void npce_limits_set(const npce_limits *l);   /* the default is no limits */


/* ---- tiles, maps and the palette: docs/api.md section 3.2 ---- */

typedef enum {
    NPCE_TILES_PLANAR,          /* the console's: an 8 x 8 tile is 16 little-endian words, words 0-7 its rows' planes 0
                                   (low byte) and 1 (high byte), words 8-15 planes 2 and 3, the leftmost texel in bit 7; a
                                   16 x 16 sprite cell is 64 words, 16 rows of plane 0, then of planes 1, 2 and 3, the
                                   leftmost texel in bit 15 */
    NPCE_TILES_PACKED           /* a byte a texel, 0-15, rows top first */
} npce_tile_format;
typedef enum { NPCE_IMAGE_INDEXED, NPCE_IMAGE_RGBA } npce_image_format;
/* which of a texel's four planes are read: all (the default), or two, as the console's four-colour modes (docs/api.md 3.3, 3.4) */
typedef enum { NPCE_PLANES_ALL = 0, NPCE_PLANES_01 = 1, NPCE_PLANES_23 = 2 } npce_planes;

/* a tile set of count tiles, each size x size texels (8 the console's layer tiles, 16 its sprite cells), 16 colours;
   texels_per_pixel 1, or more for high-resolution art; a tile never written reads 0 */
npce_tiles npce_tiles_create(uint8_t size, uint32_t count, uint8_t texels_per_pixel);
void npce_tiles_write(npce_tiles t, uint32_t first, const void *data, uint32_t count, npce_tile_format f);
typedef struct npce_map_entry { uint16_t tile; uint8_t palette; } npce_map_entry;   /* palette 0-15: entries 16 p to 16 p + 15 */
npce_map npce_map_create(uint32_t width, uint32_t height);                          /* in tiles, any size */
void npce_map_write(npce_map m, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const npce_map_entry *entries);
/* the console's 16-bit map words, for converted data: the tile in bits 0-11, the palette in bits 12-15 */
void npce_map_write_pce(npce_map m, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *words);
/* the console's 512 colours, 9 bits each: blue in bits 0-2, red in 3-5, green in 6-8. Entries 0-255 are the layers'
   sixteen palettes and 256-511 the sprites'; entry 0 is the backdrop, shown wherever a layer's texel is 0 (in every
   palette) and nothing is in front; entry 256 is the border. Unwritten entries are 0, black */
void npce_palette_write(uint32_t first, uint32_t count, const uint16_t *grb9);
void npce_palette_write_rgb(uint32_t first, uint32_t count, const uint32_t *rgb24);   /* colours past 9 bits */

npce_image npce_image_create(uint32_t w, uint32_t h, npce_image_format f);
void npce_image_write(npce_image i, const void *texels);

/* ---- layers: docs/api.md section 3.3 ---- */

typedef struct npce_layer {
    uint8_t     enabled;
    npce_tiles  tiles;              /* of 8 x 8 tiles */
    npce_map    map;
    int32_t     scroll_x, scroll_y; /* the map's pixel at the picture's top left */
    uint8_t     outside;            /* 0: the map repeats, as the console's; 1: nothing is drawn outside it */
    uint8_t     planes;             /* npce_planes: NPCE_PLANES_01 or _23 keep only those bits of each texel, as the
                                       console's four-colour background */
    npce_image  image;              /* in place of tiles and map: a whole picture (section 4) */
    npce_draw_list draw_list;       /* in place of tiles and map: a game's own drawing (section 4) */
    int16_t     scroll_x_sub, scroll_y_sub;     /* 256ths of a pixel added to the scroll where the layer is drawn, so a
                                                   scroll can stand between pixels (a game drawing between its updates);
                                                   0 is the whole scroll alone. The line rules keep to the whole scroll */
} npce_layer;
/* layer 0 is the console's background; layer 1 the SuperGrafx's second (section 3.5) */
void npce_layer_set(uint8_t layer, const npce_layer *l);

/* ---- sprites: docs/api.md section 3.4 ---- */

typedef struct npce_sprite {
    int32_t  x, y;                  /* the sprite's top left in the picture, any place */
    uint16_t width, height;         /* in pixels, multiples of 16; the console's are 16 or 32 wide by 16, 32 or 64 high */
    npce_tiles tiles;               /* of 16 x 16 cells */
    uint16_t cell;                  /* its first cell, as the console's pattern number: the cell at column c and row r of
                                       the sprite is cell + c + 2 r (at most 2 columns), cell + c + (width / 16) r past
                                       them; the bits of cell that the console's sizes replace are ignored, as there */
    uint8_t  palette;               /* 0-15: entries 256 + 16 p to 256 + 16 p + 15 */
    uint8_t  in_front;              /* 1: in front of the layer; 0: shown only where the layer's texel is 0 */
    uint8_t  hflip, vflip;          /* the whole sprite, its cells with it, as the console's */
    uint8_t  planes;                /* npce_planes: NPCE_PLANES_01 or _23 read only those two planes, as colours 0-3,
                                       as the console's two-plane sprites */
    int16_t  x_sub, y_sub;          /* 256ths of a pixel added to x and y where the sprite is drawn; the line rules go
                                       by the whole place. 0: the whole place alone */
} npce_sprite;
/* set 0 the console's sprites, set 1 the SuperGrafx's second; in order, the first in front of the others */
void npce_sprites_set(uint8_t set, const npce_sprite *list, uint32_t count);
/* whether a set's sprites are shown; until set, shown */
void npce_sprites_show(uint8_t set, uint8_t on);
/* what the console's sprite status told a game, for the sprites set this picture: the first line on which a sprite was
   left out for the console's limit of 16 cells a line (whatever npce_limits says), and the first line on which the first
   sprite of the list showed a texel over another sprite's; -1 none. Worked out from the list and the tiles, on the game
   thread, only when asked. It answers for one drawn picture's list, and which picture was drawn last before an update
   varies with timing, so kept in game state it does not replay exactly (docs/api.md 3.4) */
typedef struct npce_sprite_events { int32_t overflow_line, hit_line; } npce_sprite_events;
npce_sprite_events npce_sprites_events(uint8_t set);

/* ---- SuperGrafx: the two sets' order and windows, docs/api.md section 3.5 ---- */

enum { NPCE_REGION_OUTSIDE, NPCE_REGION_IN_1, NPCE_REGION_IN_2, NPCE_REGION_IN_BOTH };
enum {
    NPCE_ORDER_FIRST_FRONT = 0,             /* set 0's layer and sprites in front of set 1's */
    NPCE_ORDER_SECOND_SPRITES_BETWEEN = 1,  /* set 1's sprites in front of set 0's layer, behind set 0's sprites */
    NPCE_ORDER_FIRST_SPRITES_BEHIND = 2     /* set 0's sprites behind set 1's layer */
};
typedef struct npce_region { uint8_t hide_first, hide_second, order; } npce_region;
typedef struct npce_windows {
    int32_t     right[2];           /* window w covers the picture's columns 0 to right[w] - 1; 0 none */
    npce_region region[4];          /* by NPCE_REGION_*: what shows where neither window is, in one only, in both */
} npce_windows;
/* until set (and zeroed): no windows, both sets shown everywhere, set 0 in front */
void npce_windows_set(const npce_windows *w);

/* ---- changes by line: docs/api.md section 3.6 ---- */

/* what a line can change; those with a layer, set, window or region add it, the palette an entry */
typedef enum {
    NPCE_LINE_SCROLL_X = 0,         /* + layer */
    NPCE_LINE_SCROLL_Y = 2,         /* + layer: the console's, so the line shows the map's row value + 1 (section 3.6) */
    NPCE_LINE_LAYER_ON = 4,         /* + layer */
    NPCE_LINE_SPRITES_ON = 6,       /* + set */
    NPCE_LINE_SCROLL_X_SUB = 8,     /* + layer */
    NPCE_LINE_SCROLL_Y_SUB = 10,    /* + layer */
    NPCE_LINE_PLANES = 12,          /* + layer */
    NPCE_LINE_WIDTH = 16,           /* the pixels the line shows from its left; the rest the border colour */
    NPCE_LINE_PIXEL_WIDTH = 17,     /* npce_pixel_width */
    NPCE_LINE_GREY = 18,            /* 1 grey, 0 colour, as npce_screen.grey (its rule provisional) */
    NPCE_LINE_BORDER_LEFT = 19,
    NPCE_LINE_BLANK = 20,           /* the line in the backdrop's colour, as the console's with both off from a line */
    NPCE_LINE_WINDOW_RIGHT = 24,    /* + window */
    NPCE_LINE_REGION = 28,          /* + region: hide_first | hide_second << 1 | order << 2 */
    NPCE_LINE_PALETTE = 1024        /* + entry 0-511: a 9-bit colour, as npce_palette_write's */
} npce_line_field;
void npce_line(uint32_t line, npce_line_field field, int32_t value);
void npce_line_from(uint32_t line, int32_t column, npce_line_field field, int32_t value);   /* a change inside a line */
void npce_lines(uint32_t first, uint32_t count, npce_line_field field, const int32_t *values);
/* (1.3) a backdrop or border whose colour goes by the console's steps down the picture (palette entry 0 or 256 written by
   line), as a sky, drawn as the smooth shade the steps stand for, at the window's own pixels: never more than half a step
   from what the game gave. `most`: how many steps of a channel's 8 two lines beside each other may be apart in one shade;
   what is further apart is an edge and stays one. 0, as it is at first: the steps are drawn as they are. Kept until the
   next call. docs/api.md section 3.6 */
void npce_shades_smooth(uint8_t most);

/* ---- the drawing pipeline: a game's own drawing, straight into the frame as a layer: docs/api.md section 4 ---- */

typedef struct npce_vertex {
    float x, y;                     /* in the list's pixels, with sub-pixel precision */
    float z;                        /* depth in the list, 0 to 1, nearest at the end npce_draw_depth_order says (0 by default);
                                       the nearer is drawn, and of equal depths the later */
    float w;                        /* what x, y and z were divided by in projecting them, for texture coordinates that
                                       follow perspective; 0 or 1 none */
    float u, v;                     /* in the material's image's texels */
    uint32_t colour;                /* 0xAARRGGBB, without an image; alpha 0 draws nothing */
} npce_vertex;
typedef struct npce_shader { uint32_t id; } npce_shader;
typedef struct npce_material {
    npce_image image;               /* full colour, or indexed through the palette (0 see-through);
                                       no image: the vertices' colour */
    npce_shader shader;             /* none: the image's or colour's value as it is */
    float inputs[8];                /* what the shader reads with npce_input */
} npce_material;
/* a shader the game's build compiled (tools/npce-shaders), by its name. Its shade() can read npce_image(ivec2),
   npce_input(int) and npce_pixel(): the place of the pixel being shaded in the list's own pixels (x right, y down,
   the centre of the first pixel at (0.5, 0.5)) */
npce_shader npce_shader_load(const char *name);
typedef struct npce_rect { float x0, y0, x1, y1; } npce_rect;
typedef enum { NPCE_FILL_SMOOTH, NPCE_FILL_EXACT } npce_fill_rule;

npce_draw_list npce_draw_list_create(void);
void npce_draw_list_clear(npce_draw_list d, uint32_t width, uint32_t height);
void npce_draw_tris(npce_draw_list d, const npce_vertex *v, uint32_t count, const npce_material *m);
void npce_draw_lines(npce_draw_list d, const npce_vertex *v, uint32_t count, const npce_material *m);
void npce_draw_image(npce_draw_list d, npce_image i, const npce_rect *to, const npce_material *m);
/* smooth: vertices where given; exact: on the list's whole pixels */
void npce_draw_rule(npce_draw_list d, npce_fill_rule r);
/* how many samples a pixel of the list has: 1, 2, 4, 8 (the default) or 16.
   Each is composed as a pixel is and the colours averaged, so edges are
   smooth; 1 gives hard edges. A GPU that can't fill so many uses the most it
   can, and no more than the picture's own (4 where the GPU has them, since
   1.3; 8 before); a list with fewer is drawn into a target of its own, a
   window-sized pass for it. Kept until changed */
void npce_draw_samples(npce_draw_list d, uint32_t samples);
/* (1.3) this picture, the list is drawn into one of the game's full-colour images on the GPU, which it replaces, and
   not into the picture: its width x height cover the image, at the list's samples a texel, with a depth of its own
   over z's whole range in the list's order, cleared each time; its own colours, none of the picture's grey. A texel's
   alpha is how much of it the list covers, its colour the list's there (straight, as npce_image_write's); a texel the
   list does not cover is 0x00000000. Lists drawn after it in this picture (a later call, the layers, the overlays)
   read the result as they read the image. From draw, each picture it is wanted, in the order the calls are made,
   before the picture is drawn; the list as it stands when draw returns, so one list drawn into two images draws the
   same into both. A list may read the image it is drawn into: it reads what the image held before. An indexed image
   read in it goes through the palette as the picture's first line starts. docs/api.md section 4 */
void npce_draw_list_to_image(npce_draw_list d, npce_image target);

/* ---- a picture of draw lists alone (1.3) ---- */
/* This picture is `count` of the game's lists, each drawn over the ones before, and nothing of the console's picture:
   no layers, sprites, windows, blanking, grey, limits or changes by line are read, whatever was set. Of
   npce_screen_set it takes width, height, pixel_width, the border's sizes (black, being nothing of the console's) and
   aspect; the overlays are drawn over it as over any picture. Each list's width x height cover the picture, at the
   picture's samples, with a depth of its own over z's whole range in the list's order, so nothing of one list hides
   another's. A pixel is what the list draws: the vertex colour, the image or the game's shader, its alpha how much of
   the pixel it covers. Then `over`, 0xAARRGGBB, is blended over all of them by its alpha (a fade or a flash as the
   game's own colour; 0 none), under the overlays. An indexed image reads palette entries 0-255 as they stand when draw
   returns. A list never cleared or with nothing drawn is left out; count 0 is a black picture. At most
   NPCE_PICTURE_LISTS. From draw, each picture. docs/api.md section 4 */
#define NPCE_PICTURE_LISTS 64
void npce_picture_lists(const npce_draw_list *lists, uint32_t count, uint32_t over);

/* ---- a list's depth state: which faces are drawn, and how depth is tested and kept ---- */

typedef enum { NPCE_CULL_NONE, NPCE_CULL_BACK, NPCE_CULL_FRONT } npce_cull;
typedef struct npce_draw_state {
    uint8_t cull;               /* npce_cull: the triangles left out, by their winding as the list draws them (x right, y down) */
    uint8_t front_ccw;          /* 0: a front face is clockwise on the screen, as the list is drawn; 1: counter-clockwise */
    uint8_t depth_keep;         /* 1: tested against the depth (nearer or equal is drawn) and not written to it */
    float depth_bias;           /* nearer by this many (rounded to a whole number) of the depth's smallest steps at that depth */
    float depth_slope;          /* and by this times the triangle's depth slope a pixel (as a GPU's polygon offset) */
} npce_draw_state;
/* the state of the triangles (npce_draw_tris) and meshes (npce_draw_mesh) drawn after it in this list, until set again.
   All zero is how a list draws without it. Lines and images are not affected. npce_draw_list_clear sets it back to all
   zero (as it does npce_draw_rule), so a list sets what it needs each picture, as it draws. The bias is dependable only
   in a list with a depth of its own (below), and in the picture's depth where it is float (Metal and Direct3D 12 and 11,
   a Vulkan device that has it; since 1.3: 24 bits before on Vulkan and Direct3D) */
void npce_draw_state_set(npce_draw_list d, const npce_draw_state *s);
/* the list keeps a depth of its own: the z it is given (npce_vertex.z, npce_view's depth), unchanged, in 32-bit float
   over the whole range 0 to 1, cleared each picture, and drawn into a target of its own, a window-sized pass at the list's
   samples, then placed in its layer's place among the layers, like a list with fewer samples than the picture's. Kept
   until changed. A picture has room for 4 such targets (and lists with fewer samples): the rest draw in the picture's
   passes with the picture's depth, as does a list where the device has no 32-bit float depth (the engine says so once).
   (1.3) A NEAR_1 list at the picture's samples, shown on one layer alone in a picture without the SuperGrafx's other
   orders, is drawn in the picture's own pass instead, first, its z as exact as in a target of its own: no window-sized
   target for it. One such list a picture */
void npce_draw_depth_own(npce_draw_list d, uint32_t on);
/* which end of the list's z is nearer, kept until changed: NEAR_0 (the default) z = 0 nearest, cleared to 1 and drawn
   where less or equal; NEAR_1 z = 1 nearest, cleared to 0 and drawn where greater or equal. Of equal depths the later in
   both. The order a list has when it is composed (the picture's end of draw) is the one that applies to all of it. An
   image (npce_draw_image) is at the list's nearest end of z in that order; lines have the z they are given */
typedef enum { NPCE_DEPTH_NEAR_0, NPCE_DEPTH_NEAR_1 } npce_depth_order;
void npce_draw_depth_order(npce_draw_list d, npce_depth_order order);

/* ---- instanced meshes: one model drawn many times, projected on the GPU ---- */

typedef struct npce_mesh { uint32_t id; } npce_mesh;
typedef struct npce_mesh_vertex {
    float x, y, z;                  /* model space */
    float u, v;                     /* in the material's image's texels */
    uint32_t colour;                /* 0xAARRGGBB, without an image; alpha 0 draws nothing */
} npce_mesh_vertex;
/* room for max_vertices (up to 262,144); none made is id 0 */
npce_mesh npce_mesh_create(uint32_t max_vertices);
/* the mesh's triangles, count a multiple of 3 up to its room: kept until written again. Only a mesh written is
   sent to the GPU, only the vertices written. From the game thread */
void npce_mesh_write(npce_mesh m, const npce_mesh_vertex *v, uint32_t count);

typedef struct npce_view {
    float eye[3];                   /* the eye's place in the world */
    float rot[9];                   /* world to view, row major: view = rot * (world - eye); Z is view[2], ahead */
    float f, cx, cy;                /* screen x = cx + f * X / Z, y = cy + f * Y / Z, in the list's pixels */
    float near;                     /* nothing nearer than this Z is drawn: a triangle across it is cut (above 0) */
    float depth_a, depth_b, depth_max;   /* the list's depth, as npce_vertex.z, in the list's order: z = depth_a - depth_b / Z,
                                       for z from 0 up to depth_max; what would lie outside that is not drawn */
} npce_view;
typedef struct npce_instance { float x, y, z, size; } npce_instance;   /* world place, uniform scale */
/* the mesh at each instance, one instanced draw: world = instance.xyz + size * model, then the view's projection,
   done on the GPU, and the material as npce_draw_tris has it */
void npce_draw_mesh(npce_draw_list d, npce_mesh m, const npce_view *view, const npce_instance *instances,
                    uint32_t count, const npce_material *mat);

/* ---- sound: docs/api.md section 6 ---------------------------------------------------- */

typedef struct npce_sample { uint32_t id; } npce_sample;
typedef enum {
    NPCE_SAMPLE_ADPCM,          /* the console's ADPCM: 4-bit codes, two a byte, the high four bits first */
    NPCE_SAMPLE_STEPS,          /* a byte a step, 0-31: what a PSG voice in direct mode plays */
    NPCE_SAMPLE_PCM16           /* 16-bit signed little-endian, one channel */
} npce_sample_format;
typedef struct npce_sound_limits {
    uint16_t psg_voices;        /* 6 the console's */
    uint16_t sample_voices;     /* 1 the console's (its one ADPCM unit) */
    uint32_t sample_bytes;      /* 65,536 the console's ADPCM memory: the bytes of the NPCE_SAMPLE_ADPCM samples loaded
                                   together; step and 16-bit samples are not counted */
} npce_sound_limits;            /* 0: none, the default */

/* game thread */
npce_sample npce_sample_load(const void *data, uint32_t size, npce_sample_format f);
void npce_sound_limits_set(const npce_sound_limits *l);
void npce_music_send(const void *message, uint32_t size);

/* audio thread: music code must never wait, lock, allocate, do file work or block */

/* the PSG's voices (section 6.3) */
typedef enum { NPCE_PSG_OFF = 0, NPCE_PSG_WAVE = 1, NPCE_PSG_DIRECT = 2 } npce_psg_kind;
void npce_psg_mode(uint32_t v, npce_psg_kind mode);
/* the voice's 32 steps, 0-31 each, played from the first */
void npce_psg_wave(uint32_t v, const uint8_t steps[32]);
/* the console's: a step every `period` counts of the PSG's 3.58 MHz clock, so the wave's pitch is 111,861 / period Hz;
   0 is 4096 */
void npce_psg_period(uint32_t v, uint16_t period);
/* level 0-31, left and right 0-15, as the console's: each balance step and each step of the level's top four bits
   3 dB, its lowest bit 1.5 dB, summed with the whole PSG's balance; silent when any is 0 or, in 3 dB steps (the level by its top four bits), they
   sum past 15 */
void npce_psg_volume(uint32_t v, uint8_t level, uint8_t left, uint8_t right);
/* direct mode: the step the voice puts out from now, 0-31 */
void npce_psg_direct(uint32_t v, uint8_t step);
/* direct mode from a sample (NPCE_SAMPLE_STEPS its steps; NPCE_SAMPLE_PCM16 its 16 bits, the voice's full swing),
   one value every 1 / rate s, rate in thousandths of a hertz; to its end */
void npce_psg_play(uint32_t v, npce_sample s, uint32_t rate_mhz);
/* noise in place of the wave: rate 0-31, the console's (a new value every 64 x (31 - rate) counts, 32 at 31) */
void npce_psg_noise(uint32_t v, uint8_t on, uint8_t rate);
/* the console's modulation: voice 1's wave bends voice 0's period, by (step - 16) shifted up 0, 2 or 4 bits for depth
   1, 2 or 3 (0 off); voice 1 runs rate (0 as 256) times slower than its period says; hold keeps it at its first step */
void npce_psg_lfo(uint8_t depth, uint8_t rate, uint8_t hold);
/* the whole PSG's balance, 0-15 each */
void npce_psg_balance(uint8_t left, uint8_t right);
typedef struct npce_psg_state { uint8_t step, output; } npce_psg_state;   /* the wave's step now and its value */
npce_psg_state npce_psg_read(uint32_t v);

/* sample voices: ADPCM and other samples (section 6.4) */
/* 1.2. ADPCM's base rate, in thousandths of a hertz as rate_mhz: adpcm_rate n plays at NPCE_ADPCM_BASE_MHZ / (16 - n)
   codes a second. The engine plays by this value, so a game that times a play from it agrees with what is heard. The
   console's own base is OPEN (docs/hardware-rules.md A-3): this is the provisional 32,087.5 Hz, and may change */
#define NPCE_ADPCM_BASE_MHZ 32087500u
enum { NPCE_END_STOP = 0, NPCE_END_ON = 1, NPCE_END_LOOP = 2 };
typedef struct npce_voice {
    npce_sample sample;
    uint32_t start, length;     /* in the sample's units: ADPCM codes (two a byte), steps or PCM samples; 0: to its end */
    uint32_t rate_mhz;          /* samples a second, in thousandths; 0 with ADPCM: adpcm_rate */
    uint8_t  adpcm_rate;        /* 0-15, the console's: NPCE_ADPCM_BASE_MHZ / (16 - n) */
    uint8_t  end;               /* NPCE_END_STOP at the length; _ON plays on past it to the sample's end, as the chip
                                   without its stop; _LOOP from start again with no gap */
} npce_voice;
void npce_voice_play(uint32_t v, const npce_voice *voice);
void npce_voice_stop(uint32_t v);
void npce_voice_volume(uint32_t v, uint8_t left, uint8_t right);   /* 0-255; 255 until set */
void npce_voice_fade(uint32_t v, uint8_t to, uint32_t ms);         /* the volume to `to`, evenly over ms */
/* playing; ended at its length; half: the chip's half status (docs/api.md 6.4); what is left, in the sample's units */
typedef struct npce_voice_state { uint8_t playing, ended, half; uint32_t left; } npce_voice_state;
npce_voice_state npce_voice_read(uint32_t v);

/* the whole mix */
void npce_sound_mute(int on);
uint32_t npce_music_receive(void *buffer, uint32_t max);    /* the next message from the game, or 0 */

/* ---- the music player: sound files from the game's assets, docs/api.md section 6.6 ---- */

/* game thread; none waits on the decoder */
typedef struct npce_track { uint32_t id; } npce_track;
npce_track npce_track_open(const char *asset);   /* a WAV or FLAC file; id 0: not found or not one */
void npce_track_close(npce_track t);
/* plays t from sample frame `from`; at its end, from frame loop_from again if loop, else it stops */
void npce_track_play(npce_track t, uint64_t from, int loop, uint64_t loop_from);
void npce_track_pause(int on);
void npce_track_stop(void);
void npce_track_volume(uint8_t volume);          /* 0-255; 255 until set */
void npce_track_fade(uint8_t to, uint32_t ms);
typedef struct npce_track_state {
    npce_track track;
    uint8_t playing, paused, ended;
    uint64_t frame;             /* the frame being heard now */
    uint32_t rate;              /* the file's frames a second */
} npce_track_state;
npce_track_state npce_track_read(void);

/* ---- display and the window: docs/api.md section 5 ---------------------------------- */

typedef struct npce_display {
    int32_t width, height;          /* the window's pixels */
    float   safe_left, safe_top, safe_right, safe_bottom;   /* in pixels */
    float   refresh_hz;             /* 0: not known */
    float   scale;                  /* the window's pixels per system point on the display it is on now: 2 on a Retina Mac;
                                       1 where the system has no such idea. Changes when the window moves to a display of
                                       another scale or the player changes the setting; the window's pixels, the picture and
                                       the safe area keep their meaning */
    uint8_t keyboard;               /* the player has a hardware keyboard */
    uint8_t full_screen;            /* the window fills its display, or is going to */
    uint8_t full_screen_switch;     /* npce_full_screen can switch it (the desktop hosts) */
} npce_display;
npce_display npce_display_info(void);
/* the window full screen (on) or a window (off), as the player's own
   switch does it (macOS's View menu, F11 and Alt+Enter on Windows and Linux).
   It reads in npce_display_info at once; the system may take a moment to
   finish it. Nothing where full_screen_switch is 0. The window is shown once
   init returns: called in init, the game opens full screen (macOS shows the
   window, then moves it to full screen, its own way). */
void npce_full_screen(int on);
/* the game's UI over the picture: its image's corners top left, top right and
   bottom left, in window pixels; alpha 0-1; no image: off. RGBA images only. */
#define NPCE_OVERLAYS 32
void npce_overlay_set(uint32_t id, npce_image i, const float corners[6], float alpha);
/* the game takes text: the system's on-screen keyboard where there is no
   keyboard; what is typed while it is on reads with npce_text_read, and
   nothing typed while it is off, and as it was typed with npce_text_typed.
   Called in update, it holds from the next update on, so a replay collects
   the same text */
void npce_text_input(int on);

#ifdef __cplusplus
}
#endif
#endif
