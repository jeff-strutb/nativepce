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

## Where it stands (2026-11-29)

**The engine is partly built.** Its API is written, and the picture of one layer and one sprite set (stage 3), its
changes by line (stage 4) and the SuperGrafx's second set, windows and orders (stage 5) are built; sound and the music
player are not. What is here is stages 0 to 5 of the plan:

- **The plan,** approved: [docs/native-engine-plan.md](docs/native-engine-plan.md). It says what is settled, what is
  open, and what each stage is done by.
- **The layers that know nothing of any console,** copied from nativeshvc at `c024932` and renamed: the renderer
  (`src/render`: Metal, Vulkan, Direct3D 12), the hosts (`src/host`: macOS, iOS, Windows, Linux, Android, headless),
  the loop, jobs, files and input (`src/engine`), the resampler (`src/dsp`) and the build tools. Nothing of the
  PC Engine is written on them. The renderer keeps only its own three programs; nativeshvc's SNES picture programs
  were not brought.
- **The hardware's rules and the API (stage 1), for review:** [docs/hardware-rules.md](docs/hardware-rules.md), every
  rule of the hardware in scope with its source, some marked OPEN where the sources disagree;
  [docs/api.md](docs/api.md), version 1.0, which maps every rule to a call or retires it;
  [docs/contract.md](docs/contract.md); and the header, [include/npce/npce.h](include/npce/npce.h), which declares all
  of 1.0.
- **The picture (stage 3):** `src/engine/picture.c` (the calls of `api.md` 3.1 to 3.4 and their
  objects) and `src/engine/compose.c` (the picture as the renderer's draws), with the engine's programs in
  `src/engine/shaders` (GLSL, compiled for every backend by `src/render/shaders/build.sh`). Tile sets, maps and the
  palette are textures on the GPU and only changes cross; the layer is an instance a tile, sprites an instance a piece,
  priority is depth, the first sprite to show a pixel keeps it by a stencil bit, the backdrop and border are rectangles
  of their palette entries. Everything is drawn at the window's resolution; nothing makes a picture of the console's
  size. Not built: grey (no settled rule, C-8), an image or draw list as a layer (section 4). A colour's 3-bit step is shown at n x 255 / 7 (the engine's own rule, open for the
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
  section 3's table). One pass. The renderer's new stencil mode is written for Direct3D 12 but not built or run there.
- **A temporary stand-in for the sound** (`src/engine/stub.c`): no sound until stage 6. The calls of sections 4 and 6
  onward are declared and not yet defined.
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

## No emulation, and no BIOS

No bus, memory mapper, emulated processor, chip model, interrupt or console clock. The engine follows the PC
Engine's rules for how things look and sound, because those rules are the console's output.

A CD game reached the machine through a System Card. NativePCE keeps no card's interface: a BIOS re-implemented
behind its old entry points is an emulator's technique, and its calls name sectors, tracks and banks. A converted
game calls the engine's own capabilities, as a converted SNES game stopped writing registers. Only the cards' real
shared code, such as Hudson's PSG music player and the font, is converted, as optional modules a game links if it
used them.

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

You supply the card image; none ships. Place it in `references/`, which is not tracked:

```
references/[BIOS] Super CD-ROM System (Japan) (En) (v3.0).pce
    SHA-1  79f5ff55dd10187c7fd7b8daab0b3ffbd1f56a2c     262,144 bytes
```

`./setup.sh` fetches and builds the pinned assembler inside the repo. [cards/super-3.0-j/README.md](cards/super-3.0-j/README.md)
has the card's standard, what is known of it, and its tools: `cards/tools/image.py` rebuilds the image and must give
0 differing bytes, and `cards/tools/cardmap.py` finds the card's code from the image alone.

## Layout

    src/render, src/host     the renderer and the hosts, copied from nativeshvc
    src/engine, src/dsp      the loop, jobs, files, input, the picture and its programs, the sound's stand-in; the resampler
    include/npce             the API's header, 1.0
    tests/                   the checks: link (the loop runs), oracle (a test ROM on Beetle PCE), scenes, look
    cards/                   the System Card records, one folder per card, and their tools
    docs/                    the plan, the hardware's rules, the API and its contract
    tools/                   npce-build, npce-shaders, npce-icons, npce-padmap
    references/              your card images (not tracked)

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
- **The look** (`tests/scenes/look.py`): a picture with several changes by line, drawn at window sizes that are not
  the console's, with colours chosen so that a texel from a row a strip does not show (blue), or a gap in a sprite
  across a strip's edge at a fraction of a line (red), cannot hide; `--plant blue` and `--plant red` show each check
  failing. It writes a PNG of each size to look at. With `--sgx` the picture has the SuperGrafx's second layer behind
  the first, a window whose edge changes by line, and a region at a non-plain order (drawn by stencil); it checks that
  the backdrop shows nowhere but the blank lines, which a seam at a window's edge or between strips would break, and
  `--plant seam` (a region one column wide hiding both sets) shows the check failing. The sprite check (red) is the
  plain picture's: with `--sgx` the second layer covers the backdrop behind the sprite.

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

Not run: Direct3D 12 (its shaders are compiled, and its new stencil mode written; it cannot be built or run here);
Vulkan on anything but MoltenVK; a window (the window host builds; pictures were read headless); the engine's sound
(stage 6); the oracle on Linux or Windows; any sound standard
(decision D); ADPCM, which in Beetle PCE needs the CD unit, so a System Card image and a disc image (stage 7). Every host but macOS and headless.
