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

**After stage 16** (2026-11-30) the maintainer approved closing six findings, each on the approach proposed for it:
the two calls held by no check and the calls held only by the examples or by hand; Android's package read in the
engine's `files.c`; nativeshvc's SNES picture left in the renderer; three sentences of `api.md` on what depends on
timing or the machine; the audio thread's reports; and the cost of a palette entry changed by line, with this
engine's target set at nativeshvc's (at most 30 microseconds of the engine's own work a picture on the game thread at
the console's size, on the machine measured). Each row below that they close says **closed** and what was done;
section 9 is the record. **On 2026-11-30 he then ruled on every decision left** (each asked one at a time): each row
below that he ruled says **ruled** with the ruling, and section 10 is the record of the rulings and of the work they
asked for.

## 1. The principles

| # | Principle | How it was checked | What was found | Verdict |
|---|---|---|---|---|
| 1 | The engine does what the console did; the game what the card or disc did | Read `src/engine` whole against `api.md` 3 to 8; `modules` (the modules' includes and tables) | The engine's calls are the console's capabilities. The modules are the card's shared code as plain calls, linked only by a game that uses them (`CMakeLists.txt` `npce_songs`, `npce_font`, `npce_canvas`) | holds |
| 2 | The game never names a register, address or port | `leftovers` over `src` and `include` for registers' names; read `npce.h` whole | `npce.h` names none. The modules' public headers name the card's entries and its registers in their comments, mapping each call to what it replaces: `include/npce/canvas.h:37` (28 names: `grp_bios`, `_AX`, `_DL`...), `font.h:8` (`ex_getfnt`, `_AX`, `_BX`, `_DH`), `songs.h:8` (the card's `psg_*` entries, `_AL`, `_AH`, `_AX`) (`modules`) | DECISION: whether a module's documentation may name the card's entry and registers it replaces (as `system-card.md` does), principle 12 saying no System Card name is in the engine. **Ruled** (2026-11-30): the header comments stay |
| 3 | The engine owns the loop | Read `loop.c` | The game is called only from the game thread's `init`, `update`, `draw`, `shutdown` and the music code's tick (`loop.c` `one_update`, `one_draw`; `sound.c` `make`) | holds |
| 4 | No platform code in a game | `platform` over `examples`, `src/modules`, `src/engine`, `src/dsp`, `include` | None in the examples or modules. In the engine, `src/engine/files.c:324, 375, 386`: `#ifdef __ANDROID__` reads Android's package through the host | holds for games; the engine's own: principle 10, **closed** (none in the engine now) |
| 5 | Zero emulation | Read every file of `src/engine`; `leftovers` for clocks, buses and chips | No bus, mapper, processor, chip, interrupt or clock: the PSG's 3.58 MHz count is a unit of time (`sound.c:1-10`), nothing ticks; changes by line are a table of values (`picture.c` `build`). Leftovers of nativeshvc's SNES picture in the renderers (section 3 below) are dead, not emulation | holds |
| 6 | No console speed | Read `loop.c`, `sound.c`, `music.c` | Updates by real time at the game's rate; no frame timing. The sound's time is exact arithmetic, not a clock | holds |
| 7 | No modes; limits are settings | Read `npce.h` | Sprite cells, clipping, voices, ADPCM bytes and save bytes are settings, none by default. The engine's own capacities when no limit is set (256 PSG voices `sound.c:56`, 256 sample voices, 64 tracks `music.c:55`, 4,096 objects of a kind `picture.h:9`, 256 lists, 8 side targets) are reported when passed (`api.md` 13, Sound 3) | holds |
| 8 | Threads by design | `audio`, `determinism`; read `loop.c`, `music.c`, `files.c`, `inspect.c` | (a) The audio thread can reach `fprintf` and, in a debug build, `exit`: a game's misuse of an audio-thread call is reported by `eng_report` (`src/engine/report.c:37`), from the audio thread (e.g. `sound.c:891`, a voice past its limit). (b) What a game-thread call reads that depends on timing or the machine (section 4). (c) The old inspection's request flag was a plain `int` written by the system thread and read by the game thread (stage 0's `inspect.c`): a data race; the rebuilt one is atomic (`inspect.c` `asked`) | (a) VIOLATION of api.md 6.5's rule: **closed** (section 9: queued without a lock, printed and a Debug build ended by another thread; `audio` finds nothing); (b) see section 4; (c) fixed in the rebuild, with no check that fails on the race itself (no thread sanitizer was run) |
| 9 | The GPU makes every pixel | `pixels`: every loop over x and y, or a tile's or image's texels, in `src`; read `compose.c` and the shaders | No picture pixel is made on the CPU. The seven loops found are texture data the game gave (`picture.c:161` `planar`, `:187` `npce_tiles_write`, `rr_d3d12.c:1105` `record_texops`), the line limit's bookkeeping (`picture.c:584`), the sprite status (`picture.c:664` `npce_sprites_events`: per-texel CPU work on the game thread, when asked, `api.md` 13 item 3), a read-back picture written by `--shots` (`loop.c:165`) and the inspection's writing of a map (`picture.c:1033`). The canvas module (`src/modules/canvas.c`) draws dots into a bitmap on the CPU: see section 5 | holds for the engine; the canvas: DECISION, **ruled** (2026-11-30): it keeps the card routines' quirks |
| 10 | A new platform is one host and one renderer | `hosts`: every function of `host.h` defined by every host; `platform` | Every host defines all 46 functions. The engine's `files.c:324-395` reads game data under `#ifdef __ANDROID__`, so a new platform with packaged data would change the engine. Functions a host leaves doing nothing: the null host's window and audio (its purpose), the phones' window and save folder (the system's), and on the desktops `host_window_give`, `host_text_input`; `host_keyboard_attached` answers 1 always on macOS, Windows and Linux (`host_macos.m`, `host_windows.c`, `host_linux.c`), so a desktop with no keyboard (a Steam Deck in Gaming Mode) reads as having one; `host_shutdown` lets nothing go on Linux and Android | `files.c`: VIOLATION, **closed** (section 9: `host.h` `host_asset_file`, each host's own); `host_keyboard_attached`: GAP, **ruled** and **closed** (section 10: each desktop host answers from the keyboards the system reports) |
| 11 | Low specs first | `tests/speed` (the plan's stage 16 record): the engine's work per thread on this Mac and on two virtual machines | Core picture with no compute; one core works (jobs run inline). Out of proportion: a palette entry changed by line makes a whole 512-entry version of the palette for each line, converted and uploaded on every picture (`picture.c:890`, `:1211`): Glowjar's backdrop by line (`examples/glowjar/glowjar.c:999`) costs it 0.16 to 0.24 ms a picture on the game thread (this Mac), 5 to 8 times nativeshvc's 30 us target; the heavy scene 0.13 of its 0.21 ms, and most of its render thread's time | GAP: the target set (30 us) and the change made, **closed as a change**, the target not met by it (section 9: the figures and what remains); **ruled** (2026-11-30): a second change, to the strips, made; the target still met by idle alone (section 10); then the figures after it accepted as this engine's own for a busy picture, and no further work asked for (section 10, item 1) |
| 12 | No BIOS | `leftovers` for card entries, `syscard`, `bios`; read `include` | No card entry, name or version in `src/engine` or `npce.h`. The modules' public headers name the card's entries (principle 2 above). `canvas.c` keeps the card routines' quirks dot for dot, the planar layout of the console's tiles and a 256-byte seed stack as the routine kept it (`canvas.h:28-33`, `canvas.c:252`) | DECISION (section 5), **ruled** (2026-11-30): the canvas keeps the quirks, and the modules' header comments stay |

## 2. The settled decisions

| Decision | How it was checked | What was found | Verdict |
|---|---|---|---|
| 2.1 Shared code is copied, nativeshvc not touched | `git` of this repository only; `leftovers` | Copied and owned; credits kept ("adapted from nativeshvc's", 11 files); leftovers of its SNES picture in `rr.h` and the backends (section 3) | holds; the LEFTOVER **closed** (section 3) |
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
  `RR_MIPS`, `RR_MIPS_LAYER`, `RR_SHOW` (the renderer's shaders `mips`, `mips_layer` and `show`, since removed) are never used. DECISION: removing
  them changes all three backends. **Closed** (section 9): removed from `rr.h`, every backend and the shader build.
- **LEFTOVER:** the Direct3D 12 swap chain's size before the window gives one is 256 x 224, the SNES's picture
  (`rr_d3d12.c:540`); harmless. **Closed**: 256 x 240, the engine's own screen.
- **Found closing it (not fixed, not approved):** `rr.h`'s texture bindings 4 and 8 to 12 (a draw's slots 2 and 6 to
  10) are never bound by the engine's draws: no program reads them, and no texture of the frame's can be an array now.
  They stay in every backend's descriptor layout and root signature, bound to the empty textures, reading nothing.
  Taking them out changes each backend's layout, which the maintainer has not been asked.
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
| `npce_display_info` (`loop.c:96`) | the window's size, safe area, scale, full screen | **GAP**: api.md 5 did not say a game that keeps them does not replay at another size; **closed**: api.md 5 says it, and what it reads headless |
| `npce_cores` (`jobs.c:73`) | the machine | **GAP**: api.md 2 did not say it; **closed**: api.md 2 says it |
| `npce_window_to_picture` (`input.c:455`) | the window, and the last picture drawn | **GAP**: api.md 7 did not say, as 3.4 does for the events, that in a window which picture was last depends on timing; **closed**: api.md 7 says it |
| `npce_save_in_game_folder`, `npce_full_screen` | the machine, the file system | api.md 5, 8 |

The inspection itself reads and never writes; `tests/inspect/inspect.py` holds that a replay inspected at every update
gives the same pictures, sound and state as one not inspected. **DECISION:** the inspection key, F12, is also given to
the game as a key (`loop.c:641`): in a window, inspecting changes the input a game sees. The other choice, keeping F12
from games while `--inspect` is given, takes a key from them. **Ruled** (2026-11-30): hide it from the game whenever
inspection is switched on; built (section 10).

## 5. The modules (`modules`)

Each module includes only its own public header and the C library's, and calls only the public API (`modules`); none
holds a table of the card's data (none of 16 values or more). `npce_canvas`: a 256 x 256 bitmap kept as the console's
planar tiles, drawn into dot by dot on the CPU and written to a tile set the GPU draws, keeping the card routines'
quirks (the held word, the seed stack). Against principle 9 it makes no picture pixel: it makes a game's tile data, as
a game's own C could. Against principles 5 and 12 it keeps how the card's code behaved, which is preservation of what a
game saw, not of the card's interface. **DECISION** whether that is consistent with the principles as he means them,
or whether the module should be a plain bitmap with the quirks a game-side option. **Ruled** (2026-11-30):
`npce_canvas` keeps the card routines' quirks.

## 6. Every call declared, defined and held (`api`)

127 functions declared in `include/npce/*.h`, all defined (`src/engine`, `src/modules`). Each is recorded in the audit
with the check that asserts what it does. **Closed** (section 9): every one is now held by a check shown able to
fail, `npce_sprites_events` and `npce_psg_read` by the scene player's own cases (`tests/scenes/own.py`), the rest by
the feature check's calls part; `api` lists none unheld. As stage 16 found it, not held by any check:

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
| 2 Threads and jobs | yes | `feature.py` (jobs under a loaded machine; after stage 16 `npce_jobs_begin`/`_wait` and `npce_cores` too, its calls part) |
| 3.1 Screen and settings | yes; grey built after stage 16, provisionally (C-8, section 10) | `scenes.py` (grey: `grey.py`), `look.py`, `inspect.py` |
| 3.2 Tiles, maps, palette | yes | `scenes.py`, `inspect.py` |
| 3.3 Layers | yes | `scenes.py`, `draw.py` (`place`) |
| 3.4 Sprites | yes | `scenes.py`; the events: none at stage 16, now `scenes.py`'s own cases (`own.py`) |
| 3.5 SuperGrafx | yes | `scenes.py` (stage 5), `look.py --sgx` |
| 3.6 Changes by line | yes | `scenes.py`, `look.py`, `inspect.py` |
| 4 Images, the drawing pipeline, shaders | yes | `draw.py` |
| 5 Display and the window, overlays | yes | `feature.py` (display, text; full screen headless, after stage 16), `draw.py` (overlay); full screen in a window: none |
| 6.1, 6.2 Samples, settings, the music code | yes | `music.py`, `scenes.py`; the message queue: by hand at stage 16, now `feature.py`'s calls part |
| 6.3 The PSG's voices | yes | `scenes.py`'s sound scenes; `npce_psg_read`: none at stage 16, now `scenes.py`'s own cases |
| 6.4 Sample voices | yes | `music.py` |
| 6.5 The whole mix | yes | `scenes.py` (rate, the mix); mute: none at stage 16, now `feature.py`'s calls part; the audio thread's rule: `audit` (`audio`) found the engine itself breaking it on a report, closed: it finds nothing, and `music.py` holds a misuse on the audio thread |
| 6.6 The music player | yes | `music.py` |
| 7 Input | yes | `feature.py`; names and labels: none at stage 16, now its calls part (the table's names, a replayed and an absent controller's "") |
| 8 Saves and game data | yes | `feature.py` |
| 9 Profiling | yes | `feature.py`'s calls part (after stage 16: zones named, nested, summed, at most 32, a zone's time at least its busy time; no frame figure below 0); `tests/speed` reads it; no figure is held to a bound above |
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
| "Every check has been shown able to fail on a fault planted for it" | True of every suite; but `npce_sprites_events` and `npce_psg_read` are held by no check (section 6), so what the suites cover is not everything built | true as worded; incomplete at stage 16, complete after it (section 9) |
| "Profiling and inspection ... each picture's state on request" (before stage 16) | The inspection gave part of the picture and no sound | false then; rewritten with the rebuild |

## 9. After stage 16: the six findings closed

The maintainer approved closing these, each on the approach proposed (2026-11-30). For each, what was done and how it
is shown; what was not approved then (principle 2's and 12's DECISIONs, the canvas, grey, the iOS Simulator's black
screen, the inspection key reaching the game, `host_keyboard_attached`) was ruled later the same day (section 10),
except the iOS Simulator's black screen, which is another session's work (section 10's end).

1. **Every call held by a check.** `npce_sprites_events` and `npce_psg_read` are held by the scene player's own cases
   (`tests/scenes/own.py`, run by `scenes.py --player`): nine hand-worked sprite lists of both sets, at the console's
   16 cells a line and past them, hits on texels, on texel 0, flipped, cut away by the limit, past the picture's edge
   and above it; and voice 0's steps through on, off, direct and a period changed. The calls held only by the examples
   or by hand are held by the feature check's calls part (`feature.c --part calls`): key names, controller names and
   labels, `npce_cores`, full screen, groups of jobs, the profiler's zones, mute and the music code's messages. Each
   was shown failing on a fault planted in a copy of the engine: eight for the scene player's cases, eight for the
   calls part ([`checks.md`](checks.md) sections 3 and 5). `api` lists every one of the 127 as held. What a check
   cannot hold, being the machine's: `npce_cores`'s value beyond the online processors POSIX gives (Windows: at least
   1, the same every time), full screen in a window (headless only: both fields 0, asking changes nothing), a
   device's controller name and label (a replayed and an absent controller give "", api.md 13), and any profiler figure
   above a bound (only below: at least the time a zone was kept busy, none under 0).
2. **Android's files behind `host.h`.** `host.h` gives the engine a game's file as stdio (`host_asset_file`), in
   place of the folder it named (`host_resource_dir`); each host gives it (`host_file_in` in `host/posix` and
   `host/win32` for the ones that keep the package as a folder; Android's asset manager through `funopen` in
   `host_android.c`). `files.c` has no platform conditional (`platform` finds none in the engine). Built for macOS,
   iOS Simulator, Windows and Android, each with no warning from the engine or a host; in the Android emulator the
   test game read its `scene.txt` through it and drew it; `feature.py` holds the files as before, with its plants
   carried to the new code (a read a byte short, a missing file given a handle, the headless host's folder).
3. **nativeshvc's SNES picture out of the renderer.** Removed from `rr.h` and from the Metal, Vulkan and Direct3D 12
   backends: the picture target kept from frame to frame (an interlaced picture), the frame, extra and texture targets,
   their textures, the texture flags for targets, mipmaps and arrays, the passes' `load`, `mips` and `texture`, and the
   programs `RR_SHOW`, `RR_MIPS` and `RR_MIPS_LAYER` with their shaders; the three program headers made again from the
   same tools, which first reproduced the committed headers byte for byte, now the same less those three programs
   (programs 0 to 9 unchanged, byte for byte). Nothing reached any of it: the engine makes only window and side passes,
   draws only with programs 0 to 9, gives every texture flags 0 and binds only its textures and side targets. The
   Direct3D 12 swap chain's size before the window gives one is 256 x 240. Shown: section 9's pictures, below.
4. **What depends on timing or the machine, in `api.md`:** section 2 says `npce_cores` is the machine's, section 5
   that `npce_display_info` reads the window and display at the call (and what it reads headless), section 7 that
   `npce_window_to_picture` answers by the last picture drawn, which in a window depends on timing. The `determinism`
   part records each as documented.
5. **The audio thread's reports.** A report made with the audio role (and every report of the audio thread's own
   calls, from wherever they are called) is formatted by `report.c`'s own code, with nothing of the C library, into a
   slot of a bounded queue that takes no lock, and is printed by another thread, which in a Debug build then ends the
   run with 70: a report thread every 10 ms while the sound runs in a window; headless, the game thread after each
   update's sound; what is left when the sound stops. The line is the same on every thread. `audio` finds nothing the
   audio thread's calls reach (its list widened to every output, allocation, lock, wait and ending), and fails on a
   print planted on that path. `music.py` runs a misuse on the engine's own audio thread (`npce audio`, the null host
   with no device), with a library loaded into the run counting what that thread calls: the same line as headless,
   exit 70 from the report thread, and nothing called there that the run without the misuse does not call; a plant
   printing where the report is made fails it (it shows the old path: 31 mutex locks, 12 frees, writes and the exit,
   all on the audio thread).
6. **The palette by line.** A version is kept as the changes that make it, not as 512 entries; a row of the palette
   texture is made and sent only where it differs from what the texture holds (its changes, or the base palette
   written since). Every picture is the same as before (below). Speed, this Mac (an Apple M4 Pro, macOS 27.0.1, Metal,
   Release, medians of `tests/speed`, the engine's work a picture on the game thread at the screen's size): idle 0.003
   ms before and after; Glowjar's replay 0.287 before, 0.048 after; the heavy scene 0.208 before, 0.096 after (heavy
   without its palette by line 0.061 before, 0.057 after). The target, 30 us, is met by idle and not by Glowjar or the
   heavy scene. The render thread a picture at the screen's size: Glowjar 2.17 ms before, 1.31 after; heavy 3.89
   before, 3.91 after; idle 0.10, 0.11. What remains, measured after (a timed copy of the engine, not kept): no palette
   bytes are sent after the first pictures (`palette_send` at most 1 us); `build` 13 us for Glowjar and 18 for heavy;
   `compose` 40 us for Glowjar and 78 for heavy against 45 for heavy without its palette by line. Each line having its
   own palette row, the strips are cut a line each: the heavy scene makes 2,646 draws a picture against 371 without,
   which is also why its render thread did not fall. Stage 16's record put 2.9 of the heavy scene's 3.9 ms on the
   render thread on converting and uploading the versions; that was the difference with and without the palette by
   line, and the upload was not it. Meeting the target needs a change to how strips are cut by palette row (or to
   `compose`'s cost), not made: the maintainer's to decide.

**The pictures, before and after** (3 and 6 together, each of which must leave every picture as it was): the tree at
the end of stage 16 and the tree after, each built the same way, every picture kept and compared byte for byte. Metal
(this Mac): the 62 pictures `scenes.py` makes on the engine (its 56 COMPARE scenes holding against Beetle PCE, the
twins and the orders), `draw.py`'s 102, `look.py`'s 8 (plain and `--sgx`) and every picture of both examples' replays
(1,600 and 2,400, at their recorded state hashes) the same. MoltenVK: the 62 and the 102 the same. Direct3D 12 (the
Windows virtual machine): the 62, the 102, the 8 and both replays' pictures the same. Vulkan on the Windows machine and on the Linux machine (lavapipe): the 62 and the 102 the same. A program
of 16 pictures made for the rows' cases no suite reaches (the base palette written under held rows, the texture made
again larger, the versions fewer and more, a change differing at the start, the middle and the end; not kept), built on
both engines on Metal: every picture the same at the screen's size and at 1280 x 720, each case reached (a traced copy,
not kept).

**Found on the way, not fixed:**
- `npce_display.refresh_hz` is filled by no host: it is always 0 ("not known").
- On macOS the audio thread allocates once, at its first touch of its thread-local role (`eng_role`: dyld makes the
  variable's block with a calloc, `silent_thread` and the device's callback alike), and lets it go at its end: an
  allocation on the audio thread by the engine itself, outside a report. Seen by `music.py`'s watcher; not in
  `audit.py`'s reach (no call names it).
- `npce_sound_mute` takes effect for the whole piece of sound being made when its tick runs, up to 2,048 samples
  before the tick (headless an update's 800); api.md says nothing of when mute is heard.
- The renderer's bindings 4 and 8 to 12 read nothing (section 3).

## 10. The maintainer's rulings (2026-11-30), and the work they asked for

Each decision this audit left was put to the maintainer one at a time. His rulings, as given, with what was done; the
plan's section 10 keeps the same list.

1. **Speed** (principle 11): make a second change to cut the cost of cutting a picture into strips where values change
   by line; the target stays nativeshvc's, at most 30 us of the engine's own work a picture on the game thread at the
   console's size. Done: a strip's rectangle is a record of its values in the frame's words and not a draw of its own,
   and each capability draws its records together (`compose.c`, records; the shaders `tiles.vert`, `sprites.vert`,
   `image.vert` read them). The strips are cut exactly as before. Every picture is the same byte for byte: on Metal
   (this Mac) and Direct3D 12 (the Windows virtual machine), the 62 pictures `scenes.py` makes on the engine, `draw.py`'s
   102, `look.py`'s 8 and every picture of both examples' replays (1,600 and 2,400, at their recorded state hashes),
   the tree before against the tree after. Speed, this Mac (an Apple M4 Pro, macOS 27.0.1, Metal,
   Release, `tests/speed` at the screen's size, the engine's work a picture on the game thread; the two trees run
   alternately). Draws a picture: Glowjar 928 before, about 14 after; the heavy scene 2,646 before, 13 after. The parts
   of `compose` that changed (one timer a phase, a timed copy not kept): Glowjar's 34 us became 25, the heavy scene's 85
   became 56. Whole pictures, medians of two alternating runs while the machine was quiet: idle 0.003 ms before and
   after; Glowjar 0.045-0.046 before, 0.038 after; the heavy scene 0.100-0.109 before, 0.082 after. Five alternating runs
   later, with the machine loaded by a system service (load average 7), spread too widely to tell the trees apart on the
   game thread (Glowjar 0.046-0.070 before and 0.043-0.073 after; heavy 0.096-0.105 and 0.078-0.124). The render
   thread fell clearly in both sets: Glowjar 1.70 ms to 0.40, heavy 3.94 to 1.19, heavy without its palette by line
   0.78 to 0.23 (medians of the five). **The target, 30 us, is still met by idle alone.** What remains on the game
   thread, from the same phase timings: in Glowjar `build` (making the rows from the changes by line, 11 to 12 us,
   mostly sorting the changes) and walking the strips and writing their records (about 13 us); in the heavy scene the
   sprites' pieces under the line limit (20 us for 512 sprites), `build` (21 us) and the walk (19 us). The heavy scene
   without its palette by line is 0.063 ms itself, so no change to the strips alone can bring the heavy scene to 30 us.
   As the ruling said, no third change was started.
   **Ruled 2026-11-30** (the maintainer, asked whether to accept these figures and set this engine's own target for a
   busy picture or keep pushing toward 0.030 ms: "Accept those figures"): the 30 us target, taken from nativeshvc, is
   met by an idle picture; for a busy picture the measured figures are accepted as this engine's own, and no further
   work on the strips' cost is asked for. The figures, the engine's own work a picture on the game thread, on this Mac
   (an Apple M4 Pro, Metal, a Release build, at the screen's size): idle 0.003 ms, Glowjar 0.038 ms, the heavy scene
   0.082 ms. They are not a new numeric target; `tests/speed` stays a measurement, not a pass mark.
2. **Grey** (C-8, UNSOURCED): build it with a standard brightness formula, marked provisional until a real source turns
   up. Done: BT.601's brightness, 0.299 R + 0.587 G + 0.114 B, of the colour as shown, where each colour is written, by
   the picture or by line, for the layers (tiles, an image or a draw list in a layer's place), the sprites, the backdrop
   and the border; overlays stay in colour ([`hardware-rules.md`](hardware-rules.md) C-8). Held by `tests/scenes/grey.py`
   (four scenes against greys worked out from the rule; a weight planted wrong fails all four), and every picture
   that does not ask for grey the same as before, on Metal and Direct3D 12. The `grey` and `line-grey` WITNESS scenes
   record the engine's greys beside Beetle PCE's, with no verdict.
3. **The inspection key** (section 4): hide it from the game whenever inspection is switched on. Done: with `--inspect`,
   F12 asks for an inspection and never reaches the game, in a window (`loop.c`) and in a replay (`input.c`, its
   press asking for one at that update); without, it is the game's. Held by `tests/inspect/inspect.py` (part 3, under a
   replay, and `--window` in a window on this Mac); the key let through fails each.
4. **Keyboard detection** (principle 10, `host_keyboard_attached`): fix it now. Done: each desktop host answers from
   what the system reports, and follows a keyboard connected or removed: macOS, IOKit's HID devices of the keyboard
   usage, counted at start and kept by the registry's notifications; Windows, the raw-input list's keyboards, counted at
   start and on `WM_DEVICECHANGE`; Linux, the input devices udev's rule calls a keyboard (Esc to D in their key
   capabilities), read from sysfs, counted again when `/dev/input` changes. Headless, `npce_display_info` gives no
   keyboard, as `api.md` 5 says (it asked the host before). Seen: this Mac in a window answers 1; the Linux machine's
   host answers 1 from its "AT Translated Set 2 keyboard" and does not count its mouse; on the Windows machine, inside
   its ssh session, the system's list holds no keyboard and the host answers 0. Not tried: a machine with no keyboard,
   a keyboard connected or removed while a game runs, and the Windows machine's desktop session. The `hosts` part no
   longer records the three as doing nothing.
5. **The canvas** (section 5): `npce_canvas` keeps the card routines' quirks.
6. **`npce_track_read`** (section 4): it stays as it is, with a clear warning in the documentation that a game using it
   in its logic gives up exact replay ([`api.md`](api.md) 6.6).
7. **The hardware rules still OPEN or UNSOURCED** stay as documented guesses for now; he has a real PC Engine and will
   test later. The test ROMs most worth running first: [`console-tests.md`](console-tests.md).
8. **`NPCE_LINE_SCROLL_Y`** keeps the console's value + 1 rule.
9. **The modules' header comments** naming the card entry each call replaces stay (principles 2 and 12).
10. **The other System Cards** do not need decompiling: System Card 3.0 ran the earlier cards' games, the later cards
    add and do not replace, the Arcade Card is a 3.0 with more memory, and the native equivalents are capabilities. The
    plan's stage 11 is optional preservation only.
11. **Converting a game** is not NativePCE's domain: "I'll start the conversion as its own branch int hat repo when
    nativepce says it's fully ready to go. It's not nativepce's domain to do it". NativePCE's job ends at being ready and
    saying so plainly.
12. **Listening and devices:** he listened to both example games and it sounded good. Real devices are not being tested
    now; simulators are fine for now.

Not ruled here and not touched: the iOS Simulator's black screen and Linux on a real graphics card (another session's
work), and the renderer's bindings 4 and 8 to 12 (section 3). That work, the same day (the plan's record at the end
of stage 16): the black screen did not recur (the picture in every capture after start-up, on iOS 26.5 and 27.0, with
stage 9's own commit too), so its cause is not known and nothing was changed; Linux on the AMD card through dzn passed
the scene suite, `look.py`, `draw.py`, both replays, and every check of `music.py` and `feature.py`, every picture that differs from
Metal's differing by what the driver may choose (grey's rounding, a 4-sample resolve's half, two equal depths, each
found from the pixels; and three pixels of Driftwood's title, which fit a sample's coverage at an edge but could not be
reduced exactly).

## 11. After 1.3 (2026-12-29)

`tests/audit/audit.py` was run on the tree of 1.3, and every finding is recorded there. What changed in its record:

- **`api`:** 146 functions, all defined, each with the check that holds it. `npce_ahead_set` was found held by none, and
  `tests/ahead` holds it now.
- **`leftovers`:** three files of Cathode use 224, the lines of a common screen of the console's, to say the tube's sizes
  in; `undo.c` credits nativeshvc. `RR_HDR` is a setting the backends read, not a leftover.
- **`hosts`:** the hosts are read with their network file (`net_posix.c`, `net_win32.c`), and every one defines all of
  `host.h`. `host_knock` does nothing on a desktop, `host_audio_hold` but on Android, `host_display_hz` where a system
  does not tell the rate.
- **`determinism`:** `npce_net_receive`: what comes from the network is not in a replay (`api.md` 8.1 says so).
- **Principle 7:** the engine's own capacities are now 1,024 PSG and 1,024 sample voices, and 4 lists a picture in targets
  of their own (256 and 8 at stage 16).
- **Principle 9:** Cathode makes every pixel on the GPU too; the one thing worked out on the CPU is a smooth shade's
  colours, three a line (`picture.c` `shades_make`).
- **1.3.1:** the tube's sizes said in 224 moved from `screen.frag` to `tube.glsl`, and the record with them.
- `rr.h`'s light targets and its bindings 9 to 11 are used now, by the picture shaders' passes.
