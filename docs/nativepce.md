# How the engine is built

![How a game and NativePCE fit together: the game calls the API and the engine calls the game; the engine's parts; the picture's layers and how each picture reaches the window through the renderer and the host; and sound's path from the music code and the music player to the device](architecture.svg)

## The source tree

- `include/npce`: the API. `npce.h` is the engine's whole contract with a game ([`api.md`](api.md)); `songs.h`,
  `font.h` and `canvas.h` are the three optional modules', each read only by a game that links that module.
- `src/engine`, the PC Engine's capabilities, written natively:
  - `loop.c`: the loop and the threads; the command line; the game's clock, pause and full screen.
  - `jobs.c`: the job pool.
  - `picture.c` and `picture.h`: the picture calls of `api.md` 3 and their objects (tile sets, maps, the palette, the
    layers, the sprite lists, the SuperGrafx's windows), and the screen's rows with the values each part of a row
    has, from the changes by line; `npce_sprites_events` and `npce_window_to_picture`.
  - `compose.c`: the picture as the renderer's passes and draws (below).
  - `draw.c`: the drawing pipeline's calls and objects (`api.md` 4: images, draw lists, the depth state, game shaders,
    meshes) and the overlays.
  - `shaders/`: the engine's own programs, one GLSL source each, with `common.glsl`'s bindings and helpers (`sharp()`)
    and `programs.h`. `src/render/shaders/build.sh` compiles them into each backend's form.
  - `sound.c`: the audio thread's mix: the PSG's voices, the sample voices and ADPCM, the music code's tick and queue,
    the band-limited step that takes every change to the device's rate.
  - `music.c` and `decoders.c`: the music player and its thread; dr_wav and dr_flac behind one interface.
  - `input.c`: every device as it is, and the replay. `files.c`: saves and the game's packaged files.
  - `ahead.c` and `undo.c`: run-ahead (`api.md` 1.1): the game's kept memory saved and put back, and what a step ahead did
    to the engine's objects undone.
  - `picture_shader.c`, `picture_shader.h` and `cathode.c`: the table of picture shaders and Cathode (`api.md` 5.1).
  - `pace.h`: which updates each picture shows, from when the display shows them. `net.c`: the local network.
  - `inspect.c`, `report.c`: the inspection, by key or update number (api.md 10), and errors in a game's use of the API.
- `src/render`: the renderer, `rr.h` (textures, the window's target and side targets, depth, stencil, blend states,
  instanced draws, programs, light targets in 16-bit float), knowing nothing of any console, on Metal (`metal/`), Vulkan
  (`vulkan/`), Direct3D 12 (`d3d12/`) and Direct3D 11 (`d3d11/`, chosen at the start by `rr_pick.c` where a Windows machine
  has no 12), and `none/`, which draws nothing. `shaders/build.sh` makes `rr_spv.h`, `rr_msl.h`, `rr_dxil.h` and
  `rr_hlsl.h` from the GLSL of the engine and of the picture shaders (`shaders/cathode/`).
- `src/host`: what each operating system supplies, through `host.h`: `macos`, `ios`, `windows`, `linux`, `android`,
  `null` (headless), with `posix` and `win32` for time, files and the network and `common` for the controllers' button maps
  (`pad_db_*.h`, written by `tools/npce-padmap` from SDL's controller database) and Sony's reports (`pad_sony.c`).
- `src/dsp`: the resampler.
- `src/modules`: `songs.c`, `font.c`, `canvas.c`, the modules converted from the System Card's record, each calling only
  `npce/npce.h`.
- `third_party/`: dr_wav and dr_flac, unmodified, their commit and hashes in its README.
- `cmake/NpceGame.cmake`: `npce_game()`, which a game's build calls. `tools/`: the build, shader, icon and controller
  tools and the integration kit's two (the README's table), with `npcekit.py`, which reads the two guides' tables for
  `npce-find-hardware` and `tests/kit`, so the tool and the guides cannot disagree.
- `cards/`: the System Card records and their tools ([`cards.md`](cards.md)). `examples/`: two small original games.
  `tests/`: every check ([`checks.md`](checks.md)).

`src/render`, `src/host`, `src/dsp`, `loop.c`, `jobs.c`, `files.c`, `input.c`, `inspect.c`, `report.c`, the build
macro and the build, shader and icon tools were copied from nativeshvc (at its commit `c024932`) and renamed, and are
owned here. What nativeshvc gained since, up to its commit `3398078` (API 6.41.3), was brought across at 1.3, and Cathode's
from `9f26b1e` (6.41.4) at 1.3.1 (the plan, stage 18), fitted to this picture where it touches one. Nothing of the PC Engine is written in the renderer or the hosts. The renderer has no programs of its own;
its picture shaders' passes are run by the engine; nativeshvc's SNES picture programs were not brought, and what remained of its SNES picture in the renderer (a picture
target kept between frames for an interlaced picture, the frame, extra and texture targets, mipmaps, arrays and the
programs that served them) was taken out after stage 16's audit. The renderer's three array bindings (8 to 10) stay in
every backend's layout and read nothing (`docs/audit.md`).

## Threads

The **system thread** (the process's main) owns the window and its events. The **game thread** calls the game: `update`
at its fixed rate in real time, as many as are due, and `draw` once for each picture the render thread asks for; a
machine too slow for the update rate catches up on at most 0.25 seconds of real time, and older time is dropped. The
**render thread** draws each finished picture and never holds up the game. The **audio thread** is the device's: it
mixes the voices and runs the game's music code at the game's rate. The **music player's thread** ("npce music")
decodes sound files. **Jobs** run on a pool the game thread starts and waits for. Headless, real time is not used: one
update, then one draw, each picture finished before the next update. Game state depends only on the updates run and
their input, so a replay gives the same state on every run and machine.

The game reaches the music code only through a one-way queue (`npce_music_send`, `npce_music_receive`); the music code
calls only `api.md` 6.3 to 6.5 and the song module, and any other call from it (one that would wait, allocate or read a
file, such as `npce_picture_read`, `npce_sample_load`, `npce_asset_open`) is reported, naming it. The queue is made
before `init`, so what `init` sends waits for the music code's first tick.

A report made on the audio thread (a misuse of a call there, or of the audio thread's calls anywhere) does not write
there: `report.c` formats its line with code of its own into a slot of a small queue that takes no lock, and another
thread prints it and, in a Debug build, ends the run: a report thread every 10 ms while the sound runs in a window;
headless, the game thread after each update's sound; and whatever is left when the sound stops. The line is the same
on every thread.

## A new platform

A new platform implements `host.h`, and `rr.h` if it needs a GPU API the engine does not have. Nothing else changes:
the engine's own C is the same on every platform, with no platform conditional in it, and a game has no platform code.
The game's files are the host's to give (`host_asset_file`: a folder on the desktops and iOS, the asset manager on
Android, read as stdio).

## What crosses to the GPU

Tile sets, maps, images and the palette are textures on the GPU. A write records only the texels, words or entries
that changed, and a picture sends only those. A change of a palette entry by line makes a new version of the palette,
a row of its texture: a version is kept as the changes that make it, and a row is made and sent only where it differs
from what the texture holds, so a picture whose changes by line are the last picture's sends none. `draw` sets the whole picture; nothing carries over between pictures but those objects and the
overlays. `compose.c` turns what `draw` set into a frame for the renderer: its passes and their draws, the words the
draws read, and their uniforms. The CPU works nothing out per pixel: it places geometry, finds the strips and writes
the words the draws read. The one thing worked out from texels on the CPU is `npce_sprites_events`, a status a game
asks for.

## How a picture is composed, in one pass

A picture is one pass into the window: a multisampled target with depth and stencil at the window's size, resolved
into its drawable, with the overlays in the same pass. Everything is drawn at the window's resolution, with one
exception (1.3): a picture whose layers and sprites all stand on whole dots, with no list, image or see-through edge,
is drawn at its own size, one sample a pixel, and enlarged once by the same `sharp()`, which gives the same picture for
less (`straight.vert`, `straight.frag`). The frame's units are the screen's lines down and quarters of a `NPCE_PIXEL_256` pixel
across (`_256` 4 units, `_341` 3, `_512` 2: `picture.h` `ENG_UNITS`), so lines of every pixel width lie in one frame
side by side, shown at the screen's shape.

- **The layer** is an instance for each tile of the map the picture shows, placed by the scroll, its map entry and its
  tile's class read by the vertex stage from the map's and the tile set's textures: one draw for the solid tiles, one
  for the mixed, none for the blank.
- **Sprites** are an instance for each piece: a whole sprite or, where the line limit cuts it, the rows that keep the
  same columns. The first sprite in the list to show a pixel keeps it, by a stencil bit each sprite sets where it is
  drawn.
- **Priority** is depth: a sprite in front of the layer nearest, then the layer, a sprite behind it, the backdrop. So
  a sprite behind shows where the layer's texel is 0, and an earlier sprite behind the layer hides a later one in front,
  the layer showing (V-15).
- **The backdrop and the border** are rectangles of palette entries 0 and 256, over each line's picture and beside it.
- **Changes by line** are strips: the rows (and, where a change comes within a line, the columns) where a capability's
  values are the same are drawn together with those values. Each capability finds its own strips, so the sprites are
  not cut where only the layer's scroll changes. A pixel at a strip's edge takes, for the part the strip covers, only
  texels the strip shows. A strip's rectangle is not a draw of its own: its values (the rectangle, the scroll, the
  palette's version, grey) are a record in the frame's words, and each capability draws all its records together, one
  draw for each pass, sprite tile set and region's stencil, each instance finding its record (a binary search over the
  records' first instances for tiles; a record's pieces after another's for sprites). The strips are cut exactly as
  before, so each pixel is the same; strips never overlap, so only each strip's own order of draws, which is kept, can
  decide a sample (after stage 16: Glowjar's 928 draws a picture became about 14, the heavy scene's 2,646 13).
- **Grey** (C-8, the engine's provisional rule) is applied where each colour is written, by the strip's or row's value:
  the brightness 0.299 red + 0.587 green + 0.114 blue of the colour as shown. The overlays stay in colour.
- **The SuperGrafx's second set** is layer 1 and sprite set 1, with everything set 0 has. In the plain order,
  `NPCE_ORDER_FIRST_FRONT`, set 1 is a band of depth behind set 0's, so a PC Engine picture draws as before. The other
  two orders cannot be drawn by depth: each makes a cycle of what is in front of what. A picture using one is drawn by
  stencil: each set first into depth and stencil only, recording what wins in it, then each set's layer and sprites in
  colour where its set wins under the region's order (`RR_STENCIL_EQUAL_SET`, `rr.h`). Cost: a SuperGrafx picture in the
  plain order has set 1's draws and one stencil-only rectangle more; with another order, each set's layer and sprites
  are drawn twice and up to five stencil-only rectangles more. Still one pass.
- **Windows and regions** are rectangles. The windows' edges cut each strip into its regions, and each draw is kept to
  the regions where its set shows.
- **Texels stay sharp at any window size** (`sharp()` in `src/engine/shaders/common.glsl`): a pixel inside a texel takes
  that texel's colour whole, and only a pixel an edge between texels falls in mixes the texels by how much of it each
  covers, so every edge is about one window pixel wide, at any size, shape or non-integer scale. Geometric edges are
  smoothed by the pixel's samples: 4 where the GPU has them for the window's format, else fewer (1.3; 8 before).

### The drawing pipeline's place

An image or a draw list takes the place of layer 0 or layer 1 (`npce_layer_set`), and is drawn as native geometry in
the picture's pass:

| Piece | In the picture |
|---|---|
| An image in a layer's place | A quad over each rectangle of the layer's strips, drawn as the layer's tiles are (the same depth, the same draw state in each of the three SuperGrafx orders), its texels placed by the strip's scroll as a map's, the image's size over the picture's a pixel |
| A draw list, order `NPCE_ORDER_FIRST_FRONT` (every PC Engine picture) | In the pass, its z mapped into a slice of a sixteenth between its set's sprite in front and sprite behind (set 0: 0.4376 to 0.5, between 0.25 and 0.75; set 1: 0.8126 to 0.875, between 0.8 and 0.9), so a sprite in front covers it, a sprite behind shows only through its see-through, and set 1 stays behind set 0. Drawn once for all its strips, kept to them by stencil bit `SB_GROUP` (32), set over the strips' rectangles and cleared after; the sprites' bit and the orders' bits are untouched |
| A draw list in a picture with another order anywhere | Drawn first into a side target, then placed as a quad over each rectangle of its strips at its layer's depth: to the order's stencil steps (each set's winner recorded with depth, then each set's colour drawn with depth off) it is what a layer's texels are. In the pass it could not be: the colour step draws with depth off and the depth then holds the other set's band, so the list's own depths would be lost |
| A list with fewer samples than the picture's, or a depth of its own | The same: a side target at its samples (with 32-bit float depth for its own), placed at its layer's depth |
| Windows and regions, a layer off by line, each line's width, pixel width and border | Each list or image draw is kept to its layer's strips, which are cut by the regions where its set is hidden and by each line's own picture, as a layer's tiles are |
| A change of the palette by line across a list | Read by row in the list's draws (a table of each row's palette versions by the unit each starts at), so the list is not split |
| Pixel widths and the border | A list's `width` x `height` pixels lie over the picture as `npce_screen_set` gives it: the screen's `width` pixels of its `pixel_width` from `border_left`, and its lines from `border_top`, in the frame's units; a line of another width, border or picture width only cuts it. `npce_pixel()` gives the list's own pixel whatever these are |
| Overlays | A quad each in the window's pixels, after the picture, in the same pass, blended (the one blended drawing) |

What each costs, in passes and draws:

| Piece | Cost |
|---|---|
| An image in a layer's place | One draw of one quad for each rectangle of its strips (one, in a picture with no change by line or region); its texture sent once, when written |
| A draw list in the pass | One draw for each call that drew into it (`npce_draw_tris`, `_lines`, `_image`, `_mesh`) and two stencil-only draws of its strips' rectangles; its vertices put in the frame's words once a picture (28 bytes a vertex) |
| A list drawn apart (fewer samples, its own depth, or another order) | One window-sized pass more, at its samples, with a draw for each of its calls; then one quad for each rectangle of its strips in the picture's pass (two in a picture with another order: its winner, then its colour). At most 4 such lists a picture (1.3; 8 before); the rest are drawn in the pass and the engine says so once |
| An instanced mesh | One instanced draw for each `npce_draw_mesh`: 16 bytes an instance and 80 for the view in the frame's words; the mesh's vertices sent only when written |
| A game's shader | No pass or draw more: it is the fragment stage of the list's own draws, one pipeline for each shader and state |
| An overlay | One draw each |

The programs are `image`, `list`, `lines`, `list_mesh` (projected on the GPU, cut by clip distances) with
`list_fs.glsl`, `placed` and `overlay`, brought across from nativeshvc's and fitted to this picture. A game's shader, in
the engine's one shading language, takes the place of `list_fs.glsl`'s fragment stage; `tools/npce-shaders` compiles it
for every backend at build time (`npce_game`'s `SHADERS`). The engine's readings where `api.md` 4 is silent are in
[`api.md`](api.md) section 13.

### Through a picture shader

With Cathode on (`api.md` 5.1) the same draws go elsewhere: `compose.c` gives the scene by its dots, or on the tube's raster
where something lies between them, and says of it what the shader asks (`eng_scene_between`, `eng_scene_stretches`,
`eng_scene_size`, `eng_scene_picture`, `eng_scene_behind`, `eng_scene_finer`, `eng_scene_over`). `cathode.c` then makes its passes with
`eng_shader_pass`, each into a light target whose size comes from the dots or the raster, and only the last into the
window. What this console needed beyond nativeshvc's: its lines have three pixel widths and may change from line to line,
so `eng_scene_across` gives the passes a table of each line's own dots, and `cathode.glsl`'s `dot_by` finds a neighbouring
line's dot by its place across the screen.

### From a window pixel to the picture's pixel

`npce_window_to_picture` goes from a window pixel to the screen (`rr_view`: the screen at its shape, centred, bars
where the window's shape differs), then to the line (the screen's rows, the border above included) and along the line
by the values its part of the line has (pixel width, left border, width: those change by line and inside a line).
`picture.c`'s `eng_picture_place` goes back, for a replay's places in the picture's pixels: the line's middle, and the
middle of the units the pixel covers in the first part of its line that shows it; `input.c` puts that through the same
`rr_view` with the window size of that sample, which `npce_window_to_picture` then also uses. Both use the last picture
drawn, so within an update the one is the other's exact inverse whatever the window, its shape or the border. A place
the picture has no pixel at (past its line's width, in the border, before the first picture) puts the pointer not over
the window, or leaves the finger out, and says so once.

## The sound path

The PSG (the plan's decision D) is worked out at its voices' own counts with exact phase and given to the device at the
device's rate. Nothing in `sound.c` is a chip: no register, port, divider or clock runs.

- **Time.** One integer unit, 1 / (fs x 39,375,000) s for an output rate fs, in which the PSG's count (315/88 MHz, the
  clock its periods are counted in: only a unit, nothing ticks) and an output sample are both whole. A step lasts
  `period` counts; a noise value 64 x (31 - rate) counts (32 at rate 31); a tick 1 / hz s and a direct sample's value
  1 / rate s, kept as exact quotient and remainder. Nothing is rounded twice or accumulated: a change's time is exact
  to 5 x 10^-13 s at 48 kHz.
- **To the device's rate.** Each voice's output is a value held between changes, times a gain each side. Each change is
  put into the output through one band-limited step: a Kaiser-windowed sinc (32 taps, cut off centred at fs / 2, a
  transition of fs / 6, beta 8.1, at least 82 dB down), its step response a table of 257 phases a sample interpolated
  linearly. So sample n is the voices' exact output filtered and taken at n / fs; below 20 kHz nothing holds an alias
  above -82 dB at 48 kHz. A voice whose fundamental is past the stopband (7 fs / 12: period 3 or less at 48 kHz) gives
  its wave's mean, which is what that filter makes of it; its steps still count. No intermediate rate, and nothing of
  Beetle PCE's method (its two-phase steps into a 1.79 MHz buffer, its filters, its resampler).
- **Level.** Hudson's manual 2.3 (`hardware-rules.md` P-5): 10^(-A / 20), A = 1.5 (31 - level) + 3 (15 - balance) + 3
  (15 - the PSG's balance) dB, silent when any is 0 or (15 - level / 2) + (15 - balance) + (15 - the PSG's balance) >
  15. A voice at full swings 1/6 of full scale, so six at full do not clip; more are clipped at the output.
- **ADPCM** is decoded by the chip's rule (`hardware-rules.md` A-2): Dialogic's decoder (its application note
  00-1366-001, p. 5 to 7) in whole numbers, d = ss B2 + ss/2 B1 + ss/4 B0 + ss/8, each quotient truncated, negated by B3
  and added to the 12-bit value, which wraps (the MSM5205 has no overflow protection, OKI's 1987 data book p. 24); the
  step's index moved by -1, -1, -1, -1, +2, +4, +6, +8 and kept to 0-48; each play from 2,048 and index 0; the high four
  bits of a byte first. The output is the 10 bits the chip's converter takes, X >> 2. `adpcm_rate` n plays at
  `NPCE_ADPCM_BASE_MHZ` / (16 - n), 32,087.5 / (16 - n) Hz; `rate_mhz` gives any rate in its place.
- **A sample voice** is a value held between changes, as the PSG's direct samples are: each value starts at its exact
  time, one every 1 / rate s from the play's call (in the same integer unit, as a quotient and remainder), and enters
  the output through the same band-limited step. So it is brought to the device's rate exactly as the PSG is, and mixed
  with it.
- **The device** is opened at its own rate where the host can tell it (macOS, iOS, Android and Windows ask for it;
  Linux opens ALSA's default device at 48,000 Hz). Headless, `--sound` writes 16-bit stereo at 48,000 Hz. Cost, a
  release build on the Mac the engine was built on: 0.3% of a core for six voices around 1 kHz, 8.3% for the worst case (four voices at
  period 4, a change every step, and two noise voices at rate 31).

## The music player's thread and ring

- **Threads.** The game thread opens a track (the decoder reads its header: rate, channels and length) and asks for
  play, stop, pause, volume and fade. The music player's own thread owns the decoders while a track plays: it seeks,
  decodes and writes frames into a ring of 65,536 frames (1.37 s at 48 kHz) at the file's rate, two floats a frame, so a
  whole track is never in memory. The mix (the audio thread) only reads the ring and atomics: one writer moves the
  ring's head, one reader its tail, and neither waits for the other. A new play or a stop is handed over by generation
  number: the decoder stops writing the old stream and says so, the mix drops what is left of it and says so, and only
  then does the decoder write the new stream.
- **When the decoder falls behind,** the mix gives silence for each output sample whose frames are not there yet, and
  holds the music where it was: it goes on from the same frame when frames come, losing and repeating nothing, later by
  the silence. Silence while a play waits for the decoder to start it is counted apart. The decoder thread reports the
  shortfall on stderr when it next has frames, and the run's totals at its end whenever either is not 0. Headless, the
  game thread lets the decoder fill the ring before each piece of the mix, so a run repeats exactly; that wait is the
  game thread's, never the mix's.
- **A loop** is in the decoded stream itself: at the file's end the decoder goes on from a second decoder of the same
  file, moved to `loop_from` while the ring was full, so the frame after the file's last is `loop_from`.
- **The position** (`npce_track_read`): the mix counts the output samples it gave the play, n; the stream is at
  n x file rate / output rate frames, kept exactly as whole frames and a remainder; the frame reported is the file's
  frame of the last sample given (`from` on to the file's end, then `loop_from` on). Pause and a shortfall do not move
  it.
- **To the device's rate:** a file at the output's rate is given frame for frame. Any other is band-limited: a
  Kaiser-windowed sinc, its cut-off centred at half the lower of the two rates with a transition of a sixth of it, beta
  8.1 (at least 82 dB down: the PSG's filter), 32 taps at the lower rate (64 for a 96 kHz file to 48 kHz), from a table
  of 512 phases interpolated linearly, made on the game thread once a rate.
- **The decoders:** dr_wav and dr_flac (the plan's decision J: WAV and FLAC only). Each decodes to floats; one channel
  is played on both sides; files of more than two channels are refused, and so is any file that is not WAV or FLAC (an
  MP3 or an Ogg file: `npce_track_open` gives id 0). Both are lossless, and a seek is to the frame exactly. A track is a
  file of the game's package, opened through the host as stdio (`host_asset_file`; on Android `funopen` over the
  asset, which the test game's own file read has run in the emulator, a track has not).

## Where checks live

`tests/` holds every check and the reference's harness; `src/` holds none of it. Beetle PCE is only run, by the
oracle, and nothing of it is in the engine. A check that finds the engine wrong is fixed in the engine for every game,
never by a change for one game. How to run each: [`checks.md`](checks.md).

## The preservation standard

The System Card records under `cards/` are the evidence for what each of the card's entries did: assembly that
reassembles to the card's image byte for byte, and C that does exactly what that assembly does, each routine headed by
its place in the card's ROM ([`cards.md`](cards.md)). They are not the shape of anything native. A module converted
from a card's shared code is held to the record's own C, run as it is, and takes no byte of a card's image: its data is
the game's. A converted game is built from its own decompiled C on the engine, the same way: the decompilation is the
record, and the native game is made from it.
