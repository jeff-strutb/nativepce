# NativePCE's API, version 1.3

**Status: written at stage 1 (2026-11-29), for the maintainer's review; built since.** Stage 0's loop, jobs, input,
saves, game data, profiling and display (sections 1, 2, 5, 7 to 10) run as nativeshvc's do; the picture (section 3) is
built at stages 3 to 5, the sound (section 6) at stages 6 and 7, and section 4 with the overlays of section 5 at stage 17
(the plan's "Where the work stands" and section 9). `docs/contract.md` holds the stability rules,
`docs/hardware-rules.md` the console's rules each call carries, and `native-engine-plan.md` how the engine is planned.
To bring a game to it: [`conversion-guide.md`](conversion-guide.md), and for a game written for a System Card,
[`system-card.md`](system-card.md), which gives every one of the card's entries with the call here that replaces it.

## 0. Conventions

- **One header,** `npce/npce.h`, C99 and C11 with no platform types. Everything is prefixed `npce_`.
- **The PC Engine's units, without its limits.** Where a value defines how something looks or sounds, the API uses the
  console's own units: its 9-bit colours, its tile and sprite formats, its map words, its PSG's period, levels and
  balance, its ADPCM's codes and rates. A converted game's numbers carry straight across. Where the console had a
  limit, such as 64 sprites, 16 a line, six voices or 64 KB of ADPCM memory, the API takes a wider type and the limit
  becomes a setting, by default none.
- **No addresses, registers, ports, clock or BIOS.** Objects are handles, such as `npce_tiles` and `npce_map`, made by
  the game. Positions are pixels and lines. Time is the update count and real time. No call names a register, an I/O
  page address, a video memory address, a System Card entry or a disc's sectors or tracks (principles 2, 5 and 12).
  Where a rule is stated in a console clock (a period, a rate), the clock is only the unit the number is counted in.
- **Every rule has its source.** `hardware-rules.md` gives each rule's id (`V-5`) and where it comes from; this
  document names the id where a call carries one, and section 12 maps every one.
- **Errors** in a game's use of the API are reported, naming the call and the bad value, and end the run in debug builds.
  Release builds report them once and ignore the call.

## 1. The game and the loop

```c
typedef struct npce_game {
    const char *title;          /* window and app name */
    const char *id;             /* save folder name: letters, digits, dashes */
    uint32_t    update_hz;      /* the fixed rate of update(), e.g. 60; at most 1000000000, a nanosecond each */
    void (*init)(void);                         /* once, before the first update */
    void (*update)(const npce_input *input);   /* game thread, update_hz times a second */
    void (*draw)(float between);                /* game thread, once per picture */
    void (*shutdown)(void);                     /* once, at exit */
    float window_aspect;        /* the window's shape when it opens, width over height; 0: 4:3 */
    int   save_in_game_folder;  /* 1: saves in the game's own folder where the host can (section 8); 0: the system's */
    npce_music music;           /* the game's music code (section 6.2); zeroed if none */
    uint32_t run_ahead;         /* (1.3) the most steps ahead of the real update a picture may be (1.1); 0: never */
    void (*ahead)(const npce_input *input);    /* (1.3) a step ahead; NULL: update */
} npce_game;

int npce_run(const npce_game *game, int argc, char **argv);   /* returns at exit */
```

- **The engine owns the loop** and calls the game only through these functions. Nothing enters game code at any other
  time.
- `update` runs at `update_hz` in real time, as many times as needed to catch up, and then `draw` runs once for each
  picture the display takes. `between` runs from 0 to 1: how far real time is past the last update towards the next. The
  game uses it to place what moved, and the engine never interpolates on its own.
- **`draw` sets the whole picture** (sections 3 to 5). This is the PC Engine's vertical blank: the game's per-picture
  work, and its sprite table, which the console copied once a picture (`hardware-rules.md` V-21), happen here. The engine takes what `draw` set when it returns, and the render
  thread draws it while the game goes on.
- A machine too slow for `update_hz` catches up on at most 0.25 s of real time, and older time is dropped: the game runs
  slower instead of falling further behind. Game state depends only on the updates run and their input.
- `npce_updates()` returns the number of updates since `init`, and `npce_seconds()` returns real time, for a game that
  wants them. Using real time in game logic makes it non-deterministic, which is the game's own choice (principle 8).
- `npce_quit()` ends the run once the current call to the game returns.
- **`npce_pause(1)` is the system's suspension of the game,** not a game's pause screen. While it is on the engine calls
  no `update`, so no input reaches the game and the player cannot end it through the game's controls; the game's clock
  stops with it, so `npce_pause(0)` goes on from the update where it stopped and nothing is caught up. `draw` goes on,
  one call a picture, and is where the game turns it off. A headless run, which has no real time, ignores it: its
  updates are counted, not timed (section 10). **A game's own pause** (a screen the player opens and leaves with a key
  or button) is the game's own state: its `update` runs on, reads the input that ends the pause, and leaves the game's
  play where it was; so it replays like the rest of the game. Both examples pause so (`examples/*/README.md`).

### 1.1 Run-ahead (1.3)

```c
void npce_ahead_keep(void *p, size_t bytes, const char *name);
void npce_ahead_keep_calls(void (*save)(void), void (*restore)(void));
void npce_ahead_log(void *p, size_t bytes);
void npce_ahead_set(uint32_t steps);
uint32_t npce_ahead(void);
int npce_ahead_stop(void);
```

Some games answer a press a few updates after they read it, or draw what stood an update ago. Run-ahead shows the
answer sooner. Once the updates that are due have run, the engine saves the game's state, steps the game `run_ahead`
updates further with the same devices held, and `draw` draws that world; before the next real update all of it is put
back. The real game is the same with it or without, and only the picture is ahead. A game that sets nothing runs as it
did before 1.3.

- **How many steps.** Count the updates between a press and the picture that shows it, and take away one: that is the
  most that helps (`--input` and `--shots` count them). A game that answers in the update that reads the press and draws
  its newest state gains nothing. When the devices change, the steps ahead guessed wrong and the next picture is put
  right, by `run_ahead` updates at most, so more steps mean larger corrections. The most is `NPCE_AHEAD_MOST` (8).
  `npce_ahead_set` changes the number as the game runs, up to `run_ahead`, from the picture of the update it is called in.
- **What the game gives.** Only the game knows what its state is. `npce_ahead_keep` names memory its updates change,
  once for each piece, in `init` or before `npce_run`; again with the new size when it has grown in place, and with 0
  bytes before it is freed or moved. It is copied out and back around every run of steps, so 1 MB of it is 1 MB copied
  twice an update. `npce_ahead_log` is for memory too large to copy whole: called before each write to it, it notes those
  bytes in a step ahead and does nothing in a real update. `npce_ahead_keep_calls` is for state the game saves and puts
  back itself, after the kept memory in both. `ahead` in `npce_game` is for a game whose step is not the whole of
  `update` (without its menus, say).
- **What must not be run ahead** (a level's load, a file, memory freed): `npce_ahead_stop()` there returns 1 in a step
  ahead, the game returns at once, and the picture is the real update's. In a real update it returns 0.
  `npce_ahead()` is the step that is running, from 1; 0 in a real update and in `draw`.

| In a step ahead | |
|---|---|
| The devices | Held as the real update had them; nothing newly pressed or let go, no movement, wheel or typed text |
| Tile sets, maps, images, meshes, the palette, overlays, draw lists | Written as usual, then put back with the real world |
| Objects and samples made in a step | Their ids go back, and the real update's get the same ones; where `draw` made one of that kind in the meantime, its own stays and so do theirs |
| `npce_music_send`, `npce_save_write`, `npce_save_delete`, `npce_quit`, `npce_pause`, `npce_full_screen`, `npce_text_input`, `npce_knock`, `npce_background_hold`, `npce_shades_smooth`, `npce_picture_shader_set`, the music player, the sound's and the saves' limits and the network (8.1) | Do nothing: the real update does them |
| `npce_updates()` | The world's own count, in the steps and in `draw`: what the real update at that place will see |

An object on the GPU cannot be read back, so for a game with `run_ahead` the engine keeps a copy of each one's contents
in memory. No steps run while the game is paused, and `shutdown` has the real world.

- `draw` is no part of run-ahead: what it writes to an object is not put back, and what it changes in kept memory is
  lost. Write each object from the updates or from `draw`, never both.
- An update waits for the jobs it begins (section 2): one still running would write into memory being saved.
- An image a list is drawn into (`npce_draw_list_to_image`, section 4) is drawn each picture: its drawn contents are not
  put back.
- **Checking it.** `--ahead-check` holds each real update against the step ahead that guessed it, wherever the devices
  did not change: the first byte of each piece that differs is printed by its name, and the run exits 1. A variable left
  out shows there once it changes anything kept; so does anything an update reads that is not game state (real time,
  `npce_track_read`), which is a wrong guess and no fault. `--state FILE` writes a hash of the kept memory after each real
  update, and `--ahead N` starts with N steps, no more than `run_ahead`, so a run with `--ahead 0` can be held to one
  without. `npce_profile.ahead_ms` is what the save and the steps cost.

## 2. Threads and jobs

| Thread | Runs | May call |
|---|---|---|
| Game | `init`, `update`, `draw`, `shutdown` | Everything except sections 6.3 to 6.5 |
| Audio | The music code (section 6.2) | Sections 6.3 to 6.5 only |
| Job | Job functions | `npce_draw_list_*` on lists the job was given, and nothing else |
| Render, system | The engine's own | Never game code |

```c
typedef void (*npce_job_fn)(void *context, uint32_t index);
void npce_jobs(npce_job_fn fn, void *context, uint32_t count);           /* runs fn for 0..count-1; returns when all are done */
npce_job_group npce_jobs_begin(npce_job_fn fn, void *context, uint32_t count);
void npce_jobs_wait(npce_job_group group);
uint32_t npce_cores(void);
```

- On one core, jobs run in order on the calling thread, so a game is correct on any machine (principle 11).
- `npce_cores` is the machine's, read once at the start: a game that keeps it in its state, or lets it decide what
  that state becomes, does not replay the same on a machine with another count.
- **Determinism:** the engine never lets timing change game state. A job writes only its own results, and the game reads
  them after the wait. The engine never hands the game anything from the render or audio threads.

## 3. The picture

The game sets the picture in `draw` with these calls: the PC Engine's capabilities, in its units. The engine draws them
natively on the GPU, at the window's own resolution, with nothing emulated (plan, section 3; principle 9):

| Capability | Drawn as |
|---|---|
| Layers (the background, and the SuperGrafx's second) | An instance for each 8 x 8 texels of a tile the screen shows, placed by the scroll, its map entry read by the vertex stage, its texels from the tile set's texture; blank tiles (every texel 0) are not drawn and solid and mixed tiles are drawn apart, as nativeshvc's, so a layer's cost follows what its tiles hold |
| Sprites | An instance each, in pieces where the line limit cuts one; the first in the list to show a pixel keeps it, by a stencil bit (each set's in turn) |
| An image in a layer's place | A quad over each rectangle of the layer's strips, the image's texels lying over the layer's pixels as a map's do, placed by the strip's scroll (with the vertical scroll's value + 1 and the fractions), the image's size over the picture's a pixel (so at scroll 0 it covers the picture), repeating or not by `outside`; an indexed texel n is palette entry n, 0 see-through; a full-colour texel's alpha a share of the pixel's samples. Reading chosen where section 4 is silent (nativeshvc's image layer is not scrolled), for the maintainer |
| A draw list in a layer's place | Its own triangles, lines (quads a list pixel wide) and instanced meshes, over the picture as `npce_screen_set` gives it: its `width` x `height` pixels over the screen's `width` pixels of `pixel_width` from `border_left`, and its `height` lines from `border_top`, each line's own picture (its width, pixel width, left border, by line) cutting it. In the order `NPCE_ORDER_FIRST_FRONT` it is drawn in the picture's pass, its depths in a slice of a sixteenth between its set's sprite in front and sprite behind, once for all its strips (its palette read by row), kept to them by a stencil bit. With fewer samples than the picture's, a depth of its own, or in a picture with another order anywhere, it is drawn first into a window-sized target of its own and placed over each rectangle of its strips at its layer's depth, where it is what a layer's texels are to the order's stencil (another order's colour is drawn with depth off, so a list's own depths cannot be kept in the pass). A list is not scrolled by its layer's scroll (as nativeshvc's) |
| Overlays | A quad each in the window's pixels, after the picture, in the same pass |
| Priorities within a set: a sprite in front of or behind its layer | Depth and the depth test: nearest a sprite in front of its layer, then the layer, then a sprite behind it, then the backdrop. A sprite behind shows where the layer's texel is 0, the layer drawing nothing there |
| The two sets' order, `NPCE_ORDER_FIRST_FRONT` in every region (every PC Engine picture) | Depth alone: set 1's draws in a band behind all of set 0's |
| The two sets' order, another order in any region | Depth cannot give it: the other two orders put one set's layer between the other's sprites and its own, a cycle no fixed depth a draw holds. Each set is drawn first into depth and stencil only, its sprites then its layer, to record what wins in it at each sample (its sprite or its layer: two stencil bits a set); then each set's layer and sprites are drawn in colour, each draw passing only where its set's winner is its kind and the other set's winner is one the region's order puts it in front of, a single stencil equality. Each set's layer and sprites are drawn twice, with up to five stencil-only rectangles; one pass |
| The SuperGrafx's windows and regions | Rectangles made from the window edges: each row's strip is cut at them into its regions, and each draw is kept to the regions where its set is shown, with that region's order |
| The backdrop and the border | A rectangle of entry 0 over the picture at the farthest depth, and rectangles of entry 256 outside each line's picture |
| Pixel widths | The quads' width: a pixel of `NPCE_PIXEL_341` is three quarters as wide on the window as one of `_256` |
| Grey | Built, provisionally (`hardware-rules.md` C-8 has no source): where each colour is written, by its strip's or row's value, as the brightness 0.299 red + 0.587 green + 0.114 blue of the colour as the window shows it (ITU-R BT.601): a layer's tiles, the sprites and an image layer by their strip's, the backdrop and border by their rectangles', a draw list by row as its palette is. Overlays, the game's images over the window, stay in colour |
| Changes by line | Strips: the rows (and columns) where a capability's values are the same are drawn together, with those values |

Texels are drawn sharp: a pixel a texel covers takes its colour whole, and only the pixel an edge between texels falls in
mixes the two. Edges of geometry are smoothed by the picture's samples a pixel: 4 where the GPU has them, else fewer (1.3;
8 before). A picture whose layers and sprites are all on whole dots and have no such edge is drawn at its own size and
enlarged once, the same to the eye and cheaper (1.3). The cost follows what the game draws.

### 3.1 Screen and settings

```c
typedef enum { NPCE_PIXEL_256 = 0, NPCE_PIXEL_341 = 1, NPCE_PIXEL_512 = 2 } npce_pixel_width;
typedef struct npce_screen {
    int32_t width, height;      /* the picture, in its pixels and lines: any size; 0: 256 x 240 */
    uint8_t pixel_width;        /* npce_pixel_width: the shape of a pixel */
    uint8_t grey;               /* the picture in shades of grey, as the console's with its colour burst off: provisional (below) */
    uint8_t blank;              /* the whole picture the border colour */
    int32_t border_left, border_right, border_top, border_bottom;   /* the border shown around the picture; 0 none */
    float   aspect;             /* shown shape, width over height: 0 the console's pixels; NPCE_ASPECT_FILL fills the window */
} npce_screen;
void npce_screen_set(const npce_screen *s);

typedef struct npce_limits {
    uint16_t sprite_cells_per_line;  /* 16 the console's; 0 none */
    uint8_t  sprites_clip;           /* sprites kept to the picture's width, as the console's */
} npce_limits;
void npce_limits_set(const npce_limits *l);   /* the default is no limits */
```

- **The picture's size is the game's.** The console's picture is a whole number of 8-pixel columns and up to 242 lines
  of the television's picture (V-8, V-9); here `width` and `height` are any size. 0 is 256 x 240, the System
  Card's own screen (its fallback, 32 columns of 30 rows). A converted game gives the size its display settings made.
- **The pixel's shape** is `pixel_width`: the console's three pixel clocks make 256, 341 or 512 pixels across the same
  width of the television (C-5, C-6): 341 pixels of `NPCE_PIXEL_341` are as wide as 256 of `_256`, and so are 512 of
  `_512`. With `aspect` 0 the screen is shown at the console's pixel shape; its ratio has only a general source (8:7,
  6:7 and 4:7 against 4:3, `hardware-rules.md` C-6, OPEN) and is put to the maintainer before stage 3. `aspect` set overrides it, as
  nativeshvc's.
  The pixel width can change by line (3.6), as the console's clock could (C-7): a line keeps its pixels' shape.
- **The border** is palette entry 256 (C-3), shown in the `border_*` margins around the picture, on a line past its
  `NPCE_LINE_WIDTH` (3.6), and with `blank`, which is the console with both its layer and its sprites off as a picture
  begins (V-16). The margins are the console's display start and end, in pixels and lines; all 0, the default, shows
  none. Under the sprites where the layer is off the backdrop shows (V-6, SETTLED); on a line with both off, the
  backdrop or the border is OPEN (V-16).
- **Grey is built, provisionally.** `grey` (and `NPCE_LINE_GREY`, 3.6, by line or from a column) shows the picture in
  shades of grey, as the console's with its colour burst off (C-8). No source gives the console's greys
  (`hardware-rules.md` C-8, UNSOURCED), so the engine follows a standard brightness rule, marked provisional until a
  real source turns up (the maintainer, 2026-11-30): each colour as the window shows it becomes its brightness, 0.299
  red + 0.587 green + 0.114 blue (ITU-R BT.601, the weights of the brightness signal a composite television shows with
  no colour). It applies to everything of the console's picture on a grey line: the layers (tiles, an image or a draw
  list in a layer's place), the sprites, the backdrop and the border. Overlays are the game's images over the window and
  stay in colour. A game that sets grey may see its greys change if a source is found.
- **The line limit** (V-18): with `sprite_cells_per_line` 16, a line shows the sprites first in the list until their
  widths make 16 cells (a 32-wide sprite two), and no more, as the console's. Any other number is that many; 0, the
  default, none. The console's own count also fell with a narrow display or a short blank (V-18, SETTLED, its
  numbers OPEN); a converted game sets the count its display settings gave. `sprites_clip` keeps sprites to the picture's width, so a sprite drawn into a border margin or a wider
  window is cut at the picture's edge as the console's (V-11); 0 lets it be seen past it.

### 3.2 Tiles, maps and the palette

```c
typedef enum { NPCE_TILES_PLANAR, NPCE_TILES_PACKED } npce_tile_format;
npce_tiles npce_tiles_create(uint8_t size, uint32_t count, uint8_t texels_per_pixel);   /* size 8 or 16 */
void npce_tiles_write(npce_tiles t, uint32_t first, const void *data, uint32_t count, npce_tile_format f);
typedef struct npce_map_entry { uint16_t tile; uint8_t palette; } npce_map_entry;
npce_map npce_map_create(uint32_t width, uint32_t height);   /* in tiles, any size */
void npce_map_write(npce_map m, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const npce_map_entry *entries);
void npce_map_write_pce(npce_map m, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *words);
void npce_palette_write(uint32_t first, uint32_t count, const uint16_t *grb9);
void npce_palette_write_rgb(uint32_t first, uint32_t count, const uint32_t *rgb24);
```

- **Tiles** are 16 colours, 8 x 8 for layers and 16 x 16 for sprites (`size`). `NPCE_TILES_PLANAR` is the console's: a
  layer tile's 16 words of two interleaved plane pairs (V-1), a sprite cell's 64 words of four planes of 16 rows (V-12).
  `NPCE_TILES_PACKED` is a byte a texel. A tile set has any number of tiles: the console's 64 KB of video memory (V-22)
  is not a limit here, and there is no video memory address. A tile number in a map is the tile's index in the set:
  the console's tile n (at word 16 n) is the set's tile n when the game makes its set from its video memory as laid
  out.
- **Maps** are any size and their entries a tile and a palette, as the console's (V-2): no flips, no priority.
  `npce_map_write_pce` takes the console's 16-bit words.
- **The palette** is the console's 512 entries of 9-bit colour, blue in bits 0-2, red 3-5, green 6-8 (C-1): 0-255 the
  layers' 16 palettes, 256-511 the sprites' (C-2). Entry 0 is the backdrop, and a layer's texel 0 shows it in every
  palette, as the console's (C-3); entry 256 is the border. A write in `draw` shows in that picture; a write by line is
  section 3.6. `npce_palette_write_rgb` takes colours past 9 bits for new art, 0xRRGGBB, in the same entries.
  The palette has the console's 512 entries in 1.0; a game needing more palettes is a minor (contract).

### 3.3 Layers

```c
typedef struct npce_layer {
    uint8_t     enabled;
    npce_tiles  tiles;
    npce_map    map;
    int32_t     scroll_x, scroll_y;
    uint8_t     outside;            /* 0 the map repeats; 1 nothing outside it */
    uint8_t     planes;             /* NPCE_PLANES_ALL, _01, _23 */
    npce_image  image;
    npce_draw_list draw_list;
    int16_t     scroll_x_sub, scroll_y_sub;
} npce_layer;
void npce_layer_set(uint8_t layer, const npce_layer *l);   /* 0 the console's; 1 the SuperGrafx's second */
```

- **The map repeats** at its own size, as the console's always did (V-3, V-4): `outside` 0, the default. A game whose
  map is larger than the console's 128 x 64 tiles simply makes it so; `outside` 1 draws nothing past the map's edge, for
  a map that is a picture of its own.
- **Scroll** is the map's pixel at the picture's top left (V-4), any size. Through the picture each line shows the next
  row; a change by line is section 3.6, which keeps the console's vertical rule (V-5).
- **Four colours** (V-7): `planes` `NPCE_PLANES_01` keeps only bits 0 and 1 of each texel (colours 0-3), `_23` only bits 2
  and 3 (colours 0, 4, 8, 12), as the console's two-plane background. `NPCE_PLANES_ALL`, the default, is all four.
- **Off** (V-6): a layer not `enabled` draws nothing, and the sprites show over the backdrop, as the console's.
- `image` and `draw_list` take the place of tiles and map, as nativeshvc's (section 4). `scroll_x_sub` and
  `scroll_y_sub` are 256ths of a pixel added where the layer is drawn (a game drawing between its updates), as
  nativeshvc 6.10's; 0 is the whole scroll alone.

### 3.4 Sprites

```c
typedef struct npce_sprite {
    int32_t  x, y;
    uint16_t width, height;         /* in pixels, multiples of 16 */
    npce_tiles tiles; uint16_t cell;
    uint8_t  palette;               /* 0-15: entries 256 + 16 p */
    uint8_t  in_front, hflip, vflip;
    uint8_t  planes;
    int16_t  x_sub, y_sub;
} npce_sprite;
void npce_sprites_set(uint8_t set, const npce_sprite *list, uint32_t count);
void npce_sprites_show(uint8_t set, uint8_t on);
typedef struct npce_sprite_events { int32_t overflow_line, hit_line; } npce_sprite_events;
npce_sprite_events npce_sprites_events(uint8_t set);
```

- **A list, any length.** The console's 64-entry table (V-10) is a list of any length, in order: the first in front
  (V-15). The console copied its table once a picture (V-21); here the list set in `draw` is that picture's.
- **Place** is the sprite's top left in the picture's pixels: the console's x - 32 and y - 64 (V-11). Nothing wraps.
- **Size** is any multiple of 16 pixels (the console's 16 or 32 wide by 16, 32 or 64 high, V-10). A sprite larger than
  a cell takes its cells as the console's (V-13): column c, row r is `cell + c + 2 r` for sprites up to 32 wide, the
  bits of `cell` that the console's sizes replace being ignored as there; past 32 wide, `cell + c + (width / 16) r`.
- **Flips** mirror the whole sprite, its cells exchanging places (V-14).
- **Priority** (V-15): a sprite's texel (not 0) shows over the layer's texel 0 always, and over its other texels only
  `in_front`. Between sprites, the earlier in the list wins the pixel, in front or behind: so an earlier sprite
  behind the layer, under a layer texel, hides a later sprite in front there and the layer shows, as the console's.
- **Two planes** (V-17): `planes` `NPCE_PLANES_01` or `_23` read only those two planes of the cell, as colours 0-3.
- **Off** (V-16): `npce_sprites_show(set, 0)` hides a set, until shown; by line, `NPCE_LINE_SPRITES_ON` (3.6). Both a
  layer and its sprites off from a line show a plain line (`NPCE_LINE_BLANK` says it outright): the backdrop or the
  border, OPEN in V-16.
- **What the console's status told a game** (V-19, V-20, plan section 6): `npce_sprites_events` gives, for the list set
  this picture, the first line on which the console's limit of 16 cells would have left a sprite out (whatever
  `npce_limits` says), and the first line on which a texel of the list's first sprite fell on another sprite's texel
  (not 0, within the picture, among the sprites the console's limit keeps): -1 for none. It is worked out on the game
  thread from the list and the tile sets' texels, only when called, and never read back from the GPU (section 2,
  determinism). The rules' timing is OPEN (`hardware-rules.md` V-19, V-20); a game that answered the console's interrupt
  on that line uses the line given. It answers for one drawn picture's list: called from `update` it answers for the
  last picture drawn, and which picture that was depends on timing (pictures come with the display, and an update that
  catches up has none of its own: section 1). So its answer kept in game state does not replay exactly, in a game that
  interpolates or one that does not. It serves a converted game that read the console's status as the console gave it;
  a game that needs its collisions in a replayed state works them out from its own state.
- `x_sub`, `y_sub` are 256ths of a pixel added where the sprite is drawn; the line rules go by the whole place.

### 3.5 SuperGrafx

```c
enum { NPCE_REGION_OUTSIDE, NPCE_REGION_IN_1, NPCE_REGION_IN_2, NPCE_REGION_IN_BOTH };
enum { NPCE_ORDER_FIRST_FRONT, NPCE_ORDER_SECOND_SPRITES_BETWEEN, NPCE_ORDER_FIRST_SPRITES_BEHIND };
typedef struct npce_region { uint8_t hide_first, hide_second, order; } npce_region;
typedef struct npce_windows { int32_t right[2]; npce_region region[4]; } npce_windows;
void npce_windows_set(const npce_windows *w);
```

- **The second set** is layer 1 and sprite set 1: the SuperGrafx's second video controller, with everything sections
  3.3 and 3.4 give the first (S-1). Both share the palette and the screen. A game that never sets them draws as a
  PC Engine.
- **The order** (S-2), named by what it does; which of the console's values gives which is OPEN (S-2), and a converted
  game gives the meaning. `NPCE_ORDER_FIRST_FRONT` puts set 0's layer and sprites in front of set 1's (a texel 0 of set 0
  shows set 1); `_SECOND_SPRITES_BETWEEN` puts set 1's sprites in front of set 0's layer but behind set 0's sprites;
  `_FIRST_SPRITES_BEHIND` puts set 0's sprites behind set 1's layer.
- **Windows and regions** (S-3, S-4): each window covers the picture's columns from the left edge to `right[w] - 1`;
  0 is none. Each pixel is in one of four regions (in neither window, in window 1 only, in 2 only, in both), and each
  region has its own `npce_region`: which sets it hides and its order. Zeroed, the default: no windows, both sets
  everywhere, set 0 in front. The console at power on hid its second controller (S-5); here a set the game never fills
  draws nothing, so the two look the same. The console's window values count from before the picture
  (S-4, OPEN): a converted game gives the column the window ends at, as the rule settled there says.

### 3.6 Changes by line

```c
void npce_line(uint32_t line, npce_line_field field, int32_t value);
void npce_line_from(uint32_t line, int32_t column, npce_line_field field, int32_t value);   /* a change inside a line */
void npce_lines(uint32_t first, uint32_t count, npce_line_field field, const int32_t *values);
```

Any of these can change from a line on, as the console's raster interrupt and its handler's writes changed them
(V-23): a layer's scroll, enable, four colours and fractions, a set's sprites shown, the line's width, pixel width,
grey, blank and left border, the windows' edges and the regions, and the palette's entries (`NPCE_LINE_PALETTE` +
entry, a 9-bit colour). A value holds from its line to the next change or the picture's end. `line` counts from the
picture's first line, 0; the console's raster count began at 64 there (V-23), so its line value less 64 is `line`.

- **Vertical scroll keeps the console's rule** (V-5): at line 0 the layer shows its scroll's row, and each line after
  the next. `NPCE_LINE_SCROLL_Y` from line n restarts that count as the console's write did: line n shows the map's row
  *value + 1*, and the lines after go on from it. So a converted handler's value carries straight across.
- **Horizontal scroll** (V-5): `NPCE_LINE_SCROLL_X` from line n is that line's scroll.
- **Within a line**: `npce_line_from` changes a value from a column of a line on, for what the console changed during
  a line: a palette entry mid-line (C-4) above all. Which line and column a console write reached depends on its
  timing (OPEN in `hardware-rules.md` V-5, V-23, C-4): the conversion says where, the engine draws what it is told.
- **Smooth shades** (1.3). `npce_shades_smooth(most)`: a sky or a border whose colour goes by the console's steps down the
  picture (entry 0 or 256 written by line) is drawn as the shade the steps stand for. Each run of lines has its own
  colour in its middle and meets the next halfway, so no line is more than half a step from what the game gave. `most` is
  how many of a channel's 8 steps two lines beside each other may be apart in one shade (1 for a sky of single steps);
  further apart is an edge, and stays one. A line whose colour changes within it ends a shade. 0, the default, draws the steps as they are. Kept
  until the next call, and with it or without it Cathode (5.1) shows what it is given.
- This replaces the raster interrupt (V-23), which the engine does not have.

## 4. Images, the drawing pipeline and shaders

```c
npce_image npce_image_create(uint32_t w, uint32_t h, npce_image_format f);  /* indexed or full colour */
void npce_image_write(npce_image i, const void *texels);   /* a full-colour texel's alpha: how much of it covers
                                                               its place, the same as a layer and in a list */

npce_draw_list npce_draw_list_create(void);
void npce_draw_list_clear(npce_draw_list d, uint32_t width, uint32_t height);   /* its size in pixels */
void npce_draw_tris(npce_draw_list d, const npce_vertex *v, uint32_t count, const npce_material *m);
void npce_draw_lines(npce_draw_list d, const npce_vertex *v, uint32_t count, const npce_material *m);
void npce_draw_image(npce_draw_list d, npce_image i, const npce_rect *to, const npce_material *m);
void npce_draw_rule(npce_draw_list d, npce_fill_rule r);   /* smooth, or vertices on the list's whole pixels */
void npce_draw_samples(npce_draw_list d, uint32_t samples);  /* 1, 2, 4, 8 (the default) or 16 a pixel */

typedef struct npce_vertex {
    float x, y;         /* in the list's pixels, with sub-pixel precision */
    float z;            /* depth in the list, 0 to 1, nearest at the end the list's depth order says (0 by default) */
    float w;            /* what x, y and z were divided by in projecting them; 0 or 1 none */
    float u, v;         /* in the material's image's texels */
    uint32_t colour;    /* 0xAARRGGBB, without an image; alpha 0 draws nothing */
} npce_vertex;
```

- A draw list is a game's own drawing, such as its 3D, drawn natively straight into the frame at the window's
  resolution: the list's `width` x `height` pixels cover the screen, as an image layer's do.
- It takes its layer's place (`npce_layer.draw_list`) among the layers and sprites: its depths lie between those of
  the priorities in front of and behind its layer's, so the layers and sprites in front cover it and those behind are
  covered. Within the list the nearer `z` is drawn, and of equal depths the later, so a flat list draws in the order
  given. `w` makes texture coordinates follow perspective.
- Its pixels take part in the SuperGrafx's windows and order (3.5), the border and grey (3.1) as its layer's do. A list
  on a layer that is not shown is not drawn at all.
- Each of a list's pixels has several samples, 8 unless the game sets otherwise with `npce_draw_samples`. Each sample is
  composed as a pixel is (palette, see-through 0, priorities, the SuperGrafx's windows and order) and the colours averaged, so
  polygon edges are smooth and nothing else changes. 1 gives hard edges. A count above what the GPU can fill is capped
  to the most it can; the picture itself has 4 samples a pixel where the GPU has them, else fewer (1.3; 8 before). A list
  with that many or more is drawn in the picture's own pass; one with fewer is drawn into a window-sized target of its own at its
  count and placed where its layer is, which costs one extra window-sized pass for that list, only on pictures where a
  game asks for it (a picture draws at most four lists this way, 1.3, eight before; the rest are drawn with the picture's samples
  and the engine reports it). The setting is the list's, kept until changed. The picture `npce_picture_read` returns is
  made the same way. A pixel's alpha says how much of it a triangle covers. That share is kept as a whole number of the pixel's samples, so it is exact for an edge and, for a see-through surface, a step a sample: with 4 samples alphas of 0.25, 0.5, 0.75 and 1 are exact, with 8 every eighth, and anything between goes to the nearest. There is no blended drawing: a smooth fade is not available, and a game wanting the same picture on every GPU keeps its alphas to quarters. A line is a list pixel wide at any window size.
- A material's image is full colour, or indexed through the palette with 0 see-through, its texels drawn sharp; without
  one, the vertices' colours, mixed across the triangle.
- Jobs may fill separate lists in parallel.

**Instanced meshes** draw one model many times with its projection done on the GPU, for a game that draws the same few
meshes (flat-shaded triangles, a colour a face, or textured) a thousand times a picture:

```c
typedef struct npce_mesh { uint32_t id; } npce_mesh;
typedef struct npce_mesh_vertex { float x, y, z; float u, v; uint32_t colour; } npce_mesh_vertex;   /* model space; 0xAARRGGBB */
npce_mesh npce_mesh_create(uint32_t max_vertices);                                 /* up to 262,144 */
void npce_mesh_write(npce_mesh m, const npce_mesh_vertex *v, uint32_t count);    /* triangles; kept until written again */
typedef struct npce_view {
    float eye[3];                   /* the eye's place in the world */
    float rot[9];                   /* world to view, row major: view = rot * (world - eye) */
    float f, cx, cy;                /* screen x = cx + f * X / Z, y = cy + f * Y / Z, in the list's pixels */
    float near;                     /* nothing nearer than this Z is drawn (above 0) */
    float depth_a, depth_b, depth_max;   /* the list's depth z = depth_a - depth_b / Z, kept from 0 to depth_max */
} npce_view;
typedef struct npce_instance { float x, y, z, size; } npce_instance;               /* world place, uniform scale */
void npce_draw_mesh(npce_draw_list d, npce_mesh m, const npce_view *view, const npce_instance *instances,
                     uint32_t count, const npce_material *mat);
```

- A mesh is kept on the GPU between pictures: one not written in a picture costs nothing to upload, and a write sends that
  mesh's written vertices only (24 bytes a vertex: a mesh of 1,000 triangles written every picture is 72 KB). Each
  `npce_draw_mesh` sends only its instances (16 bytes each) and the view (80), in the frame's words, and is one instanced
  draw: the mesh's vertices once for each instance, with no work for the CPU per vertex or per instance but that copy.
- For each vertex of each instance, in the vertex stage: world = instance place + size * model, then view = `rot` * (world -
  `eye`), then the screen position and depth of the view, with `w` = Z for the material's texture coordinates, as for
  `npce_draw_tris`. Depth is the list's: a triangle of `npce_draw_tris` whose vertices carry `z = depth_a - depth_b / Z` and
  `w = Z`, and a mesh at the same screen point and Z, have the same depth to within float rounding, so each hides the
  other correctly, and of equal depths the later is drawn (within a call, the later instance and the later triangle).
- It is cut on the GPU, by clip distances, so a triangle across a limit is cut and not dropped or wrapped: at Z = `near`,
  and where the list's z would be below 0 or above `depth_max` (what would lie outside is not drawn, not drawn at the
  limit). The list's own rectangle clips as it does the list's other drawing. A vulkan device without `shaderClipDistance`
  does not draw meshes (the engine says so once).
- Back faces are drawn by default, depth deciding; `npce_draw_state_set` culls them (below). The material is as `npce_draw_tris`'s: no image, the vertex colours; an image
  (full colour, or indexed through the palette) at `u`, `v` with perspective; a game's shader and its inputs. The list's
  samples, the SuperGrafx's windows and its layer's place apply as to the rest of the list. The fill rule `NPCE_FILL_EXACT`
  moves given vertices to whole pixels, so it does not apply to projected ones: a mesh's edges are the smooth rule's.
- `npce_mesh_create` and `npce_mesh_write` are the game thread's (as the tile and map calls); `npce_draw_mesh` is a
  draw list's, so a job may call it for its own list.

**A list's depth state** makes a game's own 3D depth tested properly:

```c
typedef enum { NPCE_CULL_NONE, NPCE_CULL_BACK, NPCE_CULL_FRONT } npce_cull;
typedef struct npce_draw_state {
    uint8_t cull;            /* by winding on the screen as the list draws it (x right, y down) */
    uint8_t front_ccw;       /* 0: a front face is clockwise on the screen; 1: counter-clockwise */
    uint8_t depth_keep;      /* 1: tested against the depth and not written to it */
    float depth_bias;        /* nearer by this many (rounded to whole) of the depth's smallest steps at that depth */
    float depth_slope;       /* and by this times the triangle's depth slope a pixel */
} npce_draw_state;
void npce_draw_state_set(npce_draw_list d, const npce_draw_state *s);   /* for the triangles and meshes drawn after it */
void npce_draw_depth_own(npce_draw_list d, uint32_t on);                  /* the list keeps a depth of its own */
typedef enum { NPCE_DEPTH_NEAR_0, NPCE_DEPTH_NEAR_1 } npce_depth_order;
void npce_draw_depth_order(npce_draw_list d, npce_depth_order order);    /* which end of z is nearer; kept until changed */
```

- **State** is the list's own and applies to the triangles (`npce_draw_tris`) and meshes drawn after it, until set again;
  lines and images are not affected. All zero is how a list draws without it. `npce_draw_list_clear` sets it back to all
  zero, as it does `npce_draw_rule` (a list is rebuilt each picture, and a state left from the last would carry into it
  unseen), while `npce_draw_samples` and `npce_draw_depth_own`, properties of the list, are kept.
- **Cull** is by the triangle's winding as the game sees its list, x right and y down: a triangle that goes from its
  first vertex to its second to its third clockwise on the screen has the clockwise winding. For a mesh the winding is that
  of the projected triangle. It is the same on every backend and however the display is turned or mirrored.
- **Bias**, positive nearer whatever is stored, is a constant of `depth_bias` of the depth's smallest steps plus
  `depth_slope` times the triangle's greatest depth change a pixel, as a GPU's polygon offset. The step is the format's:
  dependable in a list with a depth of its own (32-bit float, the same on every backend), and in the picture's depth where
  that is float too: Metal, Direct3D 12 and 11, and a Vulkan device that has it (1.3; 24 bits before but on Metal).
- **`depth_keep`** is for a see-through surface (water): it is tested against the depth and does not write it, so what is
  drawn after it behind it shows through.
- **A depth of its own** is for a list whose 3D needs the precision: it keeps the `z` it is given, unchanged, in 32-bit
  float over the whole range 0 to 1, cleared each picture. The list is drawn into a window-sized target of its own at its
  samples, then placed in its layer's place among the layers (its windows and order as any list's), the way a list with
  fewer samples than the picture's is. A picture has room for 4 such targets together (1.3; 8 before; the rest of the lists draw in the
  picture's passes, with the picture's depth, and the engine says so once), and each costs a target of the window's size at
  the list's samples, with its depth. A device that has no 32-bit float depth attachment (a Vulkan device may lack it; Metal
  and Direct3D have it) draws the list in the picture's passes the same way, and says so once in the log. One NEAR_1 list
  a picture needs no target (1.3): at the picture's samples, on one layer alone, in a picture without the SuperGrafx's
  other orders, it is drawn first in the picture's own pass, its `z` as exact.
- **The depth order** says which end of `z` is nearer, kept until changed. `NPCE_DEPTH_NEAR_0` (the default): 0 nearest,
  cleared to 1, drawn where less or equal. `NPCE_DEPTH_NEAR_1`: 1 nearest, cleared to 0, drawn where greater or equal. Of
  equal depths the later in both; a positive bias is nearer in both. `z` of `npce_vertex` and the view of `npce_draw_mesh`
  (`z = depth_a - depth_b / Z`, kept to 0 up to `depth_max` by cutting) are in the list's order. A view must have, for NEAR_0,
  `depth_b` above 0 so that z rises with Z (a = 0.998, b = 255.488: z is 0 at Z = 256), and for NEAR_1 `depth_b` at or below 0
  so that z falls (a = 0, b = -near: z = near / Z), with `depth_max` not below z at the view's `near`. A list without a depth
  of its own has the picture's shared slice, nearer less, and NEAR_1 is mapped onto it, reversing it: the same occlusion
  with the slice's precision. The order that applies is the list's when the picture is composed (the end of `draw`), to all
  of its drawing, so it may be set before or after the drawing. An image (`npce_draw_image`) is at the list's nearest end of
  `z` in that order, 0 in NEAR_0 and 1 in NEAR_1 (so, drawn in order, it covers what was drawn before it and is covered
  by what is drawn after it that is nearer or equal); lines and triangles have the `z` they are given, meshes their view's.
  Nothing else in a list takes a depth of the engine's choosing: overlays are drawn over the picture, outside the list, and
  the exact fill moves a vertex's x and y only.
- **Precision** is a game's choice of order. Float has most of its steps near 0. With NEAR_1 and z = near / Z in float32,
  near = 256, at Z = 17,000: z = 0.01506, in [2^-7, 2^-6), step 2^-30 = 9.3e-10, which in Z is step * Z^2 / near = 0.001 units.
  With NEAR_0 and z = 0.998 - 255.488 / Z = 0.98297, in [0.5, 1), step 2^-24 = 6e-8, in Z 6e-8 * Z^2 / b = 0.07 units (a
  mesh computes a * Z - b in float, a bit worse, about 0.14). The picture's shared slice, one sixteenth of 24 bits, is 1.2
  units (1.3: that slice is in float now, where the device has it). A game that draws far away uses NEAR_1 with a depth that falls with distance, and a depth of its own.
- A pipeline is made for each different cull and front a game draws with (Vulkan, Direct3D 12) and, on Direct3D 12 alone, for each
  different `depth_bias` and `depth_slope` it uses, since that backend holds them in the pipeline: a game should use a few fixed
  values, not a value that varies.

**A list drawn into an image** (1.3) gives the game its own drawing back as an image on the GPU, for an effect of several
passes (a backdrop blurred across and then down) without showing each pass or reading the picture back:

```c
void npce_draw_list_to_image(npce_draw_list d, npce_image target);   /* from draw: this picture, d into target */
```

- For this picture the list is drawn into `target`, a full-colour image, in place of what was in it, and not into the
  picture. Its `width` x `height` pixels cover the image: of the same size, a pixel is a texel, and a smaller one is
  stretched over it.
- Its pixels are the list's own colours. None of a layer's place, the SuperGrafx's windows or grey applies, and an indexed
  image read in it goes through the palette as the picture's first line starts. All else of the list applies: its
  triangles, lines, images and meshes, a game shader and `npce_pixel()`, the fill rule, the draw state and its samples.
- It has a depth of its own over `z`'s whole range in the list's order, cleared each time, in 32-bit float where the
  device has it.
- A texel's alpha is how much of it the list covers, and its colour the list's there, straight, as `npce_image_write` takes
  them; one the list does not cover is 0x00000000. The samples are averaged in 8 bits and divided by the alpha, so the
  colour is exact where the texel is wholly covered and within about 1 in 255 at half.
- Lists drawn after it in this picture read the result as they read any image, and so do an image layer and an overlay.
  Lists into images are drawn before the picture, in the order of the calls. A list may read the image it is drawn into:
  it reads what the image held before.
- It is the list as it stands when `draw` returns, so one list drawn into two images draws the same into both. One never
  cleared has no size: the image stays as it was, and the engine says so.
- Call it from `draw`, each picture the image is wanted drawn again; the image keeps what was last drawn into it or
  written. Written in the same picture (`npce_image_write`), the drawing replaces the write.
- It costs a pass at the image's size and one that copies it into the image; nothing waits or is read back. A picture can
  draw into images of up to 8 different sizes and sample counts, with any number of images and calls of those; the rest
  stay as they were, and the engine says so once.

**A picture of draw lists alone** (1.3) is for a game, or a part of one, whose 2D is its own drawing:

```c
#define NPCE_PICTURE_LISTS 64
void npce_picture_lists(const npce_draw_list *lists, uint32_t count, uint32_t over);
```

- The picture is `count` lists, each drawn over the ones before, and nothing of sections 3.2 to 3.6: layers, sprites,
  windows, blanking, grey, limits and changes by line are not read, whatever was set. Call it from `draw`, each picture
  wanted so. Of `npce_screen_set` it takes the size, the pixel width, the border's sizes (black here) and `aspect`.
- Each list covers the picture, at the picture's samples (`npce_draw_samples` is not read), with a depth of its own over
  `z`'s whole range in its order, so nothing in one hides anything in another. A list never cleared, or with nothing
  drawn, is left out; `count` 0 is a black picture.
- A pixel is what the list draws, its alpha how much of the pixel it covers. Then `over`, 0xAARRGGBB, is blended over all
  of them by its alpha, under the overlays: a fade or a flash of the whole picture in one value, 0 none.
- An indexed image reads palette entries 0 to 255 as they stand when `draw` returns; no line has a palette of its own.
- On the GPU it is one pass into the window.

```c
npce_shader npce_shader_load(const char *name);     /* a shader in the engine's shading language, a fragment-only subset
                                                         of GLSL 4.5, compiled at build time for every backend: to SPIR-V for Vulkan,
                                                        Metal Shading Language for Metal and DXIL (and, 1.3, DXBC for
                                                        Direct3D 11) for Direct3D */
```

A material names an image, an optional shader, and its inputs. A game's shader takes the place of the fragment stage of
the engine's own draw-list program: `vec4 shade(vec2 uv)` returns the pixel's colour, its alpha how much of the pixel it
covers, and reads `npce_image(ivec2)` (the material's image's texel, an indexed one's through the palette, or the
vertices' colour without an image), `npce_input(int)` and `vec2 npce_pixel()`. The core picture needs no shader from the game, and nothing in the core needs compute
(principle 11).

`npce_pixel()` is the place of the pixel being shaded in the draw list's own pixels, the frame the vertices' `x` and `y` are
given in: x to the right, y down, the centre of the list's first pixel at (0.5, 0.5). It is the pixel's centre, not a sample's:
the engine carries the place to the fragment stage as the position in the picture's pixels, interpolated without perspective
(affine in the screen, so exact at the pixel's centre, which is where a shader that runs once a pixel reads it, and
extrapolated, not moved, where the primitive does not cover the centre), and `npce_pixel()` divides it by the picture's pixels
a list pixel. So it does not depend on the window's size or shape (a letterbox or a fill), the display's turn or mirror,
the picture's or the list's samples (a list with fewer samples is drawn into a target of its own, the same value), a depth of the
list's own, or the picture read back. It is available to a shader that is the material of `npce_draw_tris`, `npce_draw_lines`,
`npce_draw_image` and `npce_draw_mesh` (for a mesh the position is the projection's screen position, interpolated without
perspective, cut correctly at the near plane: the clipper weighs each end by its `w`). A shader that does not call it pays nothing.

## 5. Display and the window

```c
npce_display npce_display_info(void);   /* window pixels, scale, safe area, refresh rate, keyboard present, full screen */
void npce_full_screen(int on);            /* the window full screen, or a window */
void npce_overlay_set(uint32_t id, npce_image i, const float corners[6], float alpha);   /* the game's UI over the picture */
void npce_text_input(int on);             /* the game takes text: typed text is kept while on; the system's keyboard where there is none */
uint32_t npce_text_read(char *buffer, uint32_t max);   /* what has been typed, while text input was on, since the last read */
uint32_t npce_text_typed(char *buffer, uint32_t max);  /* (1.3) what was typed on the on-screen keyboard, exactly as typed (7) */
void npce_pause(int on);                  /* the system's suspension: no update, so no input, until draw turns it off (section 1) */
void npce_background_hold(int on);        /* (1.3) on Android, everything stops while the game is in the background */
void npce_knock(float strength);          /* (1.3) a short knock the player feels in a phone, 0 to 1 */
```

`npce_display_info` reads the window and the display as they are at the call (its size, safe area, scale, keyboard and
full screen): a game that keeps any of it in its state, or lets it decide what that state becomes, does not
replay the same at another window size or on another machine. Headless it reads the same on every run: no window
(width and height 0), scale 1, no keyboard, not full screen and no switch.

Drawing at any window size and shape, fullscreen and the window itself are the engine's: the picture is drawn at the
window's own pixels, never at the console's size and scaled. A game never sees which platform it is on.

Full screen fills the display the window is on; the player switches it as each system has it (macOS's View menu
and Control-Command-F, F11 and Alt+Enter on Windows and Linux, which the game never sees as keys), and so may the game,
for an options menu, with `npce_full_screen(1)` or `(0)`. `npce_display_info`'s `full_screen` says which the window is
in, or is going to: a switch, the game's or the player's, reads at once, though the system may take a moment to finish
it (macOS animates it). `full_screen_switch` is 1 where the window can be switched: macOS, Windows and Linux with a
window open. On iOS and Android the system sizes the app's window, `full_screen` reads 1 and `npce_full_screen` does
nothing; headless, both read 0. On Linux full screen is asked of the window manager (`_NET_WM_STATE_FULLSCREEN`), as
every desktop and SteamOS's Gaming Mode (gamescope) take it; there the manager sizes the window to the display. A switch
the manager refuses still reads as asked. In Gaming Mode, leaving full screen keeps
the window at the display's size: gamescope shrinks only a window of a fixed size, so the two look alike there.

**Scale**. `npce_display.scale` is the window's pixels per system point (logical unit) on the display the window is on
now: 2 on a Retina Mac, 1.5 on Windows at 150%, 1 where the system has no such idea. `npce_display_info` reads it as it is
at the call, so it changes when the window moves to a display of another scale or the player changes the setting. Nothing
else changes meaning: `width` and `height` stay the window's pixels, the picture is still drawn at them, and the safe area
stays in them. A game uses it to size what the player reads or touches (text, buttons, a cursor) as the system sizes its
own. Where it comes from, each from the system's own value: macOS the window's `backingScaleFactor`; iOS the view's
`contentScaleFactor`; Windows the window's DPI over 96 (`GetDpiForWindow`; the process is per-monitor DPI aware, version 2);
Linux (X11) `Xft.dpi` over 96 from the root window's `RESOURCE_MANAGER`, 1 where the session sets none (the screen's
physical size is not used: servers report it falsely and it gives fractions the desktops do not use); Android
`DisplayMetrics.density` (the configuration's density over 160); headless 1.

The window is shown once the game's `init` returns, as `init` left it, and nothing is drawn before. A game that keeps
the player's choice in its save reads it in `init` and calls `npce_full_screen` there (with 1 on a first launch, to
open full screen by default): on Windows and Linux the window then opens full screen, with no window seen first; on
macOS it is shown and then moves to full screen, as macOS's own full screen does for every app.

**The safe area** is what is clear of a notch or a camera, rounded corners and the system's bars, in window pixels from
each edge: iOS's `safeAreaInsets`, and on Android (1.3; 0 before) the display's cutout or the bars showing, whichever
reaches farther; the on-screen keyboard is no part of it, and it is 0 elsewhere. A phone's window turns with the device
at any time, so a game reads the size and the edges each update. Which ways it may turn is the package's:
`UISupportedInterfaceOrientations` on iOS (an app that lists none, as `npce_game()` makes, stays on its side) and
`android:screenOrientation` on Android, whose activity needs `orientation|screenSize` in its `configChanges`.

**In the background on Android** (1.3). After `npce_background_hold(1)` the engine calls neither `update` nor `draw` while
the device sleeps or another app is in front, and the device asks for no sound, so the music code stops too. The first
`update` after has `returned` set in its input and runs before the sound starts again: the place to open a pause menu. Off
until turned on; a game playing with other machines turns it off. iOS stops a background app itself, without `returned`,
and a desktop game runs on.

**A knock** (1.3). `npce_knock` is the short haptic tap a system's own controls give: on iOS a heavy impact of that
strength (an iPad has none), on Android the view's haptic feedback, the stronger from 0.5 up. The phone's own setting
decides whether it is felt, and it needs no permission. Nothing on a desktop, headless, or in a step ahead.

### 5.1 Picture shaders, and Cathode (1.3)

```c
typedef enum npce_picture_shader { NPCE_SHADER_NONE, NPCE_SHADER_CATHODE, NPCE_SHADERS } npce_picture_shader;
void npce_picture_shader_set(npce_picture_shader shader);
const char *npce_picture_shader_name(npce_picture_shader shader);
```

`npce_picture_shader_set` picks what the finished picture is shown through, overlays included, from the next picture on,
at any time, on the game thread; it holds until changed. `NPCE_SHADER_NONE`, the default, adds no pass, and the picture is
the same to the byte. `npce_picture_shader_name` gives "None", "Cathode", and NULL past the last, so a settings menu lists
them from 0 to `NPCE_SHADERS - 1` without knowing any. The game's coordinates and `npce_window_to_picture` do not change.

**Cathode** (`NPCE_SHADER_CATHODE`) is a slot-mask television, simulated from the game's own dots and layers, the same
engine work as nativeshvc's (its API 6.41.3). A picture shader is not a pass over a finished window: it says how the
scene is to be drawn, and is given it by its dots, with what lies behind each. Each is a file of passes
(`src/engine/cathode.c`), a folder of programs (`src/render/shaders/cathode`) and a line in the engine's table
(`src/engine/picture_shader.h` has the steps to add another; the renderers do not change).

- **How the scene is drawn.** Where every layer and sprite is on whole dots, the scene is kept a texel a dot and the beam
  worked out from those exactly. An overlay does not change that: it is drawn by itself on the tube's own raster and laid
  over the scene's light. Anything else, a picture of lists too, is drawn on that raster: 1,920 samples to a picture height
  along each line, and four rows to a line (two above 300 lines). Tiles and sprites that only lie between dots get what
  their movement needs, up to ten rows to a line, each sample taken from the one dot under it, so what scrolls is as
  bright at every fraction of a dot. The window's size matters only where the lit tube is shown.
- **The console's three pixel widths** may change from line to line, and each line has its own dots here: 256, 341 or 512
  across the same width of beam. What a pass compares between a line and the ones beside it, it finds by place, never by
  number, so a status line of 512 over a game of 256 is each line's own.
- **The lines** are the screen's height in lines, its border's included, and 480 above 576. They are gaussian beams integrated over each window pixel, as wide as each gun's
  own light makes them: the gap between two is dark up to the middle greys and narrows toward white, never closing.
  Below white no light is lost. Where the window has too few pixels for a line, a smooth blend takes their place before
  they could beat with the pixels.
- **Dithers.** Two colours that change places from dot to dot, along the line and from line to line, become the tone
  between them, right to the edge of the section; strokes of writing do not. Columns, as a waterfall's, run together where
  they go on for 16 lines or more, by a trap set to every other dot of the line's own, whatever its pixel width. A layer or
  sprite on every other dot is evened out over what lies behind it, which stays as sharp as it was drawn. The trap is left
  out where a picture is sent finer than its dots: a layer of tiles with more texels than one a dot, and an overlay.
- **Dots along a line** run together as a beam's brightness slides from one to the next, by a fifth to a third of a
  256-dot line's dot (a standard deviation), more the brighter they are, and by nothing else. Lines do not mix.
- **The mask** is a lattice of red, green and blue slots, each triad half a slot lower than the last, whose waves fade out
  one by one as they near what the window's pixels can hold. It moves light and loses none.
- **The phosphor** fades by the time between two pictures, so the display's rate does not change it: about 2% of red's
  light and 1% of green's is left after a 60th of a second, and nothing to be seen after three.
- **The surge.** A picture suddenly brighter pulls the high voltage down: the raster grows, by 0.9% at most from black to
  white, and comes back in about a sixth of a second. Scrolling is too small a change to show, and a held picture is in
  its place exactly.
- **Bloom** is light taken from the dot that gives it, on the slots as any other light: about 2% of white's two dots from
  a white block, 0.2% at ten.
- **Brightness and colour are kept.** A flat colour comes out within 0.5% of its light, white within 1%, black 0; at least
  98% of its strength, its hue within a degree.
- **HDR.** On a display that can go brighter than its white, Cathode uses that by itself: the picture is as bright, and the
  slots stay narrower. macOS and iOS 16 on, where the screen has headroom; Windows, where HDR is on for the monitor (and
  under Vulkan the surface offers scRGB); not on Linux or Android. With Cathode off the window is the 8-bit one it always was.
- **The beam.** On a display with at least two refreshes to each of the tube's pictures (120 Hz, 144, 240), the picture is
  drawn from the top down over them, as a television's is, and moving things stay sharp as the eye follows them. Each point
  gives the light it would have had. It starts after about a second of even pictures, and is steady instead below 1.95
  refreshes to a picture, where the machine does not keep up, and in a game that places what moves for each refresh by
  `between`. A 60 Hz tube flickers a little, and so does this. The method follows Mark Rejhon's (Blur Busters) and Timothy
  Lottes's CRT beam simulator (blurbusters.com/crt); the code is the engine's own.
- `npce_picture_read` gives the plain, steady picture: never HDR, never a part of a crossing. Another picture of the same
  update with nothing moved is not worked out again.
- **What is documented and what is estimated.** The forms are documented physics: a near-gaussian spot that grows with the
  beam's current, light spread in the faceplate, red phosphor slower than green and blue. The numbers are nativeshvc's
  estimates for a large, well kept consumer set, tuned by eye there and measured from no television, and the composite
  signal's own colour artefacts are not made (no rainbows or smeared colour). Curvature, misconvergence, noise and a
  beam limiter are left out on purpose.

| Pass | What it does |
|---|---|
| `lines` | The scene's raster to scanlines, continuous along each, from voltage to light (exponent 2.2) |
| `../show_peel`, `veil` | The layer each dot shows, and the scene without it; a layer on every other dot evened out over that |
| `weave`, `wave`, `woven` | Of each dot: whether it is in a dither's grid, how much alternates around it, how much of a dither it is in |
| `dots`, `video` | The trap, on the dots; what it found, put on the raster where the scene is drawn there |
| `laid` | The overlays, over the scene |
| `gun` | The beam along each line, once for each line however tall the window: the light that lands, how tall the spot is, and the glow of the picture before |
| `glass` | Light spread in the faceplate, near (about 3%) and far (1%) |
| `screen` | The lines, the slots and the glass, at the window's own pixels |
| `tube` | The same light, worked out once for each picture and kept while the beam scans; `screen` then shows each refresh its part of it (1.3.1) |

Only the last two draw at the window's pixels. What has not changed is not worked out again (1.3.1). A display that asks for
another picture of the same update gets the one there is, and `draw` may write the same tiles, colours and images again
and it still is the same one. A scene that stands from one update to the next is kept too, a film's frame for one, while the
phosphor and the glass go on in time. A game that is paused keeps its picture for as long as it likes: after 60 the
tube goes on in time, so what was moving settles.

Its checks are `tests/cathode/cathode.py` ([checks.md](checks.md) section 18).

## 6. Sound

One processor ran everything on the PC Engine, its sound driver included (plan, section 4): a converted game's driver
is its own C, and becomes its music code (6.2), which calls the PSG's voices (6.3) and the sample voices (6.4). CD
audio becomes sound files the music player plays (6.6).

Voices are numbered from 0 here, where the console's documents number its six from 1: the console's voice 1 is
voice 0, and its noise voices 5 and 6 are 4 and 5.

### 6.1 Samples and settings (game thread)

```c
typedef enum { NPCE_SAMPLE_ADPCM, NPCE_SAMPLE_STEPS, NPCE_SAMPLE_PCM16 } npce_sample_format;
npce_sample npce_sample_load(const void *data, uint32_t size, npce_sample_format f);
typedef struct npce_sound_limits { uint16_t psg_voices, sample_voices; uint32_t sample_bytes; } npce_sound_limits;
void npce_sound_limits_set(const npce_sound_limits *l);   /* 6, 1 and 65,536 the console's; 0 none, the default;
                                                             sample_bytes counts the ADPCM samples alone */
void npce_music_send(const void *message, uint32_t size);   /* game thread to music code; one way */
```

- `NPCE_SAMPLE_ADPCM` is the CD unit's ADPCM, two 4-bit codes a byte, the high four bits first (A-2). A game's ADPCM
  memory becomes samples it loads; there is no ADPCM memory or address (A-1).
- `NPCE_SAMPLE_STEPS` is a byte a step, 0-31: what a game wrote to a PSG voice in direct mode, one value at a time
  (P-4). `NPCE_SAMPLE_PCM16` is 16-bit signed, for new sound.
- **Limits** are settings: the PSG's six voices, the one ADPCM unit, its 64 KB (P-1, A-1). By default none: voices
  are numbered from 0 up to any count, samples any size. `sample_bytes` is the console's ADPCM memory: it counts the
  bytes of the `NPCE_SAMPLE_ADPCM` samples loaded, and a load that would take them past it is refused and reported
  ("N bytes of ADPCM would make the ADPCM samples M bytes, past the limit of L"). Step and 16-bit samples, which the
  console's ADPCM memory never held, are not counted (1.2 corrects the engine, which counted them).

### 6.2 The music code

```c
typedef struct npce_music {
    uint32_t hz;                /* how often tick() runs on the audio thread */
    void (*tick)(void);         /* the game's music code */
    uint32_t queue_bytes;       /* room for messages from the game */
    void (*mix)(float *lr, uint32_t frames, uint32_t rate);    /* (1.3) the game's own sound, as plain PCM; NULL for none */
} npce_music;
```

- The console's sound driver ran from the processor's timer, at about 6,991 / (n + 1) Hz, or from the vertical blank
  (T-1); `hz` is that rate, any whole number, so a converted driver ticks as it did. The System Card's PSG player is an
  optional module that is such code (plan, section 8).
- The game sends its driver commands with `npce_music_send`, and the music code takes them with `npce_music_receive`
  (6.5), as nativeshvc's.

- **`mix`** (1.3) is for a game that makes its own sound. The engine calls it on the audio thread, after the ticks due, with
  a buffer of `frames` stereo frames (left, right, left...) that starts at 0, to be filled in -1 to 1 at `rate` frames a
  second, the rate the engine mixes at (6.5): the device's own, 48,000 headless. What it gives is added to the voices and
  the music player's, then clipped; `npce_sound_mute` silences it and a headless `--sound` writes it. The audio thread's
  rules (6.5) hold in it. Being at the device's own rate, it takes the place of both of nativeshvc's (`mix` at its
  console's rate, and `mix_fine`).

### 6.3 The PSG's voices (audio thread)

```c
void npce_psg_mode(uint32_t v, npce_psg_kind mode);          /* NPCE_PSG_OFF, _WAVE, _DIRECT */
void npce_psg_wave(uint32_t v, const uint8_t steps[32]);
void npce_psg_period(uint32_t v, uint16_t period);
void npce_psg_volume(uint32_t v, uint8_t level, uint8_t left, uint8_t right);
void npce_psg_direct(uint32_t v, uint8_t step);
void npce_psg_play(uint32_t v, npce_sample s, uint32_t rate_mhz);
void npce_psg_noise(uint32_t v, uint8_t on, uint8_t rate);
void npce_psg_lfo(uint8_t depth, uint8_t rate, uint8_t hold);
void npce_psg_balance(uint8_t left, uint8_t right);
npce_psg_state npce_psg_read(uint32_t v);
```

- **A voice** plays its 32 steps, each 0-31 (P-1), at its period, in the console's units: a step every `period` counts
  of the PSG's 3.58 MHz clock (2 x period of its 7.16 MHz), so the wave's pitch is 111,861 / period Hz, and 0 is 4,096 (P-2). `npce_psg_wave` gives
  all 32 steps and sets the voice back to its first, which is what the console's wave writes did (P-3); a converted
  driver gathers the 32 values it wrote. That turning a voice on moves it one step (P-3) is Beetle PCE's alone,
  UNSOURCED, and the engine does not do it until it is sourced.
- **Modes** (P-4): `NPCE_PSG_OFF` silent, `_WAVE` the wave, `_DIRECT` the value last given. `npce_psg_direct` sets that
  value now, as a write in direct mode did; `npce_psg_play` plays a sample from its start, one value every 1 / rate
  seconds (`rate_mhz` in thousandths of a hertz), what a game did by writing from its timer or line interrupt: a
  `NPCE_SAMPLE_STEPS` sample its steps, a `NPCE_SAMPLE_PCM16` sample its 16 bits, -32,768 to 32,767 being the voice's
  full swing (for new sound). A voice's direct value or sample is heard at its volume and balance.
- **Volume** (P-5, SETTLED by Hudson's manual): `level` 0-31 and `left`, `right` 0-15 a voice, `npce_psg_balance` 0-15
  for all. Each balance step and each step of the level's top four bits is 3 dB, the level's lowest bit 1.5 dB, the
  three summed; a side is silent when any of the three is 0 or, counted in 3 dB steps from their tops (the level by its top
  four bits), they sum to more than 15 (P-5's arithmetic: past 45 dB in those steps, the level's lowest bit apart). When a change is heard is
  UNSOURCED (P-6); the engine applies it from the tick it is made in.
- **Noise** (P-8): `npce_psg_noise` puts noise in place of the wave, at the console's 5-bit rate. On the console only
  voices 5 and 6 (4 and 5 here, from 0) had it; here any voice may, a limit gone.
- **Modulation** (P-9): `npce_psg_lfo` is the console's: voice 1's wave bends voice 0's period, by its step less 16
  shifted up 0, 2 or 4 bits for depth 1, 2 or 3 (0 off); voice 1 runs `rate` times slower (0 as 256); `hold` keeps it
  at its first step. Voice 1 is heard meanwhile at its own volume, as the console's (P-9, SETTLED with the depth's shifts).
- `npce_psg_read` gives a voice's step and output now, for a driver that read them.
- **Very high pitches** (P-10) are Beetle PCE's shortcut, not a rule; the engine plays the steps.

### 6.4 Sample voices: ADPCM and other samples (audio thread)

```c
typedef struct npce_voice {
    npce_sample sample;
    uint32_t start, length;     /* in the sample's units: ADPCM codes (two a byte), steps, PCM samples; length 0: to its end */
    uint32_t rate_mhz;          /* thousandths of a hertz; 0 with ADPCM: adpcm_rate */
    uint8_t  adpcm_rate;        /* 0-15, the console's: NPCE_ADPCM_BASE_MHZ / (16 - n) */
    uint8_t  end;               /* NPCE_END_STOP, _ON, _LOOP */
} npce_voice;
#define NPCE_ADPCM_BASE_MHZ 32087500u   /* 1.2: the base rate adpcm_rate plays by, in thousandths of a hertz */
void npce_voice_play(uint32_t v, const npce_voice *voice);
void npce_voice_stop(uint32_t v);
void npce_voice_volume(uint32_t v, uint8_t left, uint8_t right);   /* 0-255; 255 until set */
void npce_voice_fade(uint32_t v, uint8_t to, uint32_t ms);
npce_voice_state npce_voice_read(uint32_t v);
```

- **ADPCM is decoded by the chip's rule** (A-2): from the value 2,048 and the table's first step at each play, the
  4-bit codes high first, the 49-step table and its index moves, to the 12-bit value the chip's 10-bit output takes.
  Past either end the value wraps, as the MSM5205 does (A-2).
- **Rate** (A-3): `adpcm_rate` is the console's n, the base rate / (16 - n), every n 0-15 (SETTLED: 15 is about
  32 kHz, as the hardware plays it). The base rate is OPEN (A-3); the engine plays by `NPCE_ADPCM_BASE_MHZ` (1.2), in
  thousandths of a hertz as `rate_mhz`, now the provisional 32,087.5 Hz. It is the engine's own value, read by its
  sound code, so a game that times a play from it (`NPCE_ADPCM_BASE_MHZ / (16 - n)`, `system-card.md` 4.3) agrees with
  what is heard, and follows it if the base is settled otherwise. `rate_mhz` gives any rate in place of it, for other
  samples or a game that measured its own.
- **Length and its end** (A-4): a play is `length` codes from `start`, in codes because the chip can start on any code
  (A-1, SETTLED); the console counted its length in bytes, two codes each. `NPCE_END_STOP` stops at the length, as the chip
  with its stop bit; `_ON` plays on past it, as the chip without (to the sample's end here, there being no 64 KB memory
  to wrap through); `_LOOP` plays it again from `start` with no gap, which is what the System Card's repeat did by
  restarting it from its interrupt (A-5), without the gap the interrupt left.
- **Status** (A-4): `npce_voice_read` gives playing, ended (the length reached), half (the chip's half status, by
  the reading A-4 settles: UNSOURCED there) and what is left, in the sample's units.
- **Volume and the fader** (A-7): the console's ADPCM had no volume but the CD unit's fader; here each sample voice has
  a volume, and `npce_voice_fade` takes it to another, evenly over a time, where the fader took about 2.5 or 6 s (OPEN).
- **Reset and stop** (A-6): `npce_voice_stop`.
- Beetle PCE's output filter (A-8) is its model of the CD unit's circuit, not a rule; the engine plays the decoded
  values.

### 6.5 The whole mix (audio thread)

```c
void npce_sound_mute(int on);
uint32_t npce_music_receive(void *buffer, uint32_t max);    /* the next message from the game, or 0 */
```

- **The mixing rate and the PSG's standard are decision D, settled** (plan, section 10): the PSG is mixed natively
  at its voices' own counts, with exact phase, and given to the device at the device's own rate (headless, 48,000 Hz).
  It is held first to the documents, and to Beetle PCE as a check within a stated tolerance on what can be measured,
  never sample for sample. What Beetle PCE does is in `hardware-rules.md` section 9.
- **Audio thread rules:** music code must never wait, lock, allocate, do file work or block. The engine reports any call
  that would, naming it.

### 6.6 The music player (game thread)

```c
npce_track npce_track_open(const char *asset);     /* WAV or FLAC */
void npce_track_close(npce_track t);
void npce_track_play(npce_track t, uint64_t from, int loop, uint64_t loop_from);
void npce_track_pause(int on);
void npce_track_stop(void);
void npce_track_volume(uint8_t volume);
void npce_track_fade(uint8_t to, uint32_t ms);
npce_track_state npce_track_read(void);
```

- It plays a sound file from the game's assets: WAV or FLAC (decision J; any other is refused, id 0), decoded off the audio
  thread by the engine's own decoders, the same on every platform, and streamed, so a whole track is never held in
  memory (plan, stage 7).
- **What replaces the CD's audio** (plan, sections 4 and 6): play from a place (`from`, in the file's sample frames),
  pause, stop, a loop back to `loop_from` with no gap or repeat, and volume and fade (the CD unit's fader, A-7). There
  is no disc, track number, sector, seek or subcode: a game's tracks are its files, ripped by its own build.
- `npce_track_read` gives the frame being heard and the file's rate, for a game that times anything to its music
  (plan, section 11).
- **Warning: a game that uses `npce_track_read` in its logic gives up exact replay.** In a window the frame it reads
  is the audio thread's, as far as the mix has gone at the moment of the call, so it differs from run to run and from
  machine to machine: a game state that depends on it (an event timed to the music, a choice made on its frame) does
  not come out the same from the same replay, and the replay's state hash differs. Headless it is the same every run.
  Use it for what is drawn or heard (a meter, a beat-matched effect that changes nothing kept), or count the music in
  updates for anything the game keeps. Kept as it is by the maintainer's ruling of 2026-11-30 (section 13).
- One track plays at a time, as the CD drive played one.

## 7. Input

```c
typedef struct npce_input {
    uint32_t keys[8], keys_pressed[8], keys_released[8];   /* every key, one bit each, by npce_key */
    struct { float x, y, dx, dy, wheel_x, wheel_y; uint8_t buttons, inside; } pointer;   /* window pixels; wheel in lines */
    struct { int32_t id; float x, y; } touch[10];          /* every finger, in window pixels */
    uint8_t touches;
    struct { uint8_t on, style; uint16_t buttons; float lx, ly, rx, ry, lt, rt; uint32_t seq; uint64_t id; uint16_t pressed, released; } controller[8];   /* pressed, released: 1.3 */
    uint8_t returned;           /* (1.3) 1 in the first update after the game was held in the background (section 5) */
} npce_input;

const char *npce_key_name(npce_key key);                        /* "Z", "Return", "F1"... */
const char *npce_controller_name(uint32_t c);                    /* the controller's product name */
const char *npce_controller_label(uint32_t c, uint32_t ctl);     /* an NPCE_CTL_* bit as that controller shows it */
int npce_window_to_picture(float x, float y, int32_t *picture_x, int32_t *picture_y);   /* 0 outside the picture */
```

- The engine reports each device as the device has it, and maps nothing to a game's controls. There are no PC Engine
  buttons, bindings or on-screen controls in the engine: the game decides what every key, button, stick, pointer and
  finger does, as a Unity or Godot game does.
- Every key is reported by its `npce_key` (a Windows virtual key code on every host): held, gone down and gone up since
  the last update (`NPCE_KEY_HELD`, `_PRESSED`, `_RELEASED`). The pointer is in window pixels, with how far the mouse
  moved since the last update, its buttons and its wheel. Every finger on a touch screen has an id that lasts while it is
  down. Each controller gives its buttons (`NPCE_CTL_*`, by their place, south being the bottom face button on every
  family), both sticks and both triggers.
- **Presses between two updates** (1.3). A controller's `pressed` and `released` are the buttons gone down and up since the
  last update, as a key's are: a tap that begins and ends between two updates is in both and not in `buttons`, and a button
  let go and pressed again is in all three. The connected controllers are read about every 3 to 4 ms for it, on the
  thread that takes the window's events. A button already down when a controller connects is held, not pressed (in a
  replay, where a controller is there only on the lines that name it, it is pressed). A finger that lands and lifts between
  two updates is in one update all the same.
- **Which controller is which**. A controller keeps its index (0-7) while it stays connected: another one
  coming or going does not renumber it, and a freed index goes to the next controller that connects. `id` names the
  device itself (from its vendor, product and serial or port, so the same pad has the same `id` on a later run and
  on another index; 0 on a host that cannot tell devices apart: XInput pads on Windows and the Apple hosts' pads). `seq`
  counts up each time the device at an index changes or connects, so a game that gave a controller to a player can see
  that the index now holds another device: it compares `id` (when not 0) and `seq` with what it saw.
- Which controllers each host sees. macOS and iOS: every controller GameController lists with a full gamepad. Android:
  every device with gamepad or joystick sources, one index each. Windows: XInput pads (indices 0-3, by the system's
  slot) and, at indices 4-7, the DualShock 4 and the DualSense read from the device itself (1.3) and, through
  Windows.Gaming.Input, other pads that SDL_GameControllerDB lists (Switch Pro, 8BitDo in D or S mode and other HID pads);
  `log.txt` in the save folder says which were found there, and which were left out and why. Linux: evdev nodes with a known gamepad
  driver (xpad, playstation, sony, nintendo) and others SDL_GameControllerDB lists. A pad no table lists, or one
  that no host API shows, gives nothing: the engine never guesses a layout.
- `npce_key_name` and `npce_controller_label` name a key or button as the player sees it (a controller's in its
  family's terms: A, Cross...), so a game's prompts and its "press the button you want" match the device in hand. A
  game that offers rebinding keeps the bindings in its own save.
- On a touch screen the game draws its own controls, with `npce_overlay_set`, and reads the fingers itself.
  `npce_window_to_picture` gives the picture's pixel under a window pixel, for a light gun's aim or a tap on the
  picture. It answers by the window's size now and the last picture drawn (its border, its pixel widths and widths by
  line), and in a window which picture was drawn last before an update depends on timing (as for
  `npce_sprites_events`, 3.4): from a window pixel its answer kept in game state does not replay exactly. A replay's
  places given in the picture's pixels (below) are the way a run repeats at any size.
- While `npce_text_input(1)` is on, a touch screen with no keyboard shows the system's keyboard, and what is typed
  reads with `npce_text_read`. The keys are still reported; the game decides what they do meanwhile. Typed text is
  kept only while it is on: a key typed while it is off never reads as text, then or later, and turning it off stops
  the keeping (what was kept and not yet read stays until read). Text is kept as each update's input is sampled, so
  `npce_text_input` called in `update` holds from the next update's input on and a replay keeps the same text; called
  in `draw`, it holds from the next input sampled after that picture. (1.2 corrects the engine, which kept keys typed
  while it was off.)
- **Typed text as it was typed** (1.3). `npce_text_read` gives keys, from any keyboard: `A` to `Z` whatever their case,
  digits, space, 8 and 13. `npce_text_typed` gives what was typed on the system's on-screen keyboard exactly: small and
  capital letters, digits, signs and space (` ` to `~`), 8 and 13, any other left out. A keyboard of the player's own gives
  nothing there. Each keeps up to 64 characters until it is read, whether or not the other is.
- `update` receives the input sampled for that update, so a recorded run replays exactly. A headless `--input FILE`
  gives the devices by update number: each line is the update, then what is held from it on, until the next line.
  `key=VK` (hex), `controller=N,BUTTONS` (hex), `stick=N,LX,LY,RX,RY`, `trigger=N,LT,RT`, `pointer=X,Y[,BUTTONS]` and
  `touch=ID,X,Y`; `returned` (1.3) sets `returned` in that line's own update alone; `#` begins a comment. A key held on one line and not the next reads as gone up.
- **Places in the picture's pixels** (1.2). `pointer=` and `touch=` are window pixels, so the same file in a window of
  another size presses other places. For a recording meant to be played anywhere, `picture_pointer=X,Y[,BUTTONS]` and
  `picture_touch=ID,X,Y` give the place as the picture's pixel (whole numbers, as `npce_window_to_picture` gives them,
  x along its line from the picture's first pixel, y its line). The game still receives window pixels: at each update's
  sample the engine puts the pointer or finger at the middle of that pixel in the window as it is then, through the
  picture's place and shape in the window (as it is drawn: a window of another shape leaves bars, `aspect`, 3.1), the
  line's border and the line's own pixel width (`border_*`, by line too: 3.6), as the last picture had them. So
  `npce_window_to_picture` in that update gives back the file's place exactly, at any window size, with any border, and
  the game reads the same place on every run; headless, where the screen is the window, the same. A place the picture
  has no pixel at (past its line's width, in the border, or before the first picture is drawn) puts the pointer not
  over the window (`inside` 0, its buttons as given) or leaves the finger out, and is reported. The two forms mix in a
  file and on a line; `pointer=` and `touch=` mean what they meant.

- **The PC Engine's devices are the game's to make from these** (`hardware-rules.md` I-1 to I-4). Its pad (a
  direction pad, I, II, select and run) and six-button pad (III to VI as well) are any controller's buttons, as the game
  maps them; its multitap's five pads are five of the eight controllers; its mouse is the pointer's movement (`dx`, `dy`)
  and buttons. The select and clear lines, the six-button pad's alternate reads, the multitap's count and the mouse's
  four reads were how the console read those devices, and are not here.

## 8. Saves and game data

```c
int  npce_save_write(const char *name, const void *data, uint32_t size);   /* written off the game thread; 0, or -1 refused */
int  npce_save_read(const char *name, void *data, uint32_t size);          /* returns bytes read, or -1 */
void npce_save_delete(const char *name);
int  npce_save_in_game_folder(void);   /* 1 when saves are in the game's folder now, 0 when in the system's */
void npce_save_limit_set(uint32_t bytes);   /* all saves together; 2,048 the console's backup memory, 131,072 a Memory Base 128's; 0 none */
uint32_t npce_save_space(void);             /* 1.1: the bytes a new save may hold under the limit; UINT32_MAX with none */
uint32_t npce_save_list(uint32_t index, char *name, uint32_t max, uint32_t *size);   /* 1.1: the index-th save; returns how many */

npce_asset npce_asset_open(const char *path);   /* from the game's package, on every platform */
uint32_t    npce_asset_read(npce_asset a, void *data, uint32_t size);
void        npce_asset_close(npce_asset a);
```

What a game saves and packages, and where its data comes from, is the game's.

**The console's backup memory is a limit, not a format** (decision C). The PC Engine's 2 KB of backup memory and the
Memory Base 128's 128 KB were memory the System Card kept a file system in (`hardware-rules.md` B-1 to B-3). Here a
save is a native file by its name, with no `.srm`, no header and no card file system. A game that wants the console's
room sets `npce_save_limit_set(2048)` (or 131,072): the sizes of all its saves together, as files, are kept to it, and
a write that would pass it is refused and returns -1, as a full backup memory refused a file. Zero, the default, is no limit.
The count is of the data written, not of the card's headers and checksums.

**The room left and the saves there are** (1.1; the card's `bm_free` and `bm_files`). `npce_save_space()` gives the
bytes a save not yet there may hold under the limit: the limit less all the saves together, 0 when they fill it or a limit
set below them is passed, and `UINT32_MAX` with no limit. A save written again may hold that and its own size, as the
limit judges a write by the saves it leaves. `npce_save_list(index, name, max, size)` returns how many saves there are and
gives the `index`-th, from 0, in the order of their names' bytes (each byte as unsigned, as `strcmp`), so the order is
the same on every host and file system: its name into `name` (a name is at most 127 bytes, so 128 holds any; a smaller
buffer that cannot hold it is an error) and its size into `size`; past the last, `""` and 0. With `name` NULL it only
counts. Both are game thread calls.

- **The moment they describe.** Both answer for the saves as they will be once every `npce_save_write` and
  `npce_save_delete` the game has called so far is done: a write still being made off the game thread is counted as made,
  a write the limit refused is not, and a delete counts at once. That is the table the limit already judges writes by, on
  the game thread, so neither answer depends on how far the writer has got: a run gives the same answers at the same
  update every time, whatever the threads' timing. A new run starts from the save folder as it is, as its `init` would
  find it; the folder is the run's input, as its devices are.
- What they count are the save folder's files the limit counts (section 8): not a name beginning with a dot, `log.txt`
  or a half-written `.new`, the engine's own. A write that fails off the game thread (a full disk) is told in the log, as
  it is now (stage 8), and is still listed for the rest of that run; the next run lists the folder as it is.
- Only this game's saves: no other game's folder is seen, as no other game's file was the card's to list for it.

**What the game packages replaces the disc** (plan, section 4). A converted CD game's data, read from the disc by
sectors on the console, is the game's packaged assets, read by path with `npce_asset_open`. Its CD audio is sound files
the music player plays (6.6). Turning a disc into those is the game's build step; the engine reads no disc.

**Where saves live**. By default in the system's save folder for the game's `id` (Application Support on macOS
and iOS, AppData on Windows, `$XDG_DATA_HOME` or `~/.local/share` on Linux, the app's internal storage on Android). A
game that sets `save_in_game_folder` to 1 in `npce_game` asks for its saves in its own folder, so that a built game
copied to another machine or drive carries its records and settings. `npce_save_in_game_folder()` says which
folder is in use, for a game that wants to tell the player. Zero, the default, is the system's folder; the name of a save,
its file and `npce_save_read`, `_write` and `_delete` are the same either way.

| Host | With `save_in_game_folder` | Without |
|---|---|---|
| Windows | `save` beside the program | `%APPDATA%\<id>` |
| Linux | `save` beside the program (the folder `/proc/self/exe` is in) | `$XDG_DATA_HOME/<id>` or `~/.local/share/<id>` |
| macOS | `<id>-save` beside the `.app` (a bare executable: `save` beside it) | `~/Library/Application Support/<id>` |
| iOS, Android | no choice: the app's container is the only place the system lets an app write, and it goes with the app's own data, so the flag is ignored and `npce_save_in_game_folder()` is 0 | the container |
| headless (host/null) | ignored: `build/<id>/save`, so tests do not change | the same |

- **macOS: beside the `.app`, not inside it.** Writing into the bundle changes a sealed, signed bundle: the signature
  then fails to verify, and updates and notarised copies are replaced or flagged. Beside it, the signature is untouched
  and the folder travels with the app when the two are copied together. Where that place cannot be written, which
  includes a disk image, a quarantined app that Gatekeeper runs from a read-only translocated copy (until the player
  moves it), a sandboxed app and `/Applications` for a player who is not an administrator, the fallback below applies.
- **The fallback.** The host makes the folder and writes and removes a test file in it. If that fails (a read-only disk,
  Program Files, a package-owned folder, an AppImage), the saves go to the system's folder, as without the flag, and the
  host writes one line to the log saying so (stderr; `log.txt` in the save folder on Windows). Saves are never dropped
  and the game keeps working; `npce_save_in_game_folder()` reads 0. A game moved between a place that can be written
  and one that cannot shows the records of whichever folder it can use, each kept as it was left.
- **Carrying over.** The first time the game's folder is used, the files in the system's folder are copied into it (flat
  files only; never over a file already there; never a name beginning with a dot, `log.txt` or a half-written `.new`),
  and the file `.carried-over` is left to say it is done, so it happens once. The originals are never deleted or
  changed. If a copy fails the marker is not written and the next start tries again.
- **`PORT_SAVEDIR`**, where a host has it, names the save folder outright and wins over all of this: nothing is chosen,
  carried or reported.
- **A packager** keeps the game's folder when it replaces a build: Windows and Linux `save` beside the program, macOS
  `<id>-save` beside the `.app`. A rebuild or update that clears the output folder deletes the player's records. It
  ships a game without that folder (it is made on the first start) and never ships one holding a developer's saves.

### 8.1 The local network (1.3)

```c
#define NPCE_NET_PACKET 1200   /* the most bytes of one packet */
typedef struct npce_net_address { uint32_t ip; uint16_t port; } npce_net_address;
int      npce_net_open(uint16_t port);         /* the game's one socket; port 0: any free one. 0 when the port is taken */
void     npce_net_close(void);
int      npce_net_send(npce_net_address to, const void *data, uint32_t size);    /* 1 when it left */
uint32_t npce_net_receive(npce_net_address *from, void *data, uint32_t max);     /* the next packet's size; 0: none has come */
int      npce_net_network(uint32_t i, uint32_t *ip, uint32_t *mask);  /* this machine's address on network i; 0: there are no more */
```

Packets between copies of a game on one network, over UDP and IPv4, and nothing more: a packet may be lost, come twice or
come after a later one, and what they mean and whom to trust is the game's.

- An address is a number, its first part highest: `0x7F000001` is this machine. `0xFFFFFFFF` is everybody on
  the network, as is a network's own address with every bit outside `mask` set.
- Nothing waits: `_send` hands the packet on and `_receive` gives what has come. `max` is at least `NPCE_NET_PACKET`. All
  of it is the game thread's, and does nothing in a step ahead (1.1). A game that opens no socket asks nothing of the
  system or the player.
- **What comes from the network is not in a replay.** A game that lets it change its state gives up exact replay, unless
  it records what it was sent.
- **On phones**, iOS lets an app send to everybody only with an entitlement from Apple, and neither system always passes
  such packets on. A game that looks for others asks each address on its network one by one as well.
- **Permission.** iOS and macOS ask the player once, with the words given as `NETWORK` to `npce_game()`; Android needs the
  `INTERNET` permission, which `NETWORK` adds. Windows asks through its firewall when others first reach the game.
- **Trying it.** `--net-lag MS[,JITTER[,LOSS]]` holds back what arrives, by up to JITTER ms more, and loses LOSS of a
  hundred. `--real-time` runs a headless game at its own rate, so that two can play each other.

## 9. Profiling

```c
void npce_profile_begin(const char *zone);
void npce_profile_end(void);
npce_profile npce_profile_frame(void);   /* each thread's time in the last frame, the engine's and the game's; ahead_ms (1.3), what running ahead cost */
```

## 10. Testing and headless runs

The same game runs headless with no window or audio device: `--headless --updates N --input FILE --shots DIR --sound
FILE`. The devices are replayed by update number (section 7), so a run repeats exactly; a replay whose pointer and fingers
are given in the picture's pixels (section 7, 1.2) presses the same places in a window of any size. `--sound` writes 16-bit stereo
at the mixing rate, which decision D settles (section 6.5). `npce_picture_read()` returns the last finished picture as the
renderer drew it, at the window's size with its overlays (headless, at the screen's size, a pixel for a pixel), read
back from the GPU, for checks and screenshots, or for a game's own use (from `update`, `draw` or shutdown; it waits for
a picture being drawn to finish, a picture sent and not yet drawn waits for it, the run ending or not, and it costs a
readback, so a game calls it when it needs one). `--shots` writes the same. A headless picture is drawn only when it is read; the environment variable `RR_DRAW=1` makes a run with no window draw every picture, into a texture nothing reads, to time the drawing without a display (`RR_SIZE=WxH` sets the size). A window's pictures wait to be shown one at a time
behind the one on screen (Metal two drawables, with a third on macOS for a while after a picture is late, and on iOS three,
the layer's own number; Vulkan the surface's fewest images, at least two; Direct3D 12 and 11 a frame latency of 1 through
the swap chain's waitable object), so a picture is on screen about two refreshes after it is drawn; while the
display shows none of them (a covered window: Metal's presented time 0 three times running, Direct3D's
`DXGI_STATUS_OCCLUDED`) the engine draws once an update at most, as for a minimised window. `NPCE_DEV_PRESENT_LOG=FILE`
(Metal, Direct3D 12 and 11) writes a line a picture shown: the update it was drawn after, its between, the time it was handed
on and the time it was on screen, in nanoseconds; `NPCE_DEV_FRAME_LATENCY=N` (Direct3D 12 and 11) queues N in place of 1, to
compare.

On Windows a machine whose graphics card does not offer Direct3D 12 is drawn on through Direct3D 11 (1.3), the same
pictures, without the game knowing; `src/render/rr_pick.c` chooses at the start.

**Inspection** (stage 16). `--inspect FILE` writes an inspection of what the game has set, as the engine holds it, each
time F12 is pressed in a window, and `--inspect-at LIST` (update numbers: `N`, `N-M`, and lists of them by commas) at
those updates, headless or not. Each is text a person and a script can both read: one value a line, a key and then its
values, the key's parts separated by dots; a table has a line `KEY.columns NAMES...` before its rows; each inspection
begins `inspection N`, `update U` and ends `end N`. It gives the screen as set and as drawn, the limits in force (the
picture's, the sound's, the saves'), each layer, each sprite set's list as set, the windows and regions, the palette, every
change by line in the order it takes effect with the states and rows it made and each version of the palette, the tile
sets, maps, images, draw lists and meshes the picture uses with their contents, the overlays, the music code's rate,
ticks and queue, each sample, each PSG voice (mode, wave, period, level, balances, noise, the step and output, a direct
value or sample), the modulation and the PSG's balance, each sample voice (sample, start, length, rate, end, place,
volume, fade), the music player (state, track, frame, rate, loop, volume, fade) and the tracks open. It is written at the
end of the picture drawn after the update named; its sound part, which the audio thread owns, is copied by that thread
at its next piece without a lock or a wait (headless, where the sound runs in order on the game thread, at the same
update) and says the output sample it was taken at. An inspection reads and never writes: a run inspected at every
update gives the same pictures, sound and state as one not inspected (`tests/inspect/inspect.py`). While a run inspects,
maps, images and meshes keep a copy of what the game wrote to them, for the inspection. While a run inspects
(`--inspect` given), F12 is the inspection's and is never given to the game: in a window its press asks for an
inspection and neither its press nor its release reaches the game's input; in a replay, F12 held in the file is taken
out of the keys the game is given and asks for an inspection as it goes down. Without `--inspect`, F12 is the game's
like any other key (the maintainer, 2026-11-30). A replay that holds F12 therefore gives the game other input when
inspected; every other key and device is the same.

## 11. Stability rules

- `NPCE_VERSION_MAJOR`, `_MINOR` and `_PATCH` say which version a build is. This version is 1.3.0. 1.1 is 1.0.0, the
  first, with `npce_save_space` and `npce_save_list` added (section 8). 1.2 adds `NPCE_ADPCM_BASE_MHZ` (6.4) and places
  in the picture's pixels in a replay (`picture_pointer=`, `picture_touch=`, section 7); it corrects the engine where it
  differed from this document, as a patch would: `sample_bytes` counting ADPCM samples alone (6.1), and typed text kept
  only while text input is on (7); and it says what this document had left unsaid of `npce_pause` (section 1) and
  `npce_sprites_events` (3.4).
- **1.3.1** (2026-12-29) changes no call. Cathode as nativeshvc's 6.41.4 has it: steady on a display that refreshes faster than
  the game updates, where what moved left its trail on every other refresh, and faster, since a scene that stands and the
  tube's light while the beam scans are worked out once (5.1). While the beam scans, what it has not reached is the true picture before.
  Two things are this engine's own: a paused game's picture stays, and a picture read headless is the same whether or not those before it were read.
- **1.3** (2026-12-29) brings the engine up to nativeshvc's API 6.41.3, whose work since 6.15 it adopts where it is not
  about the SNES. Added: picture shaders and Cathode (5.1); run-ahead (1.1, with `run_ahead` and `ahead` at the end of
  `npce_game`); `npce_shades_smooth` (3.6); `npce_draw_list_to_image` and `npce_picture_lists` (4); `mix` in `npce_music`
  (6.2); `pressed` and `released` of a controller, `returned` and `npce_text_typed` (7); `npce_background_hold` and
  `npce_knock` (5); the local network (8.1); `ahead_ms` in `npce_profile`; the options `--ahead`, `--ahead-check`, `--state`,
  `--real-time` and `--net-lag`; Direct3D 11. Changed inside, as a patch may: the picture's samples are 4 a pixel where they
  were 8, a picture has room for 4 lists in targets of their own where it had 8, the picture's depth is 32-bit float where the
  device has it, a voice's number may go to 1,023, and Android gives its safe area. nativeshvc's Mode 7, colour maths, interlace, brightness
  between levels, fixed-colour fade, draw list placed by tile priority, `mix_fine` and `--sound-heard` have nothing to
  answer to here: the PC Engine has none of those features, and its sound is mixed at the device's own rate already.
- **Major (2.0):** the only release that may change or remove anything a game uses.
- **Minor (1.1, 1.2, 1.3):** may only add calls, settings, or fields at the end of a struct that a zeroed struct leaves off. A
  game written for an earlier 1.x builds and plays the same.
- **Patch (1.0.1):** fixes where the engine differs from what this document describes.
- Every struct a game fills is zeroed to mean "the default". Every default is the PC Engine's own look and sound, with
  no limits.
- A rule settled after review (one marked OPEN in `hardware-rules.md`) that changes what a call does before stage 3 or
  6 builds it is a change to this document at 1.0, not a release: nothing has been built against it.

## 12. Every hardware feature, mapped

Every rule of `hardware-rules.md` is here: kept, as a call, or retired, with the reason. The plan's section 6 rows are
mapped as well.

### Kept, as these calls

| Rule | Becomes |
|---|---|
| V-1 tiles | `npce_tiles_create(8, ...)`, `npce_tiles_write` with `NPCE_TILES_PLANAR` (3.2) |
| V-2 map entries | `npce_map_entry`, `npce_map_write`, `npce_map_write_pce` (3.2) |
| V-3 map sizes, always repeating | Maps of any size; `npce_layer.outside` 0, the default, repeats (3.3) |
| V-4 scroll | `npce_layer.scroll_x`, `scroll_y` (3.3) |
| V-5 when the scroll takes effect, the vertical count's value + 1 | `NPCE_LINE_SCROLL_X`, `NPCE_LINE_SCROLL_Y` by the console's rule (3.6) |
| V-6 the background off; the border under the sprites | `npce_layer.enabled`, `NPCE_LINE_LAYER_ON`; the border by the screen's rule (3.1, 3.3) |
| V-7 four-colour background | `npce_layer.planes`, `NPCE_LINE_PLANES` (3.3) |
| V-8 picture width | `npce_screen.width`; `NPCE_LINE_WIDTH` by line (3.1, 3.6) |
| V-9 picture height and place | `npce_screen.height`, `border_*` (3.1) |
| V-10 the sprite table | `npce_sprite`, a list of any length, `npce_sprites_set` (3.4) |
| V-11 sprite place, no wrap | `npce_sprite.x`, `y` in picture pixels; `npce_limits.sprites_clip` (3.1, 3.4) |
| V-12 sprite patterns | `npce_tiles_create(16, ...)` with `NPCE_TILES_PLANAR` (3.2) |
| V-13 cells of larger sprites | `npce_sprite.cell`, `width`, `height` by the console's rule (3.4) |
| V-14 flips | `npce_sprite.hflip`, `vflip` (3.4) |
| V-15 priority | `npce_sprite.in_front`; list order (3.4) |
| V-16 sprites off; both off | `npce_sprites_show`, `NPCE_LINE_SPRITES_ON`, `npce_screen.blank`, `NPCE_LINE_BLANK` (3.1, 3.4) |
| V-17 two-plane sprites | `npce_sprite.planes` (3.4) |
| V-18 the line limit | `npce_limits.sprite_cells_per_line` (3.1) |
| V-19 overflow | `npce_sprites_events().overflow_line` (3.4) |
| V-20 sprite 0's collision | `npce_sprites_events().hit_line` (3.4) |
| V-23 raster compare | The table of values by line (3.6) |
| C-1 colours | `npce_palette_write` (3.2) |
| C-2 background and sprite palettes | `npce_map_entry.palette`, `npce_sprite.palette` (3.2, 3.4) |
| C-3 colour 0, the backdrop, the border | The palette's entries 0 and 256 (3.1, 3.2) |
| C-4 when a colour takes effect | A write in `draw` shows in that picture; `NPCE_LINE_PALETTE` with `npce_line` or `npce_line_from` (3.2, 3.6) |
| C-5 three pixel clocks | `npce_screen.pixel_width` (3.1) |
| C-6 pixel shape | `npce_screen.pixel_width` and `aspect` (3.1) |
| C-7 the pixel clock by line | `NPCE_LINE_PIXEL_WIDTH` (3.6) |
| C-8 the colour burst | `npce_screen.grey`, `NPCE_LINE_GREY` (3.1) |
| S-1 the second controller | Layer 1 and sprite set 1 (3.3 to 3.5) |
| S-2 the order | `npce_region.order` (3.5) |
| S-3 windows and regions | `npce_windows`, `NPCE_LINE_WINDOW_RIGHT`, `NPCE_LINE_REGION` (3.5, 3.6) |
| S-4 where a window ends | `npce_windows.right`, in picture columns (3.5) |
| S-5 at power on | `npce_windows` zeroed (3.5) |
| P-1 six voices, 32-step waves | `npce_psg_wave`; `npce_sound_limits.psg_voices` (6.1, 6.3) |
| P-2 period | `npce_psg_period` (6.3) |
| P-3 writing the wave | `npce_psg_wave`, which sets the first step (6.3) |
| P-4 direct mode | `npce_psg_mode(.., NPCE_PSG_DIRECT)`, `npce_psg_direct`, `npce_psg_play` (6.3) |
| P-5 volume and balance | `npce_psg_volume`, `npce_psg_balance` (6.3) |
| P-6 when a volume change is heard | `npce_psg_volume` from the tick it is made in; the console's stagger OPEN (6.3) |
| P-7 the output's form | The mix (6.5), as settled (OPEN) |
| P-8 noise | `npce_psg_noise`, on any voice (6.3) |
| P-9 modulation | `npce_psg_lfo` (6.3) |
| A-1 64 KB of sample memory | Samples, `npce_sample_load`; `npce_sound_limits.sample_bytes`, the ADPCM samples' bytes (6.1) |
| A-2 the code and its decoding | `NPCE_SAMPLE_ADPCM`, decoded by the chip's rule (6.4) |
| A-3 rates | `npce_voice.adpcm_rate`, `rate_mhz`; the base the engine plays by, `NPCE_ADPCM_BASE_MHZ` (6.4, 1.2) |
| A-4 playing a length, stop or play on, end and half | `npce_voice.start`, `length`, `end`; `npce_voice_read` (6.4) |
| A-5 the card's repeat | `NPCE_END_LOOP` (6.4) |
| A-6 reset and stop | `npce_voice_stop` (6.4) |
| A-7 the fader | `npce_voice_volume`, `npce_voice_fade`, `npce_track_volume`, `npce_track_fade` (6.4, 6.6) |
| I-1 the pad | A controller in `npce_input`, which the game maps (7) |
| I-2 the six-button pad | A controller's buttons in `npce_input` (7) |
| I-3 the multitap | Up to eight controllers in `npce_input` (7) |
| I-4 the mouse | `npce_input.pointer.dx`, `dy`, `buttons` (7) |
| B-1 backup memory | `npce_save_write`, `_read`, `_delete`; `npce_save_limit_set(2048)`; the room left and the saves there are, `npce_save_space`, `npce_save_list` (8, 1.1) |
| B-3 Memory Base 128 | The same, `npce_save_limit_set(131072)` (8) |
| T-1 the timer that ticks a driver | `npce_music.hz` (6.2) |
| Plan, section 6: CD data reads | `npce_asset_open`, `_read`, `_close` (8) |
| Plan, section 6: CD-DA play, pause, search | The music player (6.6) |
| Plan, section 6: reset, main loop, waiting for the vertical blank | `npce_game`, `npce_run`, returning from `update` and `draw` (1) |

### Retired, and why

| Rule or feature | Why |
|---|---|
| V-21's copy of the sprite table, and the table's video memory source | The list set in `draw` is the picture's (section 1: `draw` sets the whole picture); there is no video memory to copy from |
| V-21: a line's sprites found on the line before | A rule of when, which a list set for the picture has no use for; the line limit (V-18) and events (V-19, V-20) keep what it showed |
| V-22 video memory, its address steps and block copies | No console memories (principle 5). Tile sets and maps are objects of any size; a game's copies are its own C |
| V-23's interrupts, and the vertical blank interrupt | No interrupts (principle 5): the table by line, and `draw` |
| V-9's sync widths, display start and end as timing | No console clock: their effect is the border and the picture's size and place (`npce_screen`) |
| C-9 262 or 263 lines, or the half-pixel shift | No console clock: either changed the picture's timing or its fringing on a television, which the window replaces (OPEN which it was) |
| C-10 smears from writing colours during the display | An artefact of the processor and the encoder sharing the colour table, not a colour a game chose; it needs the processor's timing, and its length is not documented (the maintainer, 2026-11-29: kept retired) |
| C-11 composite blending at the middle clock | The television's, not the console's output |
| V-24 a picture shorter than the frame repeats | A timing effect: the picture's lines are the game's (`npce_screen.height`); a game wanting the repeat draws it, by changes by line |
| P-10 very high pitches | Beetle PCE's shortcut, not the console's rule |
| A-8 the output filter | Beetle PCE's model of a circuit, not a rule the game uses; whether the engine models anything of the sound's analogue path is decision D's |
| A-1's address registers, and writing and reading ADPCM memory | No console memories: a game loads samples |
| A-4's length latched while held, and the unit's DMA from the drive | Ways of driving the chip's memory; there is no memory or drive |
| I-1 to I-4's select and clear lines, the multitap's count, the mouse's four reads | The devices' protocol. The engine reports each device as it is and the game maps them (section 7; nativeshvc 5.0) |
| I-5 the port's CD and region lines | Hardware state a game read. There is no CD unit, and a game knows which console it was built for |
| I-6 run and select as a reset | A BIOS and game convention: a converted game keeps it in its own C if it wants it |
| B-2 the backup memory's format and the card's file system | Decision C: native files by name, no `.srm` and no card file system |
| B-1's lock and unlock | Hardware protection of a memory there is not |
| Plan, section 6: MPR registers, `TAM`/`TMA`, RAM banks, Super System Card RAM, the Arcade Card's RAM and four ports | Ordinary C memory (decision 6): the engine provides nothing, and the conversion guide says how |
| Plan, section 6: subcode, seek, drive status | No disc (plan, section 4) |
| Every System Card entry (`ex_*`, `cd_*`, `ad_*`, `bm_*`, `ma_*`, `psg_*`, `grp_*`) | No BIOS (principle 12): each is mapped to an engine call, a module's call, ordinary C or nothing by [`system-card.md`](system-card.md), never kept by its name |
| The processor, its clock, speed switch, wait states and timer counter | No emulated processor or console speed (principles 5, 6) |
| The SuperGrafx's register select for which controller the processor talks to | There are no registers: set 1 is named in the call |

## 13. Open for the maintainer

Not settled by this document.

1. **Every rule marked OPEN in `hardware-rules.md`** (search it for OPEN): each gives its readings and sources, and the
   engine follows the reading the maintainer settles. Rules marked SETTLED there follow the maintainer's direction of
   2026-11-29, documentation over Beetle PCE where it is proven (plan, stage 2).
2. **The pixel's shape** with `aspect` 0 (3.1; `hardware-rules.md` C-6), from a general source only.
3. **Sprite events on the game thread** (3.4): the plan asks for the overflow and collision reads; worked out from the
   tile sets' texels on the CPU, they are not pixels drawn, but they are per-texel work outside the GPU, and nativeshvc
   retired its console's equivalent (`STAT77`) as "hardware state a game read".
4. **The palette's size**: 512 entries in 1.0, where nativeshvc grew its own for sprite palettes past the console's.
5. **The engine's readings of the hardware**, where the sources are silent or OPEN (the colour levels, grey, the PSG's
   reload, start, centre, noise register and modulation, ADPCM's arithmetic, base rate, reads, loop and levels):
   [`hardware-rules.md`](hardware-rules.md) section 12.

### The engine's readings where this document is silent

Each was chosen so the engine could be built and checked, and is the maintainer's to confirm.

**The picture.**

- The engine is compared with Beetle PCE in the console's 9-bit colours, not in bytes (its levels and Beetle PCE's
  differ: `hardware-rules.md` C-1).
- The left border and a column of `npce_line_from` are in the line's own pixels, a column counted from the picture's
  first pixel (negative into the border).
- `NPCE_LINE_BLANK` shows the backdrop over the line's picture and leaves its margins the border (`npce.h`'s "the
  backdrop's colour"; V-16 OPEN, and Beetle PCE agrees).
- A change at line 0 of `NPCE_LINE_SCROLL_Y` is value + 1, as at any line (the console's rule, kept by the maintainer,
  2026-11-30); changes past the picture's last line draw nothing; the rows below the picture take the palette as the
  picture ended.
- In a SuperGrafx order, a set's sprites are its sprites that win in it (a sprite behind its own layer's texel is that
  layer); `NPCE_ORDER_FIRST_SPRITES_BEHIND` moves only set 0's sprites behind set 1's layer, set 0's sprites staying in
  front of set 1's (Beetle PCE agrees); columns outside the picture are in neither window; the border stays entry 256
  whatever the regions hide.

**The drawing pipeline** (section 4):

1. **A list under another SuperGrafx order is drawn apart.** Section 4 says a list with the picture's samples is drawn in
   the picture's own pass; under `_SECOND_SPRITES_BETWEEN` or `_FIRST_SPRITES_BEHIND` (anywhere in the picture) it takes
   a window-sized pass of its own: those orders' colour step draws with depth off and the depth then holds the other
   set's band, so in the pass the list's own depths would be lost ([`nativepce.md`](nativepce.md), the drawing
   pipeline).
2. **An image in a layer's place is scrolled as a map**, by the layer's scroll, by line (with V-5's value + 1) and its
   fractions, repeating or not by `outside`. nativeshvc's image layer covers its screen and is not scrolled; at scroll 0
   the two are the same.
3. **A list is not scrolled** by its layer's scroll (as nativeshvc's): the game places its own drawing.
4. **A list lies over the picture, not the border**, at the screen's own pixel width; a line of another pixel width or
   border keeps the list where it is and is cut to its own picture (`place.c` scenario 11 holds this).
5. **An indexed image's texel n is palette entry n**, 0 to 255: the layers' sixteen palettes. The sprites' (256 to 511)
   cannot be reached from an indexed image.
6. **Grey** (3.1) applies to a list as to its layer, by row as its palette is (built 2026-11-30, provisionally: C-8).

Settled (the maintainer, 2026-11-30: "Blended, as built"): **overlays are blended**, as nativeshvc's: the overlay's
alpha and its image's, filtered, over the picture, any alpha from 0 to 1. They are the one blended drawing; the
picture and every draw list keep a see-through share as a whole number of the pixel's samples.

**Sound.**

- `npce_psg_read`'s output is 0 for a voice that is off.
- A `NPCE_SAMPLE_PCM16` sample given to `npce_psg_play` is played at its 16 bits, -32,768 to 32,767 as the voice's full
  swing (6.3 says "a sample of steps").
- With no limit set the engine holds 1,024 PSG voices and 1,024 sample voices (1.3; 256 of each before), 64 tracks open and 32 track rates; a call
  past them is reported.
- A call at a tick sees the values begun strictly before that instant.
- A track's play clears a pause; a call in update u is heard from output sample (u - 1) x rate / update_hz (headless);
  pause, stop and a new play take effect at once, with no ramp; a closed track is freed once not in use.
- `npce_track_read` gives the frame of the last sample mixed, not counting the device's own latency after the mix.

**Input and saves.**

- The replay's movement: on the update a line moves the pointer, `dx`, `dy` are the new position less the last line's;
  0 on the updates after, and 0 when the pointer was not over the window before. A movement past the window's edge
  (where the mouse moves on and the position stops) cannot be written in the file's format.
- The replay's `seq` counts a controller coming on in the file; its `id` is 0 and its style generic, and
  `npce_controller_name` and `_label` give "" for it (no device is there to name).
- Replayed keys going down in one update type in the order of their codes.
- Settled (the maintainer, 2026-11-30): `npce_save_write` returns 0 for a write accepted and -1 for one refused, the
  limit's included, as the code always did; section 8 and `npce.h` once said a write past the limit "returns 0", and
  now say -1.

### Not settled, and found

- **A save's failure:** a write that fails is reported to the log, and the game cannot learn it: nothing in the API
  gives a write's result after `npce_save_write` returns.
- **The replay's format** has no wheel, no movement apart from position, and no name for a controller.
- **`npce_key_name(0x12)`** is "Option" on every host, where Windows and Linux show Alt: a key's name by platform would
  be a host's.
- **`npce_track_read`** (1.0) gives the game the mix's state as it is now, from the audio thread: in a window it
  differs from run to run, against section 2's "the engine never hands the game anything from the render or audio
  threads". Headless it is the same every run, the mix running in order. Ruled (the maintainer, 2026-11-30): it stays
  as it is, with a clear warning (6.6) that a game using it in its logic gives up exact replay.
- **The engine's own file names as saves:** a save named with a leading dot, `log.txt` or a name ending `.new` is
  accepted, counted and listed for the rest of the run, but is not one the next run reads at start (those are the
  engine's own names), so the limit, the room and the list differ after a restart. Refusing such names in
  `npce_save_write` would be a patch.
- **Case:** on a file system that ignores case (macOS's and Windows' defaults), `A.sav` and `a.sav` are one file, but
  two saves in the run's table until the next start. The limit has counted them so since it was built.
- **No status read on the game thread** for a voice or a song (the card's `ad_stat`, `psg_mstat`, `psg_sstat`): it
  cannot be made the same on every run without changing sections 2 and 6.2, and the maintainer chose to add none
  (2026-11-30); a game counts a play's or a song's length in updates ([`system-card.md`](system-card.md) 4.3 and 4.7).
  `cd_pcmrd` (the music player's samples for a level) is not added until a game needs it.
- **Not approved at 1.2:** a pause for a sample voice. The console's ADPCM had none either.
- **The song player** ([`system-card.md`](system-card.md) section 8.1): the reset's divider and tempo, which the card
  took from its modes 3 to 5, are given by the game; the playing mask has no way back to the game's thread (6.5's queue
  runs one way); letting a game give its own pitches or tempos is a possible addition, not made.
