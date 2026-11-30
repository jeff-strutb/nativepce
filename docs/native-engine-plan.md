# NativePCE: architecture and plan

**Status: approved by the maintainer, 2026-11-29. Stages 0 to 2 are done; stages 3 to 5 are built and their checks
are met on Metal and Vulkan (MoltenVK), not on Direct3D 12; stage 6 is built and its checks are met; stage 7 is built
and its checks are met; stage 8 is built and its checks are met on macOS and headless, and at stage 9 on Windows and
Linux; stage 9 has built every platform and run each where this Mac and two test machines allow, with what was not
run listed (section 9); stage 10's three modules are built and checked on macOS headless; stage 12's integration kit is built and checked
on macOS headless; API 1.1 (the room left and the list of saves, section 9 after stage 12) is built and checked on
macOS headless; API 1.2 (what writing the examples found, section 9 after API 1.1) is built and checked on macOS, in the
app and headless; stage 15's two examples are built for every platform and run on macOS, Windows and Linux (section 9); stage 17's drawing
pipeline is built and its checks are met on Metal, Vulkan (MoltenVK, AMD on Windows, lavapipe on Linux) and Direct3D 12,
its overlays blended, as nativeshvc's (the maintainer, 2026-11-30) (section 9). Decisions 1 to 4 (section 2) and A to C and E to I
(section 10) are settled. Decision D is settled too. No decision is open.**

## 1. What NativePCE is

> NativePCE is a native engine for decompiled PC Engine games. It provides what the PC Engine provided, natively,
> with zero emulation. A game uses it once its C is converted to native code calling NativePCE's API. Games that
> are not converted can still be played from their original card or disc in any emulator.

It is nativeshvc's counterpart for the PC Engine family: HuCard, CD-ROM², Super CD-ROM², Arcade Card and
SuperGrafx. It carries one thing nativeshvc has no counterpart for: the System Cards, as decompiled records.
What the cards did for a game the engine does natively, through its own calls; no card's interface is kept.

## 2. Settled (the maintainer, 2026-11-29)

1. **Shared code is copied.** NativePCE starts from a copy of nativeshvc's console-agnostic layers and owns them.
   nativeshvc and its two games are not touched.
2. **The System Card is a record, and no card's interface is kept** (revised the same day; it first read "a
   record and a native library"). `syscard/` moves in from rondoofblood as the record (bit-exact assembly,
   behaviour-exact C, the image gate). There is no native System Card library and no call by Hudson's names: that
   would be a BIOS re-implemented behind its old entry points, which is an emulator's technique, and its calls name
   sectors, tracks and banks. A converted game calls the engine's own capabilities. Only the card's real shared
   code (its PSG player, its font and text drawing, perhaps its drawing routines) is converted, as optional
   modules with plain interfaces (section 8).
3. **Hardware in scope for the first complete engine:** HuCard, CD-ROM² and Super CD-ROM², Arcade Card,
   SuperGrafx, and the 6-button pad, multitap, mouse and Memory Base 128.
4. **Licence:** the engine, its tools, documents and examples are AGPL-3.0. Under `cards/`, no ownership of the
   reconstructed cards is claimed, and everything there that is the maintainer's own (the names, comments and
   notes in the records, and the card tools) is CC0 1.0, as in rondoofblood (`cards/NOTICE`, `cards/LICENSE`).
   No card image ships. A card image is needed only to check a card's record (its image gate, and a check of a
   module against the record's own C); the engine and its modules never need one (the maintainer, 2026-11-30: "We
   don't need system card images if we are providing equivalent native functionality"). A module takes its data
   from the game, as the music player takes the game's sound files.
5. **The basis is the hardware, not a game.** The engine is written from the PC Engine's published
   documentation and reverse engineering, with Beetle PCE as the reference. No game's use is the metric for what
   the engine has or how it is checked. Rondo of Blood is simply the first game that will be converted to it.
6. **The Arcade Card needs nothing in the engine.** It was a System Card 3.0 with 2 MB more RAM, reached through
   four ports that each walked an address (base, offset, automatic step), and a small shift register. Natively
   that memory is ordinary memory and the ports are ordinary indexing, so a game written for it converts like any
   other. It is supported by there being no machine to add it to.
7. **Running is free.** Builds, checks and tools are run without asking. Commits and pushes are asked for.
8. **Music files:** WAV and FLAC only (decision J, revised 2026-11-29).

## 3. What nativeshvc taught (read from its tree at `c024932`, API 6.15)

| Learning | Where it is recorded | What NativePCE does with it |
|---|---|---|
| The first console was a hardware model (bus, register numbers, DMA engines, a master clock) and all of it was deleted | `native-engine-plan.md` appendix A, stage 2 | The API is written first, with no register, port or address in it. No bus is ever built |
| The first renderer ran the console's rules per pixel in a shader. It was emulation, and 45 to 60 ms a picture on a phone. 6.0 replaced it | plan stage 3 | The picture is native geometry and GPU state at the window's resolution from the first commit: instanced tile and sprite quads, priority as depth, per-line changes as strips of rows |
| `rr.h` and `host.h` know nothing of any console | `nativeshvc.md` | They are what is copied. The PC Engine is written only in `src/engine` |
| The API grew 6.0 to 6.15, each minor from a real game's need (Aladdin: offset-per-tile on the wrong lines, `blank_hides_sprites`, `nshvc_voice_sample`) | plan, "what has been run" | Minors are expected here too, when a converted game finds a gap. But the API is written from the hardware's rules, never fitted to one game (section 2, decision 5) |
| "The engine is never changed for one game" | `conversion-guide.md` section 8 | Kept as a rule |
| Checks live outside the engine; each is shown able to fail first; a scene that differs by design is listed KNOWN, never passing | plan stage 10 | Kept. The scene suite and oracle are built before the picture (stage 2), not after |
| The console's rules are held to an emulator at the console's size, byte for byte. A game's pictures at the window's size are looked at, not compared | README, Checks | Kept |
| A converted game's timing differs from its ROM's (no slow frames), so its sound was compared in loudness only | plan, Sound | The sound check is designed around this from the start (decision G) |
| Limits are settings a game chooses; by default there are none | README | Sprites a line, the PSG's 6 channels, ADPCM's 64 KB |
| Music code runs on the audio thread and never waits, locks or allocates | `conversion-guide.md` section 3 | Kept. Here it matters more: the card's PSG player is such code |
| Blended drawing was designed and shelved; coverage is a whole number of a pixel's samples | plan, Open | Inherited as it is |
| Not run on nativeshvc: a window on Windows or Linux, a real phone | README | Inherited as not run. Stage 13 lists them again and does not claim them |
| Every document says what has been run and what has not | all | The standard for these documents |

## 4. What is different on the PC Engine

- **The picture is smaller.** One background and one sprite set, with no windows, colour maths, mosaic or
  Mode 7. `compose.c` (2,621 lines on the SNES) is mostly not needed. SuperGrafx adds a second background and
  sprite set, two windows and a priority table.
- **The picture's width is the game's.** The dot clock gives about 256, 352 or 512 pixels a line, and a game can
  change it between pictures and by line. Pixel shape changes with it.
- **Raster interrupts are everywhere.** They become the per-line table, as HDMA did.
- **One processor ran everything,** sound included. There is no sound CPU to convert: a game's sound driver is
  already its own C, and becomes its music code.
- **No disc.** No converted game reads a CD, so the engine has no drive, no sectors and no CD-DA (the
  maintainer, 2026-11-29). A game's data is its packaged assets, as on nativeshvc. Its music is sound files it
  brings, such as its CD audio ripped to FLAC, which the engine plays. That player and ADPCM are new engine work:
  nativeshvc plays samples a game gives it as BRR or 16-bit PCM from memory, and decodes no sound file.
- **The System Card.** A layer between game and machine that the SNES never had. Natively the layer goes: its
  device calls are to a CD game what register writes were to a SNES game, and are converted the same way.
- **Sound has no native rate.** The SNES's DSP made 32,040 samples a second by rule. The PSG is a divider on a
  3.58 MHz clock (decision D).

## 5. Principles

nativeshvc's eleven, unchanged in meaning:

1. The engine does what the console did. The game does what the card or disc did.
2. The game says what it means. It never names a register, address or port.
3. The engine owns the loop.
4. No platform code in a game.
5. Zero emulation: no bus, mapper, emulated processor, chip model, interrupt or console clock.
6. No console speed.
7. No modes; limits are settings.
8. Threads by design.
9. The GPU makes every pixel.
10. A new platform is one host and one renderer interface.
11. Low specs first.

And one more:

12. **No BIOS.** The engine has no System Card entry, name or version in it, and neither does a converted game.
    A module converted from a card's shared code uses only the engine's public API, as a game does.

## 6. What the engine provides, and what replaces what

| On the PC Engine | On the engine |
|---|---|
| Reset, main loop, waiting for vertical blank | `npce_game`, `npce_run`, return from `update` |
| MPR registers, `TAM`/`TMA`, RAM banks, Super System Card RAM, Arcade Card RAM and its four ports | Ordinary C memory. The engine provides nothing; the conversion guide says how |
| VDC tiles and BAT (32 to 128 by 32 or 64), scroll, background and sprite enable | Tile sets, maps, a layer |
| Sprite table (64 sprites, 16 to 32 wide, 16 to 64 tall, in front of or behind the background) | A sprite list; 16 a line and the overflow and sprite-0 flags as settings and reads |
| VCE palette (512 entries, 9-bit), dot clock, the colour-burst bit | Palette writes; the screen's width and shape |
| Raster interrupt, mid-picture register writes | A table of values by line |
| SuperGrafx: second VDC, the priority controller's windows and order | A second layer and sprite set, two windows, the order as a setting |
| PSG: 6 wavetable channels, noise on 5 and 6, LFO, per-channel and master balance, DDA | Voices with a 32-step wave, noise, modulation and balance; DDA as a sample voice |
| Timer interrupt driving a sound driver | The music code's tick rate |
| CD data reads | The game's packaged assets (`npce_asset_open`), as nativeshvc has them. No disc is read |
| CD-DA play, pause, search | A music player over sound files the game packages: play, pause, stop, loop, a place to start from, volume. Subcode goes |
| ADPCM: 64 KB, sixteen rates from about 2 kHz to about 32 kHz, play, stop at length or play on (repeat was the System Card's doing, not the chip's) | Sample voices decoded by the chip's rule, with a loop at the end as a setting (`hardware-rules.md` A-3 to A-5) |
| The fader | The music player's and the voices' volume |
| Pad, 6-button pad, multitap, mouse | Devices as they are; the game maps them |
| Backup RAM, Memory Base 128 | Native save files (decision C) |
| Loop, threads, jobs, display, profiling, hosts, build | As nativeshvc has them, copied |
| The drawing pipeline: images, draw lists, game shaders, meshes, overlays | Brought across from nativeshvc at stage 17, not copied at stage 0: in nativeshvc they live in the files that draw the SNES's picture, which were rightly left behind (this plan wrongly listed them as copied and gave them no stage until stage 15's examples found them declared and defined nowhere). An image or a draw list takes a layer's place in this engine's picture (README, The drawing pipeline) |

## 7. Repository layout

    include/npce/npce.h      the engine's API
    include/npce/            one header per optional module (the PSG player, the font)
    src/engine               loop, jobs, picture, compose, sound, music, input, files, inspect, shaders
    src/render, src/host     copied from nativeshvc
    src/dsp                  the resampler
    src/modules              the optional modules converted from the cards' shared code
    cards/                   the records, one directory per card image
      super-3.0-j/           today's rondoofblood/syscard: asm, src, include, config, docs
      tools/                 cardmap, draft, huc, image, ramnames, typedrec, shared by every card
    docs/                    api, contract, nativepce, conversion-guide, cards, pce-decomp-learnings,
                             native-engine-plan, architecture.svg
    examples/                section 9, stage 15
    tests/                   scenes, oracle, feature checks
    tools/                   npce-build, npce-find-hardware, npce-shaders, npce-icons, npce-check
    references/              the user's card images (not tracked)

## 8. The System Card

**What exists** (rondoofblood `a4d7d2fc`): 713 routines, 31,965 B of distinct code in banks 00 to 04 and 17,
M1 and M2 100%, the image rebuilding with 0 differing bytes. Its C reaches RAM through a typed access layer in
which "for the native port only the bodies of RD8 and WR8 change" (`card_access.h`), and its one public header,
`syscard.h`, is typed functions that still return registers and flags (`CardExit`).

**The move.** `syscard/` comes across with its history, read from rondoofblood's public history. This project
changes nothing in rondoofblood (the maintainer, 2026-11-29): what that repository does about its own copy of the
card, and how it reaches this one, is its own concern and no part of this plan.

**What becomes of each part of the card natively.** The record is the evidence for what each entry meant; it is
not the shape of anything native.

| The card's area | Native form |
|---|---|
| `cd_*` (read, seek, play, search, pause, status, subcode) | No library. Reads become the game's packaged assets and play becomes the engine's music player; the conversion guide maps each entry. Seek, status and subcode have nothing to become |
| `ad_*` (ADPCM read, write, play, stop, status) | No library. The engine's sample voices, mapped the same way |
| `bm_*` (backup memory files) | No library. The engine's saves |
| Pad reads, video set-up | No library. The engine's input and picture |
| `ma_*` (math) | Ordinary C in the game |
| `psg_*` (Hudson's PSG player, bank 02) | An optional module, written natively: the sequencer's logic, with pitch and tempo computed by a stated rule. The instruments (waveforms and envelopes) are data the game supplies, "just like it supplies its own art" (the maintainer, 2026-11-30); the module holds none of the card's and needs no card image |
| The kanji font and text drawing | An optional module that draws text from a font the game supplies. It holds and extracts none of the card's glyphs |
| `gr_*` (drawing into tiles) | An optional module |
| Reset, boot, the jump table, RAM vectors, the stubs built in RAM | Gone: the engine owns the loop |
| The CD player (bank 04) and CD+G player (bank 17) | Record only. They exist to read a disc; nothing native is made of them |

A module is named for what it does, not for the card, and has no card version.

**The other cards** follow as records: CD-ROM² System 1.0, 2.0 and 2.1,
the USA Super System Card 3.0 (already the witness), and the Arcade Card's if its image differs from 3.0's. What differs between them in shared
code a module carries is settled per module, from the records. Each record is held to the same
standard and gate as 3.0.

## 9. The stages

Work is on `main`. Each stage states what it expects before it is built, and is
done only when its check has been shown able to fail and then passes.

**0. Set up.** Licence, NOTICE and the no-claim notice for `cards/`. Copy `src/render`, `src/host`, `src/dsp`,
`loop.c`, `jobs.c`, `files.c`, `input.c`, `inspect.c`, `report.c`, the build macro and the build, shader and icon
tools from nativeshvc at a named commit, renamed `npce`. Move the card (section 8).
*Done when:* the headless build links with no renderer and with each renderer; the card's image gate gives 0
differing bytes and fails on a planted instruction, `cardmap.py --check` and the C compile pass, all from their
new home.

**1. The hardware's rules, then the API.** Read, do not run. Appendix A of this plan ([`hardware-rules.md`](hardware-rules.md)) is written first: every
feature of the hardware in scope (the video controller and colour encoder, the SuperGrafx's second set and
priority controller, the sound generator, ADPCM, the pads and other devices, backup memory), each rule stated
with where it comes from: the published documentation and reverse-engineering notes, Beetle PCE's source, and
the card records for how the BIOS itself drove the hardware. Where sources disagree the rule is listed OPEN with
each reading. No game is read for this. Then `docs/api.md`, `npce.h` and the stability contract.
*Done when:* every rule in appendix A maps to a call or is listed as retired with its reason, every rule names
its source, and the maintainer has reviewed it.

**2. Oracle and scenes.** `tests/oracle` on a PC Engine core (decision F). `scenes.py` makes each scene twice
from one description: a HuCard test ROM, assembled with the ca65 the card's record already pins, and a scene the
engine plays.
*Done when:* the oracle plays a scene ROM and gives its picture and sound; a scene with a planted difference fails.

*Where it stands (2026-11-29):* built and run on macOS against Beetle PCE `974fe085` built from source
(README, Checks). The oracle runs this project's own scene ROMs; 36 scenes, each run twice, gave the same picture and
sound both times; one texel planted in a ROM fails the comparison (4 pixels, the tile's four places). The scene player
is written and compiles; it links at stage 3, when the engine defines the picture calls it makes (the maintainer,
2026-11-29: no do-nothing stand-ins are added for it). No engine picture has been compared: there is none until
stage 3.
*What stage 3 inherits:* the 27 COMPARE scenes (`scenes.py --list`), which its picture must match byte for byte with
`--player`; the DOCUMENT scene `layer-off-sprites`, where it must show the backdrop and Beetle PCE shows the border
(V-6); the picture's place in a capture as Beetle PCE puts it (`scenes.py` `PLACE`, measured), which a scene gives the
engine as its border margins; and the colour levels: the oracle's are Beetle PCE's own (36 a step, C-1 UNSOURCED), so
either the engine's readback uses the same levels or the comparison is made in the console's 9-bit colours, which is
the maintainer's to settle before stage 3 compares anything.

**What the reference may decide.** Beetle PCE is not cycle exact, so it is held to less than bsnes was:

- A scene is compared byte for byte only where its result does not depend on when within a line or a picture
  something happens: what a tile, a map, a sprite, a priority, a palette entry or a whole-line change produces.
- A scene whose result does depend on that (a write part-way along a line, the line a raster interrupt takes
  effect on, sprite overflow and collision at the limit, a width change mid-picture) is settled from the
  hardware's documented rules and the disassembled code that relies on them, with Beetle PCE one witness among
  them. Where they disagree the scene is listed OPEN with both readings and put to the maintainer; the engine is
  never made to match Beetle PCE for its own sake.
- Nothing of the reference enters `src`. The engine implements the PC Engine's rules natively; it models no
  clock, cycle, bus or chip to agree with an emulator.
- **More accurate than the reference where the documents prove it** (the maintainer, 2026-11-29: "we should aim to
  be even more accurate than beetlepce if possible (and substantiated through proven reliable documentation!)").
  Where a primary document (Hudson's or the chip maker's) or a hardware-tested note settles a rule and Beetle PCE
  differs, the rule follows the document, and the scene is held to the document, not to Beetle PCE. Where the
  documents themselves disagree, or say nothing, the rule stays OPEN.

**3. The picture.** Tiles, maps, the layer, sprites with their priority and line limit, the palette, the three
widths, overscan. *Done when:* every base scene matches the oracle byte for byte at the console's size on Metal,
Vulkan and Direct3D 12, and nothing in `src` makes a pixel on the CPU.

*Where it stands (2026-11-29):* built (`src/engine/picture.c`, `compose.c`, `shaders/`), for one layer and
one sprite set as `api.md` 3.1 to 3.4 give them. On macOS: all 27 COMPARE scenes match the oracle in the console's
9-bit colours on Metal and on Vulkan through MoltenVK; the DOCUMENT scene shows the backdrop, every differing pixel being
Beetle PCE's border against it; a texel planted in a scene file fails as the ROM plant does. Not run: Direct3D 12 (its
shaders are compiled with nativeshvc's `dxc`; it cannot be built here), Vulkan on any other driver, a window. Not built:
grey (C-8 has no rule), an image or draw list as a layer (section 4; built at stage 17). Provisional, for the maintainer: the comparison
in 9-bit colour, the engine's levels (n x 255 / 7), the pixel shape by C-6's general figures.

**4. Changes by line.** Scroll, enables, palette, width and the border by line. *Done when:* its scenes match.

*Where it stands (2026-11-29):* built for the one layer and sprite set (`api.md` 3.6): `npce_line`, `npce_line_from`
and `npce_lines` for the layer's scroll (V-5's value + 1 kept), enable, planes and fractions, the sprites shown, each
line's width, pixel width, left border and blank, and palette entries from a line or a column of one. Each capability's
rows and columns of equal values are a strip, drawn with those values in the one pass at the window's resolution; a
palette change is a version of the palette, a row of its texture; the CPU only finds the strips. The common unit is a
quarter of a `NPCE_PIXEL_256` pixel across (`_256` 4, `_341` 3, `_512` 2), so lines of each pixel width lie in one
frame. Scenes (`scenes.py --list`: 49, 36 COMPARE, 3 DOCUMENT, 10 WITNESS): the test ROMs change values by the raster
compare and a handler written from V-23; a by-line scene holds the rows away from each change and records the rows
around it as WITNESS, since the line and dot a write reaches are OPEN. On Metal and Vulkan (MoltenVK) all 36 COMPARE
scenes match in the rows they hold, the 3 DOCUMENT scenes differ only as their documents say, `--prove` fails on both
sides and on a fault by line in a scene file, and `look.py` finds no seam or stray texel at two window sizes that are
not the console's (README, What has been run). Not built: grey by line (C-8 has no rule: reported), the windows and
regions by line (stage 5). Not run: Direct3D 12. Readings chosen where the API is silent, for the maintainer: the
left border and a column of `npce_line_from` are in the line's own pixels, a column from the picture's first pixel
(negative into the border); `NPCE_LINE_BLANK` shows the backdrop over the line's picture and leaves its margins the
border (`npce.h`'s "the backdrop's colour"; V-16 OPEN, Beetle PCE agrees); a change at line 0 of
`NPCE_LINE_SCROLL_Y` is value + 1 as at any line; changes past the picture's last line draw nothing; the rows below the
picture take the palette as the picture ended.

**5. SuperGrafx.** The second layer and sprite set, the two windows, the order. *Done when:* its scenes match.

*Where it stands (2026-11-29):* built (`api.md` 3.5 and its fields of 3.6): layer 1 and sprite set 1 with all that 3.3
and 3.4 give set 0 (each set its own line limit and `npce_sprites_events`), `npce_windows_set`, the windows' edges and
the regions by line. The design was put to the maintainer and approved (2026-11-29), and `api.md` 3's drawing table now
says it: the order `NPCE_ORDER_FIRST_FRONT` is depth alone, set 1 in a band behind set 0, so a PC Engine picture draws
as before; the other two cannot be drawn by depth (each makes a cycle of what is in front of what), so a picture using
one is drawn by stencil: each set first into depth and stencil only, recording what wins in it, then each set's layer
and sprites in colour where its set wins under the region's order. That is one renderer stencil mode more
(`RR_STENCIL_EQUAL_SET`, `rr.h`): on Metal and Vulkan it is built and run; on Direct3D 12 it is written and has not been
built or run. Windows and regions are rectangles from the window edges that each draw is kept to. Cost, in one pass: a
PC Engine picture the same draws as before; a SuperGrafx one with the plain order set 1's draws and one stencil-only
rectangle more; with another order each set's layer and sprites drawn twice and up to five stencil-only rectangles.
The oracle runs a ROM named `.sgx` in the core's SuperGrafx mode (`--sgx`, checked from a mark the ROM writes in a RAM
bank only that mode keeps apart). Scenes (`scenes.py --list`: 68, 48 COMPARE, 3 DOCUMENT, 17 WITNESS): on Metal and
Vulkan all 48 COMPARE match (the 36 before, and 12 of the SuperGrafx: the second set alone and over its own layer, both
sets in the plain order, set 0's texel 0 showing set 1, two layouts of windows and regions with every hide flag, the
power-on state, set 1's scroll and sprites by line, a window's edge and a region by line, the orders' scene at values
0 and 3, a non-plain order where one set is hidden); the engine's three orders each draw the picture `api.md`'s
definition gives; `--prove` fails on a ROM, on scene files, on a window's edge 32 columns off and on each order played
wrong. Recorded (WITNESS): Beetle PCE's value 1 is `_SECOND_SPRITES_BETWEEN` and 2 `_FIRST_SPRITES_BEHIND` pixel for
pixel, against [MAC-SGX] (S-2 stays OPEN); a window's edge at width - 64 at the slowest clock, 14 columns later at the
middle one (S-4); each controller its own limit of 16 sprites. Found: Beetle PCE shows entry 0 in the margins wherever
set 1 is hidden, where [MAC-SGX] says only with both hidden (S-2, OPEN): the SuperGrafx scenes record the margins and
hold the picture. Readings chosen where the API is silent, for the maintainer: a set's sprites in an order are its
sprites that win in it (a sprite behind its own layer's texel is that layer); `_FIRST_SPRITES_BEHIND` moves only set 0's
sprites behind set 1's layer, set 0's sprites staying in front of set 1's (Beetle PCE agrees); columns outside the picture
are in neither window; the border stays entry 256 whatever the regions hide. Not run: Direct3D 12.

**6. PSG.** Voices, waves, noise, LFO, balance, DDA; the music code's tick. *Done when:* given the same voice
calls, the output meets decision D's standard against the oracle.

*Where it stands (2026-11-29):* built (`src/engine/sound.c`; `stub.c` is gone, stage 7 needing nothing of it): the
audio thread and the music code's tick at the game's rate, the one-way queue, and `api.md` 6.2, 6.3 and 6.5, with 6.1's
`NPCE_SAMPLE_STEPS` and `_PCM16` samples, the limits and `npce_music_send`. Not built (stage 7): ADPCM (its samples are
reported at load), the sample voices and the music player. How decision D is met: each voice's output is a value held
between changes, each change's time worked out exactly from the voice's period, rate or sample rate (in one integer unit
of time, 1 / (fs x 39,375,000) s, in which a PSG count and an output sample are both whole; ticks and direct samples as
exact quotient and remainder), and each change put into the output at the device's rate through one fixed band-limited
step (a Kaiser-windowed sinc of 32 taps, cut off centred at fs / 2, a transition of fs / 6, at least 82 dB down: nothing
below 20 kHz holds an alias above -82 dB at 48 kHz); a voice whose fundamental is past the filter's stopband gives its
wave's mean, its filtered output. Nothing passes through a fixed intermediate rate; nothing of Beetle PCE's method is
used. The level is Hudson's 2.3, 10^(-A / 20) for A dB. The device is opened at its own rate on macOS, iOS, Android and
Windows (written for the last three, not built here); ALSA's default device at 48,000. Headless, `--sound` is 48,000 Hz.
Scenes (`scenes.py --list`: 84, 56 COMPARE, 4 DOCUMENT, 24 WITNESS; 17 of them sound): the test ROM writes the PSG's
registers in a sequence of frames (and plays a direct sample from the processor's timer, its new op 09) and the scene
file makes the same calls from the scene player's music code at 240 ticks a second; each sound is measured, never
compared sample for sample (`tests/scenes/sound.py`), each measure first shown to read an ideal 32-step wave built from
its Fourier series (pitch within 1e-7, a level through a settling offset within 0.001 dB, the 32 steps within 0.005).
On Metal and Vulkan the 48 picture COMPARE scenes match as before. Every sound measure of the engine holds to the
documents, and the engine's file is the same on two runs; against Beetle PCE pitch, the wave, noise, modulation and the
direct sample hold within their tolerances, and its levels hold to 31.5 dB; from 33 dB it reads 0.18 to 0.36 dB under
the document, past a tolerance of 0.02 + 0.004 dB for each dB of attenuation (its own table's 2^(-1/4) unit explains
0.13 to 0.17 dB of it; the rest grows as its signal falls, in its arithmetic past the voices' counts). The maintainer
ruled (2026-11-29): the engine stays held to Hudson's figures, and Beetle PCE's level past 32 dB is a WITNESS, P-5's
curve being OPEN; no tolerance was widened. The whole suite exits 0. The wording of `api.md` 6.3 and 6.5 and its
section 13 was corrected to the settled rules (no API change). `--prove-sound` fails on a wrong period and a wrong attenuation step planted in a
ROM and in a scene file, each only where planted. Recorded (WITNESS): P-6, Beetle PCE's right side heard 0.59 ms after
its left; P-7, its HuC6280 above zero (off to 0 no jump) and its HuC6280A (SuperGrafx) centred, as the engine; P-8 rate
31, 2.74 dB under rate 30 (the engine 2.44: twice as fast); P-9 rate 0 as 256 (1.0916 Hz; 1.0924 by 256); P-10,
periods 5 and less silent where the engine's period 5 (22.4 kHz) is 1.05 dB under period 112 and 4 and less silent;
P-5's edge, level 2 with a balance of 14 (46.5 dB): Beetle PCE silent, the engine heard by P-5's arithmetic (api.md's
wording now says the same); T-1, the timer's direct sample at 1,747.63 Hz
(1,747.83 by T-1's figure). Found in Beetle PCE's output, recorded: an AC coupling in two stages (about 9 ms and about
0.1 s), a short cycle about once a second at periods 4,095 and 4,096, and a cycle 1.2 samples long at each change of
level (its offset moving). Provisional rules, for the maintainer: README, Sound. Not run: Direct3D 12, any host but
macOS and headless; the device path was run on macOS (the device's callback took 2.99 s of sound at 48,000 Hz and the
music code ticked on its thread) but no one listened to it.

**7. Music files and ADPCM.** The music player: a sound file from the game's assets, decoded off the audio
thread and streamed, so a whole track is never held in memory; play, pause, stop, loop, a place to start from,
volume. The formats are decision J. ADPCM samples as voices. Turning a disc into a game's assets (its data, its
audio tracks as files) is the game's own build step, not the engine's. *Done when:* a file of each format plays
sample for sample against its own decoded PCM on every host, a loop joins with no gap or repeat, the audio
thread never waits on the decoder, and ADPCM decodes as the chip maker's published rule gives, checked on values
worked by hand (the maintainer, 2026-11-29: the documents first; Beetle PCE runs ADPCM only with a CD unit, so a
System Card image and a disc, and is a witness here only if a disc image of this project's own making serves).
The decoders (decision J) are fetched from their authors' repositories at pinned commits and named in NOTICE.

*Where it stands (2026-11-29):* built. `src/engine/sound.c` has the sample voices of `api.md` 6.4: ADPCM decoded by
Dialogic's rule in whole numbers (A-2; its quotients truncated, the 12 bits wrapping, the 10 bits the converter takes
heard), 16-bit and step samples, the sixteen rates (base 32,087.5 Hz, provisional: A-3 OPEN) and any rate, the three ends,
stop, volume, fade, `npce_voice_read` and the limits; each value held from its exact time and band-limited as the PSG
is. `src/engine/music.c` and `decoders.c` have the music player of 6.6, WAV and FLAC only (decision J as revised): dr_wav
and dr_flac (`third_party/`, the commit and SHA-256 in `third_party/README.md` and NOTICE) on a decoder thread of the
engine's own, a lock-free ring of 65,536 frames to the mix, a new play handed over by generation, a loop made in the
decoded stream from a second decoder already at `loop_from`, the position counted exactly in the file's frames, other
rates band-limited to the device's (stage 6's filter); when the decoder falls behind the mix gives silence, holds its
place and the shortfall is reported. `npce_track_open` in a game's `init` is served: the player's thread starts before
it; an MP3 or Ogg file is refused. Checks (`tests/music/music.py`, README, Checks), headless on macOS, all met: 53 ADPCM
values heard as the hand-worked 10 bits of 20 plays; a round trip; the sixteen rates within 3.6 x 10^-6 (held to
1 x 10^-5, what the measure resolves); the three ends and the loop value by value; the reads at 31 ticks; WAV and FLAC
(48 kHz stereo, 44.1 kHz mono) equal to their PCM exactly, float for float, whole, from a frame, looped (each join to the
frame) and paused; the position every update; 22.05 to 96 kHz files to 48 kHz (level within 0.0003 dB, the rest 90 dB
down, frequency within 1 x 10^-11); a slow decoder not slowing the mix, its silence reported exactly, the music going on
from the frame it stopped at; the runs twice the same files. `--prove`: a wrong ADPCM step, a loop one frame late and a
decoder losing a frame each fail; a decoder reading short and losing nothing passes. The 56 COMPARE scenes, `--prove`
and `--prove-sound` as at stage 6, the PSG's 17 engine sound files the same as stage 6's byte for byte. On the macOS
device: a track played to its end at 48,000 Hz, and with a decoder slower than real time the device still took its
4.1 s of sound while the player reported the gaps. Not run: Beetle PCE's ADPCM (it needs the CD unit, so a System Card
image and a disc image; no disc image of this project's own was made); any host but macOS and headless; listening.
Provisional rules: README, Sound.

**8. Input and saves.** Every device in scope; saves. *Done when:* the feature check passes on every host.

*Where it stands (2026-11-30):* built, and the feature check passes on macOS (the window host on Metal, as an `.app`)
and headless; no other host has run it. `input.c` and `files.c`, copied at stage 0, were checked call by call against
`api.md` 7, 8 and 10 (README, Input and saves). Built: the saves' size limit (`npce_save_limit_set` was declared and not
defined), counting the folder's files through a new host call; a write that is whole or not made; the replay's pointer
movement, controller connections and long lines; typed text sampled with the update; `npce_window_to_picture` giving the
picture's own pixel by line, where it gave the screen's. A pad, six-button pad, multitap and mouse need nothing of their
own: five twelve-button pads and eight controllers replay as they are. `tests/feature/feature.py` (README, Checks) holds
the replay to a table worked out by hand, a run's state to be the same under random thread timing, on a busy machine and
in the window in real time, saves across runs, the limit, a write held on a FIFO while the game runs on, the save
folders of `api.md` 8's table for headless and macOS, and assets headless and in the bundle; 12 faults planted in the
engine and one in the game each fail. The 56 COMPARE scenes, `--prove`, `--prove-sound` and `music.py --prove` as at
stage 7. `npce_save_write` returns -1 for a write refused (the maintainer, 2026-11-30: `api.md` 8 said 0, a
write accepted's value, and was reworded). For the maintainer: no way for a game to learn a background write's failure; the replay format's gaps (wheel, movement past the
window's edge, a controller's name). Not run: Windows, Linux, iOS and Android (their input and file code copied and not
built; the Windows file code compiles with MinGW), a real controller (a DualShock 4 is paired here, not connected), touch,
the mouse on a device.

**9. Hosts and build.** Copied, so this stage is verification. *Done when:* one test game builds for every
platform with one command and has been seen on each, or is listed as not seen.

*Where it stands (2026-11-30):* done as far as this Mac, a Windows 11 machine (AMD RX 6950 XT) and an Ubuntu machine
allow, both virtual (README, What has been run, stage 9, which has the table). The test game is the scene player
packaged (`tests/scenes/package`, its picture `look.py --sgx`'s); `tools/npce-build` builds it with one command for
headless, macOS, iOS, the iOS Simulator (a platform added), Windows on Direct3D 12 and Vulkan, Linux and Android. Seen:
macOS; Windows in a window on both backends; Linux in a window (lavapipe); the Android emulator. Not seen: the iOS
Simulator's screen showed black while the drawable it was given held the right picture (open, cause not found); a real
phone. The checks ran on each backend through `tests/remote.py` (stage 13, below). Faults found and fixed, each from
its error: Windows programs needing MinGW's threads DLL (every Windows build static); paths that a buffer could cut in
the save folder's copy and the Linux host (checked, refused); the Windows window larger than its screen (fitted to the
work area); the iOS Simulator SDK's missing presented handler; Android's undeclared `funopen` (stage 7's Android file
access had never compiled). Direct3D 12, never built before, built and ran with no change, stage 5's stencil mode with
it.

**10. The modules.** The PSG player and the font, converted from the record (section 8), and the drawing routines. *Done when:* the PSG player's output for a test song meets decision D's standard
against the card playing it in the reference; the font module draws each character of the card's font as the
card's own routine does, compared texel for texel; and neither module names a card, an entry address or a
register.

*Where it stands (2026-11-30):* built, checked on macOS headless (README, Checks, the modules; What has been run). Three
libraries, each a game links only if it used that code, each using only `npce/npce.h` and taking its data from the game,
none needing a card image (the maintainer, 2026-11-30): `npce_songs`, the PSG song player, its sequencer converted from
the record, its instruments (every wave and envelope, the card's built-in numbers included) given by the game ("build it
but require the game to provide the actual instrument data just like it supplies its own art", the maintainer,
2026-11-30), its pitches and tempos computed by formulas that differ from the card's tables in 9 notes and 5 tempos by one
count each, documented; `npce_font`, a font the game supplies in the module's own plain format (thin: a lookup and a
copy); `npce_canvas`, the card's drawing routines on a bitmap of the module's own, written into a tile set (built on the
same reading, the maintainer not having ruled on these two apart). Checks of this project's own need no image; the
checks against the record run its own C with the user's image, which only that harness reads, and skip without it: the
song player tick by tick against the card's player on 40 random songs (120,000 steps, only the documented differences),
the font on every code at both sizes, the canvas on 8,000 random calls; a song through the engine measured by stage 6's
measures; 16 planted faults each fail. Kept from the card because it changes what is heard or drawn: the players' byte
arithmetic and call stacks, the drawing routines' held planes and the fill's row-below scan from the column equal to
the row's number. Not kept: a fill reaching row 0 left the card's code; the module returns and says so. Beetle PCE as a
witness was not run (README, What has been run). For the maintainer: the reset's divider and tempo, which the card took
from its modes 3 to 5, are given by the game; the playing mask has no way back to the game's thread (`api.md` 6.5 runs
one way); letting a game give its own pitches or tempos is a possible addition, not made.

**11. The other cards.** Records to M1 and M2 100% with 0 differing bytes. Where a card's shared code differs
from 3.0's, the difference is read from the records and settled in the module.

**12. Integration kit.** `docs/conversion-guide.md`; `npce-find-hardware` for HuC6280 C (`rd8`/`wr8` on the I/O
page, `st0` to `st2`, `tam`/`tma`, and every card entry, each listed with the engine call or module that
replaces it); `npce-check`.

**The System Card guide is the heart of the kit** (the maintainer, 2026-11-30: "It's vital our documentation and
integration guides detail why we made this choice and how to utilize it, so that games written with system card's in
mind know how to integrate with equivalents in nativePCe"). `docs/system-card.md`, linked from the README, the
conversion guide and `api.md`:

- **Why there is no System Card here**, in full: what the card was (drivers for the CD unit, ADPCM and backup
  memory, a pad reader, video set-up, a music player, a font, drawing and math routines, the boot); why a BIOS
  re-implemented behind its old entry points is an emulator's technique; why its calls cannot be kept (they name
  sectors, tracks, banks, zero-page parameters and registers); why no card image is needed; what was kept as optional
  modules and why only those; and what stays in the repository as the record.
- **Every entry of the card, one row each, none left out**: the jump table's entries by Hudson's name and address,
  and the music player's and bank 3's commands; what the entry did and what a caller gave it and read back, from the
  record; and what replaces it: the engine call, the module call, ordinary C, or "nothing: gone, because...". An entry
  with no equivalent says so and says what a game does instead.
- **How to convert, by area, with a worked before and after for each**: reading data (a sector read becomes a
  packaged asset), CD audio (play, pause, fade and a position become the music player), ADPCM (read, play, stop and
  status become samples and voices), backup memory (files become native saves, with the size limit), the pad (the
  joypad word becomes the game's own controls), video set-up, the PSG player (what the game must supply, and how its
  music code calls the module), text (a font the game supplies), math, and the boot and interrupts (the engine owns the
  loop).
- **What a game must bring that the card used to hold**: a font, any sound presets its songs rely on, and how its own
  build may get them.
- **Differences a game will notice**: no drive time, no card versions, saves by name, limits as settings.

*Done when:* every routine the card's record files as an entry appears in the table (checked by a script against the
record's own list, so none is missed), every row names a call that exists in `npce.h` or a module's header (checked
the same way), each area's example compiles against the engine, and `npce-find-hardware` prints, for each card call
it finds in a game's C, the row of this guide that replaces it.

*Where it stands (2026-11-30):* built and checked on macOS headless (README, Checks, the integration kit). The System
Card guide has a row for each of the record's 81 jump table entries, 21 `psg_bios` and 17 `grp_bios` commands (119),
each with its replacement: an engine call, a module call, ordinary C or nothing, with the reason; eleven areas before and
after; what a game must bring; the differences. The conversion guide follows nativeshvc's, its hardware table one row
for each name `npce-find-hardware` prints. `npce-check` is decision G's part that needs no game: it turns a recording
of PSG register writes into voice events, compares two recordings tick by tick and plays one through the engine; a
game's two recorders are its own conversion's. `tests/kit/kit.py` holds the rows to the record and the headers,
compiles and links the 13 examples, holds the math example to the record's own routines, runs both tools, and fails on
each of 13 plants. For the maintainer: entries with no equivalent (`cd_pcmrd`, `bm_free`, `bm_files`, and `ad_stat`
or the song player's playing mask read from the game thread), listed in the guide's section 6.

*API 1.1 (2026-11-30):* the maintainer approved adding three of those four. `npce_save_space` (`bm_free`) and
`npce_save_list` (`bm_files`) are added (`api.md` 8): both answer for the saves as they will be once every write and
delete the game has asked for is done, the game thread's own table, so the same at the same update on every run; no
host's code changed. A voice's or a song's status read on the game thread could not be made deterministic: the music
code takes the game's messages on the device's clock, so what it is playing at an update depends on the threads' timing;
the designs that would fix that (sound made only as far as the updates, or the music code on the game thread) change
existing behaviour and `api.md` 2 and 6.2. The maintainer chose to add no status read: a game counts a play's or a
song's length in updates (the System Card guide, 4.3 and 4.7). `cd_pcmrd` stays without one until a game needs it.
Checked on macOS headless by `feature.py`, four new plants failing (README, API 1.1). Found, for the maintainer:
`npce_track_read` hands the game the mix's state as of now; the engine's own save names and names differing only in
case are counted differently after a restart (README, API 1.1).

*API 1.2 (2026-11-30):* of what writing the examples found (stage 15, README), the maintainer approved seven, made as
1.2: `NPCE_ADPCM_BASE_MHZ` added, the base the engine's sound code plays `adpcm_rate` by (`api.md` 6.4), and places in
the picture's pixels in a replay, `picture_pointer=` and `picture_touch=` (`api.md` 7), both additions; two corrections
of the engine to its documents, as patches: `sample_bytes` counting ADPCM samples alone (6.1) and typed text kept only
while text input is on (7); and three said in the documents: `npce_pause` the system's suspension, a game's own pause its
own state (1); `npce_sprites_events` not exact-replay game state (3.4); `npce_font_tiles` four tiles whatever the font's
size (`font.h`). Not approved: a pause for a sample voice. No host's code changed. Checked by `feature.py` and
`music.py` (README, API 1.2).

**13. Checks on every backend,** on approved runs, with what was not run listed.

*Where it stands (2026-11-30), the part stage 9's machines allow:* the scene suite (all 56 COMPARE held, `--prove` and
`--prove-sound` failing on every plant), `look.py` and its plants, on Metal, Vulkan (MoltenVK), Direct3D 12 and Vulkan
on Windows (AMD) and Vulkan on Linux (lavapipe); `music.py --prove` and `feature.py --prove` on macOS, Windows and Linux.
Each backend's 62 pictures at the console's size are Metal's byte for byte; at other sizes they differ only where a pixel
is shared, by the samples a pixel (4 on the Mac's GPU, 8 on AMD and lavapipe). The 17 engine sound files are the same
on every machine. Not run: Vulkan on dzn (the Linux machine's GPU partition fails every hardware queue: outside the
engine), a real phone, real controllers, listening.

**14. Documents,** to nativeshvc's standard: `README.md` (what it provides, using it, tools, running, limits,
checks, what has and has not been run), `docs/api.md`, `contract.md`, `nativepce.md`, `architecture.svg`,
`conversion-guide.md`, `system-card.md` (stage 12), `cards.md` (the card standard, moved from `syscard/README.md` and the three hand-overs),
and `pce-decomp-learnings.md` (from rondoofblood's PLAN, PROCEDURE and HANDBOOK).

**15. Examples.** A small original HuCard-style game using every part of the picture, PSG, input and saves, as
`comet` does. A small original second example: music from a sound file, ADPCM, saves and the two modules. The System Card's
own CD player and CD+G player are not converted: they exist to read a disc, which the engine does not do. So
there is no full-scale worked example in this repository until a game is converted.

*Where it stands (2026-11-30):* built and checked (README, the examples). `examples/glowjar`, in a HuCard's manner, uses
the picture (a scrolling layer and its streamed map, sprites of four sizes with flips and priority, the palette, the
middle pixel width, changes by line of scroll, palette, layer and region, the SuperGrafx's second layer and sprite set,
a window, the line limit), the PSG through its own music code, every kind of input, full screen, a save, jobs and
profiling. `examples/driftwood`, in a CD game's manner, uses the music player (a FLAC loop that joins exactly, pause,
fade), ADPCM narration whose end the game counts from its length and rate, a looping sample faded, `npce_songs`,
`npce_font`, `npce_canvas`, saves under 2 KB with the room left, the list and a delete, typed names and packaged files.
Both are built with no warnings for macOS, headless, Windows (Direct3D 12 and Vulkan), Linux, the iOS Simulator, iOS
and Android, by `tools/npce-build` and by `examples/CMakeLists.txt`; run headless from their replays on macOS, Windows
and Linux with the same state hash and the same sound file byte for byte on all three, under varied thread timing; run
live in a window on macOS. Their pictures and sound were looked at and measured; no one listened. Not done: a window on
Windows or Linux, the iOS Simulator, Android, a phone. Section 4 (images, draw lists, shaders, meshes) and the overlays
were declared and not built (they are stage 17's, and the examples use them since), so neither example used them, against the stage's own wish for a draw list or shader as
`comet` has. Two engine faults were found and fixed (a message sent from `init` refused; a link warning for every
game with a module), and eleven gaps and awkward calls are listed for the maintainer (README, the examples).

**17. The drawing pipeline** (added 2026-11-30; it should have been a stage from the start). `docs/api.md` section 4
and the overlays: images, draw lists (triangles, lines, images, with depth and a list's own depth and samples), game
shaders in the engine's one shading language compiled for every backend, instanced meshes, a draw list or an image in
a layer's place among the layers and sprites, and overlays, drawn natively into the frame at the window's resolution.
Brought across from nativeshvc's own, on this engine's picture. *Done when:* nativeshvc's own checks of these
(`feature.c`, `mesh.c`, `depth.c`, `pixel.c`, against values worked out by hand) are brought across and pass on Metal,
Vulkan and Direct3D 12; a draw list between this engine's layers and sprites, with a window and a change by line, is
composed in its place; the 56 COMPARE scenes are unchanged by it; and the examples use it. With it, the rough edges
stage 15 listed (README) are each settled or put to the maintainer.

*Where it stands (2026-11-30):* built (README, The drawing pipeline), not committed. `src/engine/draw.c` and `compose.c`
with six programs brought across from nativeshvc's; an image or draw list in the place of layer 0 or 1. In the plain order
a list is drawn in the picture's one pass in a depth slice between its set's sprites, once for its strips by a new stencil
bit; with fewer samples, its own depth, or another SuperGrafx order anywhere in the picture it takes one window-sized
pass of its own and is placed as a layer's texels (reading 1 for the maintainer: `api.md` 4 says the pass). Checks
(`tests/draw/draw.py`): nativeshvc's `feature.c` (its drawing parts, now with its overlay checked), `mesh.c`, `depth.c`
and `pixel.c` with their values, and this engine's `place.c`, all passing on Metal, Vulkan through MoltenVK, Direct3D 12
and Vulkan on the Windows machine (AMD) and Vulkan on Linux (lavapipe); 15 plants each failing what it must on Metal, 14 on
Direct3D 12 (the `--shots` plant cannot fail through `tests/remote.py`). Between backends pictures differ only at a
geometric edge's pixel (4 samples on the Mac's GPU against 8, at most 32 of 255 a step of 8), at a list place on a whole
number (`floor` of an interpolated value), and in `depth.c`'s unasserted cases that rounding decides; Direct3D 12 and Vulkan
on the same AMD GPU are the same picture for picture, as are Metal and MoltenVK. The 56 COMPARE scenes on Metal and on
Direct3D 12: verdicts and all 62 engine pictures the same as before the stage byte for byte, `--prove` and
`--prove-sound` failing every plant; `music.py`, `feature.py`, `modules.py` and `kit.py` pass with their plants. The
examples use it (Glowjar's far sky a draw list with a game shader; Driftwood's title a list with an instanced mesh and a
shader) and replay to the same state hashes as before (`8e4d43b60d2e24d6`, `a896abdcb13766ca`; they hash game state,
which `draw` does not touch). Rough edges: 6 (the headless host's files) and 7 (`--shots`'s folder) fixed as the engine
differing from its documents; 2 to 5 and 8 to 10 put to the maintainer; 11 noted. Settled by the maintainer
(2026-11-30): overlays are blended, as built ("Blended, as built"). Open for the maintainer: readings 1 to 6. Not run: a window on any
platform for this stage, a phone, the examples on Windows and Linux for this stage.

**16. Inspection tools, then finish:** speed per thread, an audit of `src` against the twelve principles.

**After the engine:** Rondo of Blood's conversion, in its own repository, with its own plan.

## 10. Decisions

Settled by the maintainer, 2026-11-29, each as recommended:

| # | Question | Settled |
|---|---|---|
| A | The API's prefix and version | `npce_`, starting at 1.0 |
| B | Drive time. rondoofblood's PLAN (section 7.3) says "a native build needs a drive model of its own"; nativeshvc's direction says "no faked timing" and no console speed | No drive model; and since the same day no drive at all (section 4): data is packaged assets, music is sound files |
| C | Backup memory. The card's `bm_*` keep a file system inside 2 KB | Native files by name, as nativeshvc settled ("no `.srm` compatibility"); the 2 KB limit a setting |
| E | Does a game link anything of a card it did not use? | No. There is no card library (section 2, decision 2); a module is linked only by a game that used that code |
| F | The reference emulator | Beetle PCE (Mednafen's PC Engine core, the accurate one, not Beetle PCE Fast) through libretro, which fits the copied `tests/oracle`. The maintainer, 2026-11-29: it is the most accurate PC Engine emulator known, but unlike bsnes it is not cycle exact, so it is a reference and not the truth (section 9, stage 2). MAME's `h6280` stays the witness the card's record already cites |
| G | What a converted game's sound is held to, given its timing will not line up with the original's | Voice events recorded from the game's C and replayed, as Aladdin's recordings were |
| H | How rondoofblood reaches the card once it has moved | Withdrawn the same day: this project does not touch rondoofblood (section 8) |
| D | The PSG's standard | Settled 2026-11-29: the PSG is mixed natively at its voices' own counts, with exact phase, and given to the device at the device's rate. It is held first to the documents (pitch, the wave's steps, the attenuation steps, noise rates, modulation), and to Beetle PCE as a check within a stated tolerance on what can be measured (pitch, level, when a change is heard), never sample for sample: past its counts Beetle PCE's sound is its author's own filters and resampler, which are not the console's and are not copied |
| I | Games Express card | Out until a game needs it |
| J | Which sound files the music player takes, and what decodes them | WAV and FLAC only (the maintainer, 2026-11-29: "Just support wav or flac. Nothing else"; it first read WAV, FLAC, Ogg Vorbis and MP3), by small single-file decoders compiled into the engine (dr_wav, dr_flac: public domain or MIT-0, noted in NOTICE), so every platform plays the same files the same way. Not the platforms' own decoders, which differ. Any other file is refused |

Open: none.

## 11. What is not known

- Whether the API covers a real game before one runs on it.
- Where the published documentation and Beetle PCE disagree, and how many rules that leaves OPEN.
- Whether a game uses a music track's position as game state (a cutscene timed to its music). The music player
  gives its position; whether that is enough is not known until a game needs it.
- The size of the work. No duration is claimed.

## Appendix A. The hardware's rules

In its own document, [`hardware-rules.md`](hardware-rules.md) (stage 1). [`api.md`](api.md) section 12 maps each of its
rules to a call or lists it as retired.
