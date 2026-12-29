# NativePCE: architecture and plan

**Status: approved by the maintainer, 2026-11-29.** Every decision of sections 2 and 10 is settled. What is still for
the maintainer is listed where it belongs: the rules marked OPEN in [`hardware-rules.md`](hardware-rules.md), the
engine's provisional readings of the hardware in its section 12, and the API's open questions and readings in
[`api.md`](api.md) section 13.

## Where the work stands (2026-12-29)

**Ready for a first conversion, with known limits:** [`readiness.md`](readiness.md) says what that rests on and what
it does not mean.

**API 1.3** (`npce/npce.h`: 1.3 is nativeshvc's work since the copy, Cathode among it, stage 18; before it 1.0, then 1.1's room left and list of saves, then 1.2's base rate for ADPCM, places in the
picture's pixels in a replay, and two corrections of the engine to its documents; stage 12, below).

**Built:** stages 0 to 10, 12, 15, 16, 17 and 18. The engine has everything the plan gives it: the loop, threads and jobs; the
picture for one layer and sprite set, its changes by line, and the SuperGrafx's second set, windows and orders; the
PSG with the game's music code; ADPCM and the sample voices; the music player over WAV and FLAC; input and saves; the
drawing pipeline (images, draw lists, game shaders, meshes, overlays); every host and backend nativeshvc has, verified
on this project's machines; three optional modules converted from the System Card's record; the integration kit with
the System Card guide; two small original example games; the inspection, the speed measure and the audit (stage 16:
[`audit.md`](audit.md), [`open.md`](open.md)), and six of the audit's findings closed after it (below, after stage 16's
record). **Partly done:** stage 13 (the checks on every backend), as far as a Mac,
a Windows machine and a Linux machine allow; stage 14, the documents, written and not yet approved. **Not begun, and
optional:** stage 11 (the other System Cards' records), preservation only (the maintainer's ruling of 2026-11-30,
section 10). No game has been converted, and converting one is not this project's work: the maintainer starts a game's
conversion as its own branch in that game's repository once NativePCE says it is fully ready (section 10). The
maintainer's rulings of 2026-11-30 on everything the audit left for him are in section 10.

**What has been run, by platform and backend, up to 1.2** (the record under each stage below has the numbers; what 1.3
has been run on is stage 18's):

| Platform, backend | Built | Checks run there | Seen in a window | Not run |
|---|---|---|---|---|
| macOS, Metal | yes, no warnings | every suite: the 56 COMPARE scenes held, every plant failing; the sound scenes; `look.py`; `music.py`, `feature.py` (headless and as an app), `modules.py`, `kit.py`, `draw.py`; the examples from their replays | the feature game and the test game as apps; both examples live (Glowjar from a replay), before the drawing pipeline was built | the drawing pipeline in a window |
| macOS, Vulkan (MoltenVK) | yes, no warnings | the scenes, `look.py`, the sound scenes, `draw.py` | no | a window |
| Headless, no renderer (macOS) | yes, no warnings | `music.py`, `feature.py`, `modules.py`, `kit.py`; the examples from their replays | (no picture) | |
| Windows, Direct3D 12 (an AMD GPU, a virtual machine) | yes, no warnings (cross-built with MinGW) | the scenes, `look.py`, the sound scenes, `music.py`, `feature.py` (not its FIFO write: Windows has none), `draw.py` (14 of its 15 plants); the examples from their replays | the test game; the feature game's replay | the drawing pipeline in a window; any frame rate of a real machine |
| Windows, Vulkan (the same machine) | yes, no warnings | the scenes, `look.py`, the sound scenes, `draw.py`; the examples from their replays | the test game; the feature game's replay | as above |
| Linux, Vulkan (Mesa's lavapipe, a virtual machine) | yes, no warnings (built there) | the scenes, `look.py`, the sound scenes, `music.py`, `feature.py`, `draw.py`; the examples from their replays | the test game (Xwayland); the feature game's replay | |
| Linux, Vulkan (dzn over Direct3D 12 on an AMD GPU, a second virtual machine) | yes, no warnings (built there) | the scenes with `--prove` and `--prove-sound`, `look.py`, `music.py`, `feature.py` (each `--prove`), `draw.py`; the examples from their replays | no: the machine has no desktop session | a window; Vulkan's validation layers (installed nowhere) |
| iOS Simulator, Metal | yes, no warnings | none | the test game, upright and turned, after a return from the background, on iOS 27.0 and 26.5; Glowjar played by touch. Stage 9's black screen did not recur (cause not found) | Driftwood |
| iOS device | yes, no warnings | none | no device | everything |
| Android emulator, Vulkan (SwiftShader) | yes | none | the test game, upright and turned a quarter | the examples; a real phone |

**Heard:** the maintainer listened to both example games and they sounded good (2026-11-30). **Not run anywhere:**
listening to the scenes' sounds (each measured, none heard); a real phone; a real controller, touch, the mouse or
typing on a device (all were replayed; real devices are not being tested now, and simulators are fine for now, the
maintainer, 2026-11-30); a window's frame rate on a real machine (both
test machines are virtual); a converted game; Beetle PCE's ADPCM (it needs a disc image, and none of this project's own
was made); the oracle on Windows or Linux; the modules and the kit on any host but macOS headless.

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
| The console's rules are held to an emulator at the console's size, byte for byte. A game's pictures at the window's size are looked at, not compared | nativeshvc's README, Checks | Kept |
| A converted game's timing differs from its ROM's (no slow frames), so its sound was compared in loudness only | plan, Sound | The sound check is designed around this from the start (decision G) |
| Limits are settings a game chooses; by default there are none | nativeshvc's README | Sprites a line, the PSG's 6 channels, ADPCM's 64 KB |
| Music code runs on the audio thread and never waits, locks or allocates | `conversion-guide.md` section 3 | Kept. Here it matters more: the card's PSG player is such code |
| Blended drawing was designed and shelved; coverage is a whole number of a pixel's samples | plan, Open | Inherited as it is |
| Not run on nativeshvc: a window on Windows or Linux, a real phone | nativeshvc's README | Inherited as not run. Stage 13 lists them again and does not claim them |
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
| The drawing pipeline: images, draw lists, game shaders, meshes, overlays | Brought across from nativeshvc at stage 17, not copied at stage 0: in nativeshvc they live in the files that draw the SNES's picture, which were rightly left behind (this plan wrongly listed them as copied and gave them no stage until stage 15's examples found them declared and defined nowhere). An image or a draw list takes a layer's place in this engine's picture ([`nativepce.md`](nativepce.md), the drawing pipeline) |

## 7. Repository layout

    include/npce/npce.h      the engine's API
    include/npce/            one header per optional module (songs.h, font.h, canvas.h)
    src/engine               loop, jobs, picture, compose, draw, sound, music, decoders, input, files, inspect,
                             report, and the picture's programs (shaders/)
    src/render, src/host     copied from nativeshvc
    src/dsp                  the resampler
    src/modules              the optional modules converted from the cards' shared code
    third_party/             the two sound-file decoders, unmodified
    cmake/                   npce_game(), the build macro a game calls
    cards/                   the records, one directory per card image
      super-3.0-j/           the System Card 3.0 (Japan): asm, src, include, config, docs
      tools/                 bankdraft, cardmap, draft, huc, image, ramnames, typedrec, shared by every card
    docs/                    api, contract, nativepce, architecture.svg, conversion-guide, system-card, cards,
                             checks, hardware-rules, pce-decomp-learnings, native-engine-plan, audit, open
    examples/                stage 15's two games
    tests/                   link, oracle, scenes (and look, sound, compare, the test game's package), music,
                             feature, modules, kit, draw, docs, inspect, speed, audit, remote.py
    tools/                   npce-build, npce-shaders, npce-icons, npce-padmap, npce-find-hardware, npce-check,
                             npcekit.py
    references/              the user's card images and the reference core's source (not tracked)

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

*What was run, as recorded at the time (stage 0):*

On macOS (Apple clang 21), 2026-11-29:

- The card's image gate: 713 routines, 262,144 B, 0 differing bytes; with one instruction planted it fails
  (27 differing bytes).
- The card's code map check (`cardmap.py --check`), the same output as before it was brought here, and every C file of
  the card compiled on its own (41 files, 0 failed).
- The engine, built headless with no renderer and headless with Metal (`-DNPCE_TESTS=ON`), with no warnings. On
  each, `tests/link --headless --updates 5` saw 5 updates and 5 draws in order and passed; asked for 0 updates it
  fails. The macOS window host on Metal builds and links.

**1. The hardware's rules, then the API.** Read, do not run. Appendix A of this plan ([`hardware-rules.md`](hardware-rules.md)) is written first: every
feature of the hardware in scope (the video controller and colour encoder, the SuperGrafx's second set and
priority controller, the sound generator, ADPCM, the pads and other devices, backup memory), each rule stated
with where it comes from: the published documentation and reverse-engineering notes, Beetle PCE's source, and
the card records for how the BIOS itself drove the hardware. Where sources disagree the rule is listed OPEN with
each reading. No game is read for this. Then `docs/api.md`, `npce.h` and the stability contract.
*Done when:* every rule in appendix A maps to a call or is listed as retired with its reason, every rule names
its source, and the maintainer has reviewed it.

*What was run, as recorded at the time (stage 1):*

- On macOS, 2026-11-29, with stage 1's header: it compiles on its own as C99, C11 and C++11 with no warnings, and the headless build with
  no renderer links with it, with no warnings, and passes `tests/link --headless --updates 5`. The Metal and window
  builds were not re-run with it.

**2. Oracle and scenes.** `tests/oracle` on a PC Engine core (decision F). `scenes.py` makes each scene twice
from one description: a HuCard test ROM, assembled with the ca65 the card's record already pins, and a scene the
engine plays.
*Done when:* the oracle plays a scene ROM and gives its picture and sound; a scene with a planted difference fails.

*Where it stands (2026-11-29):* built and run on macOS against Beetle PCE `974fe085` built from source
([`checks.md`](checks.md)). The oracle runs this project's own scene ROMs; 36 scenes, each run twice, gave the same picture and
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

*What was run, as recorded at the time:*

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

*What was run, as recorded at the time:*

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
not the console's (below). Not built: grey by line (C-8 has no rule: reported), the windows and
regions by line (stage 5). Not run: Direct3D 12. Readings chosen where the API is silent, for the maintainer: the
left border and a column of `npce_line_from` are in the line's own pixels, a column from the picture's first pixel
(negative into the border); `NPCE_LINE_BLANK` shows the backdrop over the line's picture and leaves its margins the
border (`npce.h`'s "the backdrop's colour"; V-16 OPEN, Beetle PCE agrees); a change at line 0 of
`NPCE_LINE_SCROLL_Y` is value + 1 as at any line; changes past the picture's last line draw nothing; the rows below the
picture take the palette as the picture ended.

*What was run, as recorded at the time:*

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

*What was run, as recorded at the time:*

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
level (its offset moving). Provisional rules, for the maintainer: [`hardware-rules.md`](hardware-rules.md) section 12. Not run: Direct3D 12, any host but
macOS and headless; the device path was run on macOS (the device's callback took 2.99 s of sound at 48,000 Hz and the
music code ticked on its thread) but no one listened to it.

*What was run, as recorded at the time:*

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
it; an MP3 or Ogg file is refused. Checks (`tests/music/music.py`, [`checks.md`](checks.md) section 4), headless on macOS, all met: 53 ADPCM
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
Provisional rules: [`hardware-rules.md`](hardware-rules.md) section 12, and [`api.md`](api.md) section 13.

*What was run, as recorded at the time:*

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

**8. Input and saves.** Every device in scope; saves. *Done when:* the feature check passes on every host.

*Where it stands (2026-11-30):* built, and the feature check passes on macOS (the window host on Metal, as an `.app`)
and headless; no other host has run it. `input.c` and `files.c`, copied at stage 0, were checked call by call against
`api.md` 7, 8 and 10 (below). Built: the saves' size limit (`npce_save_limit_set` was declared and not
defined), counting the folder's files through a new host call; a write that is whole or not made; the replay's pointer
movement, controller connections and long lines; typed text sampled with the update; `npce_window_to_picture` giving the
picture's own pixel by line, where it gave the screen's. A pad, six-button pad, multitap and mouse need nothing of their
own: five twelve-button pads and eight controllers replay as they are. `tests/feature/feature.py` ([`checks.md`](checks.md) section 5) holds
the replay to a table worked out by hand, a run's state to be the same under random thread timing, on a busy machine and
in the window in real time, saves across runs, the limit, a write held on a FIFO while the game runs on, the save
folders of `api.md` 8's table for headless and macOS, and assets headless and in the bundle; 12 faults planted in the
engine and one in the game each fail. The 56 COMPARE scenes, `--prove`, `--prove-sound` and `music.py --prove` as at
stage 7. `npce_save_write` returns -1 for a write refused (the maintainer, 2026-11-30: `api.md` 8 said 0, a
write accepted's value, and was reworded). For the maintainer: no way for a game to learn a background write's failure; the replay format's gaps (wheel, movement past the
window's edge, a controller's name). Not run: Windows, Linux, iOS and Android (their input and file code copied and not
built; the Windows file code compiles with MinGW), a real controller (a DualShock 4 is paired here, not connected), touch,
the mouse on a device.

*What the check of `input.c` and `files.c` found, as recorded at the time:*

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

*What was run, as recorded at the time:*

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

**9. Hosts and build.** Copied, so this stage is verification. *Done when:* one test game builds for every
platform with one command and has been seen on each, or is listed as not seen.

*Where it stands (2026-11-30):* done as far as this Mac, a Windows 11 machine (AMD RX 6950 XT) and an Ubuntu machine
allow, both virtual (the record below has the table). The test game is the scene player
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

*What was run, as recorded at the time:*

Stage 9, 2026-11-30: built on this Mac (Apple clang 21, MinGW-w64 GCC 16 for Windows, Xcode 27.2, NDK) and on the Linux
machine (GCC 15), run on the Mac, on a Windows 11 machine (an AMD Radeon RX 6950 XT, driver 26.9.2, a desktop signed
in) and on an Ubuntu 26.04 machine (GNOME on Wayland, its GPU reached through Hyper-V's GPU partition). Both are virtual
machines: no frame rate of theirs is a real machine's, and none is given. The checks ran here, the engine there
(`tests/remote.py`, [`checks.md`](checks.md) section 9); the oracle ran only here.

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

**10. The modules.** The PSG player and the font, converted from the record (section 8), and the drawing routines. *Done when:* the PSG player's output for a test song meets decision D's standard
against the card playing it in the reference; the font module draws each character of the card's font as the
card's own routine does, compared texel for texel; and neither module names a card, an entry address or a
register.

*Where it stands (2026-11-30):* built, checked on macOS headless ([`checks.md`](checks.md) section 6; the record below). Three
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
witness was not run (the record below). For the maintainer: the reset's divider and tempo, which the card took
from its modes 3 to 5, are given by the game; the playing mask has no way back to the game's thread (`api.md` 6.5 runs
one way); letting a game give its own pitches or tempos is a possible addition, not made.

*What was run, as recorded at the time:*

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

**11. The other cards.** Records to M1 and M2 100% with 0 differing bytes. Where a card's shared code differs
from 3.0's, the difference is read from the records and settled in the module.

*Optional preservation only, not required work* (the maintainer, 2026-11-30): the other System Cards do not need
decompiling. System Card 3.0 ran the earlier cards' games; the later cards add and do not replace; the Arcade Card is a
3.0 with more memory; and the native equivalents are the engine's capabilities. Nothing a game needs waits on this
stage ([`system-card.md`](system-card.md), the other System Cards; [`cards.md`](cards.md)).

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

*Where it stands (2026-11-30):* built and checked on macOS headless ([`checks.md`](checks.md) section 7). The System
Card guide has a row for each of the record's 81 jump table entries, 21 `psg_bios` and 17 `grp_bios` commands (119),
each with its replacement: an engine call, a module call, ordinary C or nothing, with the reason; eleven areas before and
after; what a game must bring; the differences. The conversion guide follows nativeshvc's, its hardware table one row
for each name `npce-find-hardware` prints. `npce-check` is decision G's part that needs no game: it turns a recording
of PSG register writes into voice events, compares two recordings tick by tick and plays one through the engine; a
game's two recorders are its own conversion's. `tests/kit/kit.py` holds the rows to the record and the headers,
compiles and links the 13 examples, holds the math example to the record's own routines, runs both tools, and fails on
each of 13 plants. For the maintainer: entries with no equivalent (`cd_pcmrd`, `bm_free`, `bm_files`, and `ad_stat`
or the song player's playing mask read from the game thread), listed in the guide's section 6.

*What was run, as recorded at the time:*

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

*API 1.1 (2026-11-30):* the maintainer approved adding three of those four. `npce_save_space` (`bm_free`) and
`npce_save_list` (`bm_files`) are added (`api.md` 8): both answer for the saves as they will be once every write and
delete the game has asked for is done, the game thread's own table, so the same at the same update on every run; no
host's code changed. A voice's or a song's status read on the game thread could not be made deterministic: the music
code takes the game's messages on the device's clock, so what it is playing at an update depends on the threads' timing;
the designs that would fix that (sound made only as far as the updates, or the music code on the game thread) change
existing behaviour and `api.md` 2 and 6.2. The maintainer chose to add no status read: a game counts a play's or a
song's length in updates (the System Card guide, 4.3 and 4.7). `cd_pcmrd` stays without one until a game needs it.
Checked on macOS headless by `feature.py`, four new plants failing (the record below). Found, for the maintainer ([`api.md`](api.md) section 13):
`npce_track_read` hands the game the mix's state as of now; the engine's own save names and names differing only in
case are counted differently after a restart.

*API 1.1 as recorded at the time:*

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

Checked (`tests/feature/feature.py`, [`checks.md`](checks.md) section 5): the room and the list at each step of the limit's table (2,048, 131,072
and none, from a folder holding a save and three files that are not saves), a refused write, a write again, a delete;
with two writes held on a FIFO at update 1 and still at update 30; in a new run from the folder; a limit set below the
saves already there (0); eight unusual names (a space, `%`, punctuation, brackets, an upper case first letter, UTF-8 and
127 bytes) in byte order, read back by name, the same list in three runs. Four faults planted each fail: the list in the
order written, the names' first bytes compared signed, the room wrapping past the limit, and the list read from the
folder as it is now. The new checks ran on macOS headless; the macOS app's own save checks (which do not call the two)
passed unchanged. With them, as at stage 12: `scenes.py --player` on Metal (56 COMPARE held), `--prove` and
`--prove-sound`, `music.py --prove`, `feature.py --prove` (17 plants), `modules.py --prove` and `kit.py --prove`. Not
run: Windows, Linux, iOS and Android; no host's code changed, but the two calls are built there only with the engine.

*API 1.2 (2026-11-30):* of what writing the examples found (stage 15, below), the maintainer approved seven, made as
1.2: `NPCE_ADPCM_BASE_MHZ` added, the base the engine's sound code plays `adpcm_rate` by (`api.md` 6.4), and places in
the picture's pixels in a replay, `picture_pointer=` and `picture_touch=` (`api.md` 7), both additions; two corrections
of the engine to its documents, as patches: `sample_bytes` counting ADPCM samples alone (6.1) and typed text kept only
while text input is on (7); and three said in the documents: `npce_pause` the system's suspension, a game's own pause its
own state (1); `npce_sprites_events` not exact-replay game state (3.4); `npce_font_tiles` four tiles whatever the font's
size (`font.h`). Not approved: a pause for a sample voice. No host's code changed. Checked by `feature.py` and
`music.py` (the record below).

*API 1.2 as recorded at the time:*

Writing the two examples (stage 15) found where the API was awkward or silent (stage 15's record, below). The maintainer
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

**13. Checks on every backend,** on approved runs, with what was not run listed.

*Where it stands (2026-11-30), the part stage 9's machines allow:* the scene suite (all 56 COMPARE held, `--prove` and
`--prove-sound` failing on every plant), `look.py` and its plants, on Metal, Vulkan (MoltenVK), Direct3D 12 and Vulkan
on Windows (AMD) and Vulkan on Linux (lavapipe); `music.py --prove` and `feature.py --prove` on macOS, Windows and Linux.
Each backend's 62 pictures at the console's size are Metal's byte for byte; at other sizes they differ only where a pixel
is shared, by the samples a pixel (4 on the Mac's GPU, 8 on AMD and lavapipe). The 17 engine sound files are the same
on every machine. Since then (2026-11-30, the record at the end of stage 16) the same on Linux on a real GPU (dzn over
Direct3D 12 on an AMD card, a second Linux machine), and the grey added by the maintainer's ruling, whose pictures on
the AMD card are a level lower than Metal's in places, within grey's check. Not run: a real phone, real controllers,
listening, Vulkan's validation layers.

**14. Documents,** to nativeshvc's standard: `README.md` (what it provides, using it, tools, running, limits,
checks, what has and has not been run), `docs/api.md`, `contract.md`, `nativepce.md`, `architecture.svg`,
`conversion-guide.md`, `system-card.md` (stage 12), `cards.md` (the card standard, moved from `syscard/README.md` and the three hand-overs),
and `pce-decomp-learnings.md` (from rondoofblood's PLAN, PROCEDURE and HANDBOOK).

*Where it stands (2026-11-30):* written, not yet approved. The README was rewritten to nativeshvc's standard and
length, and what it held moved where a reader would look: the record of what was run, stage by stage, into this plan;
how to run every check into [`checks.md`](checks.md); how the engine is built into [`nativepce.md`](nativepce.md),
with [`architecture.svg`](architecture.svg); the engine's provisional readings into [`hardware-rules.md`](hardware-rules.md)
section 12 and [`api.md`](api.md) section 13; the modules' guidance into [`system-card.md`](system-card.md) section 8.
New: [`cards.md`](cards.md), the standard the System Card records are held to and how one is filed (from the card's
README, its writers' three handover notes, which are in this repository's history, and the tools), and
[`pce-decomp-learnings.md`](pce-decomp-learnings.md). `tests/docs/docs.py` holds the documents to the tree (every
link, every path, option and name they give, the counts and the version they state, and nothing private), each of its
checks shown able to fail ([`checks.md`](checks.md) section 11). No engine behaviour changed. Three disagreements the
work found were fixed in wording only, as the maintainer approved (2026-11-30, "Yes, fix then commit"): `api.md` and
`npce.h` now say grey is not built (a request is reported and nothing is drawn grey, C-8 having no settled source);
`api.md` no longer gives nativeshvc's version numbers (6.11, 6.12) as this API's; and every comment in the headers,
engine and tests that pointed at a README section now names the document and section that holds it, which
`tests/docs/docs.py` holds.

**15. Examples.** A small original HuCard-style game using every part of the picture, PSG, input and saves, as
`comet` does. A small original second example: music from a sound file, ADPCM, saves and the two modules. The System Card's
own CD player and CD+G player are not converted: they exist to read a disc, which the engine does not do. So
there is no full-scale worked example in this repository until a game is converted.

*Where it stands (2026-11-30):* built and checked (the record below). `examples/glowjar`, in a HuCard's manner, uses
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
game with a module), and eleven gaps and awkward calls are listed for the maintainer (the record below).

*What was built, run and found, as recorded at the time:*

Two small original games, [examples/glowjar](../examples/glowjar) (a HuCard's manner: the picture, the PSG, input and saves)
and [examples/driftwood](../examples/driftwood) (a CD game's: the music player, ADPCM, saves, the three modules). Each is one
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
1.2 (stage 12's API 1.2, above) as each says; the eleventh was not proposed and stays as it is:

1. **Built at stage 17** (below; [`nativepce.md`](nativepce.md), the drawing pipeline): Glowjar's far sky is now a draw list with a game shader, and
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

**17. The drawing pipeline** (added 2026-11-30; it should have been a stage from the start). `docs/api.md` section 4
and the overlays: images, draw lists (triangles, lines, images, with depth and a list's own depth and samples), game
shaders in the engine's one shading language compiled for every backend, instanced meshes, a draw list or an image in
a layer's place among the layers and sprites, and overlays, drawn natively into the frame at the window's resolution.
Brought across from nativeshvc's own, on this engine's picture. *Done when:* nativeshvc's own checks of these
(`feature.c`, `mesh.c`, `depth.c`, `pixel.c`, against values worked out by hand) are brought across and pass on Metal,
Vulkan and Direct3D 12; a draw list between this engine's layers and sprites, with a window and a change by line, is
composed in its place; the 56 COMPARE scenes are unchanged by it; and the examples use it. With it, the rough edges
stage 15 listed (its record, above) are each settled or put to the maintainer.

*Where it stands (2026-11-30):* built and committed ([`nativepce.md`](nativepce.md), the drawing pipeline). `src/engine/draw.c` and `compose.c`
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

*What was run, as recorded at the time:*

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

**16. Inspection tools, then finish:** speed per thread, an audit of `src` against the twelve principles. Modelled on
nativeshvc's stages 13 and 14 and its decision F.

*Where it stands (2026-11-30):* built and run; not committed. Three parts.

*Inspection.* What stage 0 copied did not describe this engine: `--inspect` wrote the picture's screen, layers, sprites,
palette and raw changes by line when F12 was pressed, but no tile set, map, image, draw list, mesh or overlay, no sound
at all (its own comment said "each voice"), a colour past 9 bits as a wrong number, and its request flag was a plain
`int` shared by two threads. It is rebuilt (`inspect.c`, and a writer in `picture.c`, `draw.c`, `sound.c`, `music.c`):
everything [`api.md`](api.md) section 10 lists, as text a person and a script read, by key and by update number
(`--inspect-at`, new), the sound's part copied by the audio thread without a lock or a wait. No call was added to the
API; a command-line option was (the maintainer's to say whether that is 1.3). Checks (`tests/inspect/inspect.py`,
[`checks.md`](checks.md) section 13): 182 fields of a scene of known content equal to values stated by hand; each
example's replay inspected at every update gives the same pictures, sound and state hash as without (Glowjar 1,600
pictures, `8e4d43b60d2e24d6`; Driftwood 2,400, `a896abdcb13766ca`); eleven plants each fail their fields, and a replay
with one key moved fails the comparison. In a window on this Mac the sound's part arrived from the audio thread (update
100 taken at output sample 79,360). One expectation of mine was wrong before any engine change and corrected from the
arithmetic: the screen's shape, which the engine rounds to float twice.

*Speed* (`tests/speed`, [`checks.md`](checks.md) section 14), Release builds, the engine's profiler, the first 10
pictures left out; medians, in ms. Machines: **Mac**, an Apple M4 Pro (14 cores), macOS 27.0.1, Metal, Apple clang 21;
**Win**, a Windows 11 virtual machine (Hyper-V) given 16 logical processors of an AMD Ryzen 9 9955HX and a partition of an
AMD Radeon RX 6950 XT, MinGW GCC, Direct3D 12 (Vulkan within 10% unless said); **Lin**, an Ubuntu virtual machine given
2 vCPUs of an Intel Core i9-13900K, GCC 15.2, Mesa's lavapipe (the GPU's work done on those 2 CPUs). The virtual
machines' figures are theirs, not a real machine's. The game thread's time in the engine, a picture (`engine`), against
nativeshvc's target for the same measure, 30 us at the original resolution (its decision F, stage 0; it measured 7.9 us
on this same Mac):

| Picture | Mac | Win | Lin |
|---|---|---|---|
| idle | 0.003 | 0.004 | 0.006 |
| tiles (a 64 x 32 layer scrolling, 64 sprites) | 0.008 | 0.011 | 0.016 |
| heavy (both layers, a list of 2,000 triangles and 500 mesh instances, 512 sprites, windows, both scrolls and a palette entry every line) | 0.208 | 0.287 | 0.514 |
| heavy without the palette by line | 0.081 | 0.076 | 0.104 |
| order FIRST_FRONT (both sets tiled, 256 sprites, windows) | 0.022-0.025 | 0.024 | 0.037 |
| order SECOND_SPRITES_BETWEEN | 0.025 | 0.032 | 0.052 |
| order FIRST_SPRITES_BEHIND | 0.025 | 0.032 | 0.052 |
| Glowjar's replay | 0.163-0.289 | 0.208 | 0.369 |
| Driftwood's replay | 0.007-0.021 | 0.011 | 0.016 |

The render thread's time a picture (its own, which includes waiting for a frame in flight: in the heavy scene on the Mac
70 to 85% of it is that wait, so it is the GPU's time), at the screen's size / 1920 x 1080 / 3840 x 2160: Mac idle 0.14 /
0.12 / 0.20, tiles 0.12 / 0.36 / 0.91, heavy 3.8 / 5.2 / 7.5, heavy without the palette by line 1.0 / 2.8 / -, the orders
0.17-0.23 / 0.75-1.38 / 1.9-3.9, Glowjar 1.7 / 2.0 / 3.4, Driftwood 0.24 / 0.67 / 0.71; Win (Direct3D 12) idle 0.19 /
0.34 / 0.50, heavy 4.3 / 7.0 / 4.4, the orders 0.29-0.41 / 0.57-0.81 / 1.0-2.2, Glowjar 0.60 / 0.44 / 0.43, Driftwood
0.24 / 0.44 / 0.85; Lin at the screen's size: tiles 9.5, heavy 200, the orders 19-34, Glowjar 54, Driftwood 4.9 (a CPU
rasterizer). The sound, per second of sound: every voice (six PSG voices with noise and modulation, one direct, one ADPCM)
on the audio thread in a window on the Mac 6.2 ms (idle 0.47), with a 22,050 Hz FLAC track playing 20.8; headless, made
on the game thread, every voice 1.9 (Mac), 2.4 (Win), 4.0 (Lin). The decoder alone, a 48 kHz stereo FLAC: 0.38 (Mac),
0.24 (Win), 0.79 (Lin); WAV 0.03-0.07.

Out of proportion, with where the time goes (nothing was optimised): (1) **a palette entry changed by line** makes a
whole 512-entry version of the palette for each such line, built (`picture.c` `build`), converted and uploaded on every
picture (`picture.c:890`, `:1211`): 0.13 of the heavy scene's 0.21 ms on the game thread and 2.9 of its 3.9 ms on the
render thread at the screen's size, and Glowjar's backdrop by line (`glowjar.c:999`) puts it at 5 to 8 times
nativeshvc's 30 us; (2) **the music player's mix** costs 14.6 ms per second of sound to resample a 22,050 Hz track (its
32 taps a sample read one frame at a time through the ring), forty times what decoding it costs; (3) headless, a track's
sound waits on the decoder thread's condition with a 1 ms poll (`music.c` `eng_music_headless_fill`): a mean of 1.3 ms
an update on Win against a median of 0.07; (4) Glowjar's own update takes 0.40 ms on Win against 0.027 on the Mac and
0.012 on Lin: not explained (the game's code and the engine calls it makes, `npce_display_info` twice an update among
them); (5) on the Mac the game thread's figure grows with the window's size in some runs (heavy without the palette 0.081
at the screen's size, 0.151 at 1080p) and not in others: not explained, one run each. This engine's own target is the
maintainer's to set.

*The audit* ([`audit.md`](audit.md), `tests/audit/audit.py`, [`checks.md`](checks.md) section 15): ten parts, each
holding what it finds to a record and each failing on a plant; everything still open in one place, [`open.md`](open.md)
(83 items). Fixed as plain faults: the build's version said 1.1.0 (`CMakeLists.txt`; the `version` part fails on it);
the inspection's shared flag (in the rebuild; no check fails on the race itself). Every other finding is listed for the
maintainer in `audit.md`.

*What was run, as recorded at the time:*

Stage 16, on this Mac (Apple clang 21), the Windows machine and the Linux machine, 2026-11-30:

- Built with no warnings: headless with Metal and with no renderer (Release and Debug), the macOS host (Release), the
  Windows checks cross-built here (Direct3D 12 and Vulkan), the Linux ones built there (Release).
- On the Mac with the stage's engine: `link`; `scenes.py --prove --prove-sound` (every verdict as before, every plant
  failing); `look.py --sgx` and its `blue` and `seam` plants failing; `music.py --prove`; `feature.py --prove` (headless);
  `modules.py --prove`; `kit.py --prove`; `draw.py --prove` (its `mesh-size` plant first did not build: the run lacked
  `DXC`; run again with it, it fails as it must); `docs.py --prove`; `inspect.py` and `--prove`; `audit.py` and `--prove`.
- The examples' replays at four window sizes on the Mac, Win (both backends) and at the screen's size on Lin: the recorded
  state hashes, `8e4d43b60d2e24d6` and `a896abdcb13766ca`, every time.
- In a window on the Mac: Glowjar inspected at updates 100 and 200; the speed scenes' sound (played aloud, through the
  speakers, without warning the maintainer first: it was noise by design).
- Not run at this stage: the scene suite, `look.py`, `music.py`, `feature.py` and `draw.py` on Windows, Linux or MoltenVK;
  the feature check in its app; the card's image gate; iOS and Android; any check of a figure against a target (none is
  set).

*After stage 16: six of the audit's findings closed* (2026-11-30; the maintainer approved each on the approach
proposed). What was done and how each is shown is [`audit.md`](audit.md) section 9; in short: every declared call is
held by a check shown able to fail (`tests/scenes/own.py` for `npce_sprites_events` and `npce_psg_read`, the feature
check's calls part for the twelve held only by the examples or by hand); the game's files are the host's to give
(`host_asset_file`), with no platform conditional left in the engine; nativeshvc's SNES picture is out of the renderer
(the interlaced picture target, the frame, extra and texture targets, mipmaps, arrays and three programs); `api.md`
says what `npce_cores`, `npce_display_info` and `npce_window_to_picture` read; a report made on the audio thread is
queued without a lock and printed (and a Debug build ended) by another thread; and a palette row by line is sent only
where it differs from what the texture holds. This engine's speed target is nativeshvc's, set by the maintainer: at most
30 us of the engine's own work a picture on the game thread at the console's size. After the change, on this Mac
(medians, ms): idle 0.003 (0.003 before), Glowjar's replay 0.048 (0.287), the heavy scene 0.096 (0.208): met by idle
only. What remains is `compose`'s strips, cut a line each where each line has its own palette row (the heavy scene's
2,646 draws against 371 without it), which is also the heavy scene's render-thread time (3.91 ms after, 3.89
before); stage 16's record above put that time on the palette's upload, which it was not (`audit.md` section 9).

*The second change, to the strips* (the maintainer's ruling of 2026-11-30, section 10): a strip's rectangle is a record
of its values in the frame's words, not a draw, and each capability draws its records together, the strips cut
exactly as before. Glowjar's 928 draws a picture became about 14, the heavy scene's 2,646 13; every picture of the
scene suite, `draw.py`, `look.py` and both examples' replays the same byte for byte on Metal and Direct3D 12. On this
Mac the render thread fell to about a quarter (Glowjar 1.70 to 0.40 ms, heavy 3.94 to 1.19) and the game thread by
less: in quiet runs Glowjar 0.045 to 0.038 ms and heavy 0.100-0.109 to 0.082; in loaded runs within the noise. The
30 us target is still met by idle alone; what remains is `build`, the line limit's pieces and the walk of the strips
([`audit.md`](audit.md) section 10, item 1). Grey, the inspection key and the keyboard were built the same day (the
same section's items 2 to 4).
**Ruled 2026-11-30** (the maintainer, asked whether to accept these figures and set this engine's own target for a busy
picture or keep pushing toward 0.030 ms: "Accept those figures"): the 30 us target, taken from nativeshvc, is met by an
idle picture; for a busy picture the measured figures are accepted as this engine's own, and no further work on the
strips' cost is asked for. The figures, the engine's own work a picture on the game thread, on this Mac (an Apple M4
Pro, Metal, a Release build, at the screen's size): idle 0.003 ms, Glowjar 0.038 ms, the heavy scene 0.082 ms. They are
not a new numeric target; `tests/speed` stays a measurement, not a pass mark.

Run, 2026-11-30: built with no warnings headless with Metal, with MoltenVK and with no renderer (Release and Debug), the
Windows checks cross-built here (Direct3D 12 and Vulkan), the Linux ones built there (the same 2 warnings as before the
change), and the test game for macOS, the iOS Simulator, Windows and Android; the test game run in the Android emulator
(its packaged scene read through the host and drawn). On this Mac: `link`; `scenes.py` with `--prove` and
`--prove-sound`; `look.py` and `--sgx`; `music.py --prove`; `feature.py --prove` (headless); `modules.py --prove`;
`kit.py --prove`; `draw.py --prove`; `inspect.py --prove`; `docs.py --prove`; `audit.py` and `--prove`: every check
passing and every plant failing. Every picture of the scene suite and `draw.py` on all five backends (Metal, MoltenVK,
Direct3D 12 and Vulkan on the Windows machine, Vulkan on the Linux machine), `look.py` and both examples' replays on
Metal and Direct3D 12, byte for byte the same as before the change, the replays at their recorded state hashes. Not run:
`feature.py --app`, `music.py` and `feature.py` on Windows or Linux, iOS beyond its build, any figure on another machine.
Correction (found after): the pictures before and after this change were compared on Metal and Direct3D 12 only (its
runs hold no others); Vulkan was compared in the next record, on MoltenVK and on the Windows machine, not on lavapipe.

*The iOS Simulator, Linux on a real GPU, and Vulkan after the strips* (2026-11-30, the maintainer's rulings: the
Simulator's black screen "Fix it yes"; a second Linux machine, whose GPU works). No engine code was changed.

- **The iOS Simulator** (Xcode 27.2, which ships no Simulator app here: the screen read with `simctl io screenshot` and
  the desktop app's Simulator panel). The test game (`tests/scenes/package`) on an iPhone 18 Pro, iOS 27.0: the first
  launch after boot showed black for 3 s while starting, then the picture; launched again, 60 captures over 81 s, every
  one from 1.0 s on the picture (the Android emulator's picture of the same scene, letterboxed). The same with stage 9's
  own commit built, with the panel's stream detached, turned a quarter both ways, after a return from the home screen,
  and on an iPhone 17e with iOS 26.5. nativeshvc's example (its last commit before its presented handler, which its
  current tree calls on the Simulator and so does not build there) the same: black while it starts, then its picture.
  Glowjar played by touch: its title, then the lamplighter walking on the right button. Stage 9's black screen did not
  recur, and its procedure (device, timing) is not recorded, so its cause is not known; nothing was changed for it. The
  code read for it, the same as nativeshvc's but for names: a `CAMetalLayer` in BGRA8, no colour space set,
  `framebufferOnly` off, `presentsWithTransaction` off, opaque, its drawable the view's bounds times the screen's
  native scale, two drawables, taken and presented from the engine's system thread through the command buffer.
- **Linux on a real GPU:** a second Ubuntu 26.04.1 virtual machine (16 vCPUs, GCC 15.2, CMake 4.2.3, Vulkan's headers
  installed), its AMD Radeon RX 6950 XT reached through dzn (Mesa 26.0.8's Vulkan over Direct3D 12, Vulkan 1.2, not
  conformant; 1 or 4 samples a pixel), the oracle and every comparison here (`tests/remote.py`). Built there with no
  warnings (headless with Vulkan, and with no renderer in Debug). The scene suite: all 56 COMPARE held, `--prove` and
  `--prove-sound` failing every plant (the engine's-own and grey plants are built and run on this Mac whatever the
  player, so those ran on Metal); `look.py` and `--sgx`; `draw.py`; `music.py --prove` and `feature.py --prove`, every
  check met (two plants not judged there: below); both examples to their recorded state hashes. Every picture against
  Metal's: 140 of 174 the same byte for byte, all 56 COMPARE scenes among them. The others, each from the pixels:
  (a) grey's five, a level lower (134 to 133 and the like) everywhere they differ, and the same byte for byte as
  Direct3D 12's and AMD's own Vulkan's on the Windows machine: the AMD card's conversion to 8 bits, within grey's
  check; (b) 27 pictures of `look.py --sgx` and `draw.py`'s pixel tests, by 1 of 255, every one on an edge, each of the 57,001
  channels at a value a mix of 4 samples of its neighbouring colours makes exactly half-way (a test such a rounding must
  pass): a resolve rounding a half
  the other way, with the same 4 samples as this Mac's GPU (`look.py` plain is Metal's byte for byte; Direct3D 12 on
  Windows, at 8 samples, differs from both as before); (c) `draw.py`'s depth pictures 25 and 26, two coplanar floors
  drawn with no bias, which the check shows and does not judge: 1,312 of 1,617 points green, as Direct3D 12 on the same
  card gives, against Metal's 954 and 963: which of two equal depths wins is the GPU's rounding. The examples' pictures:
  Glowjar's 1,259 of 1,600 differ, every channel by 1 and always lower (as grey); Driftwood's 64 of 2,400 (in its first 68
  updates, the title), 9,145 channels by 1 and 9 channels of three pixels by 3 to 11, on the crystals' edges where three
  colours meet, which fits a sample's coverage at a geometric edge and could not be reduced exactly from the pixels.
  None is a fault of the engine's Vulkan backend: MoltenVK, the same backend, gives Metal's pictures byte for byte, and
  each difference is one Vulkan leaves to the driver. Vulkan's validation layers are installed on no machine used, so
  were not run. No window: the machine has no desktop session.
- **Vulkan after the strips:** MoltenVK and Vulkan on the Windows machine, each built from the commit before the change
  and from the change: the scene suite, `draw.py` and `look.py` (plain and `--sgx`) passing on both, and every
  picture the two share the same byte for byte (168 each); the six grey pictures are new. MoltenVK's pictures are Metal's
  byte for byte, all 174, at every size; the Windows machine's at the console's size are Metal's but grey's (as above).
- **Found in the checks, not changed:** off macOS, `music.py`'s `audio-print` plant and `feature.py`'s `null-resdir`
  plant cannot be judged (the only checks that catch them run on macOS, or beside the program), yet each is counted as
  a plant that did not fail, so both suites exit 1 through `tests/remote.py` with every check met and every other plant
  failing. A program a check gives up on there (the `pause-headless` plant, which waits for good) runs on until the
  runner's own limit on that machine (870 s); it was stopped by hand.
- **On this Mac:** `scenes.py` with `--prove` and `--prove-sound`, `look.py` and `--sgx`, `music.py --prove`,
  `feature.py --prove` with the app, `modules.py --prove`, `kit.py --prove`, `draw.py --prove` (with `DXC`; without it
  its `mesh-size` plant does not build, as before), `inspect.py --prove`, `docs.py --prove`, `audit.py --prove`: every
  check passing, every plant failing. Both examples replayed to `8e4d43b60d2e24d6` and `a896abdcb13766ca`.

**18. nativeshvc's work since the copy** (2026-12-29). The maintainer: "Update nativePCE to be up to date with all the
enhancements and features of nativesvhc since nativepce's last work, including Cathode, the CRT simulation nativesvhc now
includes." nativeshvc's commits from `c024932` (6.15) to `3398078` (6.41.3) were gone through one by one.

- **Brought across:** picture shaders and Cathode; run-ahead; the local network; a list drawn into an image; a picture of
  lists alone; smooth shades; the game's own sound; presses between two updates, the characters of the on-screen keyboard,
  Android's background, haptics and the safe area; Sony's pads read from the device on Windows; Direct3D 11 where a
  machine has no 12; the pace of pictures from when the display shows them; and the renderers' speed work (passes that
  need no depth or samples without them, a picture of whole dots at its own size, textures sent once however often they
  are written, tiles as rectangles on PowerVR).
- **Made again for this console,** since its picture is not the SNES's: a line may be 256, 341 or 512 dots and change from
  one to the next, so every pass of Cathode that looks at a neighbouring line finds its dots by place; the scene by its
  dots is this engine's strips, with the SuperGrafx's second set and orders; smooth shades are of the backdrop's and the
  border's palette entries by line; `mix` is at the device's own rate.
- **Not brought, having nothing to answer to:** Mode 7, colour maths and its fixed-colour fade, interlace, brightness
  between levels, a list placed among tile priorities (a tile has none here), `mix_fine`, `--sound-heard` and the
  32,040 Hz sound path. nativeshvc had work not committed on that day; it is not here.
- **Run on this Mac:** the scene suite, 0 failing, the COMPARE scenes byte for byte as before; `look.py` and `--sgx`;
  `draw.py --prove` on Metal, and `draw.py` on MoltenVK; `cathode.py` at four sizes with HDR and the beam on Metal, every one of
  its twelve plants failing, and at two sizes on MoltenVK; `ahead.py`; `parts.py`; `music.py`; `feature.py`; `modules.py`;
  `inspect.py`; `kit.py`; `audit.py`; `docs.py`. Glowjar in a macOS window with Cathode and without, its own picture read back
  and looked at.
- **Built, with no warnings, and not run:** Glowjar for iOS, the iOS Simulator, Android, Windows with Direct3D 12 and 11,
  and Windows with Vulkan. **Not built:** Linux. **Not seen:** HDR and the beam on a display; Direct3D 11 at all.
- **Speed,** 1.2 and 1.3 measured one after the other on this Mac (`speed.py`, Release, Metal; the engine's own work a
  picture on the game thread, then the render thread's, in ms, at 1920 x 1080): idle 0.003 to 0.004 and 0.27 to 0.16; tiles
  0.010 to 0.009 and 1.04 to 0.14; the heavy scene 0.087 to 0.066 and 7.85 to 4.14; the SuperGrafx's second order 0.047 to 0.027
  and 2.90 to 0.24; Glowjar 0.048 to 0.038 and 1.00 to 0.54; Driftwood 0.010 to 0.008 and 0.56 to 0.18.

- **1.3.1, the same day:** nativeshvc's `9f26b1e` (6.41.4), Cathode's alone, brought across. Two faults of it were found by checks
  written here and closed here: a game paused for more than 120 pictures went black, its light let go by the renderer, and
  headless a scene that stood was made from light never drawn, unless every picture was read. Both were seen in
  nativeshvc's own commit as well. A light target's pass runs on every frame now, as a sized side target's does (`rr.h`).
  Its `still` check, as first ported here, could not see a texture written while the scene stood, as both of its rounds missed it
  alike (nativeshvc's own sees it, in fewer pictures); the second round is drawn whole by something else now. Run: `cathode.py` on Metal at four sizes and on MoltenVK at two, all seventeen plants failing; the
  scene suite and `draw.py` on both; `inspect.py`, `ahead.py`, `feature.py`, `music.py`, `modules.py`, `parts.py`, `kit.py`, `audit.py`,
  `docs.py`; Glowjar with Cathode in a window at 60 Hz, and a small game paused in one for 360 pictures. Built with no warnings for the
  same six platforms. Not seen: a display faster than 60 Hz, which is what the work is for.
  The GPU's time for a refresh, two to an update, 1.3.0 to 1.3.1 (the least of five runs in turn, M4 Pro, its clock not held, so rough): at a phone's
  1179 x 2556, moving 1.80 to 1.53 ms, with the beam 1.14 to 0.88; a film at 15 a second 1.11 to 0.61, with the beam 1.11 to 0.62.
  At 1920 x 1080 1.20 to 0.90, 1.48 to 0.96, 1.33 to 0.78 and 2.06 to 1.16.

**After the engine:** Rondo of Blood's conversion, in its own repository, with its own plan. Converting a game is not
NativePCE's domain (the maintainer, 2026-11-30: "I'll start the conversion as its own branch int hat repo when nativepce
says it's fully ready to go. It's not nativepce's domain to do it"). NativePCE's work ends at being ready, and saying so
plainly.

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

**Ruled by the maintainer, 2026-11-30**, on each question the audit (stage 16, [`audit.md`](audit.md),
[`open.md`](open.md)) left for him, asked one at a time:

| # | Question | Ruled |
|---|---|---|
| 1 | Speed: the engine's own work a picture on the game thread, with the target nativeshvc's | Make a second change to cut the cost of cutting a picture into strips where values change by line. The target stays at most 30 us at the console's size (what was done and measured: stage 16's record, after the six findings). Then, asked whether to accept the figures after it or keep pushing toward 0.030 ms: "Accept those figures": 30 us is met by an idle picture; for a busy picture the measured figures (this Mac, an Apple M4 Pro, Metal, Release, the screen's size: Glowjar 0.038 ms, the heavy scene 0.082 ms) are this engine's own, no further work on the strips' cost is asked for, and `tests/speed` stays a measurement, not a pass mark |
| 2 | Grey (`npce_screen.grey`, `NPCE_LINE_GREY`; C-8, UNSOURCED) | Build it with a standard brightness formula, marked provisional until a real source turns up ([`hardware-rules.md`](hardware-rules.md) C-8) |
| 3 | The inspection key reaching the game | Hide it from the game whenever inspection is switched on ([`api.md`](api.md) section 10) |
| 4 | `host_keyboard_attached` answering 1 on every desktop | Fix it now: each desktop host answers from what is attached, by the system's own means |
| 5 | `npce_canvas` keeping the card routines' quirks | It keeps them |
| 6 | `npce_track_read` reading the audio thread's mix | It stays as it is, with a clear warning that a game using it in its logic gives up exact replay ([`api.md`](api.md) 6.6) |
| 7 | The hardware rules still OPEN or UNSOURCED | They stay as documented guesses for now. He has a real PC Engine and will test later: the ROMs most worth running first are [`console-tests.md`](console-tests.md) |
| 8 | `NPCE_LINE_SCROLL_Y`'s value + 1 | Kept: the console's rule |
| 9 | The modules' header comments naming the card entry each call replaces | They stay |
| 10 | The other System Cards | Not needed: System Card 3.0 ran the earlier cards' games, the later cards add and do not replace, the Arcade Card is a 3.0 with more memory, and the native equivalents are capabilities. Stage 11 is optional preservation only |
| 11 | Converting a game | Not NativePCE's domain: "I'll start the conversion as its own branch int hat repo when nativepce says it's fully ready to go. It's not nativepce's domain to do it". NativePCE's job ends at being ready and saying so plainly |
| 12 | Listening, and real devices | He listened to both example games and it sounded good. Real devices are not being tested now; simulators are fine for now |

## 11. What is not known

- Whether the API covers a real game before one runs on it.
- Which of the rules still OPEN or UNSOURCED in `hardware-rules.md` a converted game depends on. The scenes have
  recorded each place they reach where the documents and Beetle PCE disagree (DOCUMENT and WITNESS scenes,
  [`checks.md`](checks.md) section 3); what a game needs is not known until one is converted.
- Whether the sound is right to a listener beyond the example games, which the maintainer heard and found good
  (2026-11-30): the scenes' sounds have been measured and not heard.
- How the engine runs on a real phone, with a real controller, or at a real machine's frame rate: none has been run.
- Whether a game uses a music track's position as game state (a cutscene timed to its music). The music player
  gives its position, as it is (ruled 2026-11-30); a game that uses it in its logic gives up exact replay
  ([`api.md`](api.md) 6.6).
- The size of the work. No duration is claimed.

## Appendix A. The hardware's rules

In its own document, [`hardware-rules.md`](hardware-rules.md) (stage 1). [`api.md`](api.md) section 12 maps each of its
rules to a call or lists it as retired.
