# NativePCE - a true native PC Engine / TurboGrafx-16

NativePCE is a native engine for decompiled PC Engine games. It provides what the PC Engine provided, natively, with
zero emulation. A game uses it once its C is converted to native code calling NativePCE's API. Games that are not
converted can still be played from their original card or disc in any emulator.

It is the PC Engine counterpart of [nativeshvc](https://github.com/jeff-strutb/nativeshvc), which does the same for
the Super Nintendo: a game writes against one API and builds for every platform the engine supports.

**Maintainer:** Jeffrey Wilbur, Strut B, LLC\
**Contact:** [retro@strutb.com](mailto:retro@strutb.com)\
**Licence:** AGPL-3.0 for the engine, its tools, documents and examples. Under `cards/` I claim no ownership of
the reconstructed System Cards, and what is mine there is CC0 1.0: see [cards/NOTICE](cards/NOTICE).

## Where it stands (2026-11-30)

**The engine is partly built.** Its API is written, and the picture of one layer and one sprite set (stage 3), its
changes by line (stage 4), the SuperGrafx's second set, windows and orders (stage 5), the PSG with the music code
(stage 6), ADPCM, the sample voices and the music player (stage 7), and input and saves (stage 8) are built, and
the hosts and backends have been built and run where this Mac and two test machines allow (stage 9: What has been run),
and `api.md` section 4 (images, draw lists, game shaders, meshes) with the overlays of section 5 (stage 17). What is
here is stages 0 to 10, 12, 15 and 17 of the plan, and API 1.2:

- **The plan,** approved: [docs/native-engine-plan.md](docs/native-engine-plan.md). It says what is settled, what is
  open, and what each stage is done by.
- **The layers that know nothing of any console,** copied from nativeshvc at `c024932` and renamed: the renderer
  (`src/render`: Metal, Vulkan, Direct3D 12), the hosts (`src/host`: macOS, iOS, Windows, Linux, Android, headless),
  the loop, jobs, files and input (`src/engine`), the resampler (`src/dsp`) and the build tools. Nothing of the
  PC Engine is written on them. The renderer keeps only its own three programs; nativeshvc's SNES picture programs
  were not brought.
- **The hardware's rules and the API (stage 1), for review:** [docs/hardware-rules.md](docs/hardware-rules.md), every
  rule of the hardware in scope with its source, some marked OPEN where the sources disagree;
  [docs/api.md](docs/api.md), version 1.2, which maps every rule to a call or retires it;
  [docs/contract.md](docs/contract.md); and the header, [include/npce/npce.h](include/npce/npce.h), which declares all
  of 1.2 (1.0; the room left and the list of saves, API 1.1; and what writing the examples found, API 1.2: both below).
- **The picture (stage 3):** `src/engine/picture.c` (the calls of `api.md` 3.1 to 3.4 and their
  objects) and `src/engine/compose.c` (the picture as the renderer's draws), with the engine's programs in
  `src/engine/shaders` (GLSL, compiled for every backend by `src/render/shaders/build.sh`). Tile sets, maps and the
  palette are textures on the GPU and only changes cross; the layer is an instance a tile, sprites an instance a piece,
  priority is depth, the first sprite to show a pixel keeps it by a stencil bit, the backdrop and border are rectangles
  of their palette entries. Everything is drawn at the window's resolution; nothing makes a picture of the console's
  size. Not built: grey (no settled rule, C-8). A colour's 3-bit step is shown at n x 255 / 7 (the engine's own rule, open for the
  maintainer: the console's levels are unsourced, C-1).
- **Changes by line (stage 4):** `npce_line`, `npce_line_from` and `npce_lines` for every field of `api.md` 3.6 that
  the one layer and sprite set have: the layer's scroll (with V-5's value + 1), enable, planes and fractions; the
  sprites shown; each line's width, pixel width, left border and blank; and palette entries, from a line or from a
  column of one. They become strips: each capability's rows (and columns) of equal values are drawn together with those
  values, in the same one pass at the window's resolution, a palette change being a version of the palette, a row of
  its texture. The frame's unit across is a quarter of a `NPCE_PIXEL_256` pixel, so lines of every pixel width lie in
  one frame (`picture.h` `ENG_UNITS`). A pixel at a strip's edge takes, for the part the strip covers, only texels the
  strip shows. Grey by line is reported, not drawn (C-8 has no rule).
- **The SuperGrafx (stage 5):** layer 1 and sprite set 1, with all set 0 has, `npce_windows_set`, and the windows'
  edges and regions by line. The windows' edges cut each strip into its regions, and each draw is kept to the regions
  where its set shows. The order `NPCE_ORDER_FIRST_FRONT` is depth, set 1 behind set 0, so a PC Engine picture draws as
  before; the other two orders, which no depth a draw holds can give, are drawn by the stencil: each set first into
  depth and stencil to record what wins in it, then each set's colour where it wins under the region's order (`api.md`
  section 3's table). One pass. The renderer's stencil mode for them runs on Metal, Vulkan and Direct3D 12 (stage 9).
- **The PSG and the music code (stage 6):** `src/engine/sound.c`. The game's music code runs on the audio thread at
  the rate the game names, takes the game's messages from a one-way queue, and plays the PSG's voices: the 32-step
  wave, the period, the level and the two balances, direct mode and `npce_psg_play`, noise, modulation,
  `npce_psg_read`, mute and the voice limit. Each voice is worked out at its own counts with exact phase and band-limited
  straight to the device's own rate (decision D; Sound, below).
- **ADPCM, the sample voices and the music player (stage 7):** `src/engine/sound.c` (`api.md` 6.4: ADPCM decoded by the
  chip's rule, 16-bit and step samples, the sixteen rates and any rate, the three ends, stop, volume, fade, the reads and
  the limits) and `src/engine/music.c` with `decoders.c` (6.6: WAV and FLAC from the game's package, and nothing else,
  decoded on a thread of their own and streamed through a bounded buffer to the mix, which never waits on it). The two
  decoders are in `third_party/` (Sound, below; NOTICE).
- **Input and saves (stage 8):** `src/engine/input.c` and `src/engine/files.c` (`api.md` 7, 8 and 10's replay), checked
  against this API and the PC Engine's devices. Every device as the device has it (keys, eight controllers with 16
  buttons, both sticks and both triggers each, the pointer with its movement, buttons and wheel, ten fingers), which a
  game maps to its pad, six-button pad, multitap or mouse: none of them needs anything of its own in the engine. The
  replay (`--input`) gives the pointer's movement and a controller's connections, and typed text is sampled with the
  update, so all of it replays. `npce_window_to_picture` gives the picture's own pixel, each line in its own pixels.
  Saves: the size limit (`npce_save_limit_set`, the console's 2,048 or a Memory Base 128's 131,072), counting the save
  folder's files, and a write that is whole or not made. Assets as before. What was built, what differed and what is
  left for the maintainer: Input and saves, below.
- **The modules (stage 10):** three optional libraries converted from the System Card's record, each a game links only
  if it used that code, each using only `npce/npce.h` and taking its data from the game, so no part of the engine or a
  module needs a card image (the maintainer, 2026-11-30): `npce_songs`, the PSG song player (the game gives its songs
  and instruments; pitch and tempo are computed); `npce_font` (a font the game supplies, in the module's own format);
  `npce_canvas` (the card's drawing on a bitmap of the module's own). Each is held to the card's own C, run as it is
  (Checks, the modules). For converting a game: The modules, below.
- **The drawing pipeline (stage 17):** `src/engine/draw.c` (the calls of `api.md` 4 and `npce_overlay_set`, and their
  objects) and `compose.c` (where they go in the picture), with the programs `image`, `list`, `lines`, `list_mesh`,
  `placed` and `overlay` in `src/engine/shaders`, brought across from nativeshvc's (where they lived in the files that
  draw the SNES's picture, which were not copied at stage 0) and fitted to this engine's picture: an image or a draw list
  takes a layer's place, for layer 0 and layer 1. A list is the game's own triangles, lines and instanced meshes drawn as
  native geometry at the window's resolution, in the picture's one pass, its depths in a slice between its set's sprites
  in front and behind; it is kept to its layer's strips, so the windows' regions, a layer turned off by line and each
  line's own width and border apply to it, and it reads the palette as each row has it. With fewer samples than the
  picture's, a depth of its own, or in a SuperGrafx picture with another order than the plain one, it is drawn first into
  a window-sized target of its own and placed where its layer is (one pass more, only on those pictures). Game shaders
  in the engine's one shading language are compiled by `tools/npce-shaders` for Metal, Vulkan and Direct3D 12 from one
  source, and `npce_game()`'s `SHADERS` folder is compiled at build time. The whole design, its costs and the readings
  chosen where the API is silent: The drawing pipeline, below. Checked on Metal, Vulkan (MoltenVK, AMD on Windows, lavapipe
  on Linux) and Direct3D 12 (Checks; What has been run). Overlays are blended, as nativeshvc's (the maintainer).
- **The examples (stage 15):** two small original games, [examples/glowjar](examples/glowjar) and
  [examples/driftwood](examples/driftwood), that use the API together as a game does, built for every platform and run
  on three machines (The examples, below, with what they found).
- **The integration kit (stage 12):** [docs/conversion-guide.md](docs/conversion-guide.md),
  [docs/system-card.md](docs/system-card.md) (why there is no System Card, and every one of its 119 entries and
  commands with what replaces it), `tools/npce-find-hardware` and `tools/npce-check`, held to the record and the
  engine by `tests/kit/kit.py` (Checks).
- **The oracle and the first scenes (stage 2):** `tests/oracle` runs a HuCard test ROM on Beetle PCE, which you
  build from source; `tests/scenes/scenes.py` makes each scene as a test ROM and as a scene file of the engine's own
  calls; `tests/scenes/compare.py` compares two captures byte for byte, or in 9-bit colour (see Checks).
- **The System Card 3.0 decompilation,** brought here from
  [rondoofblood](https://github.com/jeff-strutb/rondoofblood) with its history: [cards/super-3.0-j](cards/super-3.0-j).

## What it will provide

In scope for the first complete engine: HuCard, CD-ROM² and Super CD-ROM², Arcade Card, SuperGrafx, and the
6-button pad, multitap, mouse and Memory Base 128.

- **A loop, threads and jobs,** as nativeshvc has them.
- **The picture, drawn natively on the GPU** at the window's own resolution: tiles, maps, the background, sprites
  with their priority and line limit, the palette, the PC Engine's three picture widths, changes by line, and
  SuperGrafx's second background and sprite set with its windows. Nothing renders a console-sized picture.
- **Sound.** The six wavetable channels, noise, modulation, balance and sample playback, with the game's music
  code on the audio thread.
- **Music from sound files.** A game brings its music as files, such as its CD audio ripped to FLAC, and the
  engine plays them. No disc is read: a game's data is its packaged assets. ADPCM voice samples play as voices.
- **Input, saves, game data, a drawing pipeline with game shaders, profiling and inspection,** as nativeshvc has
  them.

The PC Engine's limits are settings a game chooses. By default there are none.

## Using it

Read [docs/api.md](docs/api.md) for the contract and [docs/conversion-guide.md](docs/conversion-guide.md) to bring a
game to the engine. A game written for a System Card also needs [docs/system-card.md](docs/system-card.md): why
NativePCE has no System Card, every one of the card's 119 entries and commands with what replaces it, and each area of a
card game (reading data, CD audio, ADPCM, backup memory, the pad, video set-up, the PSG player, text, the canvas, math,
the boot and interrupts) converted before and after.

Two small original games show the whole API used together, the way a game uses it, each built for every platform with
one command and each with a README that maps every piece of it to `docs/api.md`:

- [examples/glowjar](examples/glowjar): in the manner of a HuCard. A scrolling lane and its map written as the camera
  moves; sprites of four sizes with flips and priority; a picture 336 pixels wide at the middle pixel width; a split
  status bar, a raster sky, a mirrored pond and palette changes by line; the SuperGrafx's second layer, second sprite
  set, a window and regions; the line limit; the PSG through its own music code; keys, controllers, the mouse and touch;
  full screen, a pause, a save.
- [examples/driftwood](examples/driftwood): in the manner of a CD-ROM game. Music from a FLAC file with a loop that joins;
  ADPCM narration timed by the game from its length and rate; a looping wave faded; a tune through `npce_songs`; four
  named saves under the console's 2 KB with the room left and the list; text from its own font through `npce_font`;
  pictures drawn with `npce_canvas`; every file opened with `npce_asset_open`.

They are not conversions: there is no worked example of a whole converted game here until one is converted (the plan,
stage 15).

| Tool | What it does |
|---|---|
| `tools/npce-find-hardware` | Lists what a game's C must change: each hardware touch with its row of the conversion guide's table, each System Card call with its row of the System Card guide |
| `tools/npce-build PLATFORM GAME_DIR` | Builds and packages a game |
| `tools/npce-shaders SRC OUT [RENDER]` | Compiles a game's shaders for every backend (`npce_game` runs it) |
| `tools/npce-icons IMAGE OUT PLATFORM` | Makes a platform's icon from one square PNG (`npce_game` runs it for `ICON`) |
| `tools/npce-check` | Holds a converted game's sound to its original's by voice events: turns a recording of the PSG's register writes into voice events, compares two recordings tick by tick, and plays one through the engine (the conversion guide, section 8) |

```bash
tools/npce-find-hardware path/to/game/src
```

```bash
tools/npce-build macos path/to/game
```

## No emulation, and no BIOS

No bus, memory mapper, emulated processor, chip model, interrupt or console clock. The engine follows the PC
Engine's rules for how things look and sound, because those rules are the console's output.

A CD game reached the machine through a System Card. NativePCE keeps no card's interface: a BIOS re-implemented
behind its old entry points is an emulator's technique, and its calls name sectors, tracks and banks. A converted
game calls the engine's own capabilities, as a converted SNES game stopped writing registers. Only the cards' real
shared code, such as Hudson's PSG music player and the font, is converted, as optional modules a game links if it
used them. Why, and what replaces each of the card's entries: [docs/system-card.md](docs/system-card.md).

Beetle PCE is the reference for the console's rules. It is not cycle exact, so it is a witness and not the truth,
and nothing of it enters the engine (the plan, stage 2).

## The System Cards

The cards are kept as records, to the standard of the game decompilations they come from: assembly that
reassembles to the card's image byte for byte, and C that does exactly what the assembly does. System Card 3.0
(Japan) is complete. The others follow: CD-ROM² System 1.0, 2.0 and 2.1, the USA Super System Card 3.0 and the
Arcade Card.

<!-- card-progress:start -->
### System Card

![Progress by ROM bank](cards/super-3.0-j/docs/progress.svg)

**M1 100.0%, M2 100.0%** of 31,965 B of distinct code found by the card's static code map (every copy counted once). Generated by `cards/tools/cardmap.py --progress`.

![Every routine of the card by ROM bank, coloured by status](cards/super-3.0-j/docs/progress-map.svg)

Every box is one routine, sized by its code bytes and grouped by ROM bank: dark blue M2, light blue M1 only, amber assembly filed but C not finished, grey not filed yet. Hover a box for its name and place.
<!-- card-progress:end -->

You supply the card image; none ships. It is needed only to check the card's record (its image gate) and to hold a
module to the record's own C (Checks, the modules): the engine and its modules never read one, and build and pass their
own checks without it. Place it in `references/`, which is not tracked:

```
references/[BIOS] Super CD-ROM System (Japan) (En) (v3.0).pce
    SHA-1  79f5ff55dd10187c7fd7b8daab0b3ffbd1f56a2c     262,144 bytes
```

`./setup.sh` fetches and builds the pinned assembler inside the repo. [cards/super-3.0-j/README.md](cards/super-3.0-j/README.md)
has the card's standard, what is known of it, and its tools: `cards/tools/image.py` rebuilds the image and must give
0 differing bytes, and `cards/tools/cardmap.py` finds the card's code from the image alone.

## Layout

    src/render, src/host     the renderer and the hosts, copied from nativeshvc
    src/engine, src/dsp      the loop, jobs, files, input, the picture and its programs, the drawing pipeline (draw.c),
                             the sound, the music player and its decoders; the resampler
    third_party/             the two sound-file decoders (WAV, FLAC), unmodified, the commit and hashes in its README
    src/modules              the optional modules converted from the card's shared code (songs, font, canvas)
    include/npce             the API's header, 1.2, and one header for each module
    tests/                   the checks: link (the loop runs), oracle (a test ROM on Beetle PCE), scenes, look,
                             music (the sample voices, ADPCM and the music player), feature (input and saves),
                             modules (the song player, the font and the canvas, against the card's own C),
                             kit (the guides against the record and the headers, their examples, the two tools),
                             draw (the drawing pipeline: nativeshvc's own checks of it, and its place in this picture)
    examples/                two small original games that use the whole API (stage 15): glowjar, driftwood
    cards/                   the System Card records, one folder per card, and their tools
    docs/                    the plan, the hardware's rules, the API and its contract, the conversion guide and the
                             System Card guide
    tools/                   npce-build, npce-shaders, npce-icons, npce-padmap, npce-find-hardware, npce-check, and
                             npcekit.py, which reads the two guides' tables for them and for tests/kit
    references/              your card images (not tracked)

## Sound

The PSG (decision D, the plan's section 10) is worked out at its voices' own counts with exact phase and given to the
device at the device's rate:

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
- **Level.** Hudson's manual 2.3 (P-5): 10^(-A / 20), A = 1.5 (31 - level) + 3 (15 - balance) + 3 (15 - the PSG's
  balance) dB, silent when any is 0 or (15 - level / 2) + (15 - balance) + (15 - the PSG's balance) > 15. A voice at
  full swings 1/6 of full scale, so six at full do not clip; more are clipped at the output.
- **The device.** Opened at the device's own rate where the host can tell it (macOS: read from the output unit, run;
  iOS, Android, Windows: written, not built here); ALSA's default device at 48,000 Hz. Headless, `--sound` writes
  16-bit stereo at 48,000 Hz. Cost, a release build on this Mac: 0.3% of a core for six voices around 1 kHz, 8.3% for
  the worst case (four voices at period 4, a change every step, and two noise voices at rate 31).
- **The audio thread.** The music code may call `api.md` 6.3 to 6.5 only; any other call from it (one that would wait,
  allocate or read a file, such as `npce_picture_read`, `npce_sample_load`, `npce_asset_open`) is reported, naming it.

**Provisional readings,** where the documents are silent, for the maintainer: a period changed while a step plays
takes effect from the next step (no primary source covers reload, `hardware-rules.md` P-2); a voice turned on, or given
its wave, starts its current step afresh at its period then, and one turned off keeps its step; leaving direct mode
starts the wave at its first step (P-3); the output is centred, a step s being (s - 15.5) / 15.5 (P-7 OPEN); noise is a
17-bit shift register, x^17 + x^14 + 1, seeded 1 (P-8's register UNSOURCED), a rate changed while on from its next
value, and only in `NPCE_PSG_WAVE` mode; a direct value or a play replaces a play, and a play's last value holds;
`npce_psg_read`'s output is 0 for a voice that is off; a `NPCE_SAMPLE_PCM16` sample given to `npce_psg_play` is played
at its 16 bits, -32,768 to 32,767 as the voice's full swing (`api.md` 6.3 says "a sample of steps"); a decibel in P-5 is
10^(-1/20) (Hudson's "about 1.5 dB": Beetle PCE takes 2^(-1/4), 0.15 dB apart at 45 dB); with no limit set the engine
holds 256 voices, and a voice past them is reported; modulation needs voice 1 in `NPCE_PSG_WAVE` mode (Hudson: both on),
and held, bends voice 0 by voice 1's first step (Hudson: "using channel 2's sample 0").

### Sample voices and ADPCM (stage 7)

- **ADPCM** is decoded by the chip's rule (`hardware-rules.md` A-2): Dialogic's decoder (its application note
  00-1366-001, p. 5 to 7) in whole numbers, d = ss B2 + ss/2 B1 + ss/4 B0 + ss/8, each quotient truncated, negated by B3
  and added to the 12-bit value, which wraps (the MSM5205 has no overflow protection, OKI's 1987 data book p. 24); the
  step's index moved by -1, -1, -1, -1, +2, +4, +6, +8 and kept to 0-48; each play from 2,048 and index 0; the high four
  bits of a byte first. The output is the 10 bits the chip's converter takes, X >> 2.
- **A sample voice** is a value held between changes, as the PSG's direct samples are: each value starts at its exact
  time, one every 1 / rate s from the play's call (the code's time in the same integer unit, as a quotient and
  remainder), and enters the output through stage 6's band-limited step. So it is brought to the device's rate exactly
  as the PSG is, and mixed with it.
- **The rate:** `adpcm_rate` n plays at 32,087.5 / (16 - n) Hz (provisional, below); `rate_mhz` any rate in its place.

### The music player (stage 7)

- **Threads.** The game thread opens a track (the decoder reads its header: rate, channels and length) and asks for play, stop, pause, volume and fade. A thread of the engine's own
  ("npce music") owns the decoders while a track plays: it seeks, decodes and writes frames into a ring of 65,536 frames
  (1.37 s at 48 kHz) at the file's rate, two floats a frame, so a whole track is never in memory. The mix (the audio
  thread) only reads the ring and atomics: one writer moves the ring's head, one reader its tail, and neither waits for
  the other. A new play or a stop is handed over by generation number: the decoder stops writing the old stream and says
  so, the mix drops what is left of it and says so, and only then does the decoder write the new stream.
- **What is heard when the decoder falls behind:** silence for each output sample whose frames are not there yet, and
  the music held where it was: it goes on from the same frame when frames come, losing and repeating nothing, later by
  the silence. Silence while a play waits for the decoder to start it is counted apart. The decoder thread reports the
  shortfall on stderr when it next has frames, and the run's totals at its end whenever either is not 0. Headless, the
  game thread lets the decoder fill the ring before each piece of the mix, so a run repeats exactly; that wait is the
  game thread's, never the mix's.
- **A loop** is in the decoded stream itself: at the file's end the decoder goes on from a second decoder of the same
  file, moved to `loop_from` while the ring was full, so the frame after the file's last is `loop_from`.
- **The position** (`npce_track_read`): the mix counts the output samples it gave the play, n; the stream is at
  n x file rate / output rate frames, kept exactly as whole frames and a remainder; the frame reported is the file's
  frame of the last sample given (`from` on to the file's end, then `loop_from` on). Pause and a shortfall do not move it.
- **To the device's rate:** a file at the output's rate is given frame for frame. Any other is band-limited: a
  Kaiser-windowed sinc, its cut-off centred at half the lower of the two rates with a transition of a sixth of it, beta
  8.1 (at least 82 dB down: stage 6's filter), 32 taps at the lower rate (64 for a 96 kHz file to 48 kHz), from a table
  of 512 phases interpolated linearly, made on the game thread once a rate.
- **The decoders:** dr_wav and dr_flac (decision J: WAV and FLAC only, the maintainer, 2026-11-29; `third_party/README.md`
  gives the commit and SHA-256). Each decodes to floats; one channel is played on both sides; files of more than two
  channels are refused, and so is any file that is not WAV or FLAC (an MP3 or an Ogg file: `npce_track_open` gives id 0).
  Both are lossless, and a seek is to the frame exactly. A track is a file of the game's package (`files.c` opens it through stdio; on Android through `funopen` over the
  asset, written and not built).

**Provisional readings of stage 7,** where the documents are silent or OPEN, for the maintainer:
- A-2's arithmetic: Dialogic's quotients taken whole (truncated): its pseudocode divides whole numbers into a whole
  12-bit value; A-2's "step times (b2 + b1/2 + b0/4 + 1/8)" read so. Taken exactly and then rounded, codes would differ
  (17 x 1.875 is 31.875, against 17 + 8 + 4 + 2 = 31).
- A-3's base rate (OPEN): 32,087.5 Hz, the hardware's measured 1.5402 MHz / 48 ([AP-5205]).
- The output centred on half scale: (X / 4 - 512) / 512 of a voice's swing; a sample voice's full swing a PSG voice's,
  1/6 of full scale; its volume v / 255 of that each side (A-7's curve OPEN); a fade even in those units, a step each
  output sample; the music player's volume and fade the same, its full scale the output's.
- A play's first value is heard from the call; after its end or a stop the voice is silent (the last value is not held).
  A loop starts each pass from 2,048 and index 0, as the card's repeat restarted the play (A-5). A call at a tick sees
  the values begun strictly before that instant.
- The reads (A-4, UNSOURCED at register level): `left` counts the code being heard to the length's end; `half` is
  playing with under half the length left, as [MAC-PCE] and [HU-BIOS] word it (not Beetle PCE's 32,768 bytes); past the
  length with `NPCE_END_ON`, ended 1, left 0, half 1 while it plays on; a loop never ends; a stop does not set ended.
- `sample_bytes` counts every sample loaded (ADPCM, steps and 16-bit), as at stage 6; `npce.h` calls it "the
  console's ADPCM memory".
- The engine holds 256 sample voices, 64 tracks open and 32 track rates; past them a call is reported.
- A track's play clears a pause; a call in update u is heard from output sample (u - 1) x rate / update_hz (headless);
  pause, stop and a new play take effect at once, with no ramp; a closed track is freed once not in use.
- `npce_track_read` gives the frame of the last sample mixed, not counting the device's own latency after the mix.

## Input and saves (stage 8)

The engine reports every device as the device has it (`api.md` 7) and has nothing shaped like the console's pad word,
ports, select and clear lines, multitap count, mouse protocol, backup memory or card file system. A game maps the
devices to its own controls: its pad and six-button pad are a controller's buttons (twelve of the sixteen), its
multitap's five pads five of the eight controllers, its mouse the pointer's movement and buttons. The check plays five
twelve-button pads and eight controllers at once through the replay: none of it needed anything in the engine.

What `src/engine/input.c` and `files.c` (copied from nativeshvc at stage 0) were found to need, and now do:

- `npce_save_limit_set` was declared and not defined. The limit counts the save folder's files as they will be once
  every earlier write is done: read at start (all but names beginning with a dot, `log.txt` and half-written `.new`
  files, the carry-over's own exclusions), then kept by each write and delete. A write that would take the total past
  the limit is not made and a line says why ("b.sav not written: 49 bytes would make the saves 2049 bytes, past the
  limit of 2048"); a delete is never refused. Listing the folder is a host's (`host_dir_files`: POSIX and Windows; an
  app with its own host, `NPCE_HOST=none`, now supplies it too).
- A write is whole or not made: the writer checks every byte written and the close, and only then renames the new file
  over the old (in one step on POSIX); before, a write that failed part-way replaced a good save with a short one.
- The replay gives the pointer's movement, a controller's connections (`seq`), and lines as long as a whole state
  (8,192 bytes; it was 1,024, and the rest of a longer line was read as a line of its own).
- Typed text is sampled with the update, as the keys are, so it replays; replayed key presses type as live ones do.
- `npce_window_to_picture` gave the screen's pixel: over the border it said the picture, and the column was off by the
  left border and wrong on a line of another pixel width. It now gives the picture's pixel as the last picture drew it:
  the line, and the column in that line's own pixels from the picture's first (`api.md` 3.6's columns), 0 over the
  border and before any picture.

Readings where `api.md` is silent, for the maintainer:

- The replay's movement: on the update a line moves the pointer, `dx`, `dy` are the new position less the last line's;
  0 on the updates after, and 0 when the pointer was not over the window before. A movement past the window's edge
  (where the mouse moves on and the position stops) cannot be written in the file's format.
- The replay's `seq` counts a controller coming on in the file; its `id` is 0 and its style generic, and
  `npce_controller_name` and `_label` give "" for it (no device is there to name).
- Replayed keys going down in one update type in the order of their codes.
- `npce_save_write` returns 0 for a write accepted and -1 for one refused, the limit's included, as the code did before.
  `api.md` 8 and `npce.h` said a write past the limit "returns 0", the value of a write accepted; the maintainer kept -1
  (2026-11-30) and their wording now says so.

Not settled, for the maintainer (no API change made):

- A save's write is reported to the log when it fails, and the game cannot learn it: nothing in the API gives a write's
  result after `npce_save_write` returns.
- The replay's format has no wheel, no movement apart from position, and no name for a controller.
- `npce_key_name(0x12)` is "Option" on every host, where Windows and Linux show Alt: a key's name by platform would be a
  host's, on hosts not built here.
- `api.md` 7's `/* seq, id: 6.11 */` and 8's "the behaviour before 6.12" are nativeshvc's version numbers, not this
  API's.

## API 1.1: the room left and the list of saves

Stage 12's System Card guide found four of the card's entries with no native equivalent. The maintainer approved three
(2026-11-30) and, once the first was found unable to be made deterministic, chose to add only the two of saves
(2026-11-30, "Yes" to adding no status read):

- `npce_save_space()`, for `bm_free`: the bytes a new save may hold under `npce_save_limit_set`'s limit, 0 when the
  saves fill it, `UINT32_MAX` with none.
- `npce_save_list(index, name, max, size)`, for `bm_files`: how many saves there are, and the `index`-th's name and size,
  in the order of the names' bytes (unsigned, as `strcmp`), the same on every host and file system.

**The moment they describe**: the saves as they will be once every write and delete the game has called is done, a write
still being made off the game thread counted as made, a refused one not, a delete at once. That is the table the limit
already kept on the game thread (stage 8), so neither reads the folder or depends on the writer's progress: the same
answer at the same update on every run. A new run starts from the folder as it is. `files.c` keeps the table in name
order; no host's code changed (the folder is read at start by `host_dir_files`, as before), so the Windows, Linux, iOS
and Android builds take the change with the engine's own code.

**Not added: a voice's or a song's status on the game thread** (`ad_stat`, `psg_mstat`, `psg_sstat`). The voices and
the music code run on the device's clock and the game on its own, and the music code takes a message from the game at a
tick that depends on how far ahead the audio thread has run. So whether a clip is playing at update N is a matter of the
threads' timing, however the engine handed it back (a snapshot taken each update or a message back), and could not be
the same on every run (`api.md` 2). The designs that make it deterministic change existing behaviour: making sound only
as far as the updates have run (sound stops while paused or when the game runs slow, and every game gets a buffer of
latency), or running the music code on the game thread; both contradict `api.md` 2 and 6.2 and are not a minor release.
The maintainer chose neither: a game counts a play's or a song's length in updates itself (System Card guide, 4.3 and
4.7), which is exact for a play given its rate in thousandths of a hertz. The fourth entry, `cd_pcmrd` (the music
player's samples for a level), is not added until a game needs it.

Found, for the maintainer (no change made):

- `npce_track_read` (1.0) gives the game the mix's state as it is now, from the audio thread: in a window it differs from
  run to run, against `api.md` 2's "the engine never hands the game anything from the render or audio threads".
  Headless it is the same every run, the mix running in order.
- A save named with a leading dot, `log.txt` or a name ending `.new` is accepted, counted and listed for the rest of the
  run, but is not one the next run reads at start (those are the engine's own names), so the limit, the room and the list
  differ after a restart. Refusing such names in `npce_save_write` would be a patch.
- On a file system that ignores case (macOS's and Windows' defaults), `A.sav` and `a.sav` are one file, but two saves in
  the run's table until the next start. The limit has counted them so since stage 8.

Checked (`tests/feature/feature.py`, Checks): the room and the list at each step of the limit's table (2,048, 131,072
and none, from a folder holding a save and three files that are not saves), a refused write, a write again, a delete;
with two writes held on a FIFO at update 1 and still at update 30; in a new run from the folder; a limit set below the
saves already there (0); eight unusual names (a space, `%`, punctuation, brackets, an upper case first letter, UTF-8 and
127 bytes) in byte order, read back by name, the same list in three runs. Four faults planted each fail: the list in the
order written, the names' first bytes compared signed, the room wrapping past the limit, and the list read from the
folder as it is now. The new checks ran on macOS headless; the macOS app's own save checks (which do not call the two)
passed unchanged. With them, as at stage 12: `scenes.py --player` on Metal (56 COMPARE held), `--prove` and
`--prove-sound`, `music.py --prove`, `feature.py --prove` (17 plants), `modules.py --prove` and `kit.py --prove`. Not
run: Windows, Linux, iOS and Android; no host's code changed, but the two calls are built there only with the engine.

## API 1.2: what writing the examples found

Writing the two examples (stage 15) found where the API was awkward or silent (The examples, below). The maintainer
approved seven of the proposals (2026-11-30, "Yes, all seven"); each is made as `docs/contract.md` allows:

| | What changed | By the contract |
|---|---|---|
| `npce_pause` | Said: the system's suspension, no `update` and so no input while it is on, the game's clock stopped and nothing caught up, `draw` going on and turning it off, ignored headless; a game's own pause is its own state (`api.md` 1, `npce.h`) | Documentation; no call changes |
| The ADPCM base rate | `NPCE_ADPCM_BASE_MHZ` (32,087,500, thousandths of a hertz) added to `npce.h`; `sound.c` plays `adpcm_rate` by it, its own copy gone, so there is one value (`api.md` 6.4, `system-card.md` 4.3) | Minor: an addition |
| `sample_bytes` | Counts `NPCE_SAMPLE_ADPCM` samples alone, as `api.md` 6.1 and `npce.h` call it the console's ADPCM memory; a refusal says "N bytes of ADPCM would make the ADPCM samples M bytes, past the limit of L" | A correction of the engine to its document |
| Typed text | Kept only while `npce_text_input` is on, as `api.md` 7 says; on the game thread at each update's sample, so a replay keeps the same text | A correction of the engine to its document |
| `npce_sprites_events` | Said: it answers for one drawn picture's list, so kept in game state it does not replay exactly (`api.md` 3.4, `npce.h`) | Documentation |
| A replay's places | `picture_pointer=X,Y[,BUTTONS]` and `picture_touch=ID,X,Y` in an `--input` file: the picture's pixel, put in the window at each update's sample at the middle of that pixel, through the picture's place and shape in the window, the line's border and its pixel width, so `npce_window_to_picture` gives it back exactly at any window size; `pointer=` and `touch=` unchanged (`api.md` 7) | Minor: an addition to the file |
| `npce_font_tiles` | Said: four tiles whatever the font's size, and which a narrow or short font fills (`font.h`) | Documentation |

So the version is 1.2.0. Not approved, and left as it is: a pause for a sample voice. Nothing changed in a host: the
engine's own C (`input.c`, `loop.c`, `picture.c`, `sound.c`), which every platform builds.

**How a place in the picture's pixels is found.** `npce_window_to_picture` goes from a window pixel to the screen
(`rr_view`: the screen at its shape, centred, bars where the window's shape differs), then to the line (the screen's
rows, the border above included) and along the line by the values its part of the line has (pixel width, left border,
width: those change by line and inside a line, `api.md` 3.6). `picture.c`'s `eng_picture_place` goes back: the line's
middle, and the middle of the units the pixel covers in the first part of its line that shows it; `input.c` puts that
through the same `rr_view` with the window size of that sample, which `npce_window_to_picture` then also uses. Both use
the last picture drawn, so within an update the one is the other's exact inverse whatever the window, its shape or the
border. A place the picture has no pixel at (past its line's width, in the border, before the first picture) puts the
pointer not over the window, or leaves the finger out, and says so once.

**The examples.** Driftwood reads `NPCE_ADPCM_BASE_MHZ` to count a clip's end (and `make_data.py` reads it from `npce.h`
to make the narration at that rate: the same bytes as before), sets the console's 65,536 bytes of ADPCM (its 52 KB of
narration counted, its 125 KB of 16-bit sea not), and turns text input on as the naming begins without reading the
buffer empty first. Both READMEs say how the game pauses: in its own state, `update` running on. Each game's state hash
and sound are unchanged, as worked out before the change (nothing refused under the limit, the same value of the base,
no text kept while off that the old drain did not throw away): Glowjar `8e4d43b60d2e24d6`, Driftwood
`a896abdcb13766ca`, before and after.

**Checked (2026-11-30, macOS, Apple clang 21), each new check shown able to fail by a fault planted for it:**

- `feature.py` (headless, and in the macOS app): typed text kept only while text input is on, under replay (Z before it
  never appears, Return, H and I while on do, Space after it does not; plants: kept while off, off ignored); places in
  the picture's pixels (`place.txt`): headless, every window pixel as worked out by hand, through both pixel widths and
  the border; in the app in a 1,776 x 1,332 window (bare at the picture's sides) and a 1,332 x 1,332 one (above and
  below), every place read back as given and the game's log of what it read the same as headless, update by update; a
  place on no pixel reported; `pointer=` and `touch=` as given (plants: the line's border left out, the picture's place
  in the window left out); `npce_pause`: in the app no update while on (31 updates through 30 pictures), turned off from
  `draw`, then at most 1 update between two pictures; headless ignored (plants: updates while paused, which takes both
  of the loop's guards away, since either alone holds; the paused time not taken off the game's clock, which caught up
  16 updates at once; a headless run stopping at it). All checks met; all 25 plants failed.
- `music.py`: the sixteen ADPCM rates measured within 1e-5 of `NPCE_ADPCM_BASE_MHZ` as the program was built with it;
  200,000 bytes of 16-bit samples, 64 KB of ADPCM and 70,000 steps all loaded under a limit of 65,536, and one ADPCM byte
  more refused with its reason (plants: the engine's own base of 32,000 Hz, which reads 2.7e-3 low, and the limit
  counting every sample, fail; the header's constant changed to 32,000,000 passes: the engine plays by it).
- Unchanged and met: `scenes.py --player` on Metal (all 56 COMPARE held), `--prove` and `--prove-sound`; `music.py
  --prove`; `feature.py --prove`; `modules.py --prove`; `kit.py --prove` (the System Card guide's ADPCM example, now
  with `NPCE_ADPCM_BASE_MHZ`, compiles); `draw.py --prove` on Metal (with nativeshvc's `dxc`, run only, as at stage 17:
  without it the shader build warns and one plant is not built). Both examples, twice each with no renderer and with
  Metal: the same hashes and sound as before. Not run: Windows, Linux, iOS and Android; the change there is the same C.

## The drawing pipeline (stage 17)

`api.md` section 4 and the overlays of section 5, brought across from nativeshvc (`fe9be79`, API 6.15), where they lived
in `picture.c` and `compose.c` among the SNES's picture and were therefore not copied at stage 0 (the plan wrongly listed
them as copied until stage 15 found them declared and defined nowhere). The calls and objects are `src/engine/draw.c`;
where they go in the picture is `compose.c`; the programs are `image`, `list`, `lines`, `list_mesh` (projected on the
GPU, cut by clip distances) with `list_fs.glsl`, `placed` and `overlay` (`src/engine/shaders`). The renderer needed
nothing new: its side targets, a list's own depth, culling, bias and game shaders came at stage 0; the Vulkan backend's
check for `shaderClipDistance` before it builds the mesh program, dropped then, is back. `npce_layer_set` takes an image
or a draw list for layer 0 or layer 1.

**Where each sits in the one pass** (the GPU makes every pixel, at the window's resolution; nothing is drawn at the
console's size and scaled; no pixel is made on the CPU, which only places geometry and writes the words it reads):

| Piece | In the picture |
|---|---|
| An image in a layer's place | A quad over each rectangle of the layer's strips, drawn as the layer's tiles are (the same depth, the same draw state in each of the three SuperGrafx orders), its texels placed by the strip's scroll as a map's, the image's size over the picture's a pixel |
| A draw list, order `NPCE_ORDER_FIRST_FRONT` (every PC Engine picture) | In the pass, its z mapped into a slice of a sixteenth between its set's sprite in front and sprite behind (set 0: 0.4376 to 0.5, between 0.25 and 0.75; set 1: 0.8126 to 0.875, between 0.8 and 0.9), so a sprite in front covers it, a sprite behind shows only through its see-through, and set 1 stays behind set 0. Drawn once for all its strips, kept to them by stencil bit `SB_GROUP` (32, unused before), set over the strips' rectangles and cleared after; the sprites' bit and the orders' bits are untouched |
| A draw list in a picture with another order anywhere | Drawn first into a side target, then placed as a quad over each rectangle of its strips at its layer's depth: to the order's stencil steps (each set's winner recorded with depth, then each set's colour drawn with depth off) it is what a layer's texels are. In the pass it could not be: the colour step draws with depth off and the depth then holds the other set's band, so the list's own depths would be lost |
| A list with fewer samples than the picture's, or a depth of its own | The same: a side target at its samples (with 32-bit float depth for its own), placed at its layer's depth |
| Windows and regions, a layer off by line, each line's width, pixel width and border | Each list or image draw is kept to its layer's strips, which are cut by the regions where its set is hidden and by each line's own picture, as a layer's tiles are |
| A change of the palette by line across a list | Read by row in the list's draws (a table of each row's palette versions by the unit each starts at), so the list is not split |
| Pixel widths and the border | A list's `width` x `height` pixels lie over the picture as `npce_screen_set` gives it: the screen's `width` pixels of its `pixel_width` from `border_left`, and its lines from `border_top`, in the frame's units (a quarter of a `NPCE_PIXEL_256` pixel); a line of another width, border or picture width only cuts it. `npce_pixel()` gives the list's own pixel whatever these are |
| Overlays | A quad each in the window's pixels, after the picture, in the same pass |

**What each costs**, in passes and draws:

| Piece | Cost |
|---|---|
| An image in a layer's place | One draw of one quad for each rectangle of its strips (one, in a picture with no change by line or region); its texture sent once, when written |
| A draw list in the pass | One draw for each call that drew into it (`npce_draw_tris`, `_lines`, `_image`, `_mesh`) and two stencil-only draws of its strips' rectangles; its vertices put in the frame's words once a picture (28 bytes a vertex) |
| A list drawn apart (fewer samples, its own depth, or another order) | One window-sized pass more, at its samples, with a draw for each of its calls; then one quad for each rectangle of its strips in the picture's pass (two in a picture with another order: its winner, then its colour). At most 8 such lists a picture; the rest are drawn in the pass and the engine says so once |
| An instanced mesh | One instanced draw for each `npce_draw_mesh`: 16 bytes an instance and 80 for the view in the frame's words; the mesh's vertices sent only when written |
| A game's shader | No pass or draw more: it is the fragment stage of the list's own draws, one pipeline for each shader and state |
| An overlay | One draw each |

**Readings chosen where the API is silent**, each for the maintainer:

1. **A list under another SuperGrafx order is drawn apart.** `api.md` 4 says a list with the picture's samples is drawn in the
   picture's own pass; under `_SECOND_SPRITES_BETWEEN` or `_FIRST_SPRITES_BEHIND` (anywhere in the picture) it takes a
   window-sized pass of its own, for the reason above.
2. **An image in a layer's place is scrolled as a map**, by the layer's scroll, by line (with V-5's value + 1) and its
   fractions, repeating or not by `outside`. nativeshvc's image layer covers its screen and is not scrolled; at scroll 0
   the two are the same.
3. **A list is not scrolled** by its layer's scroll (as nativeshvc's): the game places its own drawing.
4. **A list lies over the picture, not the border**, at the screen's own pixel width; a line of another pixel width or
   border keeps the list where it is and is cut to its own picture (`place.c` scenario 11 holds this).
5. **An indexed image's texel n is palette entry n**, 0 to 255: the layers' sixteen palettes. The sprites' (256 to 511)
   cannot be reached from an indexed image.
6. **Grey** (3.1) applies to a list as to its layer, and like the layer's is not drawn until C-8 has a rule.

**Overlays are blended** (the maintainer, 2026-11-30: "Blended, as built"): as nativeshvc's, the overlay's alpha and
its image's, filtered, over the picture (`RR_BLEND_OVER`), any alpha from 0 to 1. They are the one blended drawing; the
picture and every draw list keep a see-through share as a whole number of the pixel's samples.

## The examples (stage 15)

Two small original games, [examples/glowjar](examples/glowjar) (a HuCard's manner: the picture, the PSG, input and saves)
and [examples/driftwood](examples/driftwood) (a CD game's: the music player, ADPCM, saves, the three modules). Each is one
C file of its own art, sound and font, made in the file or by a script in its folder; each folder's README says what each
piece shows, against `docs/api.md`. They are the first programs to use the API together as a game does, and what that
found is below.

**Checks (2026-11-30).**

| Platform | Built (no warnings) | Run | Seen |
|---|---|---|---|
| macOS, Metal | both, `tools/npce-build macos`, and by `-DNPCE_EXAMPLES=ON` | headless from each replay, and live in a window | the pictures read back, headless and from the window |
| headless (no renderer) | both | from each replay | (no picture) |
| Windows, Direct3D 12 and Vulkan (the AMD machine, cross-built here) | both | headless from each replay | Direct3D 12's pictures read back |
| Linux, Vulkan (lavapipe; built there) | both | headless from each replay | pictures read back |
| iOS Simulator, iOS device, Android | both | not run | not seen |

- **The same state and the same sound everywhere.** Each game prints a hash of its state at the end. From its replay
  (`replay.txt` in its folder: keys, a controller's buttons and stick, the mouse and touch; Glowjar 1,600 updates,
  Driftwood 2,400), every run gave the same hash: three runs each with no renderer and with Metal, idle, with all 14 of
  this Mac's cores kept busy, and at background priority; twice on Direct3D 12 and once on Vulkan on Windows; twice on
  Linux. Every sound file was the same byte for byte on all three machines. A live run in a window from a replay of keys
  and a controller (590 updates of Glowjar at 60 a second, 593 pictures) ended in the headless run's state. A replay's
  pointer and fingers are window pixels, so a window of another size replays them elsewhere: that is the file's
  meaning, not a difference in the engine (API 1.2 adds places in the picture's pixels, for replays meant to be played
  in any window).
- **The pictures**, looked at: the split status bar, the wipe, the hedges in front of the fireflies, the mirrored and
  tinted pond, the sky graded by line, the far layer and clouds, the touch buttons; Driftwood's title, each page, the
  letterbox, the pause's banner over the canvas, the log. Glowjar's picture at frame 720 differs between Metal, Direct3D 12 and lavapipe
  in 117 to 305 of its 75,264 pixels, each by 1 of 255, all on lines placed between pixels (its scroll and its
  lamplighter move by 256ths): a pixel two texels share, resolved with each GPU's samples, as stage 9 found. Driftwood's
  picture is the same on all three.
- **The sound, measured** (no one listened). Glowjar: the lead's A4 at 440 Hz with the bass's A2 at 110 Hz, then E5 and
  F2 where the tune has them; a pause 18 dB down (the PSG's balance 9 for 15, 6 steps of 3 dB) from update 260 exactly;
  silence while muted from update 840 to 900 exactly. Driftwood: from the loop's join (20 s) the mix equals itself 16
  s later in every sample (576,000 compared at each of five places); its narration measured apart (two runs differing
  only in whether a page opens, subtracted) starts at update 68.06, gives way to the chime at update 231.8 where the game
  counted 232, and ends at 258.79 where it counted 259; the jingle's D5, F#5, A5 and D6 an eighth apart over its D3 and
  A3; the pause silent; the ending's fade over 4 s.
- **The sources**: neither has any `#if`, `#ifdef` or other conditional line, or any platform's name; neither includes
  anything but `npce/npce.h`, the modules' headers and the C library. Every file of Driftwood's `data/` is made by
  `make_data.py`, which makes the same bytes on each run; Glowjar read no file (from stage 17 it reads its moon's shader).
- **The existing suites**, on the engine as changed below, all passed on macOS: `scenes.py --player` on Metal (all 56
  COMPARE held), its `--prove` and `--prove-sound` (each plant failing, only where planted), `look.py` and `look.py --sgx`
  at both sizes (no blue, no red, no seam), `music.py --prove` and `feature.py --prove` (with the app) on a debug build
  with no renderer, `modules.py --prove` and `kit.py --prove`. (Run first on a release build, `music.py` failed one
  check, `limit-voices`, which needs a debug build's stop at a refused call; a release build reports it and goes on, as
  `api.md` 0 says.) Not run on Windows or Linux: the engine's change there is the same C.

**Engine faults found and fixed** (each for every game):

1. **A message sent from `init` was refused.** `api.md` 2 lets the game thread call `npce_music_send`, `init` included,
   and a game sets up its sound there; but the queue was made in `eng_sound_start`, which `loop.c` calls after `init`, so
   the call reported "no queue: music.queue_bytes is 0" with 1,024 given (Driftwood's first run). The queue is now made
   before `init` (`eng_sound_queue`, `sound.c`; called in `loop.c`), and what `init` sends waits for the music code's
   first tick. Glowjar's save of a muted game and Driftwood's set-up message both rely on it.
2. **Every game that links a module warned at link on Apple's linker** ("ignoring duplicate libraries: libnpce.a"):
   CMake names `libnpce.a` again after the module that needs it, which a linker that reads once (GNU ld) needs. The engine
   now gives Apple's linker `-no_warn_duplicate_libraries` (`CMakeLists.txt`); nothing else changes.

**What the API lacked, made awkward or did not say**, each with what the examples did and a proposal; nothing here was
changed in the engine at stage 15. At stage 17 the first was built, the sixth and seventh were found to be the engine
differing from its own documents and were fixed, and the rest, each needing an addition to the API or a decision, were put
to the maintainer with these proposals (stage 17's report). The maintainer approved seven (2026-11-30), settled at API
1.2 (below) as each says; the eleventh was not proposed and stays as it is:

1. **Built at stage 17** (The drawing pipeline, above): Glowjar's far sky is now a draw list with a game shader, and
   Driftwood's title its mesh. As stage 15 found it: **Section 4 is not built, nor `npce_overlay_set`.** Every call of `api.md` 4 (images, draw lists, game shaders,
   meshes, depth state) and the overlays of 5 are declared in `npce.h` and defined nowhere; `npce_layer_set` reports "an
   image or draw list as a layer is section 4's, not yet built". The stage asked for a draw list or game shader as
   nativeshvc's comet uses one, and touch buttons drawn as overlays: neither could be done. Glowjar's far sky is a tile
   layer and its touch buttons sprites; Driftwood's planned mesh title was dropped. For the maintainer: building section
   4 (it is the largest part of the API no program has run), or saying in `api.md` and `npce.h` that it is not built.
2. **Settled at 1.2, documented:** `npce_pause` is the system's suspension (`api.md` 1, `npce.h`): no `update`, so no
   input, while it is on; the game's clock stops and nothing is caught up; `draw` goes on and turns it off; a headless
   run ignores it. A game's own pause is its own state, `update` running on, and both examples' READMEs say how they
   pause so. As stage 15 found it: nothing in the documents said the player could not undo it.
3. **Settled at 1.2, added:** `NPCE_ADPCM_BASE_MHZ` in `npce.h`, which the engine's sound code plays `adpcm_rate` by,
   so a game times a clip from the engine's own value (`api.md` 6.4, `system-card.md` 4.3); Driftwood and its
   `make_data.py` read it. As stage 15 found it: Driftwood copied 32,087,500 from the documents.
4. **Settled at 1.2, corrected:** `sample_bytes` counts ADPCM samples alone, as `api.md` and `npce.h` say (the console's
   ADPCM memory), and a refusal names the ADPCM. Driftwood now sets the console's 65,536 with its 125 KB of 16-bit sea.
   As stage 15 found it: the sea was refused under 65,536, so Driftwood set no limit.
5. **Settled at 1.2, corrected:** typed text is kept only while text input is on (`api.md` 7), so letters typed before
   it is turned on never appear. Driftwood no longer reads the buffer empty first. As stage 15 found it: keys typed
   while it was off waited in the buffer (a replay's S and L).
6. **Fixed at stage 17:** the null host now reads the game's files from its package, as `host.h` and `api.md` 8 say
   (the program's folder, or a macOS app's `Contents/Resources`; `PORT_RESDIR` still overrides), and `feature.py` holds
   it (the program beside its files, run from another folder; a plant reading the working folder fails). As stage 15
   found it: **A headless build does not find its own files.** The null host reads files from the working folder or
   `PORT_RESDIR`, not from the package `npce-build headless` makes, so the conversion guide's check command fails for a
   game with files; `PORT_RESDIR` and `PORT_SAVEDIR` are not in `api.md` or the guide. Proposal: the null host reading
   from the program's package as the others do, or both settings documented.
7. **Fixed at stage 17:** `--shots` makes its folder, each level of it, as `api.md` 10's "writes the same" asks, and
   says once if a picture still cannot be written; `draw.py` holds it (each run into a folder not yet made; a plant not
   making it fails). As stage 15 found it: **`--shots` needs its folder to exist**, and otherwise prints "cannot write" for every picture and goes on.
   Proposal: make the folder, or stop with one message.
8. **Settled at 1.2, documented:** `npce_sprites_events` answers for one drawn picture's list, so kept in game state
   it does not replay exactly (`api.md` 3.4, `npce.h`); it serves a converted game that read the console's status.
9. **Settled at 1.2, added:** `picture_pointer=` and `picture_touch=` in a replay give places in the picture's pixels,
   which the game reads back as given in a window of any size (`api.md` 7). `pointer=` and `touch=` are unchanged.
10. **Settled at 1.2, documented:** `font.h` says `npce_font_tiles` writes four tiles whatever the font's size, and which
    a narrow or short font fills.
11. **No pause for a sample voice.** The console's ADPCM had none either; Driftwood hushes the voice on a pause and shows
    the page whole on resuming. Noted, not proposed; not approved, and left as it is.
12. **Surprises that are as documented:** the canvas's flood fill leaks under a sloped line, as the card's routine did
    (`canvas.h`): Driftwood draws the beach's slope a column at a time. `npce_save_read` waits for every write still
    being made, so reading saves in `draw` would stall a picture after each save: Driftwood keeps what its log shows in
    its state. The headless picture includes the border (`npce_screen.border_*`), so a replay's pointer is offset by it
    (a place in the picture's pixels, API 1.2, is not).

**What was easy, which says as much:** the console's rules carried straight across: the vertical scroll's value + 1
made the pond's mirror right first time, the split, the raster sky, the palette by line and from a column, the windows
and regions by line, the line limit and every sprite size, flip and priority did exactly what `api.md` says. The music
player looped a file with no seam and paused, faded and stopped as documented; a clip's end counted from its length and
rate matched the sound within a tick of the music code; the room left and the list of saves answered at once after a
write and a refusal; mapping every device in the game was a few lines each. The engine owned the loop and the threads
and nothing in either game needed to know which platform it ran on.

## The modules (stage 10): for a game written for a System Card

A game written for a System Card called the card's routines by its jump table; NativePCE has no card and keeps none of
its entries (the plan, principle 12). Where the card held real shared code that a game may have used for itself, a
module does the same work natively: a library of its own that a game links only if it used that code, calling only the
engine's API, as a game does, and taking every byte of data it needs from the game, as the engine takes a game's art and
sound files. None needs a card image. Each header says, above each call, which of the card's routines it stands for,
what the game gave that routine and read back, and what it gives and gets now. Each is held to the card's own code
(Checks, the modules).

### The PSG song player (`npce/songs.h`, library `npce_songs`)

**What it is for.** A game whose music and sound effects were songs in Hudson's PSG format, played by the card's PSG
player (its psg_ routines) from the timer or the vertical blank. The module plays the same songs on the engine's PSG
voices, step for step as the card's player did: two tracks, notes and the 48 commands, envelopes, slides, modulation,
percussion, noise, fades. It is music code: every call is from the game's music tick, on the audio thread.

**What the game supplies.**

- Its songs, as they were: the bytes of its song data (the song list, the headers, the tracks, the frequency modulation,
  pitch envelope and percussion lists) as regions (`npce_songs_data`: each region's bytes and the value its pointers
  have at its first byte), and the four tables' places (`npce_songs_set_tables`). Hudson's format holds 16-bit
  pointers, so the game gives the bytes with the addresses they had.
- Its instruments, every one its songs select, by number (`npce_songs_wave`: 32 steps of 0-31; `npce_songs_envelope`:
  the envelope's bytes as Hudson's lists had them). The card held waves 0-44 and envelopes 0-15 in its ROM and the game
  only its own (waves from 45, envelopes from 16): now the game gives all of them, the card's numbers included, from
  wherever it gets them, as it supplies its art. The module holds none, and has no defaults. Wave 0 is given to every
  voice at a reset; envelope 0 is every song's until it selects one.
- At a reset, the divider and tempo to start with. The card took them from its mode (0 to 5); a game converted from
  modes 3, 4 or 5 gives the values its mode had (the maintainer's to confirm: the plan, stage 10).

An instrument not given is never replaced by anything: a wave not given leaves its voice silent until a given wave is
selected; an envelope not given holds its voice at level 0, silent; each is counted in `npce_songs_read().missing`.

**Computed, not supplied.** Each note's period and each tempo's step are worked out by a formula (`songs.h`), where the
card read two tables. The formulas reproduce the card's tables but for these entries, each by one count (a check reads
the card's tables and holds the differences to exactly this list):

| Note n | Note | The card's period | The module's | The module against the card |
|---|---|---|---|---|
| 2 | D1 | 3,047 | 3,048 | -0.57 cents |
| 8 | G#1 | 2,154 | 2,155 | -0.80 cents |
| 12 | C2 | 1,711 | 1,710 | +1.01 cents |
| 13 | C#2 | 1,615 | 1,614 | +1.07 cents |
| 17 | F2 | 1,282 | 1,281 | +1.35 cents |
| 20 | G#2 | 1,077 | 1,078 | -1.61 cents |
| 33 | A3 | 508 | 509 | -3.40 cents |
| 37 | C#4 | 403 | 404 | -4.29 cents |
| 66 | F#6 | 75 | 76 | -22.93 cents |

| Tempo | The card's count | The module's | The module's step against the card's |
|---|---|---|---|
| 43 | 101 | 102 | +0.98% |
| 76 | 58 | 57 | -1.69% |
| 92 | 48 | 47 | -2.04% |
| 94 | 47 | 46 | -2.08% |
| 131 | 34 | 33 | -2.86% |

Notes are numbered from the card's octave 1's C (n = 12 (octave - 1) + the note); A4 is n 45. Past the card's table (n
85 on, which only a song transposed past its last octave reaches) the card read the bytes after it, and the module's
formula goes on. Letting a game give its own pitches or tempos in place of the formulas is a possible addition, not
made.

**Before and after.** On the card, a game set the player up and started a song through the PSG BIOS entry, its
function in _DH:

```
_AL = 2: psg_init (both tracks)          _AX = songs: psg_track          _AL = 0: psg_on (by the timer)
A = song, _AH = wave: psg_play           and the timer interrupt stepped the player
```

Now, in the game's music code:

```c
npce_songs_wave(0, wave0);  /* and every wave and envelope its songs use */
npce_songs_envelope(0, env0, sizeof env0);
npce_songs_data(regions, 1);
npce_songs_reset(2, 0, 38);
npce_songs_set_tables(&tables);
npce_songs_on(0);
npce_songs_play(song, wave);
/* and in every tick of the music code, at its own rate: */
npce_songs_tick(music_hz);
```

**Not provided, and why.** The banks (`psg_bank`): there is no memory map; the game gives its bytes. The card's timer
and its vertical-blank stepping: the module times its own steps from the music code's ticks (`npce_songs_tick`), or the
game steps it once a picture. The wave and envelope tables (`psg_wave`, `psg_env`): they are instruments. The card's
built-in instruments: they were the card's, and no part of NativePCE reads a card. Reading the playing mask from the
game's own thread: the music code can read it, but `api.md` 6.5's queue runs one way, from the game to the music code,
so nothing carries it back (the maintainer's to settle).

### The font (`npce/font.h`, library `npce_font`)

**What it is for.** A game that drew Japanese text with the card's font, through ex_getfnt (a Shift-JIS code to a
16 x 16 or 12 x 12 glyph), or through the card's graphics calls that fetched it.

**What the game supplies.** A font: its glyphs' width and height (up to 16 x 16), the glyphs (each a row of two bytes,
bit 7 of the first the leftmost dot) and a table from a code to a glyph, in rising order of code. One font for each size.
The card's own glyphs are not provided: where a game's font comes from is its business. A table for Shift-JIS codes
can be made by the card's rules: the first byte gives two JIS rows and the second the column and which of the two;
rows 0x21 to 0x27 and the kanji rows 0x30 to 0x4F hold glyphs; in the alphanumeric, Greek and Cyrillic rows (0x23,
0x26, 0x27) the unused columns are closed up; first bytes 0xC1 to 0xDF are read as 0x81 to 0x9F (`cards/super-3.0-j/src/font.c`
has the rules exactly).

**Before and after.** `_AX = code, _BX = buffer, _DH = 1: ex_getfnt` became `npce_font_glyph(&font12, code, glyph)`;
the glyph is the same 32 bytes. `npce_font_tiles` writes a glyph into a tile set as four 8 x 8 tiles, which a game did
by hand into video memory.

**Not provided, and why.** The card's font and its Shift-JIS rules as code: they were the card's font's layout, and a
game's own table says the same for its own font. This module is thin: a lookup and a copy.

### The canvas (`npce/canvas.h`, library `npce_canvas`)

**What it is for.** A game that drew with the card's graphics calls (grp_bios): dots, lines, boxes, filled boxes, flood
fills, characters and enlarged characters on a 256 x 256 bitmap of 16 colours, and a map of the bitmap's tiles.

**What the game supplies.** Nothing but its calls: the canvas is an object it holds (zeroed), and the module's tables
are arithmetic. Glyphs for characters come from the font module, or the game's own.

**Before and after.** `_AL = y, _AH = x, _BL = y1, _BH = x1, _DL = colour: grp_line` became
`npce_canvas_line(&canvas, x, y, x1, y1, colour)`; the bitmap is shown by writing it into a tile set
(`npce_canvas_write`) and a map of it (`npce_canvas_map`) on a layer.

**Kept as the card drew, though unexpected:** a vertical line stops a dot short of its far end; the planes of the word
last drawn are reused for a dot in that word, and are not renewed by a horizontal line or a clear; the flood fill keeps
128 seeds at most and scans the row below a span from the column equal to that row's number. **Not kept:** a fill
reaching row 0 made the card return through bytes left on its stack (it would crash); the module returns, and says so.

**Not provided, and why.** grp_set_base, grp_get_base and grp_dot_address: places in video memory, which there is not.
grp_show_text: the card's own message, from its own ROM.

## Checks

The PC Engine's rules are held to Beetle PCE (Mednafen's accurate PC Engine core, not Beetle PCE Fast) at the
console's size, byte for byte, where a result does not hang on timing within a line or a picture. Beetle PCE is not
cycle exact: it is a witness, not the truth, and where a primary document settles a rule against it, the scene is held
to the document (the plan, stage 2). It is only run, outside the engine; nothing of it is in `src`, and no core is
committed or downloaded.

**Building the core.** From source, into a folder that is not tracked (`build/` is ignored):

```bash
git clone https://github.com/libretro/beetle-pce-libretro.git references/beetle-pce
```

```bash
git -C references/beetle-pce checkout 974fe085a9842be2069afc95beaf469a90e9ae44
```

```bash
mkdir -p build/beetle-pce && rsync -a --delete --exclude .git references/beetle-pce/ build/beetle-pce/src/
```

```bash
make -C build/beetle-pce/src -j8 platform=osx HAVE_CHD=0 NEED_BPP=32
```

`NEED_BPP=32`: the core hands over 8-bit levels (its own, 36 a step of the console's 3-bit colours) in place of
RGB565, so nothing is rounded; the oracle refuses a 16-bit core. `HAVE_CHD=0`: leaves out CHD disc images and the zlib
1.2.11 they bring, whose `zutil.h` defines `fdopen` away when `TARGET_OS_MAC` is set and so breaks today's macOS
`stdio.h`; a HuCard needs neither, and no source is changed. On Linux use `platform=unix`. Built here (Apple clang
21): `mednafen_pce_libretro.dylib`, SHA-256 `95e2fd45...ef3eb`.

**Running.** The test ROMs are assembled with the pinned ca65 and ld65 (`./setup.sh`):

```bash
cmake -B build/stage2 -DNPCE_TESTS=ON && cmake --build build/stage2 --target oracle
```

```bash
python3 tests/scenes/scenes.py --oracle build/stage2/tests/oracle --core build/beetle-pce/src/mednafen_pce_libretro.dylib --out build/scenes
```

With the engine, `--player` plays each COMPARE and DOCUMENT scene's file on it, headless at the capture's size, and
compares (the player is `build/.../tests/scene_player`; on Vulkan on macOS it opens MoltenVK directly, so leave
`DYLD_LIBRARY_PATH` unset, which would load the Vulkan loader, which hides MoltenVK):

```bash
python3 tests/scenes/scenes.py --oracle build/stage3-metal/tests/oracle --core build/beetle-pce/src/mednafen_pce_libretro.dylib --out build/scenes3 --player build/stage3-metal/tests/scene_player
```

`--prove` plants one texel in one scene's ROM and must fail; with `--player` it also plays that scene's file on the
engine, which must match, and the same texel planted in the file, which must fail. `--list` gives every scene, its kind
and its rules, and the rules with no scene. The engine is compared in the console's 9-bit colours: each picture's
bytes are read back to 3-bit steps through its own maker's levels (Beetle PCE's 36 a step, the engine's n x 255 / 7),
a byte that is no level counting as a difference (`compare.py` `compare_9bit`).

- **The oracle** (`tests/oracle/oracle.c`) loads the core you name, fixes its options (overscan shown, lines 0 to 242,
  its RGB colours, no sprite limit lifted, no blending, no overclock), runs a ROM for N frames with no button pressed,
  and writes `frame_N.ppm` exactly as the core gives it (280 x 243 at the slowest pixel clock, 375 at the middle one,
  560 at the fastest) and the raw sound (16-bit stereo, 44,100 Hz), and the work RAM if asked.
- **The test ROMs** are this project's own: `tests/scenes/pcetest.s`, reset code and a small step interpreter written
  from `docs/hardware-rules.md`, and each scene's steps and data. No BIOS, card image or game is involved.
- **A scene** is COMPARE (settled, timing-free: the engine must match the oracle), DOCUMENT (settled by a document
  against Beetle PCE: the oracle is expected to differ, and what it shows is recorded) or WITNESS (OPEN or UNSOURCED:
  recorded, no verdict). The margins around a picture in a capture are Beetle PCE's placement, measured, so a COMPARE
  scene holds their colour (the border, entry 256) and not their width.
- **Changes by line.** A test ROM changes values down the picture as the console did: its raster compare and a handler
  (`pcetest.s`, V-23), a change "from line n" being the compare 64 + n - 1 (the count as [MAC-PCE] has it, and a write
  shown from the next line, V-5). Which line, and where in it, a write reaches is OPEN (V-5, V-23, C-4, C-7), so a
  by-line scene holds only the rows away from each change: the two lines before and the two from it are WITNESS rows,
  recorded against the engine's, with no verdict. Where a strip's content depends on the line it starts on (the
  vertical scroll's count; a pixel clock changed within a line, after which Beetle PCE's lines run one television line
  higher), each strip is held up to a whole-line offset of -2 to 2, recorded. An engine-only twin holds the engine to
  the API's own rule where Beetle PCE cannot (V-5's value + 1). `--prove` with `--player` also plants a fault by line in
  a scene file (one change's value + 3), which must fail.
- **The SuperGrafx** (stage 5). A scene's ROM named `.sgx` runs in the core's SuperGrafx mode: the oracle's `--sgx`
  (refused for a `.pce`, and a `.sgx` refused without it) checks after the run that the mode was taken, from a byte the
  ROM writes at the start of RAM bank $F9, which the core keeps apart from bank $F8 only in that mode. The ROM's step
  `08` chooses the controller the following steps write (the second's ports at $0010), and the priority controller is
  written at its ports $0008-$000D. Every ROM writes $A5 at zero page $16 once all its steps have run, which
  `scenes.py` checks in the oracle's `--ram`; a SuperGrafx scene runs 120 frames (two controllers' 64 KB set up runs
  past frame 59). Which console value is which order is OPEN (S-2), so the orders are held on the engine to pictures
  worked out from `api.md`'s definitions, and Beetle PCE's pictures for each value are recorded against them. A
  window's edge in picture columns is OPEN (S-4): COMPARE scenes hold no column within 24 of one, and the margins of
  a SuperGrafx capture are recorded, not held (S-2's border, OPEN). `--prove` with `--player` also moves a window's
  edge 32 columns and plays the orders wrong, which must fail.
- **Sound** (stage 6). A sound scene is a sequence: the ROM writes the PSG's registers ([HU-PSG] 2.1) and waits a
  number of frames, and plays a direct sample from the processor's timer (its op 09); the scene file makes the same
  calls from the scene player's music code at 240 ticks a second, four a frame (`@T` before a call: at tick T). Each
  output is measured from its own onset, each segment only in its middle (8 frames left out at each end), and never
  compared sample for sample (decision D): `tests/scenes/sound.py` reads a pitch from the crossings of the wave's mean
  over whole cycles each way (a cycle more than 1% from the median left out and counted), a level over whole cycles
  about a line through each cycle's mean (which follows a settling offset and takes nothing of a periodic wave), silence
  as the tone's fundamental, the wave's 32 steps from its 16 harmonics at the document's pitch, a noise or a direct
  sample's rate from its jumps, which fall a whole number of values apart, a direct sample's values from its jumps
  through an AC coupling found from the output, and modulation from the carrier's cycles. Each measure was first shown
  to read an ideal 32-step wave built from its Fourier series: a pitch within 1 x 10^-7, a level through a settling
  offset within 0.001 dB, the 32 steps within 0.005 of a step. Tolerances, each from what the measure resolves: a pitch
  within 1 x 10^-4 (it resolves 1 x 10^-6; Beetle PCE's own resampler's stated error is 9 x 10^-7; and 1 x 10^-4 still
  tells period p from p + 1, 2.4 x 10^-4 apart at 4,095); a level within 0.02 dB on the engine and, on Beetle PCE,
  0.02 + 0.004 dB for each dB of attenuation (its 2^(-1/4) unit, 0.0034 dB a dB, which Hudson's "about 1.5 dB" admits);
  silence more than 70 dB down; Beetle PCE's level past 32 dB recorded, not judged (P-5's curve OPEN, the maintainer); the wave's steps and a direct sample's jumps within 0.5 of a step, the values in
  order; a noise rate within 1 x 10^-3; modulation's periods within 0.5 of a count and its rate within 2% (a change of
  period is placed to a carrier cycle, about 10 ms in 0.23 s). Each scene's engine file is played twice and must be the
  same. `--prove-sound` plants a wrong period (256 written 257) in `psg-pitch` and a wrong attenuation step (level 20
  written 21) in `psg-level`, in the ROMs and in the scene files, and each must fail only where planted.
- **The look** (`tests/scenes/look.py`): a picture with several changes by line, drawn at window sizes that are not
  the console's, with colours chosen so that a texel from a row a strip does not show (blue), or a gap in a sprite
  across a strip's edge at a fraction of a line (red), cannot hide; `--plant blue` and `--plant red` show each check
  failing. It writes a PNG of each size to look at. With `--sgx` the picture has the SuperGrafx's second layer behind
  the first, a window whose edge changes by line, and a region at a non-plain order (drawn by stencil); it checks that
  the backdrop shows nowhere but the blank lines, which a seam at a window's edge or between strips would break, and
  `--plant seam` (a region one column wide hiding both sets) shows the check failing. The sprite check (red) is the
  plain picture's: with `--sgx` the second layer covers the backdrop behind the sprite.

- **Sample voices, ADPCM and the music player** (stage 7): `tests/music/music.py` with `tests/music/music_check` (a
  script of the calls, track calls by update and voice calls by the music code's tick, its reads logged), all headless,
  with the sound as 32-bit floats as the mix made them (`NPCE_DEV_SOUND_F32=1`) and, to hold a file at its own rate,
  the mix at that rate (`NPCE_DEV_SOUND_RATE`; 48,000 otherwise, `api.md` 10). All material is this project's own: tones,
  sweeps and ADPCM codes; FLAC encoded here with `flac`; an MP3 (`lame`) and an Ogg Vorbis file (ffmpeg) made only to
  be refused.

  ```bash
  python3 tests/music/music.py --player build/stage7-none/tests/music_check --out build/music --prove
  ```

  - ADPCM: 20 plays worked by hand from the rule (every code from the start state; the index to its top and held there;
    the index kept at 0; the 12 bits wrapping above and below; a byte's high four bits first) in `tests/music/adpcm.py`,
    each first checked against the rule as written there, then played at 480 codes a second (100 output samples a code)
    and each value read where it has settled: within 0.01 of the hand-worked 10 bits, and silent after its length. A
    round trip: a signal encoded by Dialogic's encoder, every code heard as the rule decodes it. The sixteen rates: a
    64-code triangle looped at each n, its period read from the span of its upward crossings (each read to +-0.3 of a
    sample, so 2 s resolve 6.3 x 10^-6): within 1 x 10^-5 of 32,087.5 / (16 - n) Hz; a gap of a code at each loop would
    read 1.6% low. The three ends and the loop, value by value; `npce_voice_read` at 31 ticks against the rule; 16-bit and
    step values, volume, a fade (each sample within 1 x 10^-6 of the line the band-limited steps give); the two limits
    reported.
  - The music player, each of WAV and FLAC (48 kHz stereo, 44.1 kHz mono) at its own rate: the whole file, from a frame,
    a loop with three joins and more, and a pause and resume, each equal to the PCM it was made from exactly, float for
    float, and to the engine's own straight decode. `npce_track_read` is held every update to the frame of the last
    sample given and the state, by the rule that a call in update u is heard from output sample (u - 1) x rate / 60. The
    same runs twice give the same files byte for byte. An MP3 and an Ogg Vorbis file are refused, id 0.
  - Files at 22.05, 32, 44.1 and 96 kHz brought to 48 kHz: a tone's level within 0.01 dB, the rest of the output more than
    80 dB under it, its frequency (from the phase it turns between two halves of the window) within 1 x 10^-7, the output
    as long as the rates say within a sample, and the position floor(n x file rate / 48,000) every update.
  - The audio thread: the engine built with its decoder made slow (40 ms before each piece of 4,096 frames) and the
    headless wait taken out: the mix must finish far sooner than the decoder could have fed it, and report its silence;
    the decoder stalled 30 ms once in a 60 s loop: one gap, then the file's frames on from where they stopped, the
    silence reported equal to the silence heard; the slow build with the headless wait kept: every frame, and the run as
    slow as the decoder.
  - `--prove` builds the engine from a copy of its source with one fault planted: ADPCM's step 24 as 158 for 157; the loop
    seeking `loop_from + 1`; a decoder losing the last frame of each read. Each must fail; and a decoder giving short reads
    and losing nothing must pass.

- **Input and saves** (stage 8): `tests/feature/feature.py` with `tests/feature/feature.c`, a game whose parts each check
  one thing against values worked out by hand, headless and, with `--app`, packaged as a macOS app by
  `tools/npce-build macos tests/feature` (its window shown, its assets in the bundle):

  ```bash
  python3 tests/feature/feature.py --feature build/stage8-none/tests/feature --app tests/feature/build/macos/feature.app --out build/feature8 --prove
  ```

  - The replay (`tests/feature/replay.txt`, written by hand): every update's keys held, gone down and gone up, eight
    controllers' sixteen buttons each (five six-button pads at once), sticks, triggers, `seq`, the pointer's place,
    movement, buttons and whether it is over the window, the fingers by id, and the text typed, each as `feature.c`
    tables it for that update; the picture under 13 window pixels (the borders, both pixel widths, both edges of a line).
    The same file twice writes the same log.
  - Game state from its updates and input alone: each update's input and the game's state (a world moved by the sticks,
    triggers and pointer, and the results of 16 jobs) logged; the log of runs with random sleeps in update, draw and each
    job while every core is kept busy, and of the app's window run in real time (updates caught up in batches), must
    equal the plain run's byte for byte.
  - Saves: written in one run and read back byte for byte in the next (70,000 bytes, and 0); a deleted and a
    never-written save missing; one name written twice ending as the second; the limit refusing exactly the writes
    tabled (2,048, then 131,072, then none) with one line each saying why, and counting a folder already holding saves
    and files that are not saves; a write held on a FIFO the check made, `npce_save_write` returning at once and the game
    running on, the write asked for after it not on disk until it is done; the headless folder `build/<id>/save`
    whatever the game asks. API 1.1: the room left and the list at each step of that table, with the two writes held,
    after a delete and in a new run, and eight unusual names in byte order, the same in three runs (API 1.1, above).
  - Assets: `data.bin` (1,000 bytes) byte for byte read 300 at a time, a file in a folder, a missing file id 0.
  - The app: the same assets from its bundle; saves in `~/Library/Application Support/<id>`; with
    `save_in_game_folder`, `<id>-save` beside the `.app` (`npce_save_in_game_folder` 1), the system's saves carried over
    once and left as they were, nothing written inside the bundle; where beside the `.app` cannot be written, the
    system's folder and a line saying so; `save` beside a bare executable. The system folder is this check's own id and
    is removed after.
  - `--prove` plants, each in a copy of the source: a replayed line taken an update late; controllers 4 to 7 dropped; the
    pointer's movement across lost; `npce_window_to_picture` ignoring the border; a save written a byte short; a second
    writer thread; the limit not kept; the folder's saves not counted; `npce_save_write` waiting for the write; an asset
    read a byte short; a missing asset given a handle; the macOS folder named `<id>-saves`; the list in the order
    written; the names' first bytes compared signed; the room wrapping past the limit; the list read from the folder as
    it is now. And the game putting
    `npce_seconds()` into its state, run with sleeps. Each must fail.

- **The modules** (stage 10): `tests/modules/modules.py` configures and builds the engine and `npce_songs`,
  `npce_font` and `npce_canvas` as a game links them (headless; the configure names no card image), scans their
  sources, plays a song through the engine, and runs `modules_check`:

  ```bash
  python3 tests/modules/modules.py --prove
  ```

  - **The scan:** no module's source holds a card name or version, an address of the card's ROM or the console's map,
    `rd8`, `wr8`, a port or mapping call, a register file or flag helper, a zero-page location or the record's RAM
    names, a bank, a register's name or a card entry's name, and each includes only `npce/npce.h` and its own header. A
    header's comments may name the card's routines and what their callers gave: that is the conversion's documentation.
  - **Heard through the engine:** `tests/modules/songs_play.c` plays a song of this project's own (two notes of A4,
    tempo 120, by the timer's steps) headless at 48,000 Hz, twice: the same file both times; its pitch period 254's
    (within 1e-5), its second note 6.00 dB under its first (volume -4: 4 x 1.5 dB), its two sides alike, its length 1 +
    191 x 37 timer counts and its second note from step 97, by stage 6's measures.
  - **Of this project's own,** needing no card image: the song player on a song and instruments worked by hand (the
    reset; A4's period from the formula; the envelope's level; the length, the end and the track idle; the timer's
    steps by the tick, the tempo's count heard a period late; an envelope not given leaving the voice silent and
    counted). The font on test fonts of 12 x 12 and 16 x 16 (codes found and not, a 12-dot glyph's rows and width
    kept, a glyph past the font refused, the tiles a glyph is written as, texel for texel). The canvas on shapes worked
    by hand, all 65,536 dots compared (a dot and its planes, a sloped line by Bresenham's steps, a vertical line a dot
    short, a horizontal line across three tiles, a box, a filled box, a fill inside a box round a dot of another
    colour, a border fill, a character cut at the edge, a 12-dot character without paper, an enlarged character, the
    held word bringing cleared dots back, the tiles written, a map).
  - **Against the record,** when the user's card image is in `references/` (its SHA-1 checked; without it these are
    skipped and the check says so): `tests/modules/record.c` runs the card's own C (`psg_bios.c`, `psg_driver.c`,
    `psg_track.c`, `cd_irq.c`'s run_bank2_tasks, `font.c`, `graphics.c`) on a machine of its own, the image supplying its
    ROM, what it wrote to the PSG read into meaning, its video controller's ports into a video memory. The image is read
    only by this harness, which gives the modules what a game converted from the card would give them.
    - The song player: the formulas against the card's pitch and tempo tables (the differences exactly the 9 and 5
      documented above); then 40 random songs of this project's own in Hudson's format (both tracks, every command,
      percussion, noise, loops, repeats and calls, the game's own and the card's instruments), 3,000 steps each, with
      random calls between (play, stop, pause, resume, fade, divider, tempo, stop all, off and on), on the card's player
      and on the module: after every step each voice's wave and its writes, its turnings on, and when on its level,
      balance, noise or period, the PSG's balance and modulation, both tracks' playing masks and the timer's count all
      agree, except a period of a documented note and a count of a documented tempo, by exactly the documented
      amounts; every documented difference was heard.
    - The font: every one of the 65,536 codes at both sizes, the module given the card's font in its own format (the
      table made by the card's routine): 14,664 glyphs the same byte for byte, their tiles texel for texel, 116,032
      refused by both, and 376 the card found past its own font's glyphs (a first byte of 0xC0, read from bytes before
      its row table), which are not in the table.
    - The canvas: 20 runs of 400 random calls (every call; coordinates at edges and tile boundaries often; characters
      of the card's font and of this project's own; dots in the held word often), the whole bitmap compared after
      every call, every point read and every map entry compared.
  - **`--prove`:** in a copy of a module's source, each must fail the checks named: a glyph's rows shifted a row and a
    12-dot glyph's width taken as 13 (both font checks); a vertical line reaching its far end, a sloped line a dot long
    and the held planes never used (both canvas checks); a tempo's count from a wrong constant (both song checks), a
    tempo heard a period sooner (the hand-worked song), an envelope's segment a step longer and the sub track not
    playing over the main (the record song check); and `rd8` planted in a module's source (the scan). Without the
    image the record's half of each is skipped and says so.
- **The integration kit** (stage 12): `tests/kit/kit.py` holds the two guides and their tools to the record and the
  engine, headless:

  ```bash
  python3 tests/kit/kit.py --prove
  ```

  - **The entries:** the jump table's 81 entries are `cardmap.py`'s (`TABLE`, `TABLE_COUNT`), each named by the
    record's `@card 00:XXXX` tag; `psg_bios`'s 21 and `grp_bios`'s 17 commands are the record's own dispatch, and with
    the card's image in `references/` their numbers are read from the card's tables at $FE2D and $FE70. Each has exactly
    one row of `docs/system-card.md`, by address or number and record name, and no row names one the record lacks.
  - **The names:** every `npce_` or `NPCE_` name in a row's replacement, and in the conversion guide's hardware table,
    is declared in `npce.h` or a module's header; a row naming none says Nothing or Ordinary C; the hardware table's
    rows are exactly the names `npce-find-hardware` prints.
  - **The examples:** every C block of either guide whose first line is `/* after: ... */` (13 of them) is extracted
    and compiled (C11, `-Wall -Wextra -Werror`) and linked against the engine and its three modules, built headless.
  - **The math:** the System Card guide's math (4.10) against the record's own `math.c` and `system.c`, run on a flat
    machine of their own (`tests/kit/math_check.c`): every pair for the byte multiplies and divide, 300,000 pairs for
    the word ones with divisors of 0, every word's square root, every byte's BCD, 256,000 random bytes from 4,000
    states, and with the image `ma_sin`, `ma_cos` and `ma_atni` against the card's tables (without it the tables are
    held to their formulas).
  - **The finder:** `npce-find-hardware` on the record's C finds each kind of hardware touch the record makes; on
    `tests/kit/every_entry.c` (each entry and command called once, by its name, its `vec_` name, its `abi_` wrapper or
    its address) it prints the guide's row of all 119; on the engine's `src` and on the extracted examples it finds
    nothing.
  - **`npce-check`:** the stage 6 sound scenes that make no timer-driven direct play (16): the PSG register writes each
    one's ROM makes, recorded from `scenes.py`'s own description, turned into voice events by `npce-check writes`,
    compare the same as the scene file's own calls at every tick, and play through the engine (`npce-check play`, the
    scene player) to the same sound byte for byte.
  - **`--prove`:** a row removed, a row for an entry the record lacks, a command's row removed, a replacement naming an
    undeclared call, a hardware row the finder never prints, an example calling an undeclared call and one calling a
    declared function no library defines, the math's sine of 3 degrees one too large and its divide by 0 answered as C
    would, a PSG write planted in a copy of the engine's `sound.c`, a call removed from `every_entry.c`, a period write one
    count off and a wave a write short in `npce-check`'s input: each must fail.
- **The drawing pipeline** (stage 17): `tests/draw/draw.py` compiles the check shaders (`tests/draw/shaders`) with
  `tools/npce-shaders` for every backend and runs five programs headless, each holding its pictures to values worked out
  by hand in its own comment; each run's pictures are kept, so `--compare` sets two backends' side by side:

  ```bash
  python3 tests/draw/draw.py --tests build/s17-metal/tests --out build/draw-metal --render metal --prove
  ```

  ```bash
  python3 tests/draw/draw.py --compare build/draw-metal build/draw-d3d12
  ```

  - `features`, `mesh`, `depth` and `pixel` are nativeshvc's own checks of these, brought across with their values:
    the exact rule, lines, a full-colour and an indexed image, a game's shader and an overlay; meshes against the same
    triangles projected on the CPU, the near plane, kept and rewritten meshes and 4,096 instances; cull, bias, a kept
    depth, equal depths and a list's own depth in both orders, its precision far away, and an image over drawing that
    wrote depth; `npce_pixel()` in every kind of draw, with its own depth, its own samples and lists of other sizes, at
    the screen's size and at 640 x 360 and 360 x 640. `depth`'s composed scenario is rewritten for this picture (a list
    with and without its own depth between layer 0's sprites in front and behind and layer 1, a window's region cutting
    it) and `pixel` has two more (the screen's pixels `_341`, and a border).
  - `place` is this engine's: a list between a layer and its sprites and between the two layer sets, with a window's
    regions, a region changed by line, the layer turned off by line, a line's width and a palette entry changed by line
    across it, under each of the three SuperGrafx orders, at each pixel width with a border, at one sample and with a
    depth of its own; a list on layer 1; two lists at once in the plain order and in another; an image as a layer scrolled
    and split by line (V-5's value + 1); and a line of another pixel width cutting a list by its own picture.
  - Every run writes its pictures with `--shots` into a folder not yet made, and must find them all there.
  - `--prove`: in a copy of the engine, each must fail the checks named: the exact rule not moving x; a list's z reversed
    in its slice; the front face's winding reversed; `depth_keep` writing depth; a mesh's instances at size 1; a list
    placed from the screen's edge, not the picture's; no overlays; a list not kept to its strips; a list drawn apart
    placed at the sprites' front depth; set 0's slice past its sprites behind; one palette version for a list's whole
    box; an image layer not scrolled across, or its vertical scroll by line lost; `--shots` not making its folder; and, in
    the shader tool, `npce_pixel()` half a pixel off. Through `tests/remote.py` the `--shots` plant cannot fail (the
    wrapper makes the folder there) and is not run.
- **On another machine** (stage 9): `tests/remote.py` runs the engine's check program on another machine while the
  check itself (its oracle, its comparisons, its verdicts) runs here, unchanged. A wrapper stands where the check expects
  the program: it sends the program's inputs over ssh (`--scene`, `--script`, `--input`, the files of `PORT_RESDIR`,
  and with `--cwd` the whole working folder), runs it there with the same arguments and the settings the check gives
  (`RR_*`, `SCENE_*`, `NPCE_*`, `PORT_*`, and the target's own, such as the Vulkan driver), brings back what it wrote
  (`--shots`, `--sound`, `--log`, the working folder exactly), its output and its exit code, and reports its run time
  as measured there (`music.py` judges the audio thread by that time, not by the transfer's). A fault planted in the
  engine (`music.py` and `feature.py --prove`) is built for that machine: cross-built here with MinGW for Windows, sent
  as source and built there for Linux. A target is a small JSON file naming the machine, its folder and its build
  settings (described at the top of `tests/remote.py`). `feature.py` keeps the far machine's own cores busy for its loaded-machine check.
  Each scene suite's plants (a texel, a by-line value, a window's edge, the orders, a period and a level) go through
  the same path, and each failed there as here (What has been run, stage 9).

  ```bash
  python3 tests/remote.py wrap build/remote/win-d3d12.json scene_player.exe build/remote/win-d3d12/scene_player
  ```

  ```bash
  python3 tests/scenes/scenes.py --oracle build/stage9-metal/tests/oracle --core build/beetle-pce/src/mednafen_pce_libretro.dylib --out build/scenes-d3d12 --player build/remote/win-d3d12/scene_player --prove
  ```

  ```bash
  NPCE_REMOTE=build/remote/win-none.json python3 tests/music/music.py --player build/remote/win-none/music_check --out build/music-win --prove
  ```

  `music.py`'s limit checks need a Debug build of `music_check` (a call past a limit ends a Debug build with exit 70,
  and only reports in a Release one: `report.c`). Windows has no FIFO, so `feature.py`'s held write and its
  `write-waits` plant are not run there, and the check says so.
- **A test game for every platform** (stage 9): `tests/scenes/package` packages the scene player with
  `tools/npce-build`, playing its asset `scene.txt` (`look.py --sgx`'s picture) with no command line, read through
  `npce_asset_*`, so it builds with one command for every platform and can be looked at on a phone.

  ```bash
  tools/npce-build ios-simulator tests/scenes/package
  ```

## What has been run

On macOS (Apple clang 21), 2026-11-29:

- The card's image gate: 713 routines, 262,144 B, 0 differing bytes; with one instruction planted it fails
  (27 differing bytes).
- The card's code map check (`cardmap.py --check`), the same output as before it was brought here, and every C file of
  the card compiled on its own (41 files, 0 failed).
- The engine, built headless with no renderer and headless with Metal (`-DNPCE_TESTS=ON`), with no warnings. On
  each, `tests/link --headless --updates 5` saw 5 updates and 5 draws in order and passed; asked for 0 updates it
  fails. The macOS window host on Metal builds and links.
- With stage 1's header: it compiles on its own as C99, C11 and C++11 with no warnings, and the headless build with
  no renderer links with it, with no warnings, and passes `tests/link --headless --updates 5`. The Metal and window
  builds were not re-run with it.

Stage 2, on macOS, 2026-11-29, with the core above:

- 36 scenes (27 COMPARE, 1 DOCUMENT, 8 WITNESS), each built and run on the oracle twice for 60 frames: every pair of
  runs gave the same picture and the same sound, and every picture was the same at frames 59 and 60.
- `--prove`: one texel planted in `tiles-map`'s ROM. It fails: "first difference at pixel (12, 3): #00fc6c and
  #b46c24; 4 of 68040 pixels differ", the four places that tile is shown.
- What Beetle PCE showed: the picture at (12, 3) of 280 x 243 for 256 x 240 at the slowest clock, (2, 3) of 375 for
  352 at the middle, (0, 3) of 560 for 512 at the fastest, (12, 11) for 224 lines; with the layer off and sprites on,
  the border under them, where the document says the backdrop (V-6, DOCUMENT); two-plane sprites at the sprite reading
  setting 1 only, the pattern's bit 0 choosing planes 0-1 or 2-3 as colours 0-3 (V-17); 16 of 24 sprites on a line,
  the first 16 (V-18); grey with 141 levels (C-8); the same picture with the colour encoder's bit 2 set or clear (C-9);
  a 32-step wave at period 256 at 436.6 Hz (P-2 gives 437.0), its two sides apart for 21 ms after it starts, by
  Beetle PCE's staggered volume (P-6).
- The oracle builds with no warnings. The scene player compiles with no warnings; it links from stage 3, its PSG
  calls compiled in only with `PLAYER_SOUND` once the engine has sound (stage 6).

Stage 3, on macOS (Apple clang 21, Apple GPU), 2026-11-29:

- Built with no warnings: headless with no renderer, with Metal and with Vulkan (MoltenVK 1.4.2, opened directly),
  and the macOS window host on Metal. The programs compiled with glslangValidator and spirv-cross from Homebrew, and
  `dxc` from nativeshvc's own git-ignored `build/tools/dxc` (run only), into all three backends' headers.
  `tests/link --headless --updates 5` passes with no renderer and with Metal.
- `scenes.py --player`, on Metal and on Vulkan: all 27 COMPARE scenes match the oracle in 9-bit colour at the
  capture's size; the DOCUMENT scene `layer-off-sprites` shows the backdrop where Beetle PCE shows the border, and
  every one of the 57,164 pixels that differ is that (border on Beetle PCE, backdrop on the engine), no other.
- `--prove` with `--player`, on each: the ROM plant fails (4 pixels at (12, 3)); the clean scene file matches; the
  same texel planted in the scene file fails (4 pixels at (12, 3), the same 9-bit colour as the ROM plant's).
- At 1280 x 960 with the console's shape: shown 1264 x 960 for 280 x 243 at the 256 width (1.3167; 8:7 gives 1.3169)
  and the 512 width, 1270 x 960 for 375 x 243 at the 341 width (1.3229; 6:7 gives 1.3228); texels 4.5 pixels wide,
  each texel edge one mixed pixel, looked at.
- `npce_sprites_events` on five hand-worked cases (overlap, 17 sprites, see-through texels, a half see-through cell,
  a sprite past the 16-cell limit).

Stage 4, on macOS (Apple clang 21, Apple GPU), 2026-11-29:

- Built with no warnings: headless with no renderer, with Metal and with Vulkan (MoltenVK 1.4.2, opened directly: its
  library seen loaded), and the macOS window host on Metal; the programs recompiled for all three backends (`dxc` as
  before, run only). `tests/link --headless --updates 5` passes with no renderer and with Metal.
- `scenes.py --list`: 49 scenes, 36 COMPARE, 3 DOCUMENT, 10 WITNESS. With `--player`, on Metal and on Vulkan, the same
  results: all 36 COMPARE scenes match (stage 3's 27 unchanged, and 9 by line in the rows they hold); `layer-off-sprites`
  as before; `line-layer-off`: in its off lines 11,103 pixels differ, each the border on Beetle PCE and the backdrop on
  the engine (V-6); `four-colour-by-line`: Beetle PCE keeps the picture's first plane choice in every line, equal there
  to the engine's picture with planes 0-1 throughout, where [HU-VDC] gives the change from the next line (V-7).
- `--prove`, on each: the ROM plant and the scene-file plant fail as at stage 3; `line-scroll-x`'s file played clean
  holds, and with its first change's value + 3 fails (8,095 pixels in the rows held).
- What Beetle PCE showed at each change (the compare 64 + n - 1): the scrolls, CR and the display width and start from
  line n; a colour from column 65 or 66 of line n - 1 (the raster interrupt at the start of the line its count names,
  64 at the display's first line: [MAC-PCE]'s reading of V-23), not at the same pixel in every picture (pictures 59
  and 60 differ there in 3 pixels); a display width
  widened back from the line it was written on; with a pixel clock changed within a line, its lines one television line
  higher from there to the picture's end, its last line all border, and on clock 1's lines in its 1,120-wide capture
  the last column unwritten (black); V-5's value + 1 at the line the engine was told (offset 0 in every strip); both
  the layer and sprites off from a line: the backdrop (V-16, OPEN); grey by line: only the lines asked for (C-8).
- `look.py` at 1280 x 960 and 1000 x 777 (the console's shape) on Metal and on Vulkan: no texel of a row a strip does
  not show, no gap in the sprite across its strips' edge at y_sub 128; each plant fails (9,322 and 8,294 blue pixels;
  1,476 and 970 red). Looked at: texels 3.57 pixels wide on clock 0's lines and 2.68 on clock 1's, each texel edge
  one mixed pixel; no row at a change mostly the backdrop.

Stage 5, on macOS (Apple clang 21, Apple GPU), 2026-11-29:

- Built with no warnings: headless with no renderer, with Metal and with Vulkan (MoltenVK 1.4.2, opened directly). The
  renderer has one stencil mode more (`RR_STENCIL_EQUAL_SET`): built and run on Metal and Vulkan; on Direct3D 12 it is
  written and has not been built or run.
- `scenes.py --list`: 68 scenes, 48 COMPARE, 3 DOCUMENT, 17 WITNESS. With `--player`, on Metal and on Vulkan, the same
  results: all 48 COMPARE scenes match (the 36 before, unchanged; and 12 SuperGrafx scenes, in the rows and columns they
  hold); the three DOCUMENT scenes as before; on `sgx-order-value-0` the engine's three orders each draw the picture
  their definition in `api.md` gives. With the ROMs' new code (the controller choice, the marks) Beetle PCE's pictures
  of the PC Engine scenes are the same as at stage 4 but on the line before a colour written within a line in
  `line-palette` and `line-grey` (a WITNESS row there: the write's column moved with the code's timing).
- `--prove`, on each: as at stage 4, and `sgx-windows-a`'s file played clean holds, with window 1's edge 32 columns on
  fails (1,724 pixels); `sgx-order-value-0` with every region at `FIRST_SPRITES_BEHIND` fails against the oracle, and
  `FIRST_FRONT` played as `FIRST_SPRITES_BEHIND`, and `SECOND_SPRITES_BETWEEN` as `FIRST_FRONT`, each fail against
  their definitions (2,112 pixels).
- What Beetle PCE showed: values 0 and 3 the plain order; value 1 `NPCE_ORDER_SECOND_SPRITES_BETWEEN`'s picture and
  value 2 `NPCE_ORDER_FIRST_SPRITES_BEHIND`'s, pixel for pixel, on single-colour content and on random content (S-2
  OPEN: [MAC-SGX] has them the other way round); a window's edge at picture column width - 64 at the slowest clock
  (100 and 180 for 164 and 244) and 14 columns later at the middle one (114 and 194) (S-4); in the margins, entry 0
  wherever the second controller is hidden and 256 where it is shown (S-2's border, OPEN); 16 of 20 sprites a line in
  each controller, the first 16 of each.
- `look.py --sgx` at 1280 x 960 and 1000 x 777 on Metal and on Vulkan: no backdrop outside the blank lines, no blue, one
  mixed pixel at each window edge (also on the 352-wide lines); `--plant seam` fails (3,580 and 2,089 pixels); the plain
  picture's checks and plants as at stage 4. Looked at.
- `npce_sprites_events` for set 1 on a hand-worked list (`SCENE_EVENTS=1` on the player): set 0 overflow 100, hit 30,
  set 1 overflow 200 (18 cells), hit -1 (its first sprite's texels beside the next's), as worked out.

Stage 6, on macOS (Apple clang 21, Apple GPU), 2026-11-29:

- Built with no warnings: headless with no renderer (and as a release build), with Metal, with Vulkan (MoltenVK 1.4.2,
  seen loaded) and the macOS window host on Metal. `tests/link --headless --updates 5` passes, and fails asked for 0.
  The release and unoptimised builds give the same sound files byte for byte.
- `scenes.py --list`: 84 scenes, 56 COMPARE, 4 DOCUMENT, 24 WITNESS. With `--player` on Metal: the 48 picture COMPARE
  scenes match, and the DOCUMENT and WITNESS pictures read as at stage 5. 64 of stage 5's 67 oracle pictures are the
  same byte for byte; three differ only in a WITNESS row where a colour is written within a line (`line-palette`,
  `line-palette-column`, `line-grey`), the write's column moving with the ROM's code again. On Vulkan the 48 match too.
  `--prove` on Metal as at stage 5.
- The sound scenes, on the oracle and on the engine (every engine file the same on two runs):
  - **Held on both sides:** `psg-pitch` (the engine and Beetle PCE within 1 x 10^-5 at periods 256, 112, 1,024, 4,095,
    0 as 4,096 and 16), `psg-wave` (the 32 steps in order: the engine within 0.002 of a step, Beetle PCE 0.29),
    `psg-noise` (rates 0, 15, 25: the engine within 2.3 x 10^-5, Beetle PCE 1.1 x 10^-5), `psg-lfo` (depths 1 to 3 and
    held: the periods within 0.1 of a count on both, the modulation within 0.3%), `psg-direct` (256 values in order:
    the engine's jumps within 0.005 of a step and its rate within 2 x 10^-5, Beetle PCE's jumps within 0.11 through an
    AC coupling the measure found of 7.3 ms), and the DOCUMENT `psg-balance-8` (the engine 21.00 dB, Beetle PCE 22.59).
  - **Held, Beetle PCE's quietest levels recorded:** `psg-level`, `psg-balance` and `psg-silence`. The engine is within
    0.01 dB of every step to 45 dB (0.0099 at most) and silent where Hudson's 2.3 says. Beetle PCE holds to 31.5 dB
    (0.13 dB under, its tolerance 0.146) and from 33 dB does not (0.18 under, its tolerance 0.152): 0.27 at 42 dB,
    0.36 at 45. Its own table (2^(-1/4) a unit, its values truncated to whole numbers, read from `pce_psg.cpp` and
    worked out, not copied) predicts 0.13 at 33 and 0.17 at 45; the rest, up to 0.19 dB, grows as its signal falls and
    is the same for a level, a balance or the PSG's balance at the same attenuation: its arithmetic past the voices'
    counts. The maintainer's ruling (2026-11-29): the engine stays held to Hudson's figures, and Beetle PCE's level past
    32 dB is a WITNESS (P-5's curve OPEN, `hardware-rules.md`), with no tolerance widened. So the split is at 32 dB,
    between the deepest attenuation it held and the first it did not.
  - **Recorded (WITNESS):** Beetle PCE's right side heard 0.59 ms after its left (P-6; the engine the same tick); its
    output above zero as the HuC6280 (off to 0, no jump) and centred as the HuC6280A in the SuperGrafx's mode (P-7; the
    engine centred); noise at rate 31 2.74 dB under rate 30 (the engine 2.44, its rate 31 twice rate 30's; P-8);
    modulation at rate 0 as 256 (1.0916 Hz, 256 giving 1.0924; P-9); periods 5 and less silent (P-10; the engine's
    period 5, 22.4 kHz, 1.05 dB under period 112, and period 4 and less silent); level 2 with a balance of 14 (46.5 dB),
    silent on Beetle PCE, heard on the engine by `hardware-rules.md` P-5's arithmetic (as `api.md` 6.3 now says too); the timer's direct sample at 1,747.63 Hz (T-1's figure gives 1,747.83); stage 2's tone
    at 436.955 Hz, its sides apart for 17 ms after it starts.
  - **Found in Beetle PCE's output:** an AC coupling in two stages (about 9 ms, and about 0.1 s that still settles
    after a direct sample ends); about once a second at periods 4,095 and 4,096 one cycle 41 samples short, its wave
    held near its middle for 9 samples (left out of the pitch, and counted); at each change of level one cycle 1.2
    samples long (its offset moving with its gain).
- `--prove-sound`: period 256 written 257 fails on the oracle (-3.89 x 10^-3) and on the engine (the same), and level
  20 written 21 fails on each (+1.44 dB on the oracle, +1.50 on the engine), each only where planted. The whole suite
  exits 0.
- By hand, headless: a tone's step read by `npce_psg_read` at ticks 0, 1, 2, 3, 10 and 240 is the one worked out (0,
  26, 20, 14, 6, 30); 600 messages sent from `update` are all received by the music code, in order; `npce_picture_read`,
  `npce_sample_load` and `npce_asset_open` called from the music code are each reported, named; with the voice limit
  at 6, voice 6 is reported.
- The device path, with the macOS window host: the scene player's tone ran 180 updates, the engine opened the device at
  its own rate (48,000 Hz), the device's callback took 143,360 samples (2.99 s), and the music code ran 717 ticks at 240
  a second on the device's thread. No one listened to it: whether it sounded right has not been heard.

Stage 7, on macOS (Apple clang 21, Apple M4 Pro), 2026-11-29:

- Built with no warnings: headless with no renderer, with Metal, with Vulkan (MoltenVK) and the macOS window host;
  the two decoders compile with the engine's flags (`decoders.c` quiets their unused-function warnings only).
- `tests/music/music.py --prove` (headless, no renderer): every check met, exit 0.
  - ADPCM: the 20 hand-worked plays (46 codes) agree with the rule as written apart; 53 values heard through the engine
    each within 0.01 of the hand-worked 10 bits, silent after each length; a round trip of 1,200 codes heard as the rule
    decodes them (35.8 dB from the signal); the sixteen rates within 3.6 x 10^-6 of 32,087.5 / (16 - n) Hz (held to
    1 x 10^-5); stop, play on and loop value by value; `npce_voice_read` at 31 ticks as worked out; 16-bit and step
    values, volume 128 and 64, a fade within 3.7 x 10^-9 of its line; both limits reported.
  - The player at each file's own rate: WAV and FLAC (48 kHz stereo, 44.1 kHz mono) equal their PCM exactly, whole, from
    a frame, looped (4 joins, each frame N - 2, N - 1, then `loop_from`, `loop_from` + 1) and paused (frames 0 to the
    end once each, 24,000 or 22,050 samples of silence between), and equal to the engine's own straight decode;
    `npce_track_read` as the timeline gives it in every update of every run; volume 128 within 1.9 x 10^-9; stop,
    close, a fade of 500 ms within 3.7 x 10^-9; the runs twice, the same files byte for byte; an MP3 and an Ogg Vorbis
    file refused (id 0, "not a WAV or FLAC file").
  - Other rates to 48 kHz (22.05, 32, 44.1 and 96 kHz, mono and stereo): a tone's level within 0.0003 dB, the rest of the
    output 89.9 to 93.8 dB under it, its frequency within 1.1 x 10^-11, its length as the rates say, the position
    floor(n x rate / 48,000) every update.
  - The audio thread: with the decoder made slow (40 ms a piece) and the headless wait out, the mix ran 3.5 s of sound in
    0.19 s where the decoder needed at least 1.40 s, every sample the next frame or silence, and the silence reported
    sample for sample; the decoder stalled 30 ms once in a 60 s loop: one gap, then 2.1 million frames on from where
    they stopped, the silence reported exactly; with the headless wait kept, every frame, in 1.9 s.
  - `--prove`: ADPCM's step 24 as 158 fails the hand-worked values and the round trip; a loop one frame late fails every
    loop run of both formats; a decoder losing a frame each read fails every run (76 checks); a decoder reading short
    and losing nothing passes all.
- The scene suite with `--player` on Metal: 84 scenes, 56 COMPARE held, 4 DOCUMENT and 24 WITNESS as at stage 6, exit 0;
  the PSG's 17 engine sound files the same as stage 6's byte for byte; `--prove` and `--prove-sound` exit 0 as at stage 6.
- The macOS device, with the window host: the 3 s WAV played to its end at 48,000 Hz (`npce_track_read` frame 143,999,
  ended), the music code ticking 239 times, 512 samples (one callback) of silence waiting for the decoder to start the
  play; with a decoder made slower than real time (150 ms a piece of 4,096 frames), the device still took 197,120
  samples in 4.1 s and the music code ticked 247 times, while the player reported 86,016 samples of silence in 25 gaps
  and the music advanced only as the decoder gave it. No one listened.

Not run: Direct3D 12 (its shaders are compiled, and its new stencil mode written; it cannot be built or run here);
Vulkan on anything but MoltenVK; a window's pictures (the window host builds and played sound; pictures were read
headless); listening to the sound; the hosts' new device rate on iOS, Android, Windows and Linux (written, not built);
the music player's Android file access (`funopen` over the asset: written, not built); the oracle on Linux or Windows;
ADPCM in Beetle PCE (it needs the CD unit, so a System Card image and a disc image; no disc image of this project's own
was made). Every host but macOS and headless.

Stage 8, on macOS (Apple clang 21, Apple M4 Pro), 2026-11-30:

- Built with no warnings: headless with no renderer, with Metal, and the feature check packaged as a macOS app on the
  window host with Metal (`tools/npce-build macos tests/feature`, a release build). The Windows file code
  (`host_win32.c`, with `files.c` and `input.c`) compiles with MinGW-w64 with no warnings; it was not linked or run.
  `tests/link --headless --updates 5` passes on both builds, and fails asked for 0.
- `tests/feature/feature.py --app ... --prove`: all 41 checks met, headless and in the app.
  - The replay: 300 updates, every one's input and text as tabled (613 checks a run headless), twice, the logs the same;
    the 13 window pixels as worked out (the border both sides, above and below, both pixel widths).
  - Timing: two runs with random sleeps in update, draw and 16 jobs an update, with 14 busy processes on the 14 cores
    (1.3 to 1.7 s each), and the app's window run (300 updates in 7.15 s, at 60 a second, with its own
    catching up), each log the same as the plain run's byte for byte.
  - Saves: 70,000 bytes read back in the next run; the limit's four refusals, each line as tabled; the folder after it
    as tabled, and in a new run its 331,072 bytes counted at start; the write held on a FIFO: `npce_save_write` returned
    in 0.002 ms and the game ran 69 updates while the write waited, the write after it not on disk until then.
  - The app: assets from the bundle; saves in Application Support; `npce-feature-save` beside the `.app` with the flag,
    carried over once; the fallback with the folder holding the `.app` made read-only, its line printed; `save` beside a
    bare executable. Nothing left in Application Support after.
  - Each of the 13 plants failed: the late line (2 checks), the four controllers (2), the lost movement (2), the border
    (2), the short write (8), the second writer (5), no limit (4), no count of the folder (3), the waiting write (1: 0
    updates while it waited, 3 s), the short asset (1), the missing asset's handle (1), `<id>-saves` (6), the game's
    real time (its log differed).
- The scene suite with `--player` on Metal: 84 scenes, all 56 COMPARE held, 4 DOCUMENT and 24 WITNESS as at stage 7,
  exit 0; `--prove` and `--prove-sound` exit 0, each plant failing with the same numbers as at stage 7.
- `tests/music/music.py --prove`: every check met, each plant failing (or, `split`, passing) as at stage 7, exit 0.

Not run at stage 8: Windows, Linux, iOS and Android (their input and file code is copied and unbuilt, but for the
Windows file code compiled); a real controller (a DualShock 4 is paired with this Mac but was not connected, so no
controller's buttons, names or labels were read from a device); touch; the mouse on a device (the pointer was
replayed, not moved); typing on a device (replayed keys typed); the scene suite on Vulkan (the picture's drawing did
not change; `npce_window_to_picture` reads the CPU's rows).

Stage 9, 2026-11-30: built on this Mac (Apple clang 21, MinGW-w64 GCC 16 for Windows, Xcode 27.2, NDK) and on the Linux
machine (GCC 15), run on the Mac, on a Windows 11 machine (an AMD Radeon RX 6950 XT, driver 26.9.2, a desktop signed
in) and on an Ubuntu 26.04 machine (GNOME on Wayland, its GPU reached through Hyper-V's GPU partition). Both are virtual
machines: no frame rate of theirs is a real machine's, and none is given. The checks ran here, the engine there
(`tests/remote.py`, Checks); the oracle ran only here.

| Platform, backend | Built | Scenes: 56 COMPARE | `--prove` | Sound scenes, `--prove-sound` | Pictures against Metal's | `music.py --prove` | `feature.py --prove` | A window |
|---|---|---|---|---|---|---|---|---|
| macOS, Metal | yes, no warnings | all held | every plant fails | held; 17 files as stage 8's | (the reference) | met | met, with the app | the app's replay |
| macOS, Vulkan (MoltenVK) | yes, no warnings | all held | every plant fails | held; the same 17 files | 62 of 62 the same | (headless: no renderer) | (headless) | not opened |
| Windows, Direct3D 12 (AMD) | yes, no warnings | all held | every plant fails | held; the same 17 files | 62 of 62 the same | met | met; the held write not run (no FIFO) | seen |
| Windows, Vulkan (AMD) | yes, no warnings | all held | every plant fails | held; the same 17 files | 62 of 62 the same | (as above) | (as above) | seen |
| Linux, Vulkan (Mesa's lavapipe) | yes, no warnings | all held | every plant fails | held; the same 17 files | 62 of 62 the same | met | met | seen |
| Linux, Vulkan (dzn on the AMD RX 7900 XT) | yes | not run: the driver fails (below) | | | | | | |
| iOS Simulator, Metal | yes, no warnings | | | | | | | the picture drawn, the screen black (below) |
| iOS device | yes, no warnings | not run: no device | | | | | | |
| Android emulator, Vulkan (SwiftShader) | yes | | | | | | | seen |

- **Direct3D 12 had never been built.** It compiled with no error or warning, stage 5's stencil mode with it, and drew
  every order on `sgx-order-value-0` as its definition gives on its first run. It runs on the system's default adapter,
  which a probe of DXGI's adapters showed is the RX 6950 XT (8 samples a pixel for the screens' format).
- **The pictures of every backend are Metal's.** At the console's size (the scenes) all 62 engine pictures of each
  backend are Metal's byte for byte. At window sizes that are not the console's (`look.py`, 1280 x 960 and 1000 x 777,
  plain and SuperGrafx, which passes on every backend, each of its plants failing on each), Direct3D 12 and Vulkan on
  AMD are the same as each other and differ from Metal's in 4,103 to 10,068 pixels, by up to 64 of 255: every one of
  those pixels was read as a pixel two or three of the picture's colours share, in quarters on Metal and in eighths on
  the others. That is the samples a pixel: 4 on this Mac's GPU, 8 on the AMD card and on lavapipe (nativeshvc found the
  same). Lavapipe differs from AMD in 301 to 601 pixels of three of the four pictures, each by 1 of 255 (an 8-sample
  resolve rounding a half differently).
- **Sound.** Every engine sound file of the 17 sound scenes is the Mac's byte for byte on every backend and machine
  (x86-64 Windows and Linux against arm64 macOS). `music.py --prove` met every check on Windows and Linux, the slow
  decoder's run timed there (0.14 s Windows, 0.07 s Linux, where the decoder needs at least 1.40 s). A device opened at
  its own rate: Windows (WASAPI) 48,000 Hz in a window; macOS 48,000 Hz; the iOS Simulator 48,000 Hz. Linux opens ALSA's
  default device at 48,000 Hz, as written (it does not ask the device). Android asked AAudio for the device's rate; the
  rate it gave was not read. No one listened, on any machine.
- **Input and saves.** `feature.py --prove` met every check on Windows and Linux, headless, every plant failing; the
  loaded-machine check ran with every core of each machine busy (16 on Windows, 2 on Linux). On Windows the write held
  on a FIFO, and the plant only it catches (`write-waits`), are not run: Windows has no FIFO. The feature game's replay in
  a window, on Windows (Direct3D 12 and Vulkan) and on Linux, wrote the same log as the headless run.
- **One command a platform.** `tools/npce-build` packaged the test game (`tests/scenes/package`) for headless, macOS,
  iOS, the iOS Simulator (a platform added: `ios` builds for a device only), Windows on Direct3D 12 and on Vulkan,
  Android, and Linux (on the Linux machine, with `NPCE_VULKAN_INCLUDE` naming headers sent there, as none are
  installed; the tool now takes that variable), and the feature game for macOS, Windows (both) and Linux. The engine
  builds with no warnings on each; Android's NDK marks `strtok` deprecated, which the test player uses (18 warnings,
  in `tests/scenes/player.c` only).
- **Seen in a window.** Windows: the test game's window on the desktop on Direct3D 12 and on Vulkan, captured: the
  picture right. Linux (Xwayland on GNOME, lavapipe): the window's own pixels read back: the picture right, in a window
  the window manager fitted to its 1024 x 768 screen. Android emulator: the picture right, upright and turned a
  quarter. The iOS Simulator: below.
- **Faults found and fixed, each from its error:**
  - The headless Windows programs would not start (0xC0000135, a DLL not found): MinGW's threads library was a DLL,
    `-static` being given to the window host only. Every Windows build is now static (`CMakeLists.txt`).
  - GCC 15 warned that the save folder's copy could cut a path (`host_posix.c`): a path too long for its buffer
    named another file. Each path is now checked and a save that does not fit is not carried (also in `host_win32.c`).
    The same class in the Linux host: a node's name in `pad_evdev.c` (its slot's path was 40 bytes for a 48-byte path)
    and the save folder from `XDG_DATA_HOME` or `HOME` (`host_linux.c`), which now says so and stops rather than save
    in a cut folder.
  - The Windows window was three times the picture with nothing keeping it on the screen: at 243 lines on a 768-line
    display it ran under the taskbar and off the screen (seen). It is now at most the monitor's work area, the
    picture's shape kept, centred (seen fitted).
  - The iOS Simulator's SDK has no presented handler (`addPresentedHandler:`, `presentedTime`): the Simulator did not
    build. On the Simulator `rr_metal.m` now leaves it out.
  - Android's `files.c` called `funopen`, which bionic declares only under `_BSD_SOURCE`: Android did not build (so
    stage 7's Android file access had never compiled). It is defined there now.
- **Not run, and why:**
  - Vulkan on dzn (Linux): the Linux machine's kernel driver for the GPU partition fails every hardware queue it is
    asked for (`dxgvmb_send_create_hwqueue ... c0000001` in its kernel log, since its boot, and in the boot before), so
    Direct3D 12 under dzn removes its device and dzn crashes in `vkEnumeratePhysicalDevices` (a backtrace: in
    `dzn_physical_device_create`), as `vulkaninfo` does. It is outside the engine and needs the host machine's GPU
    partition seen to; Vulkan on Linux ran on lavapipe instead.
  - The iOS Simulator's screen: the test game runs, its frame has 95 draws, every command buffer completes with no
    error, the layer is in the view at the drawable's size (874 x 402 points, scale 3), and the drawable's own texture,
    read back, holds the right picture; but 11 of 12 captures of the Simulator's screen were black (one, early, showed
    the picture). Pacing was ruled out (the same at 16 ms and 150 ms a frame). Why the screen does not show the
    drawable is not known: open, for the maintainer.
  - A real iPhone or Android phone, a real controller, touch, the mouse and typing on a device.
  - Vulkan in a window on macOS; any window's frame rate (both machines are virtual).
  - Listening to the sound anywhere.
  - Once, with three suites and the feature check running on the Windows machine at once, one Direct3D 12 run took
    longer than the suite's 120 s for one picture; run alone the whole suite passed. Its cause was not found.

Stage 10, on macOS (Apple clang 21), 2026-11-30, headless:

- `tests/modules/modules.py --prove`: the engine and `npce_songs`, `npce_font` and `npce_canvas` build with no warnings
  from a configure that names no card image; the scan finds nothing; the song through the engine the same twice (288,000
  bytes), its pitch 440.3965 and 440.3972 Hz against period 254's 440.3968, its second note -5.9999 dB from its first,
  its length 1.010958 s against 1.010971 s, its second note from 0.503 s against 0.502911 s; the checks of this
  project's own and against the record all pass (120,000 song steps, 131,072 glyph lookups, 8,000 drawing calls); all 16
  plants fail as they must. With `NPCE_CARD_IMAGE` pointed at no file, the checks against the record and their plants
  are skipped, each saying so, and the rest pass.
- The suites as at stage 9, rebuilt with the modules in the tree: `scenes.py --player` (56 COMPARE, 4 DOCUMENT, 24
  WITNESS) on Metal, `--prove`, `--prove-sound`, `music.py --prove` and `feature.py --prove` (the macOS app rebuilt), all
  passing.
- The test programs have ids of their own: the scene player `npce-scene` (it was `scene`, nativeshvc's test player's
  too, so on a machine with both the two shared a settings folder), `tests/link` `npce-link`, `music_check`
  `npce-music-check`; `feature` was already `npce-feature`, `songs_play` is `npce-songs-play`.
- Not run: any host but macOS headless for the modules (the libraries are plain C over the API, and were not built for
  Windows, Linux, iOS or Android); listening to the song; Beetle PCE as a witness: the modules' results are what the card's
  own code wrote, which its record's C rebuilds byte for byte and runs here, and making the card run its routines in the
  reference needs a disc image of this project's own to boot a program that calls them, which was not made.

Stage 12, on macOS (Apple clang 21), 2026-11-30, headless:

- `tests/kit/kit.py --prove`: the record's 81 jump table entries, 21 `psg_bios` and 17 `grp_bios` commands (their
  numbers read from the card's tables), each with one row of `docs/system-card.md` and none other; every name the
  guides give declared; the 13 examples compile with warnings as errors and link; the math example the same as the
  record's routines on every case run and the card's sine and arctangent tables; `npce-find-hardware` on the record's C
  (5,045 lines, 44 kinds), on every entry's call (all 119 rows printed), and nothing on the engine's `src` or the
  examples; `npce-check` on 16 sound scenes, the same at every tick and the same sound byte for byte. All 13 plants
  fail.
- The suites as at stage 10, rebuilt: `scenes.py --player` on Metal (56 COMPARE match), `--prove` and `--prove-sound`,
  `music.py --prove`, `modules.py --prove` and `feature.py --prove` headless, all passing. Not run: `feature.py`'s half
  in the macOS app (`--app`), which was not rebuilt.
- Not run: `npce-check` on a game's recordings (no game is converted), and the tools on any host but macOS.

Stage 17, the drawing pipeline, on macOS (Apple clang 21), the Windows machine (AMD) and the Linux machine, 2026-11-30:

- Built with no warnings: headless with Metal, with Vulkan (MoltenVK) and with no renderer; the Windows checks cross-built
  here (Direct3D 12 and Vulkan), the Linux ones built there. The programs' three forms made by `src/render/shaders/build.sh`
  with nativeshvc's `dxc`.
- `tests/draw/draw.py`: `features`, `mesh`, `depth`, `pixel` (at the screen's size, 640 x 360 and 360 x 640) and `place`
  pass on Metal, Vulkan (MoltenVK), Direct3D 12, Vulkan on Windows (AMD) and Vulkan on Linux (lavapipe). `--prove`: all 15
  plants fail what they must on Metal; 14 on Direct3D 12 (the `--shots` plant is not run through `tests/remote.py`).
  Two of my own expectations were wrong before any engine change and were corrected from the pixels: a sprite seen past a
  line's width (`sprites_clip` 0, `api.md` 3.1), and a line count in `pixel.c` at a window size (300 x 500) where a list
  pixel is 1.17 window pixels, too narrow for a line to cover a pixel's samples whole; that size was replaced by 360 x 640.
  One plant first passed: `depth.c`'s scenario 34 drew at one sample, so into a side target, not the pass the plant moves;
  it now asks for the picture's samples and the plant fails it.
- Between backends: Metal and MoltenVK the same picture for picture; Direct3D 12 and Vulkan on the AMD GPU the same; Metal
  against the AMD GPU and lavapipe, differences only at a geometric edge's pixel (4 samples against 8: at most 32 of 255),
  at a list place that falls on a whole number (`pixel.c`'s shader's `floor`, which the check leaves to rounding), and in
  `depth.c`'s cases marked "shows" that rounding decides (coplanar floors without bias, the far pair in NEAR_0).
- The 56 COMPARE scenes on Metal and Direct3D 12: verdicts the same as before the stage, every one of the 62 engine
  pictures the same byte for byte on both; `--prove` and `--prove-sound` fail every plant there. `music.py --prove`,
  `feature.py --prove` (with the app), `modules.py --prove` and `kit.py --prove` pass on macOS.
- The examples, from their replays, headless with Metal and with no renderer, with no `PORT_RESDIR` (their files and
  shaders from their packages): Glowjar `8e4d43b60d2e24d6`, Driftwood `a896abdcb13766ca`, the same as before the stage.
  Their pictures looked at, at the screen's size and at 1,280 x 720: the far sky's hills, stars and moon; the title's
  crystals.
- Not run: a window for this stage (the pictures are headless reads), a phone, the examples on Windows and Linux.

