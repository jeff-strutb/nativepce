# What rests on a choice not yet the maintainer's

Stage 16 gathers in one place every rule of [`hardware-rules.md`](hardware-rules.md) still marked OPEN or UNSOURCED,
every reading the engine took where the sources are silent (that document's section 12), and every reading and open
question of the API ([`api.md`](api.md) section 13), each with what the engine does today. Nothing here is settled by
being listed: each is the maintainer's. `tests/audit/audit.py` (its part `open`) holds this list to those two documents:
an item added there and missing here, or listed here and no longer there, fails it. Each row carries its item's name in
a comment the audit reads.

"Timing" marks a rule whose open part is *when* within a line or a picture something happened on the console. The
engine has no console timing (principles 5 and 6): for each, the game says the line or column, and the engine draws
what it is told.

## 1. The hardware's rules marked OPEN or UNSOURCED

| Rule | What is open | What the engine does today |
|---|---|---|
| V-5 <!-- V-5 --> | Timing: where in a line the scroll is taken | A change from the line the game gives (`npce_line`, `npce_line_from` with a column); value + 1 for the vertical, as SETTLED (kept, ruled 2026-11-30) |
| V-9 <!-- V-9 --> | 262 or 263 lines a frame (with C-9) | Nothing: no frame timing (api.md 12, retired) |
| V-16 <!-- V-16 --> | Both the layer and the sprites off from a line: the backdrop or the border; timing of the burst | `NPCE_LINE_BLANK` shows the backdrop over the line's picture and the border in its margins (Beetle PCE agrees); `npce_screen.blank` the border, as a picture begins |
| V-17 <!-- V-17 --> | Which setting gives two-plane sprites; which colours planes 2-3 give | `npce_sprite.planes` reads planes 0-1 or 2-3 as colours 0-3 (Beetle PCE's reading), any setting |
| V-18 <!-- V-18 --> | Timing of the sprite search; the narrower count's exact numbers | `npce_limits.sprite_cells_per_line`, the count the game gives (16 the console's), the first in the list kept; none by default |
| V-19 <!-- V-19 --> | Timing: the line overflow is raised on | `npce_sprites_events().overflow_line`: the first line a 17th cell is left out; held on hand-worked lists by `scenes.py`'s own cases (after stage 16, `tests/scenes/own.py`) |
| V-20 <!-- V-20 --> | Timing: when in the line sprite 0's collision is raised | `npce_sprites_events().hit_line`: the first line of an overlap of texels; held on hand-worked lists by `scenes.py`'s own cases |
| V-23 <!-- V-23 --> | The raster count's 64 on the line before or the first line; where the interrupt falls | Line 0 is the picture's first: a conversion takes 64 from the console's value (api.md 3.6); the game says which line |
| C-1 <!-- C-1 --> | The levels each colour step gives (UNSOURCED) | n x 255 / 7 (the engine's own rule); the scenes compare in 9-bit colours |
| C-4 <!-- C-4 --> | Timing: where along a line a colour write lands | `NPCE_LINE_PALETTE` with `npce_line_from` at the column the game gives |
| C-5 <!-- C-5 --> | The 10.74 MHz clock's sources, and how it is chosen | Three pixel widths, 256, 341 and 512 across the same width (`npce_pixel_width`) |
| C-6 <!-- C-6 --> | The pixel's shape (weakly sourced) | 8:7, 6:7 and 4:7 against a 4:3 picture, with `aspect` 0 (C-6's general figures) |
| C-7 <!-- C-7 --> | Timing: a clock change within a line | `NPCE_LINE_PIXEL_WIDTH`, by line or from a column |
| C-8 <!-- C-8 --> | The greys with the colour burst off (UNSOURCED) | Built, provisionally (ruled 2026-11-30): BT.601's brightness, 0.299 R + 0.587 G + 0.114 B, of the colour as shown, by the picture or by line; Beetle PCE's greys recorded beside it |
| C-9 <!-- C-9 --> | Bit 2: 262 or 263 lines, or a half-pixel shift | Nothing: retired (api.md 12) |
| S-2 <!-- S-2 --> | Which of the console's values gives which order; the border where the second controller is hidden | The three orders by name (`NPCE_ORDER_*`); the conversion gives the meaning; the border stays entry 256 whatever a region hides |
| S-4 <!-- S-4 --> | Timing: a window's edge in columns depends on the display start; a window under 64 (UNSOURCED) | `npce_windows.right` in the picture's columns, any value, as the game gives it |
| P-3 <!-- P-3 --> | Writes while a voice plays; that turning a voice on moves it one step (UNSOURCED) | `npce_psg_wave` gives all 32 steps and starts from the first; turning a voice on moves nothing |
| P-5 <!-- P-5 --> | The level's curve | 1.5 dB a level step exactly, 3 dB a balance step (reading P-5 below) |
| P-6 <!-- P-6 --> | When a volume change is heard (UNSOURCED; timing) | From the instant of the tick it is made in, exactly |
| P-7 <!-- P-7 --> | The output's form (UNSOURCED; OPEN) | Centred: step s is (s - 15.5) / 15.5 of the voice's swing |
| P-8 <!-- P-8 --> | Rate 31; the shift register's length and taps (UNSOURCED) | A 17-bit register, x^17 + x^14 + 1, seeded 1; rate 31 a value every 32 counts |
| P-9 <!-- P-9 --> | The modulation's fastest rates | `npce_psg_lfo` as the console's, voice 1 run `rate` times slower, nothing special at the fastest |
| P-10 <!-- P-10 --> | Very high pitches (Beetle PCE's shortcut, UNSOURCED) | The steps are played; past the filter's stopband a voice is its wave's mean (sound.c) |
| A-2 <!-- A-2 --> | That the chip's table is Dialogic's (UNSOURCED for this console) | Dialogic's table and index moves, whole-number quotients (reading A-2 below) |
| A-3 <!-- A-3 --> | The base rate: 32,000 Hz or the measured 32,087.5 Hz | 32,087.5 Hz, `NPCE_ADPCM_BASE_MHZ` (1.2) |
| A-4 <!-- A-4 --> | The end and half bits (UNSOURCED at register level) | `npce_voice_read`: ended at the length, half under half the length left (reading A-4 below) |
| A-7 <!-- A-7 --> | The fader's times and curve | A volume 0-255 a voice, linear in amplitude, and a fade even over the milliseconds the game gives |
| A-8 <!-- A-8 --> | Beetle PCE's output filter (UNSOURCED) | None: the decoded values, through the mix's one band-limiting filter |
| I-2 <!-- I-2 --> | What edge changes the six-button pad's set | Nothing: a controller's buttons as the device gives them; the game maps them |
| I-4 <!-- I-4 --> | The mouse's signs and range (UNSOURCED) | `npce_input.pointer.dx`, `dy` in window pixels, as the system gives them |
| I-5 <!-- I-5 --> | Each port line's sense | Nothing: retired (no CD unit, no region line) |
| T-1 <!-- T-1 --> | The timer's rate (UNSOURCED in the documents gathered) | `npce_music.hz`, the rate the game gives |

## 2. The engine's readings where the sources are silent (hardware-rules.md section 12)

| Reading | What the engine does today |
|---|---|
| C-1 <!-- reading C-1 --> | n x 255 / 7 a step; the scenes compare in 9-bit colours |
| C-6 <!-- reading C-6 --> | The pixel's shape from the general figures (above) |
| C-8 <!-- reading C-8 --> | Grey drawn by the provisional rule, for every capability of the picture, by line; overlays in colour |
| P-2 <!-- reading P-2 --> | A period changed while a step plays takes effect from the next step |
| P-3 <!-- reading P-3 --> | A voice turned on, or given its wave, starts its step afresh; one turned off keeps its step; leaving direct mode starts the wave at its first step |
| P-4 <!-- reading P-4 --> | A direct value or a play replaces a play; a play's last value holds |
| P-5 <!-- reading P-5 --> | A decibel as 10^(-1/20), 1.5 dB a level step exactly; silent where Hudson's 2.3 says |
| P-7 <!-- reading P-7 --> | Centred output |
| P-8 <!-- reading P-8 --> | The 17-bit register; a rate change from the next value; noise only in wave mode |
| P-9 <!-- reading P-9 --> | Modulation needs voice 1 in wave mode; held, it bends by voice 1's first step |
| A-2 <!-- reading A-2 --> | Whole-number quotients (17 + 8 + 4 + 2 = 31, not 31.875 rounded) |
| A-3 <!-- reading A-3 --> | 32,087.5 Hz base |
| A-4 <!-- reading A-4 --> | `left`, `half` and `ended` as stated there; a loop never ends; a stop does not set ended |
| A-5 <!-- reading A-5 --> | A loop's pass from 2,048 and index 0; silent after the end |
| A-7 <!-- reading A-7 --> | (X / 4 - 512) / 512 of a voice's swing, a PSG voice's swing, volume v / 255, fades even |

## 3. The API's open items and readings (api.md section 13)

| Item | What the engine does today |
|---|---|
| 1 <!-- api 13 1 --> Every OPEN rule | As section 1 above |
| 2 <!-- api 13 2 --> The pixel's shape with `aspect` 0 | 8:7, 6:7, 4:7 against 4:3 |
| 3 <!-- api 13 3 --> Sprite events on the game thread | Worked out from tile texels on the CPU when asked (picture.c `npce_sprites_events`): per-texel CPU work, no pixel made; held by `scenes.py`'s own cases (after stage 16) |
| 4 <!-- api 13 4 --> The palette's size | 512 entries |
| 5 <!-- api 13 5 --> The engine's readings of the hardware | Section 2 above |
| The picture 1 <!-- api the-picture 1 --> Comparison in 9-bit colours | As built (tests/scenes/compare.py) |
| The picture 2 <!-- api the-picture 2 --> The left border and a column in the line's own pixels | As built (picture.c `build`) |
| The picture 3 <!-- api the-picture 3 --> `NPCE_LINE_BLANK` the backdrop over the line's picture | As built |
| The picture 4 <!-- api the-picture 4 --> Scroll Y at line 0 is value + 1; past the last line nothing; rows below take the palette as it ended | As built; value + 1 kept (ruled 2026-11-30) |
| The picture 5 <!-- api the-picture 5 --> A set's sprites in an order are its winning sprites; columns outside the picture in neither window; the border entry 256 | As built (compose.c) |
| Drawing 1 <!-- api the-drawing-pipeline 1 --> A list under another order drawn apart | A window-sized pass of its own (compose.c `side_lists`) |
| Drawing 2 <!-- api the-drawing-pipeline 2 --> An image layer scrolled as a map | As built |
| Drawing 3 <!-- api the-drawing-pipeline 3 --> A list not scrolled by its layer | As built |
| Drawing 4 <!-- api the-drawing-pipeline 4 --> A list over the picture, not the border | As built (`place.c` scenario 11 holds it) |
| Drawing 5 <!-- api the-drawing-pipeline 5 --> An indexed image's texel n is entry n, 0-255 | As built: the sprites' palettes cannot be reached |
| Drawing 6 <!-- api the-drawing-pipeline 6 --> Grey applies to a list | As built, by row (C-8, provisional) |
| Sound 1 <!-- api sound 1 --> `npce_psg_read`'s output 0 for a voice off | As built; held by `scenes.py`'s own cases (after stage 16: a voice never set, and one turned off) |
| Sound 2 <!-- api sound 2 --> A 16-bit sample to `npce_psg_play` at its 16 bits | As built |
| Sound 3 <!-- api sound 3 --> 1,024 PSG voices, 1,024 sample voices (1.3; 256 before), 64 tracks, 32 rates held with no limit | As built (sound.c, music.c) |
| Sound 4 <!-- api sound 4 --> A call at a tick sees what began strictly before | As built |
| Sound 5 <!-- api sound 5 --> A play clears a pause; when a call in update u is heard; no ramp | As built |
| Sound 6 <!-- api sound 6 --> `npce_track_read` the frame of the last sample mixed | As built |
| Input 1 <!-- api input-and-saves 1 --> The replay's movement | As built (input.c) |
| Input 2 <!-- api input-and-saves 2 --> The replay's `seq`, `id` 0, generic style | As built |
| Input 3 <!-- api input-and-saves 3 --> Replayed keys type in the order of their codes | As built |
| Input 4 <!-- api input-and-saves 4 --> `npce_save_write` returns -1 refused (settled 2026-11-30) | As built |
| Not settled 1 <!-- api not-settled-and-found 1 --> A save's failure cannot be learnt | Reported to the log only |
| Not settled 2 <!-- api not-settled-and-found 2 --> The replay's format: no wheel, no movement apart from position, no controller name | As built |
| Not settled 3 <!-- api not-settled-and-found 3 --> `npce_key_name(0x12)` is "Option" everywhere | As built |
| Not settled 4 <!-- api not-settled-and-found 4 --> `npce_track_read` from the audio thread, not the same every run in a window | As built; the audit's determinism part records it. Ruled (2026-11-30): it stays, with a warning in api.md 6.6 that a game using it in its logic gives up exact replay |
| Not settled 5 <!-- api not-settled-and-found 5 --> The engine's own file names as saves | Accepted for the run, not read at the next start |
| Not settled 6 <!-- api not-settled-and-found 6 --> Case on a file system that ignores it | Two saves for the run, one file |
| Not settled 7 <!-- api not-settled-and-found 7 --> No status read on the game thread for a voice or a song | None added (the maintainer, 2026-11-30) |
| Not settled 8 <!-- api not-settled-and-found 8 --> A pause for a sample voice | Not approved, not built |
| Not settled 9 <!-- api not-settled-and-found 9 --> The song player's divider, tempo, mask and pitches | As system-card.md 8.1 says |

## 4. Settled since the audit: speed

The audit's speed item (principle 11) is no longer open. The maintainer, 2026-11-30, asked whether to accept the
figures after the second change to the strips or keep pushing toward 0.030 ms: "Accept those figures". The 30 us
target, taken from nativeshvc, is met by an idle picture; for a busy picture the measured figures are accepted as this
engine's own, and no further work on the strips' cost is asked for. The engine's own work a picture on the game thread,
on this project's Mac (an Apple M4 Pro, Metal, a Release build, at the screen's size): idle 0.003 ms, Glowjar 0.038 ms,
the heavy scene 0.082 ms (the plan's stage 16 record; at 1.3 0.004, 0.039 and 0.067 ms, its stage 18). They are not a new numeric target: `tests/speed` stays a
measurement, not a pass mark.

## 5. What 1.3 rests on

Cathode's numbers (`api.md` 5.1: the beam's width, the spread in the glass, the phosphor's fade, the bloom, the surge, the
mask's strength in HDR) are nativeshvc's estimates for a good consumer set, measured from no television, and were tuned
there by eye on the SNES's picture. How they suit the PC Engine's 341 and 512 dot lines has been measured by
`tests/cathode` and not judged by the maintainer.
