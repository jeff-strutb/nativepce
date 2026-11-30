# Tests for the real console

The maintainer has a real PC Engine and will run tests on it (his ruling of 2026-11-30: the unsettled hardware rules
stay as documented guesses until then). This is the short list worth an afternoon: the rules still open or unsourced in
[`open.md`](open.md) that a test ROM this project already builds would settle, most first by how much rests on each.
It starts with the three places where the engine follows a document against Beetle PCE, because a console that agrees
with Beetle PCE there would mean changing the engine.

## Making a scene's ROM and putting it on the console

Each scene is a HuCard image written by the scene suite (`tests/scenes/scenes.py`, [`checks.md`](checks.md) section 3):
`--only NAME --out DIR` writes `DIR/NAME/NAME.pce` (`.sgx` for a SuperGrafx scene), a plain image of 8 KB banks with no
copier header. The ROM sets the scene up once at reset and then holds the picture (or plays its sounds) for ever. It
was written for Beetle PCE and has **not yet run on a console**: that it boots there is the first thing the afternoon
shows.

```bash
python3 tests/scenes/scenes.py --oracle build/s16-metal/tests/oracle --core build/beetle-pce/src/mednafen_pce_libretro.dylib --out build/console --only layer-off-sprites
```

To run one, copy the `.pce` to a HuCard flash cartridge and start it as that cartridge says. A TurboGrafx-16 (the US
console) reads a HuCard's data lines in the reverse order; use the cartridge's own setting for that. A `.sgx` scene
needs a SuperGrafx.

For a picture, photograph the screen square on, the whole picture in view; the colours named below are far enough
apart to read from a photograph. For a sound, record the console's audio output into a computer (a line input, not a
microphone) at 44.1 kHz or more, with nothing else playing.

## The list

| # | Rule | Scene | What to look at | What each result settles |
|---|---|---|---|---|
| 1 | V-6: the colour under the sprites with the layer off (the engine: the backdrop, as the documents say; Beetle PCE: the border) | `layer-off-sprites` | The space around the six sprites, the picture's top left above all: red is the backdrop (entry 0), cyan the border (entry 256) | Red: the documents and the engine are right. Cyan: Beetle PCE is, and V-6, `npce_layer.enabled` 0 under sprites and the `layer-off-sprites` and `line-layer-off` scenes change |
| 2 | V-6 by line | `line-layer-off` | Lines 100 to 159 (the layer off there, the sprites on): around the sprites on those lines, red or cyan, as in 1 | As 1, and that the layer turned off within the picture takes effect from that line |
| 3 | V-7: the four-colour choice by line (the engine: from the next line, as [HU-VDC]; Beetle PCE: once a picture) | `four-colour-by-line` | Lines 100 to 169 against the rest: a different pattern there (planes 2-3) or the same as above and below (planes 0-1 throughout) | Different: the document and the engine (`NPCE_LINE_PLANES`) are right. The same: the console takes it once a picture, and `NPCE_LINE_PLANES` would have no console behind it |
| 4 | P-5: a balance step at 8 (the engine: 21 dB by Hudson's 3 dB a step; Beetle PCE: 22.5) | `psg-balance-8` (sound) | A recording: the sine's level at each of the five holds of 24 pictures, the first at full balance, then left, right and the overall balance each at 8 | The fall at 8 against the first hold: 21 dB the engine's rule, 22.5 Beetle PCE's table, or something else, which would also say how P-5's curve runs |
| 5 | V-18, V-19: the sprites a line (16 cells, the first in the list kept) | `line-limit` | How many of the 24 sprites on the line are seen, and whether they are the first 16 from the left (each a different colour) | 16, the first: the engine's default rule as documented. Any other count or choice changes `sprite_cells_per_line`'s meaning |
| 6 | V-16: both the layer and the sprites off by line: the backdrop or the border | `line-blank` | Lines 100 to 139 across the picture: red (backdrop, the engine's `NPCE_LINE_BLANK` and Beetle PCE) or cyan (border) | Red: as built. Cyan: `NPCE_LINE_BLANK` would show the border |
| 7 | C-9: the colour encoder's bit 2 (262 or 263 lines, or a half-pixel shift) | `vce-bit-2`, then `vce-bit-2-set` | The two side by side: whether either's edges shimmer, blur or roll, and whether they differ at all | Which of the documents' two readings is true; the engine draws neither (retired, api.md 12), so this settles a record, not a call |
| 8 | V-17: which sprite setting gives two-plane sprites, and which colours | `two-plane-sm1`, `-sm2`, `-sm3` | The two sprites at 64 and 128 across, line 100: their colour in each of the three | Which setting the console reads planes 0-1 and 2-3 by, and the colours they give (Beetle PCE's reading is what `npce_sprite.planes` does now) |
| 9 | C-8: the greys with the colour burst off | `grey`, `line-grey` | On a television: the picture in grey (lines 100 to 139 alone for `line-grey`, in colour above and below); photograph it, and the engine's provisional greys of the same scene can be made beside it from its scene file | Whether the console's greys follow a brightness weighting like the engine's provisional one ([`hardware-rules.md`](hardware-rules.md) C-8): only roughly from a photograph, see below |

If a SuperGrafx is at hand: `sgx-line-limit-sets` (S-1, V-18: whether each controller has its own 16 a line; Beetle
PCE shows 16 of 20 in each) and `sgx-window-edge-c0` (S-4: where a window's edge falls).

## What a ROM cannot settle

- **The levels** of the 3-bit colour steps (C-1) and the exact greys (C-8): a photograph's colours are the camera's.
  They need the console's video measured with a capture device, or a television's signal with an oscilloscope.
- **Timing within a line** (V-5, V-19, V-20, V-23, C-4, C-7, S-4's display start): the engine has no console timing
  by design (principles 5 and 6). A ROM can show where a change landed on a line, but nothing in the engine would
  follow from it.
- **The PSG's analogue output** past what a recording at the line output shows: the output's form (P-7), the filter
  Beetle PCE adds (P-10, A-8) and the curve of the fader (A-7) need a measured signal, and A-2 to A-8 need the CD
  unit's ADPCM, which needs a disc this project has not made.
- **The mouse's signs and range** (I-4) and the six-button pad's switching (I-2): the engine gives a device's input as
  the system gives it, so neither changes a call.
- **262 or 263 lines a frame** (V-9): no frame timing in the engine (retired).
