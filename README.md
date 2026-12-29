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

## Where it stands

**Ready for a first game to be converted onto it, with known limits:** [docs/readiness.md](docs/readiness.md).

The engine is at API 1.3, which brings across everything nativeshvc gained up to its own 6.41.4 that is not about the SNES
(the plan, stage 18). The picture, sound, music files, input, saves, the drawing pipeline, three optional
modules, the integration kit and two small example games are built. Its checks have been run on macOS, Windows and
Linux, on Linux both on a software driver and on a real graphics card (through dzn, Vulkan over Direct3D 12); a test
game has also been seen on the Android emulator, and the test game and an example seen and played on the iOS Simulator. The inspection tools, the speed measure and the audit of the source against its principles are built
(stage 16): what the audit found is [docs/audit.md](docs/audit.md), six of its findings since closed (its section 9), and
everything still open is [docs/open.md](docs/open.md). The maintainer then ruled on every decision the audit left
(2026-11-30; the plan's section 10): grey is built with a standard brightness rule, marked provisional; the inspection
key is kept from a game while inspecting; the desktops say whether a keyboard is attached from what the system reports;
the hardware rules still open stay documented guesses until he tests them on his own console
([docs/console-tests.md](docs/console-tests.md) lists the test ROMs to run first). The engine's own work a picture is
held to nativeshvc's target, 30 us at the console's size; idle pictures meet it and the busiest do not (the plan,
stages 16 and 18). The other System Cards' records are optional preservation, not needed by any game. No game has been
converted to it, and converting one is not this project's work: a game's conversion is its own branch in that game's
repository, begun once NativePCE says it is ready. The plan, [docs/native-engine-plan.md](docs/native-engine-plan.md),
opens with what has and has not been run on each platform, and keeps the record of each stage.

In scope: HuCard, CD-ROM² and Super CD-ROM², Arcade Card, SuperGrafx, and the 6-button pad, multitap, mouse and Memory
Base 128.

![How a game and NativePCE fit together: the game calls the API and the engine calls the game; the engine's parts; the picture's layers and how each picture reaches the window through the renderer and the host; and sound's path from the music code and the music player to the device](docs/architecture.svg)

## What it provides

- **A loop.** The engine calls the game's `update` at the rate it chooses and its `draw` once per picture, telling it
  how far it is between two updates.
- **Threads.** System, game, render and audio threads, a thread that decodes music files, and a job pool. Game state
  depends only on the updates run and their input, so a replay gives the same state on every run and machine.
- **The picture, drawn natively on the GPU.** Tiles, maps, the background layer, sprites of every size with their
  flips, priority and line limit, the 512-entry palette in the console's 9-bit colours, the three pixel widths and the
  border, as the PC Engine had them, at any picture size. Each becomes native geometry and GPU state at the window's
  own resolution: the layer and the sprites are instanced quads, priority is depth, the first sprite to show a pixel
  keeps it by stencil. A picture all on whole dots, with nothing between them, is drawn at its own size and enlarged once,
  the same to look at and cheaper. Backends: Metal, Vulkan, Direct3D 12, and Direct3D 11 where a machine has no 12.
- **Cathode, a television** (`npce_picture_shader_set`): the finished picture shown through a simulated slot-mask CRT, made
  from the game's own dots and layers rather than a finished window. Scanlines as beams whose width follows their light,
  dithers and every-other-dot transparency run together as a set showed them, phosphor that fades, bloom, and the slots;
  each line at its own pixel width; colours and brightness kept. It uses an HDR display's extra light by itself, and on
  120 Hz and up draws the picture as a beam does, for sharper motion. Off unless a game turns it on.
- **The SuperGrafx.** The second layer and sprite set, the two windows and their regions, and the three orders of the
  two sets; the two orders no depth can give are drawn by stencil, still in one pass.
- **Changes by line,** from a table of values: the scroll, the layer and sprites on and off, the planes read, each
  line's width, pixel width, border and blank, the windows and regions, and palette entries from a line or from a
  column of one. They become strips of rows drawn with their own values, in the same pass.
- **A drawing pipeline.** A game's own drawing straight into the frame in a layer's place among the layers and
  sprites: images, triangles and lines with depth and perspective-correct textures, instanced meshes, a list's own depth
  and samples, and game shaders compiled for every backend at build time; and overlays, the game's UI over the picture
  in window pixels. A draw's alpha is how much of a pixel it covers, kept as a whole number of the pixel's samples;
  overlays are the one blended drawing.
- **Lists as images and whole pictures.** A draw list drawn into an image on the GPU, for effects of several passes, and a
  picture made of draw lists alone.
- **Sound.** The PSG's six voices and more: the 32-step wave, noise, modulation, the balances and direct mode, worked
  out at their own counts with exact phase and band-limited to the device's own rate, with the game's music code on the
  audio thread, or its own sound as plain PCM mixed in.
- **ADPCM.** Voice samples decoded by the chip's rule at its sixteen rates or any other, with stop, play on, loop,
  volume and fade, as sample voices mixed with the PSG.
- **Music from sound files.** A game brings its music as WAV or FLAC files, such as its CD audio ripped to FLAC, and the
  engine streams them from a thread of its own: play, pause, stop, a loop that joins exactly, a place to start from,
  volume and fade, and the position.
- **Input.** Every keyboard key; eight controllers, each with sixteen buttons, two sticks and two triggers; the pointer
  with its movement, buttons and wheel; ten fingers on a touch screen; each as the device has it. The game maps its pad,
  six-button pad, multitap or mouse onto them, and every device replays from a file.
- **Run-ahead.** For a game that answers a press late: the engine steps it a few updates on for the picture alone and puts
  everything back, so the answer shows sooner and the real game is unchanged.
- **The local network.** Packets between copies of a game on one network, and options to try it on a bad one.
- **Saves and game data.** Native files by name, written off the game's thread, whole or not at all, with the room left
  and the list of saves; in the system's save folder or, when the game asks, its own folder; and packaged assets.
- **Full screen and the window.** The picture at its shape in any window; full screen switched by the player or the
  game on macOS, Windows and Linux.
- **Profiling and inspection.** Time per thread and per zone; on request (a key, or an update number) a text of
  everything the game has set: the picture, the draw lists, the overlays, every voice, the music player and the limits.
- **Three optional modules,** converted from the System Card's shared code, each linked only by a game that used that
  code, each taking its data from the game: `npce_songs`, Hudson's PSG song player; `npce_font`, text from a font the
  game supplies; `npce_canvas`, the card's drawing on a bitmap.

## Sharp at any window size

An emulator draws a 256 x 240 picture and then stretches it to the window, so it has to choose a filter.
Nearest-neighbour keeps the pixels hard but gives uneven pixel widths at non-integer scales. Bilinear gives even widths
but blurs every texel edge, more the larger the window. Sharp-bilinear shaders patch over this with an integer
pre-scale and a smoothing pass, and still resample a finished picture.

NativePCE has no finished low-resolution picture to stretch. Tiles and sprites are drawn as geometry at the window's
own resolution, and each window pixel looks up its texel as it is shaded. The shader does the edge mixing itself
(`sharp()` in `src/engine/shaders/common.glsl`): it reads exact texels with no hardware filtering, and works out from
how many texels one window pixel spans how wide the blend at an edge should be.

- A pixel inside a texel takes that texel's colour whole, exactly.
- Only a pixel an edge between texels falls in mixes the neighbouring texels, so every edge is about one window pixel
  wide.
- That holds at any window size, shape and non-integer scale, and for each of the console's three pixel widths on its
  own lines of one picture, with no integer pre-scale and no post-filter.

## No emulation, no System Card, no disc

No bus, memory mapper, emulated processor, chip model, interrupt or console clock. The engine follows the PC Engine's
rules for how things look and sound, because those rules are the console's output.

A CD game reached the machine through a System Card. NativePCE keeps no card's interface: a BIOS re-implemented behind
its old entry points is an emulator's technique, and its calls name sectors, tracks and banks. A converted game calls
the engine's own capabilities, as a converted SNES game stopped writing registers. Only the card's real shared code is
converted, as the optional modules. Why, and what replaces each of the card's 119 entries and commands:
[docs/system-card.md](docs/system-card.md).

No disc is read. A game's data is its packaged assets, and its music is the sound files it brings. Neither the engine
nor a module needs a card image.

The rules come from the published documentation first. Beetle PCE is the reference emulator, but it is not cycle exact,
so it is a witness and not the truth: where a primary document settles a rule against it, the engine follows the
document, and where the sources disagree the rule is marked OPEN ([docs/hardware-rules.md](docs/hardware-rules.md)).
The basis is the hardware, never one game's use of it, and nothing of the reference enters the engine.

## The System Cards

The cards are kept as records, to the standard of the game decompilations they come from: assembly that reassembles to
the card's image byte for byte, and C that does exactly what the assembly does. System Card 3.0 (Japan) is complete,
in [cards/super-3.0-j](cards/super-3.0-j). The other cards need no record for any game: System Card 3.0 ran the
earlier cards' games, the later cards add and do not replace, the Arcade Card is a 3.0 with more memory, and what a
game needed of any of them the engine gives as its own capabilities; recording them would be preservation only. The
standard and the tools: [docs/cards.md](docs/cards.md).
You supply the card image; none ships. It is needed only to check the record and to hold a module to the record's own
C: the engine and its modules never read one.

## Using it

Read [docs/api.md](docs/api.md) for the contract and [docs/conversion-guide.md](docs/conversion-guide.md) to bring a
game to the engine. A game written for a System Card also needs [docs/system-card.md](docs/system-card.md): every one
of the card's entries with what replaces it, each area converted before and after, and the three modules in full.
How the engine is built: [docs/nativepce.md](docs/nativepce.md). What decompiling for this machine taught:
[docs/pce-decomp-learnings.md](docs/pce-decomp-learnings.md).

Two small original games show the whole API used together, each built for every platform with one command and each
with a README that maps every piece of it to `docs/api.md`: [examples/glowjar](examples/glowjar), in the manner of a HuCard (the picture, the SuperGrafx, changes by
line, a draw list with a game shader, the PSG, every device, saves), and [examples/driftwood](examples/driftwood), in
the manner of a CD game (music from a FLAC file, ADPCM narration, the three modules, named saves, an instanced mesh).
They are not conversions: there is no worked example of a whole converted game here until one is converted.

| Tool | What it does |
|---|---|
| `tools/npce-find-hardware` | Lists what a game's C must change: each hardware touch with its row of the conversion guide's table, each System Card call with its row of the System Card guide |
| `tools/npce-build PLATFORM GAME_DIR` | Builds and packages a game |
| `tools/npce-shaders SRC OUT [RENDER]` | Compiles a game's shaders for every backend (`npce_game` runs it) |
| `tools/npce-icons IMAGE OUT PLATFORM` | Makes a platform's icon from one square PNG (`npce_game` runs it for `ICON`) |
| `tools/npce-check` | Holds a converted game's sound to its original's by voice events: turns a recording of the PSG's register writes into voice events, compares two recordings tick by tick, and plays one through the engine |
| `tools/npce-padmap` | Writes the controllers' button maps from SDL's controller database (for the engine's maintainers) |

```bash
tools/npce-find-hardware path/to/game/src
```

```bash
tools/npce-build macos path/to/game
```

Platforms: `headless`, `macos`, `ios`, `ios-simulator`, `android`, `windows` (Direct3D 12, with 11 behind it), `windows-vulkan`, `linux`.

Android needs `ANDROID_HOME` and `ANDROID_NDK_HOME`. Building a game with shaders needs `glslangValidator` and
`spirv-cross` on the build machine, and `dxc` for Direct3D 12 (without it the Direct3D 12 shaders are left out with a
warning). A Windows build from macOS or Linux uses MinGW-w64. The System Card's tools need the pinned assembler, which
`./setup.sh` fetches and builds inside the repository.

## Running

```
game                                  in a window
game --headless --updates N           N updates, one picture each, no real time
     --updates N                      end after N updates
     --input FILE                     the devices by update number (docs/api.md section 7)
     --shots DIR                      each picture, as DIR/NNNNNN.ppm (the folder is made)
     --sound FILE                     16-bit stereo at 48,000 Hz (headless)
     --inspect FILE                   the engine's state, as text, each time F12 is pressed (docs/api.md 10)
     --inspect-at N[-M][,...]         and at these update numbers
     --ahead N                        start with N steps of run-ahead, no more than the game's (docs/api.md 1.1)
     --ahead-check                    hold each update against the step that guessed it; exit 1 if any differ
     --state FILE                     a hash of the kept memory after each update
     --real-time                      headless at the game's own rate, for two that play each other
     --net-lag MS[,JITTER[,LOSS]]     what the network brings held back, and some of it lost (docs/api.md 8.1)
```

Full screen: macOS's View menu or Control-Command-F; F11 or Alt+Enter on Windows and Linux.

## The PC Engine's limits

Limits are settings a game chooses: `npce_limits_set` for sprite cells a line and sprites kept to the picture,
`npce_sound_limits_set` for PSG voices, sample voices and ADPCM memory, `npce_save_limit_set` for the saves' bytes (the
console's 2,048 or a Memory Base 128's 131,072). By default there are none.

## Checks

Build with `-DNPCE_TESTS=ON`. Each check is made for one part of the engine; none is a game. How to run each:
[docs/checks.md](docs/checks.md).

The scene suite (`tests/scenes/scenes.py`) makes each of the PC Engine's picture and sound features both as a test ROM
of this project's own, run on Beetle PCE through `tests/oracle`, and as a scene the engine plays, and compares them at
the console's size: 84 scenes, 56 COMPARE (the engine must match), 4 DOCUMENT (a document settles the rule against
Beetle PCE) and 24 WITNESS (recorded, no verdict); sound is measured, never compared sample for sample. The others hold
the picture at other window sizes (`look.py`), ADPCM and the music player (`music.py`), input, the replay and saves
(`feature.py`), the modules against the card's own C (`modules.py`), the conversion guides (`kit.py`), the drawing
pipeline (`draw.py`), Cathode (`cathode.py`), run-ahead (`ahead.py`), the parts that need no picture (`parts.py`: the
network, the pace of pictures, Sony's controllers, a game's own sound), the inspection (`tests/inspect/inspect.py`) and these documents (`tests/docs/docs.py`) to values
worked out by hand or to the record; `tests/audit/audit.py` holds the source to the principles and `tests/speed/speed.py`
measures the engine's work per thread.
Every call the API declares is held by a check, and every check has been shown able to fail on a fault planted for it.

## What has been run, and what has not

The table is of the engine as it stood on 2026-11-30. **API 1.3** has been run on this project's Mac alone (2026-12-29): every suite on
Metal; the scenes, `draw.py` and `cathode.py` on Vulkan through MoltenVK too; Glowjar with Cathode in a window. It builds for iOS, the iOS
Simulator, Android and Windows (Direct3D 12 with 11, and Vulkan) with no warnings and has not been run on them, nor built on
Linux; Direct3D 11 has never been run here, and neither HDR nor the beam has been looked at on a display. **1.3.1**, Cathode's later work, has been run and built the same way.

| Platform, backend | Built | Checks | Seen |
|---|---|---|---|
| macOS, Metal | yes | every suite, every plant failing | the test games and the examples in a window |
| macOS, Vulkan (MoltenVK) | yes | the scenes, sound, `look.py`, `draw.py` | not in a window |
| Windows, Direct3D 12 and Vulkan (AMD, a virtual machine) | yes | the scenes, sound, `look.py`, `music.py`, `feature.py`, `draw.py`; the examples' replays | the test game in a window |
| Linux, Vulkan (Mesa's lavapipe, a virtual machine) | yes | the scenes, sound, `look.py`, `music.py`, `feature.py`, `draw.py`; the examples' replays | the test game in a window |
| Linux, Vulkan (dzn over Direct3D 12 on an AMD GPU, a virtual machine) | yes | the scenes, sound, `look.py`, `music.py`, `feature.py`, `draw.py`; the examples' replays | not in a window (the machine has no desktop session) |
| iOS Simulator | yes | none | the test game, upright and turned, and Glowjar played by touch, in every capture after start-up |
| iOS device | yes | none | no device |
| Android emulator, Vulkan | yes | none | the test game, upright and turned |

At the console's size every backend's pictures are Metal's byte for byte but grey's (the AMD GPU, through Direct3D 12,
its own Vulkan and dzn alike, gives some greys a level lower than Apple's, within the 0.6 of a level grey's check
allows), and every sound
file is the same on every machine. The maintainer has listened to both example games, and they sounded good. Not run: listening to the scenes'
sounds (each measured, none heard), a real phone, a real controller, touch or a mouse on a device (real devices are not
being tested now; simulators are fine for now), Vulkan's validation layers (installed on no machine used), a real
machine's frame rate, the drawing pipeline in a window, the
modules and the kit off macOS, a machine with no keyboard, a whole converted game.
