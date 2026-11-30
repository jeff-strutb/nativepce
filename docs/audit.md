# The audit of the tree against the principles

Stage 16 (2026-11-30) went through `src`, `include`, `tools`, `tests` and `examples` against each of the twelve
principles ([`native-engine-plan.md`](native-engine-plan.md) section 5) and each settled decision (its sections 2 and
10). This is its record: for each, how it was checked, what was found with file and line, and the verdict. **No verdict
here is the maintainer's ruling**: a VIOLATION is reported as found, a DECISION is his to make, and nothing that needed
a decision was changed. What rests on a reading not yet his is in [`open.md`](open.md).

`tests/audit/audit.py` holds the searches that can be scripted (its parts are named below in `code`). Each part prints
what it finds and holds it to a record kept in the script with what each finding is: something new, or something
recorded and no longer found, fails it, and each part fails on a fault planted for it (`--prove`). A finding in the
record is a finding, not a pass. Run it with `python3 tests/audit/audit.py`; [`checks.md`](checks.md) section 15.

Verdicts: **holds** (looked for and not found, by the means said); **VIOLATION**; **GAP** (not against a principle, but
something claimed or built is not held); **LEFTOVER** (dead or meaningless here, from nativeshvc); **DECISION** (for the
maintainer). Line numbers are of the tree at the end of stage 16.

## 1. The principles

| # | Principle | How it was checked | What was found | Verdict |
|---|---|---|---|---|
| 1 | The engine does what the console did; the game what the card or disc did | Read `src/engine` whole against `api.md` 3 to 8; `modules` (the modules' includes and tables) | The engine's calls are the console's capabilities. The modules are the card's shared code as plain calls, linked only by a game that uses them (`CMakeLists.txt` `npce_songs`, `npce_font`, `npce_canvas`) | holds |
| 2 | The game never names a register, address or port | `leftovers` over `src` and `include` for registers' names; read `npce.h` whole | `npce.h` names none. The modules' public headers name the card's entries and its registers in their comments, mapping each call to what it replaces: `include/npce/canvas.h:37` (28 names: `grp_bios`, `_AX`, `_DL`...), `font.h:8` (`ex_getfnt`, `_AX`, `_BX`, `_DH`), `songs.h:8` (the card's `psg_*` entries, `_AL`, `_AH`, `_AX`) (`modules`) | DECISION: whether a module's documentation may name the card's entry and registers it replaces (as `system-card.md` does), principle 12 saying no System Card name is in the engine |
| 3 | The engine owns the loop | Read `loop.c` | The game is called only from the game thread's `init`, `update`, `draw`, `shutdown` and the music code's tick (`loop.c` `one_update`, `one_draw`; `sound.c` `make`) | holds |
| 4 | No platform code in a game | `platform` over `examples`, `src/modules`, `src/engine`, `src/dsp`, `include` | None in the examples or modules. In the engine, `src/engine/files.c:324, 375, 386`: `#ifdef __ANDROID__` reads Android's package through the host | holds for games; the engine's own: principle 10 |
| 5 | Zero emulation | Read every file of `src/engine`; `leftovers` for clocks, buses and chips | No bus, mapper, processor, chip, interrupt or clock: the PSG's 3.58 MHz count is a unit of time (`sound.c:1-10`), nothing ticks; changes by line are a table of values (`picture.c` `build`). Leftovers of nativeshvc's SNES picture in the renderers (section 3 below) are dead, not emulation | holds |
| 6 | No console speed | Read `loop.c`, `sound.c`, `music.c` | Updates by real time at the game's rate; no frame timing. The sound's time is exact arithmetic, not a clock | holds |
| 7 | No modes; limits are settings | Read `npce.h` | Sprite cells, clipping, voices, ADPCM bytes and save bytes are settings, none by default. The engine's own capacities when no limit is set (256 PSG voices `sound.c:56`, 256 sample voices, 64 tracks `music.c:55`, 4,096 objects of a kind `picture.h:9`, 256 lists, 8 side targets) are reported when passed (`api.md` 13, Sound 3) | holds |
| 8 | Threads by design | `audio`, `determinism`; read `loop.c`, `music.c`, `files.c`, `inspect.c` | (a) The audio thread can reach `fprintf` and, in a debug build, `exit`: a game's misuse of an audio-thread call is reported by `eng_report` (`src/engine/report.c:37`), from the audio thread (e.g. `sound.c:891`, a voice past its limit). (b) What a game-thread call reads that depends on timing or the machine (section 4). (c) The old inspection's request flag was a plain `int` written by the system thread and read by the game thread (stage 0's `inspect.c`): a data race; the rebuilt one is atomic (`inspect.c` `asked`) | (a) VIOLATION of api.md 6.5's rule, for the maintainer (DECISION: how a report leaves that thread); (b) see section 4; (c) fixed in the rebuild, with no check that fails on the race itself (no thread sanitizer was run) |
| 9 | The GPU makes every pixel | `pixels`: every loop over x and y, or a tile's or image's texels, in `src`; read `compose.c` and the shaders | No picture pixel is made on the CPU. The seven loops found are texture data the game gave (`picture.c:161` `planar`, `:187` `npce_tiles_write`, `rr_d3d12.c:1105` `record_texops`), the line limit's bookkeeping (`picture.c:584`), the sprite status (`picture.c:664` `npce_sprites_events`: per-texel CPU work on the game thread, when asked, `api.md` 13 item 3), a read-back picture written by `--shots` (`loop.c:165`) and the inspection's writing of a map (`picture.c:1033`). The canvas module (`src/modules/canvas.c`) draws dots into a bitmap on the CPU: see section 5 | holds for the engine; the canvas: DECISION |
| 10 | A new platform is one host and one renderer | `hosts`: every function of `host.h` defined by every host; `platform` | Every host defines all 46 functions. The engine's `files.c:324-395` reads game data under `#ifdef __ANDROID__`, so a new platform with packaged data would change the engine. Functions a host leaves doing nothing: the null host's window and audio (its purpose), the phones' window and save folder (the system's), and on the desktops `host_window_give`, `host_text_input`; `host_keyboard_attached` answers 1 always on macOS, Windows and Linux (`host_macos.m`, `host_windows.c`, `host_linux.c`), so a desktop with no keyboard (a Steam Deck in Gaming Mode) reads as having one; `host_shutdown` lets nothing go on Linux and Android | `files.c`: VIOLATION (DECISION: how the Android host gives its package's files); `host_keyboard_attached`: GAP |
| 11 | Low specs first | `tests/speed` (the plan's stage 16 record): the engine's work per thread on this Mac and on two virtual machines | Core picture with no compute; one core works (jobs run inline). Out of proportion: a palette entry changed by line makes a whole 512-entry version of the palette for each line, converted and uploaded on every picture (`picture.c:890`, `:1211`): Glowjar's backdrop by line (`examples/glowjar/glowjar.c:999`) costs it 0.16 to 0.24 ms a picture on the game thread (this Mac), 5 to 8 times nativeshvc's 30 us target; the heavy scene 0.13 of its 0.21 ms, and most of its render thread's time | GAP, for the maintainer to set this engine's target and decide whether the palette by line is to change (stage 16 does not optimise) |
| 12 | No BIOS | `leftovers` for card entries, `syscard`, `bios`; read `include` | No card entry, name or version in `src/engine` or `npce.h`. The modules' public headers name the card's entries (principle 2 above). `canvas.c` keeps the card routines' quirks dot for dot, the planar layout of the console's tiles and a 256-byte seed stack as the routine kept it (`canvas.h:28-33`, `canvas.c:252`) | DECISION (section 5) |

## 2. The settled decisions

| Decision | How it was checked | What was found | Verdict |
|---|---|---|---|
| 2.1 Shared code is copied, nativeshvc not touched | `git` of this repository only; `leftovers` | Copied and owned; credits kept ("adapted from nativeshvc's", 11 files); leftovers of its SNES picture in `rr.h` and the backends (section 3) | holds; LEFTOVER below |
| 2.2 No card interface kept | `leftovers`; read the modules | No card entry is callable; the modules are plain calls | holds (principle 2's DECISION aside) |
| 2.3 Hardware in scope | `api.md` 12 | Every feature maps to a call or is retired with a reason | holds |
| 2.4 Licence | `NOTICE`, `LICENSE`, `cards/` | As stated | holds (not re-read line by line) |
| 2.5 The basis is the hardware, not a game | `leftovers` for game names (`rondo`, `dracula`, `aladdin`) in `src` and `include` | None | holds |
| 2.6 No Arcade Card in the engine | Read | None | holds |
| 2.7 Running is free | (a rule of work) | | n/a |
| 2.8 Music files WAV and FLAC only (J) | Read `decoders.c` | dr_wav and dr_flac only; anything else refused (`music.py` holds it) | holds |
| A Prefix `npce_`, version | `version`: the build's version against `npce.h`'s | `CMakeLists.txt:13` said 1.1.0 while the API is 1.2.0 | fixed (a plain fault; `version` fails on it, shown) |
| B No drive | Read | None | holds |
| C Saves as native files | `feature.py` | As built | holds |
| D The PSG's standard | `scenes.py`'s sound scenes | As settled | holds |
| E Nothing of an unused card linked | `CMakeLists.txt` | Modules are separate libraries | holds |
| F Beetle PCE as the reference | `leftovers` for `beetle`, `mednafen`, `libretro` in `src` | None in `src` (only `tests/oracle`) | holds |
| G Sound held by voice events | `tools/npce-check` | As built | holds (not re-run at stage 16) |
| I Games Express out | | None | holds |

## 3. Leftovers, dead code, stand-ins (`leftovers`)

- **LEFTOVER, nativeshvc's interlaced picture:** `src/render/rr.h:16, 90` and each backend (`rr_metal.m:518, 816, 887`,
  `rr_vulkan.c:1842-2295`, `rr_d3d12.c:1209, 1462, 1546`) keep a picture target kept from frame to frame, "an interlaced
  picture", which the SNES had and the PC Engine does not. `compose.c` makes only window and side passes
  (`compose.c:840, 1137`): the picture, frame and extra targets (`RR_TARGET_FRAME`, `_EXTRA0`, `_EXTRA1`, `_TEXTURE`,
  `_PICTURE`), their textures (`RR_TEX_FRAME`, `_EXTRA*`, `_PICTURE`, `_MIPS`, `_ARRAY`, `_TARGET`) and the programs
  `RR_MIPS`, `RR_MIPS_LAYER`, `RR_SHOW` (`src/render/shaders/mips*.frag`, `show.frag`) are never used. DECISION: removing
  them changes all three backends.
- **LEFTOVER:** the Direct3D 12 swap chain's size before the window gives one is 256 x 224, the SNES's picture
  (`rr_d3d12.c:540`); harmless.
- No TODO, FIXME or stand-in in `src`, `include`, `tools`, `tests` or `examples` (`leftovers`; one `XXXX` in
  `tests/kit/kit.py:7` is a card address's form in prose).
- **No unreachable branch was searched for by a tool** (no coverage was measured): stated, not claimed.

## 4. Determinism (`determinism`)

What a game-thread call reads that does not come from the updates and the input (the call graph through `src/engine`,
with what it cannot see added by hand):

| Call | What it reads | Said where |
|---|---|---|
| `npce_seconds`, `npce_pause` | real time | api.md 1 |
| `npce_track_read` | the audio thread's mix | api.md 13 "Not settled" |
| `npce_sprites_events` | the last picture drawn (from `update`) | api.md 3.4 |
| `npce_profile_*` | real time, the audio thread's cost | api.md 9 |
| `npce_picture_read` | the render thread's picture | api.md 10 |
| `npce_display_info` (`loop.c:96`) | the window's size, safe area, scale, full screen | **GAP**: api.md 5 does not say a game that keeps them does not replay at another size |
| `npce_cores` (`jobs.c:73`) | the machine | **GAP**: api.md 2 does not say it |
| `npce_window_to_picture` (`input.c:455`) | the window, and the last picture drawn | **GAP**: api.md 7 does not say, as 3.4 does for the events, that in a window which picture was last depends on timing |
| `npce_save_in_game_folder`, `npce_full_screen` | the machine, the file system | api.md 5, 8 |

The inspection itself reads and never writes; `tests/inspect/inspect.py` holds that a replay inspected at every update
gives the same pictures, sound and state as one not inspected. **DECISION:** the inspection key, F12, is also given to
the game as a key (`loop.c:641`): in a window, inspecting changes the input a game sees. The other choice, keeping F12
from games while `--inspect` is given, takes a key from them.

## 5. The modules (`modules`)

Each module includes only its own public header and the C library's, and calls only the public API (`modules`); none
holds a table of the card's data (none of 16 values or more). `npce_canvas`: a 256 x 256 bitmap kept as the console's
planar tiles, drawn into dot by dot on the CPU and written to a tile set the GPU draws, keeping the card routines'
quirks (the held word, the seed stack). Against principle 9 it makes no picture pixel: it makes a game's tile data, as
a game's own C could. Against principles 5 and 12 it keeps how the card's code behaved, which is preservation of what a
game saw, not of the card's interface. **DECISION** whether that is consistent with the principles as he means them,
or whether the module should be a plain bitmap with the quirks a game-side option.

## 6. Every call declared, defined and held (`api`)

127 functions declared in `include/npce/*.h`, all defined (`src/engine`, `src/modules`). Each is recorded in the audit
with the check that asserts what it does. Not held by any check:

- **VIOLATION** of "every check shown able to fail" for what is built: `npce_sprites_events` (V-19, V-20; printed by
  `tests/scenes/player.c` under `SCENE_EVENTS` for a check by hand, asserted nowhere) and `npce_psg_read` (the scene
  player's `read` op, which no scene uses). Both are built, documented and untested, the same kind of hole the drawing
  pipeline was.
- **GAP:** `npce_controller_name` is called nowhere; `npce_controller_label`, `npce_key_name`, `npce_cores`,
  `npce_full_screen`, `npce_jobs_begin`, `npce_jobs_wait`, `npce_profile_begin`, `_end`, `_frame` only by the examples
  (or read by `tests/speed`, asserting nothing); `npce_sound_mute` only by Glowjar; `npce_music_send` and
  `npce_music_receive` by the scene player under `SCENE_MESSAGES`, by hand.

## 7. Every section of api.md, built and held

| Section | Built | Held by |
|---|---|---|
| 0 Conventions: errors reported, a debug build ending | yes | `music.py`'s limit checks (a Debug build ends with 70) |
| 1 The game and the loop | yes | `link`, `feature.py` (pause, quit, timing) |
| 2 Threads and jobs | yes | `feature.py` (jobs under a loaded machine); `npce_jobs_begin`/`_wait`: examples only |
| 3.1 Screen and settings | yes; grey not built (C-8, known) | `scenes.py`, `look.py`, `inspect.py` |
| 3.2 Tiles, maps, palette | yes | `scenes.py`, `inspect.py` |
| 3.3 Layers | yes | `scenes.py`, `draw.py` (`place`) |
| 3.4 Sprites | yes | `scenes.py`; the events: **none** |
| 3.5 SuperGrafx | yes | `scenes.py` (stage 5), `look.py --sgx` |
| 3.6 Changes by line | yes | `scenes.py`, `look.py`, `inspect.py` |
| 4 Images, the drawing pipeline, shaders | yes | `draw.py` |
| 5 Display and the window, overlays | yes | `feature.py` (display, text), `draw.py` (overlay); full screen: none |
| 6.1, 6.2 Samples, settings, the music code | yes | `music.py`, `scenes.py`; the message queue: by hand |
| 6.3 The PSG's voices | yes | `scenes.py`'s sound scenes; `npce_psg_read`: **none** |
| 6.4 Sample voices | yes | `music.py` |
| 6.5 The whole mix | yes | `scenes.py` (rate, the mix); mute: none; the audio thread's rule: `audit` (`audio`) finds the engine itself breaking it on a report |
| 6.6 The music player | yes | `music.py` |
| 7 Input | yes | `feature.py`; names and labels: none |
| 8 Saves and game data | yes | `feature.py` |
| 9 Profiling | yes | none asserts a figure; `tests/speed` reads it |
| 10 Testing and headless runs, the inspection | yes | `feature.py`, `draw.py`, `inspect.py` |
| 11, 12, 13 | documents | `docs.py`, `open.md` (`audit` part `open`) |

Built and not described: nothing found in `src` that `api.md` does not describe, beyond the engine's own environment
settings (`RR_DRAW`, `RR_SIZE`, `NPCE_DEV_*`, `NPCE_SOUND_INFO`), which `api.md` 10 and `checks.md` name.

## 8. The README's record of what has been run, re-checked

Each claim of `README.md`'s table and the paragraph after it, as stage 16 found it:

| Claim | Stage 16 | Mark |
|---|---|---|
| macOS, Metal: built, every suite, every plant failing | Re-run with the stage's engine: every suite passed and every plant failed (`draw.py`'s `mesh-size` plant once the run had `DXC`; the plan's stage 16 record) | confirmed |
| macOS, Metal: the test games and the examples in a window | Glowjar run in a window (its inspection); not looked at | not re-run |
| macOS, Vulkan (MoltenVK): the scenes, sound, `look.py`, `draw.py` | | not re-run |
| Windows, Direct3D 12 and Vulkan: built; the examples' replays | Cross-built with no warnings; both replays gave the recorded state hashes on both backends, at four window sizes | confirmed |
| Windows: the scenes, sound, `look.py`, `music.py`, `feature.py`, `draw.py`; the test game in a window | | not re-run |
| Linux, lavapipe: built there; the examples' replays | Built there in Release; both replays gave the recorded hashes | confirmed |
| Linux: the scenes, sound, `look.py`, `music.py`, `feature.py`, `draw.py`; the test game in a window | | not re-run |
| iOS Simulator, iOS device, Android emulator | | not re-run |
| Every backend's pictures Metal's byte for byte at the console's size; every sound file the same on every machine | | not re-run |
| "Every check has been shown able to fail on a fault planted for it" | True of every suite; but `npce_sprites_events` and `npce_psg_read` are held by no check (section 6), so what the suites cover is not everything built | true as worded; incomplete |
| "Profiling and inspection ... each picture's state on request" (before stage 16) | The inspection gave part of the picture and no sound | false then; rewritten with the rebuild |
