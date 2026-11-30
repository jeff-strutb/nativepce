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

**The engine does not exist yet.** Its API is written; nothing of the picture, sound or music player is built. What
is here is stages 0 and 1 of the plan:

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
- **A temporary stand-in,** so that the copied layers build and run before the engine exists: a picture and sound
  that do nothing (`src/engine/stub.c`). Most of the header's calls are declared and not yet defined. The stand-in
  goes when stages 3 and 6 write the picture and the sound. `tools/npce-shaders` is copied but cannot run until the
  engine has a drawing program of its own.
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
    src/engine, src/dsp      the loop, jobs, files, input, the temporary stand-in; the resampler
    include/npce             the API's header, 1.0
    tests/                   the one check so far: the engine links and its loop runs
    cards/                   the System Card records, one folder per card, and their tools
    docs/                    the plan, the hardware's rules, the API and its contract
    tools/                   npce-build, npce-shaders, npce-icons, npce-padmap
    references/              your card images (not tracked)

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

Not run: the macOS window host; the Vulkan and Direct3D 12 builds, and every host but macOS and headless. Nothing is
drawn or heard: there is no picture or sound yet.
