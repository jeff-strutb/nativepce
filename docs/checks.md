# The checks, and how to run them

Every check lives outside the engine: `tests/` holds the test machinery and the reference's harness, `src/` holds none
of it. Each check is made for one part of the engine, none is a game, and each was shown able to fail (a fault planted
for it, `--prove`) before it was trusted to pass. A check that finds the engine wrong is fixed in the engine for every
game. What each has given on each platform, and when, is the plan's record ([native-engine-plan.md](native-engine-plan.md),
"Where the work stands" and each stage); this document is how to run them.

Build them with `-DNPCE_TESTS=ON`. The engine's CMake options are `NPCE_HOST` (`null`, headless, the default; `macos`,
`ios`, `android`, `windows`, `linux`, or `none` for an app with its own host), `NPCE_RENDER` (`none`, `metal`, `vulkan`,
`d3d12`), `NPCE_TESTS` and `NPCE_EXAMPLES`:

```bash
cmake -B build/checks -DNPCE_TESTS=ON -DNPCE_RENDER=metal && cmake --build build/checks
```

| Suite | Holds | Needs |
|---|---|---|
| `tests/link.c` | the loop runs: `link --headless --updates 5` sees 5 updates and 5 draws in order, and fails asked for 0 | nothing |
| `tests/scenes/scenes.py` | the picture and the PSG against Beetle PCE and the documents (section 3) | the reference core, built from source (section 2); the pinned assembler (`./setup.sh`) |
| `tests/scenes/look.py` | the picture at window sizes that are not the console's (section 3) | a renderer |
| `tests/music/music.py` | sample voices, ADPCM and the music player (section 4) | `flac`; `lame` and `ffmpeg` only to make the files that must be refused |
| `tests/feature/feature.py` | input, the replay, saves, the files, the pause (section 5) | for `--app`, the feature game packaged for macOS |
| `tests/modules/modules.py` | the three modules (section 6) | for the half against the record, the user's card image |
| `tests/kit/kit.py` | the two conversion guides and their tools (section 7) | for the card's own tables, the user's card image |
| `tests/draw/draw.py` | the drawing pipeline (section 8) | `glslangValidator`, `spirv-cross`, and `dxc` for Direct3D 12 |
| `tests/ahead/ahead.py` | run-ahead (section 16) | a renderer |
| `tests/parts/parts.py` | the network, the pace of pictures, Sony's controllers, a game's own sound (section 17) | nothing |
| `tests/cathode/cathode.py` | Cathode, the television (section 18) | a renderer; for `--prove`, what `draw.py` needs |
| `tests/docs/docs.py` | the documents themselves (section 11) | nothing |
| `tests/inspect/inspect.py` | the inspection: known content field by field, and nothing disturbed (section 13) | a build with `NPCE_EXAMPLES` for the second half |
| `tests/speed/speed.py` | the engine's work per thread, measured, judged by nothing (section 14) | a Release build with `NPCE_EXAMPLES`; `flac` |
| `tests/audit/audit.py` | the tree against the principles: its findings held to a record (section 15) | nothing |
| `cards/tools/image.py`, `cardmap.py --check` | the card's record (section 12) | the user's card image, the pinned assembler |
| `tests/remote.py` | any of the above with the engine on another machine (section 9) | that machine, reached over ssh |

## 1. The reference

The PC Engine's rules are held to Beetle PCE (Mednafen's accurate PC Engine core, not Beetle PCE Fast) at the
console's size, byte for byte, where a result does not hang on timing within a line or a picture. Beetle PCE is not
cycle exact: it is a witness, not the truth, and where a primary document settles a rule against it, the scene is held
to the document (the plan, stage 2, "What the reference may decide"). It is only run, outside the engine; nothing of it
is in `src`, and no core is committed or downloaded.

## 2. Building the reference core

From source, into a folder that is not tracked (`build/` and `references/` are ignored):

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
`stdio.h`; a HuCard needs neither, and no source is changed. On Linux use `platform=unix`. Built on macOS with Apple
clang 21, it gave `mednafen_pce_libretro.dylib`, SHA-256 `95e2fd45...ef3eb`. The oracle has been run only on macOS.

## 3. The scene suite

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
- **The SuperGrafx.** A scene's ROM named `.sgx` runs in the core's SuperGrafx mode: the oracle's `--sgx`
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
- **Sound.** A sound scene is a sequence: the ROM writes the PSG's registers ([HU-PSG] 2.1) and waits a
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
- **The engine's own answers** (after stage 16, `tests/scenes/own.py`, run with `--player`; `--only own` alone): what
  the engine tells a game, held to values worked out by hand in `own.py` (no oracle: the timing of V-19 and V-20 is
  OPEN, and a voice's step is the engine's own reading). `npce_sprites_events`, which the player prints each picture
  with `SCENE_EVENTS=1`, on nine sprite lists of both sets: 16 cells a line and no overflow (a game's own limit of 8
  changing nothing), 17 from line 20, a hit on line 37 where an earlier overlap is only texel 0, a mirrored sprite's
  hit, a hit only from line 76 where the console's limit cut the overlapping cells away above it (and the overflow on
  line 60), an overlap past the picture's last column (none), one above the picture (line 0), and each set answering
  for its own list. `npce_psg_read`, by the player's `read` op, along voice 0's steps at 240 ticks a second with
  period 100 (13125 / 88 steps a tick): running, turned off (its step kept, output 0), on again, direct (the value),
  out of direct (from step 0), a period changed taking effect from the next step (step 25 at tick 11, where at once
  would give 24), and a voice never set (0, 0). `--prove` with `--player` also builds the scene player from a copy of
  the engine with each of eight faults planted (no renderer: both are worked out on the CPU), and each must fail: the
  overflow at 17 cells, a hit on cells the limit left out, a hit on the first sprite's texel 0, a flip ignored, set 1
  answered from set 0's list, an off voice's output its wave, a direct voice's output its wave, and a period taking
  effect at once.
- **Grey** (2026-11-30, `tests/scenes/grey.py`, run with `--player`; `--only grey` with the WITNESS scene of that name):
  the engine's provisional rule (C-8: BT.601's brightness, 0.299 R + 0.587 G + 0.114 B, of the colour as shown) held on
  pictures at the console's size, each point against the grey worked out in `grey.py` from the rule and C-1's levels
  (a whole level within 0.6 of the exact value, the most a GPU's conversion to 8 bits may differ by, Direct3D's stated
  tolerance; Direct3D 12 gives 133 for 133.57 where Metal gives 134):
  the whole screen grey (sixteen layer colours and the backdrop, fifteen sprite colours, the border above and beside
  the picture), grey by line (lines 60 to 119) and from a column (line 200 from column 128, holding on the lines after
  as `npce_line_from` does) with the lines outside in their colours, an image in a layer's place in full colour, and a
  draw list's triangle, both grey from line 120. `--prove` with `--player` builds the player from a copy of the engine
  with red's and green's weights exchanged (its shaders made again in the copy), which must fail. The `grey` and
  `line-grey` WITNESS scenes also run on the engine, and its greys are recorded beside Beetle PCE's with no verdict.


## 4. Sample voices, ADPCM and the music player

`tests/music/music.py` with `tests/music/music_check` (a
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
- The audio thread's reports (after stage 16): a sample voice past the limit, played by the music code on the audio
  thread itself (a run with no `--headless` on the null host, whose audio thread is the engine's own `npce audio`, with
  no device), must be reported with the line headless gives (`nativepce: npce_voice_play: sample voice 1 (the limit 1;
  the engine holds 256)`), and the Debug build must end with 70 from another thread. `tests/music/audio_watch.c`, a
  library loaded into the run (`DYLD_INSERT_LIBRARIES`, macOS only: elsewhere this part says it was not run), counts
  every call of the C library's output, allocation, locking, waiting and ending made on the thread named `npce audio`,
  and which thread ended the run; the run with the misuse must call nothing there that the same run without it does not
  (that run's own: the thread-local block of the thread's role made at its first touch and let go at its end, macOS's,
  a calloc and a free). `AUDIO_WATCH_TRACE=1` writes each kind's first call's backtrace.
- `--prove` builds the engine from a copy of its source with one fault planted: ADPCM's step 24 as 158 for 157; the loop
  seeking `loop_from + 1`; a decoder losing the last frame of each read; an audio-thread report printed (and a Debug
  build ended) where it is made, as before stage 16's audit was closed. Each must fail; and a decoder giving short reads
  and losing nothing must pass.


## 5. Input and saves

`tests/feature/feature.py` with `tests/feature/feature.c`, a game whose parts each check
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
  after a delete and in a new run, and eight unusual names in byte order, the same in three runs (`api.md` 8).
- Assets: `data.bin` (1,000 bytes) byte for byte read 300 at a time, a file in a folder, a missing file id 0.
- The app: the same assets from its bundle; saves in `~/Library/Application Support/<id>`; with
  `save_in_game_folder`, `<id>-save` beside the `.app` (`npce_save_in_game_folder` 1), the system's saves carried over
  once and left as they were, nothing written inside the bundle; where beside the `.app` cannot be written, the
  system's folder and a line saying so; `save` beside a bare executable. The system folder is this check's own id and
  is removed after.
- The calls no other part held (after stage 16, `--part calls`, headless, with `tests/feature/calls.txt` and `--sound`):
  `npce_key_name` against the engine's table (and "" past it); a replayed controller's name and label "", an absent
  one's and the ninth's (api.md 13); `npce_cores` at least 1, the same in `init` and later, and the machine's online
  processors where POSIX gives them (the posix host's rule); headless display and full screen (api.md 5: no window,
  scale 1, no keyboard, both full-screen fields 0, and `npce_full_screen` changing nothing); two groups of jobs begun
  together and waited for in the other order, every result right, and none for no jobs; the profiler's zones (outer 2
  ms around inner 1 ms and outer again 1 ms: at least 4 and 1, summed, an end with nothing begun ignored; 33 names giving
  `NPCE_PROFILE_ZONES`, the 33rd left out; 20 levels and back, a zone after still timed; no frame figure below 0, and
  the audio thread's 0 headless); and the music code's messages, update u sending u: all 40 taken, in order, u at tick
  4u - 3 (the first at 0), the first tick of the sound made after its update. Its sound: a square wave from tick 0,
  muted from tick 120 to 240, every sample exactly 0 from sample 24,000 to 45,952 and the wave before and after
  (mute takes effect for the whole piece of sound its tick runs in, up to 2,048 samples before it: headless the
  silence runs from 23,200 to 47,200, recorded, not held).
- `--prove` plants, each in a copy of the source: a replayed line taken an update late; controllers 4 to 7 dropped; the
  pointer's movement across lost; `npce_window_to_picture` ignoring the border; a save written a byte short; a second
  writer thread; the limit not kept; the folder's saves not counted; `npce_save_write` waiting for the write; an asset
  read a byte short; a missing asset given a handle; the headless host reading the working folder; `npce_key_name(0x12)`
  "Alt"; a label for an absent controller; `npce_cores` one short; full screen asked headless; a group of jobs one
  short; a zone's time not summed; every second message to the music code lost; mute ignored; the macOS folder named
  `<id>-saves`; the list in the order
  written; the names' first bytes compared signed; the room wrapping past the limit; the list read from the folder as
  it is now. And the game putting
  `npce_seconds()` into its state, run with sleeps. Each must fail.


## 6. The modules

`tests/modules/modules.py` configures and builds the engine and `npce_songs`,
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
  191 x 37 timer counts and its second note from step 97, by the sound scenes' measures (section 3).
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
    documented in the System Card guide, section 8); then 40 random songs of this project's own in Hudson's format (both tracks, every command,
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

## 7. The integration kit

`tests/kit/kit.py` holds the two guides and their tools to the record and the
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
- **`npce-check`:** the sound scenes that make no timer-driven direct play (16): the PSG register writes each
  one's ROM makes, recorded from `scenes.py`'s own description, turned into voice events by `npce-check writes`,
  compare the same as the scene file's own calls at every tick, and play through the engine (`npce-check play`, the
  scene player) to the same sound byte for byte.
- **`--prove`:** a row removed, a row for an entry the record lacks, a command's row removed, a replacement naming an
  undeclared call, a hardware row the finder never prints, an example calling an undeclared call and one calling a
  declared function no library defines, the math's sine of 3 degrees one too large and its divide by 0 answered as C
  would, a PSG write planted in a copy of the engine's `sound.c`, a call removed from `every_entry.c`, a period write one
  count off and a wave a write short in `npce-check`'s input: each must fail.

## 8. The drawing pipeline

`tests/draw/draw.py` compiles the check shaders (`tests/draw/shaders`) with
`tools/npce-shaders` for every backend and runs its programs headless, each holding its pictures to values worked out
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
- `to_image`, `rewrite` and `shades_smooth` (1.3) are nativeshvc's too: lists drawn into images and read there, by other
  lists, a layer and an overlay; a map and a tile written more than once between two pictures; a backdrop and a border by
  line drawn as one shade, never more than half a step from the game's, an edge staying an edge.
- `lists` (1.3) is this engine's: a picture of draw lists alone, each with its own depth in its own order over the ones
  before, with a border, `over` and an overlay, and nothing of the console's picture though all of it is set.
- Every run writes its pictures with `--shots` into a folder not yet made, and must find them all there.
- `--prove`: in a copy of the engine, each must fail the checks named: the exact rule not moving x; a list's z reversed
  in its slice; the front face's winding reversed; `depth_keep` writing depth; a mesh's instances at size 1; a list
  placed from the screen's edge, not the picture's; no overlays; a list not kept to its strips; a list drawn apart
  placed at the sprites' front depth; set 0's slice past its sprites behind; one palette version for a list's whole
  box; an image layer not scrolled across, or its vertical scroll by line lost; `--shots` not making its folder; and, in
  the shader tool, `npce_pixel()` half a pixel off. Through `tests/remote.py` the `--shots` plant cannot fail (the
  wrapper makes the folder there) and is not run.

## 9. On another machine

`tests/remote.py` runs the engine's check program on another machine while the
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
the same path, and each failed there as here (the plan, stage 9).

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

Where a machine has more than one Vulkan driver (a GPU's and Mesa's lavapipe, say), the target's `env` names the one to
run with `VK_DRIVER_FILES` (its ICD's JSON file), and only that one is loaded. Through `tests/remote.py`, three things
are not what they are here (2026-11-30): `music.py`'s `audio-print` plant and `feature.py`'s `null-resdir` plant cannot
be judged (the only checks that catch them run on macOS, or with the program beside its assets), yet each is counted as
a plant that did not fail, so both suites exit 1 there with every check met; `scenes.py --prove`'s engine's-own and grey
plants are built and run on this Mac whatever the player; and a program a check gives up on (the `pause-headless`
plant waits for good) runs on there until the runner's own limit, so end it with `remote.py stop TARGET.json`.

## 10. A test game for every platform

`tests/scenes/package` packages the scene player with
`tools/npce-build`, playing its asset `scene.txt` (`look.py --sgx`'s picture) with no command line, read through
`npce_asset_*`, so it builds with one command for every platform and can be looked at on a phone.

```bash
tools/npce-build ios-simulator tests/scenes/package
```

On the iOS Simulator it is installed and launched with `xcrun simctl install` and `xcrun simctl launch`
(`com.nativepce.scene`), and its screen read with `xcrun simctl io` and its `screenshot`, repeatedly: the screen is black
for one to three seconds while it starts, then shows the picture (2026-11-30, iOS 26.5 and 27.0).


## 11. The documents

`tests/docs/docs.py` holds the documents to the tree, with no build and no card image:

```bash
python3 tests/docs/docs.py --prove
```

- **Links:** every relative link and image in every tracked Markdown document resolves to a file that exists, and an
  anchor (`#...`) to a heading of that file, by GitHub's rule for heading anchors.
- **Names:** every path a document names in code (`tools/...`, `tests/...`, `src/...`, `docs/...` and the other
  tracked folders) is a file or folder; every option a document gives a command in a code block or a code span is one
  that command's own source parses (a game's options are `loop.c`'s; a script's or a tool's, its own file's); every
  `npce_` or `NPCE_` name is declared in a header of `include/npce`, or is one of the build's own names (a library, a
  CMake option or function, an environment variable the engine reads), with a name ending in `_*` standing for any
  name it begins.
- **Counts and the version:** the scenes by kind that the README and this document state equal what
  `scenes.py --list` prints now; the card's entries and commands stated equal the record's jump table
  (`cardmap.py`'s `TABLE_COUNT`) and its two command tables (as `tests/kit/kit.py` reads them); the version the README,
  `contract.md`, `api.md` and `architecture.svg` state equals `NPCE_VERSION_MAJOR` and `_MINOR` in `npce.h`.
- **What is no longer true:** none of a list of statements the README once made that are false now (each with why,
  in the script) is in the README.
- **Nothing private:** no tracked text file holds a home folder's path, a network address, a user name, a key file's
  name, a session id, or any credit of the work to an AI or a tool.
- **Pointers from source:** a comment or message in a source file that names a document's section (`api.md 6.4`,
  `docs/system-card.md section 8.1`, `docs/native-engine-plan.md stage 15`) names one that has that numbered heading,
  and none points at a section of the README.
- **`--prove`** plants, in memory, one fault for each: a link to no file, an anchor to no heading, a path that does
  not exist, an option nothing parses, an undeclared name, a wrong count of scenes, a wrong count of entries, a wrong
  version, one of the old false statements, a home folder's path, a network address, an attribution line, a source
  comment naming a section a document lacks, and one pointing at a README section. Each must fail.

## 12. The card's record

The System Card's record is held to its own standard ([cards.md](cards.md)): its filed assembly rebuilt in place must
equal the user's image byte for byte, and must fail with one instruction planted; its static code map must agree with
what is filed; every C file must compile on its own. With the image in `references/` and the assembler from
`./setup.sh`:

```bash
python3 cards/tools/image.py --image "references/[BIOS] Super CD-ROM System (Japan) (En) (v3.0).pce" --cc65 tools/toolchains/cc65 --out build/card
```

```bash
python3 cards/tools/image.py --image "references/[BIOS] Super CD-ROM System (Japan) (En) (v3.0).pce" --cc65 tools/toolchains/cc65 --out build/card-plant --plant
```

```bash
python3 cards/tools/cardmap.py --check
```

`cardmap.py --progress` measures M1 and M2, compiles each C file on its own, and redraws the card's two progress
pictures and the progress block of `cards/super-3.0-j/README.md`.

## 13. The inspection

`tests/inspect/inspect.py` (stage 16) holds `--inspect` and `--inspect-at` ([api.md](api.md) section 10). First,
`tests/inspect/scene.c`, a game that sets every part an inspection describes to values written there, is inspected
headless at update 30, and every field is compared with a value the script states itself, worked out by hand (the
sprite cells decoded from the console's planar rule on their own; the values that move with time from the headless
run's arithmetic: the output sample, the music code's ticks, the ADPCM voice's place, the music player's frame). Then each
example's replay is run twice with every picture and the sound kept, once plain and once inspected at every update, and
the two must be the same byte for byte, with the same state hash. `--prove` runs the first half with each of eleven
plants in `scene.c` (a value set other than stated), each of which must fail its field and the fields that follow from it
and no other, and the second against a replay with one key moved an update later, which must differ.

The inspection key (the maintainer's ruling of 2026-11-30: hidden from the game whenever inspection is on): `scene.c`
with `--keys` prints, each update, what the game is given of F12 and of A, under a replay that holds F12 from update 5
to 8 and A from 9 to 11. Without `--inspect` the game is given both as written; with it, never F12, one inspection is
taken, at update 6 (the picture after the update the press came in), and A is given as before. `--prove` builds the
engine from a copy of the tree with the replay's F12 let through, which must fail it. `--window BUILD` (a build with the
macOS host) runs the same in a window on this Mac: F12 and then A pressed through System Events (the terminal needs
Accessibility), F12 the game's without `--inspect`, and with it one inspection and A alone given; the engine with the
window's F12 let through (built by hand) fails it.

```bash
python3 tests/inspect/inspect.py --build build/s16-metal --out build/s16-inspect --prove
```

## 14. Speed

`tests/speed/speed.py` (stage 16) measures, and judges nothing. `tests/speed/bench.c` stands in for `npce_run` (a game is
compiled with `-Dnpce_run=speed_run`, the examples unchanged) and reads the engine's profiler at every picture:
the game thread's time in the engine, the render thread's, the game's own update and draw, and with an audio device the
audio thread's per second of sound. Headless, every picture is drawn (`RR_DRAW=1`) at each window size (`RR_SIZE`), for
the speed scenes (`tests/speed/scenes.c`: idle, a tile layer, a heavy picture with and without a palette change on every
line, each SuperGrafx order, every voice, every voice and a track) and each example's replay; the sound's time is the time
from an update's end to the next draw (headless, the sound is made there on the game thread). `tests/speed/decode.c`
times the music player's decoders alone. The render thread's figure is its own time, which includes waiting for a frame
in flight: where the GPU is the bound, that wait is most of it. A figure is of the machine it was taken on; the virtual
machines' are labelled so. Through `tests/remote.py` the programs run on another machine (cross-built and sent, or built
there in Release with `--build-there`).

```bash
python3 tests/speed/speed.py --build build/s16-metal --out build/s16-speed/mac --label "this Mac"
```

## 15. The audit

`tests/audit/audit.py` (stage 16) reads the tree and prints what it finds against the principles, each with file and
line: every call declared and whether a check holds it, every loop over pixels or texels in `src`, leftovers and names of
another console or the card, the modules' includes and tables, platform conditionals, what each host leaves empty, what
the audio thread's calls can reach (no output, allocation, lock, wait, file or ending: a report from there is queued,
`report.c`), what a game-thread call reads that is not the updates and input, that the build's version is
the API's, and that [open.md](open.md) lists every open rule and reading. Each finding is held to a record in the script
saying what it is; a new one, or a recorded one no longer found, fails. `--prove` plants a fault for each part in a copy
of the tree, and each must fail (the audio part two: an allocation in the mix, and a print on the audio thread's report
path). What it found is [audit.md](audit.md).

```bash
python3 tests/audit/audit.py --prove
```

## 16. Run-ahead

`tests/ahead/ahead.py` runs `ahead.c`, a made-up world that changes every kind of object the engine keeps for a game, with
its kept memory, a logged map, its own save and restore, messages, samples, a track and saves. Without steps ahead, and
with 1, 2 and 3: the real world after every update, the messages, the end and the save are the same; each picture is the
plain run's so many updates on, wherever the devices did not change between; with every step ahead stopped, each picture
is the plain run's own; an image `draw` makes stays its own; steps set by the game as it runs (`npce_ahead_set`) are those
of the pictures from then on, and a step ahead sets none. `--ahead-check` finds nothing, and with one variable left out of
the kept memory it must. With the engine letting a step ahead set the steps, the check fails.

```bash
python3 tests/ahead/ahead.py --program build/checks/tests/ahead --out build/ahead
```

## 17. The parts that need no picture

`tests/parts/parts.py` runs four programs. `net`: 40 packets of 1 to 1,200 bytes to this machine and back whole, one too large
refused, and the same held back by `--net-lag`. `pace` (nativeshvc's): the updates each picture shows (`pace.h`), on
made-up displays with late pictures and long stalls. `pad_sony` (nativeshvc's): the reports of Sony's controllers, each
kind, button, stick and trigger. `mix`: a game's own sound, every sample of a saw on both sides, and silence while muted.

```bash
python3 tests/parts/parts.py --tests build/checks/tests --out build/parts
```

## 18. Cathode

`tests/cathode/cathode.py` measures Cathode ([api.md](api.md) 5.1) headless, at window sizes from 1191 x 893 to 2560 x 1440, plain, on a display of
2.2 times white (`RR_HDR`), and over 2 and 4 refreshes a picture (`RR_SCAN`). Its programs are nativeshvc's, their scenes made again
from this console's picture, and `over`: `energy` (light, edges, gaps, the phosphor's tail, off again to the byte), `look` (tones, primaries,
56 colours, dithers, strokes, lines of 512, of 341 and of 256 among them, the halo, the shape), `dots` (a layer or sprites
on every other dot, see-through), `scroll` (a stroke at eleven parts of a dot each way), `shade` (a backdrop's steps),
`surge`, `over` (an empty overlay changes nothing, an opaque one covers its place alone; a scene in three stretches of a
line against ten rows; lines of 512 around one of 256), and `scan` (the refreshes add up to the steady picture, and what the
beam has not reached is the picture before). Four hold what is not worked out again (1.3.1), to the bit: `twice` (an update drawn
three times, `RR_DRAWS=3`, is one picture, and a draw that changes something is seen), `still` (scenes that stand, against the
same drawn whole), `seldom` (a picture read with none before it read) and `paused` (300 pictures of one update).
`RR_SAY=1` prints their numbers. `--prove` builds the engine with each of seventeen faults (`--plant` names some), each of which must fail the
programs named for it. What it cannot hold is taste, and what a display does: HDR and the beam are to be looked at.

```bash
python3 tests/cathode/cathode.py --tests build/checks/tests --prove
```
