# Bringing a decompiled game to the engine

The steps are in order. [`api.md`](api.md) is the full contract. A CD game was also written against a System Card:
everything one of its entries did, and what replaces it, is in the [System Card guide](system-card.md), which is the
other half of this one.

## 1. Find every hardware touch

```bash
tools/npce-find-hardware path/to/game/src
```

It lists each line of the game's C that touches the hardware or calls the card, with what replaces it: for the hardware,
the row of section 2's table; for a card entry, its row of the [System Card guide](system-card.md), printed whole. It
reads the C as a HuC6280 decompilation writes it: `rd8` and `wr8` (and `RD8`, `WR8`) on the I/O page's addresses,
the record's names for the ports and its typed port records, `st0` to `st2`, `tam` and `tma`, the register file and its
wrappers, jumps into original code, and every card entry by its name, its `vec_` name or its address. The totals at the
end are the size of the work. A converted game has none left.

## 2. The hardware and the calls that replace it

The I/O page's addresses are as the processor saw them with the I/O page mapped at $0000 (MPR0 $FF), as every program
on the console mapped it. Each port's address is the record's (`cards/super-3.0-j/config/symbols.csv`, from the card's
own use of it) or, for the SuperGrafx and the Arcade Card, Beetle PCE's (`mednafen/pce/vce.cpp:886-905`,
`mednafen/hw_misc/arcade_card/arcade_card.cpp:43-101`, read only). The video controller's register numbers are the
record's (`video.c`) and Beetle PCE's (`mednafen/hw_video/huc6270/vdc.cpp:1216-1293`). The first column is the name
`npce-find-hardware` prints.

<!-- table:hardware -->
| Name | On the PC Engine | On the engine |
|---|---|---|
| `vdc-select` | The video controller's register select: a write to $0000 (`st0`); its status, a read of $0000 | The register's own row below. The status's vertical blank is the end of `update`; its raster bit a change by line, `npce_line`; its overflow and collision bits `npce_sprites_events` |
| `vdc-data` | Its data ports, $0002 and $0003 (`st1`, `st2`): the selected register's low and high bytes | What the register selected means: its row below |
| `vdc-00` | Register 0, MAWR: the video memory write address | Where the words written next go: `npce_tiles_write` for tiles (word address / 16) and sprite cells (/ 64), `npce_map_write_pce` for the map |
| `vdc-01` | Register 1, MARR: the video memory read address | Ordinary C: the game keeps what it wrote and reads its own copy |
| `vdc-02` | Register 2, VWR / VRR: the data written to or read from video memory | `npce_tiles_write`, `npce_map_write_pce`, by where the address lies; a read is the game's own copy |
| `vdc-05` | Register 5, CR: the background and sprites on (bits 7, 6), the interrupt enables, the address step | `npce_layer` `enabled`, `npce_sprites_show`, `npce_screen` `blank`; by line `NPCE_LINE_LAYER_ON`, `NPCE_LINE_SPRITES_ON`. The interrupts and the step: Nothing |
| `vdc-06` | Register 6, RCR: the raster compare | `npce_line`, `npce_lines`, `npce_line_from`: the line is the compare less 64 (`api.md` 3.6) |
| `vdc-07` | Register 7, BXR: the horizontal scroll | `npce_layer` `scroll_x`; written during the picture, `NPCE_LINE_SCROLL_X` |
| `vdc-08` | Register 8, BYR: the vertical scroll | `npce_layer` `scroll_y`; during the picture, `NPCE_LINE_SCROLL_Y`, which keeps the console's value + 1 (V-5) |
| `vdc-09` | Register 9, MWR: the map's size, the reading widths | `npce_map_create` at the map's size; the four-colour background and sprites, `npce_layer` and `npce_sprite` `planes` (V-7, V-17) |
| `vdc-0a` | Register 10, HSR: the horizontal sync and display start | `npce_screen` `border_left`; by line `NPCE_LINE_BORDER_LEFT` |
| `vdc-0b` | Register 11, HDR: the display width and end | `npce_screen` `width`, (the width + 1) x 8, and `border_right`; by line `NPCE_LINE_WIDTH` |
| `vdc-0c` | Register 12, VSR (VPR in the record): the vertical sync and display start | `npce_screen` `border_top` |
| `vdc-0d` | Register 13, VDR (VDW in the record): the display height | `npce_screen` `height` |
| `vdc-0e` | Register 14, VCR: the display end | `npce_screen` `border_bottom` |
| `vdc-0f` | Register 15, DCR: the DMA control | Nothing: the copies are the game's own |
| `vdc-10` | Register 16, SOUR: a video memory copy's source | Ordinary C, then `npce_tiles_write` or `npce_map_write_pce` of the copy |
| `vdc-11` | Register 17, DESR: its destination | Ordinary C, as SOUR: the copy's words written with `npce_tiles_write` or `npce_map_write_pce` where they went |
| `vdc-12` | Register 18, LENR: its length, which starts it | Ordinary C, as SOUR |
| `vdc-13` | Register 19, SATB (DVSSR): the sprite table's address, for its copy | `npce_sprites_set` with the game's list, in `draw` |
| `vce-control` | The colour encoder's control, $0400: the dot clock, bit 2, the colour burst | `npce_screen` `pixel_width` and `grey`; by line `NPCE_LINE_PIXEL_WIDTH`, `NPCE_LINE_GREY`. Bit 2 is retired (`api.md` 12, C-9) |
| `vce-address` | Its colour address, $0402 and $0403 | The first entry of `npce_palette_write` |
| `vce-data` | Its colour data, $0404 and $0405 | `npce_palette_write`; during the picture, `NPCE_LINE_PALETTE` |
| `raster` | The raster compare's interrupt and the handler that wrote registers during the picture | `npce_line`, `npce_lines`, `npce_line_from`: each value from its line (`api.md` 3.6) |
| `vblank` | The vertical blank's interrupt, and a loop that waited for it | The `npce_game`'s `update` for the game's work and `draw` for the picture: the engine owns the loop |
| `psg-select` | The PSG's voice select, $0800 | The voice argument `v` of each voice's call (`npce_psg_wave`, `npce_psg_period`, `npce_psg_volume`...): the console's voice 1 is voice 0 |
| `psg-main-balance` | Its main balance, $0801 | `npce_psg_balance` |
| `psg-frequency` | A voice's frequency, $0802 and $0803 | `npce_psg_period` |
| `psg-control` | A voice's control, $0804: on, direct, the level | `npce_psg_mode`, and the level in `npce_psg_volume`; writing off then direct to start a wave is part of `npce_psg_wave` |
| `psg-balance` | A voice's balance, $0805 | `npce_psg_volume` `left`, `right` |
| `psg-wave` | A voice's wave data, $0806: 32 writes, or one value in direct mode | `npce_psg_wave` with the 32 values gathered; in direct mode `npce_psg_direct`, or `npce_psg_play` for a run of them |
| `psg-noise` | Voices 5 and 6's noise, $0807 | `npce_psg_noise` |
| `psg-lfo` | The modulation, $0808 and $0809 | `npce_psg_lfo` |
| `timer` | The timer, $0C00 and $0C01, and its interrupt | `npce_music` `hz`: a driver on the timer at count n ticked about 6,991 / (n + 1) times a second (T-1) |
| `irq` | The interrupt controller, $1400 to $1403: its disable bits and status | Nothing: the engine has no interrupts |
| `pad` | The pad port, $1000 | The `npce_input` given to `update` (System Card guide, 4.5) |
| `cd` | The CD unit's ports, $1800 to $180F: the drive, ADPCM, the fader | The System Card guide, 4.1 to 4.3: `npce_asset_read`, `npce_track_play`, `npce_sample_load`, `npce_voice_play` |
| `backup` | Backup memory: its unlock ($1807 written) and its bank ($F7) | `npce_save_write`, `npce_save_read`, `npce_save_delete`, `npce_save_space`, `npce_save_list` (System Card guide, 4.4) |
| `card-ram` | The Super System Card's and the Arcade Card's RAM, found by their signatures at $18C0 to $18C7 | Ordinary C: the game's own memory |
| `arcade` | The Arcade Card's ports, $1A00 to $1A3F (four ports of a base, an offset and a step) and $1AE0 to $1AFF (its shift register and identity) | Ordinary C: its 2 MB is an array, each port an index into it the game moves itself (plan, decision 6) |
| `sgx-priority` | The SuperGrafx's priority controller, $0008 to $000F: the order and the two windows | `npce_windows_set`; by line `NPCE_LINE_WINDOW_RIGHT`, `NPCE_LINE_REGION` |
| `sgx-vdc` | The SuperGrafx's second video controller, $0010 to $0013 | Layer 1 and sprite set 1: `npce_layer_set` and `npce_sprites_set` with 1 |
| `mpr` | The memory mapper: `tam`, `tma`, the eight MPRs, banks mapped in and out | Ordinary C: each bank's data is an array (or a file of the game's package), and a bank switch is a pointer |
| `cpu-state` | The processor's speed and interrupt flag: `csl`, `csh`, `sei`, `cli` | Nothing: there is no console speed and no interrupt |
| `register-file` | The decompilation's processor: the `cpu` register file, `abi_` wrappers, `CardExit` and flag helpers | Ordinary C: arguments, return values and locals (section 5) |
| `original-code` | A jump into code the C does not hold: `call_orig`, `call_original_at` | Ordinary C: a call of the game's own function; into the card, its entry's row of the System Card guide |

The card's entries are in the [System Card guide](system-card.md), section 3, each with what replaces it.

Two examples of a game's own writes converted. The video controller, writing tiles and then the scroll:

```c
/* before: the video controller's ports */
void tiles_and_scroll(const uint16_t *tiles, unsigned words, uint16_t x)
{
    st0(0x00);                                       /* MAWR */
    st1(0x00);                                       /* video memory word $1000 */
    st2(0x10);
    st0(0x02);                                       /* VWR */
    for (unsigned i = 0; i < words; i++) {
        st1((uint8_t)tiles[i]);
        st2((uint8_t)(tiles[i] >> 8));
    }
    st0(0x07);                                       /* BXR */
    st1((uint8_t)x);
    st2((uint8_t)(x >> 8));
}
```

```c
/* after: the video controller's ports */
#include <stdint.h>

#include "npce/npce.h"

npce_tiles layer_tiles;
npce_map layer_map;
int32_t layer_scroll_x;

/* when the tiles change: video memory word $1000 is tile $1000 / 16 */
void tiles_write(const uint16_t *tiles, unsigned words)
{
    npce_tiles_write(layer_tiles, 0x1000 / 16, tiles, words / 16, NPCE_TILES_PLANAR);
}

/* in draw: the scroll is part of the layer */
void layer_draw(void)
{
    npce_layer layer = { 0 };

    layer.enabled = 1;
    layer.tiles = layer_tiles;
    layer.map = layer_map;
    layer.scroll_x = layer_scroll_x;
    npce_layer_set(0, &layer);
}
```

A sound driver's register writes, which become its music code's calls:

```c
/* before: the PSG's registers */
void voice_note(uint8_t voice, uint16_t period, uint8_t level, const uint8_t *wave)
{
    wr8(0x0800, voice);                              /* select */
    wr8(0x0804, 0x40);                               /* off and direct: the wave's index to its start */
    wr8(0x0804, 0x00);
    for (unsigned i = 0; i < 32; i++)
        wr8(0x0806, wave[i]);
    wr8(0x0802, (uint8_t)period);
    wr8(0x0803, (uint8_t)(period >> 8));
    wr8(0x0805, 0xFF);                               /* both sides full */
    wr8(0x0804, (uint8_t)(0x80 | level));            /* on, at the level */
}
```

```c
/* after: the PSG's registers */
#include <stdint.h>

#include "npce/npce.h"

/* in the music code, on the audio thread */
void voice_note(uint8_t voice, uint16_t period, uint8_t level, const uint8_t wave[32])
{
    npce_psg_wave(voice, wave);
    npce_psg_period(voice, period);
    npce_psg_volume(voice, level, 15, 15);
    npce_psg_mode(voice, NPCE_PSG_WAVE);
}
```

## 3. The System Card

A CD game's calls into the card are converted by what each was for, never kept by its name: the engine has no BIOS and
no entry of the card's (plan, principle 12). The [System Card guide](system-card.md) says why, gives every one of the
card's 119 entries and commands with what replaces it, and shows each area (reading data, CD audio, ADPCM, backup
memory, the pad, video set-up, the PSG player, text, the canvas, math, the boot and interrupts) before and after. What
a game must bring that the card held (a font, the instruments its songs select) is its section 5.

## 4. Rules for music code

`npce_music.tick` runs on the audio thread, at the rate the game names (`api.md` 6.2). It must never wait, lock,
allocate, do file work or block; the engine reports a call that would, naming it. It calls only `api.md` 6.3 to 6.5 and
the modules' music calls (`npce/songs.h`). It reaches the game only through the one-way queue: the game sends
(`npce_music_send`) and the music code takes (`npce_music_receive`). A sound driver that ran from the timer interrupt
or the vertical blank is such code already: its register writes become the voices' calls (section 2), and the game's
calls to it become messages. Data it needs (samples, songs, instruments) is loaded on the game thread first, and a
message says it is ready (System Card guide, 4.3 and 4.7).

A game that made its own samples (a decoder or a software mixer of its own) gives them as they are, through
`npce_music.mix` (1.3), under the same rules.

## 5. Clean up

Replace the `cpu` register file, the `abi_` wrappers, `CardExit` and the flag helpers, the typed access macros and data
at console addresses with ordinary C in the same pass: arguments and return values for registers, locals for zero page,
arrays and structs for RAM and banks. The engine never sees this code, but register state shared between functions
stops a game using threads, and an address means nothing natively.

## 6. Pacing

A game whose speed came from how long its work took, or from the drive's delays, must set that speed in its own code.
The engine has no console speed and no drive time: `update` runs at the game's `update_hz`, and a read or a play is
done when its call returns.

**A pause** that looped on the pad until Run was pressed again becomes a flag in the game's state: `update` runs on,
reads the pad and leaves the play where it was while the flag is on, so the same button ends it and a replay keeps it.
Not `npce_pause`: that is the system's suspension, which calls no `update` and so gives the game no input to end it
(`api.md` 1). A time counted from a rate (a clip's end, a song's) is counted in updates from the engine's own values:
an ADPCM play's from `NPCE_ADPCM_BASE_MHZ` (System Card guide, 4.3).

## 7. Build

Your `CMakeLists.txt` adds the engine from `NPCE_ROOT`, which `tools/npce-build` sets, calls `npce_game()`, and links any
module the game used:

```cmake
cmake_minimum_required(VERSION 3.16)
project(mygame C)
add_subdirectory(${NPCE_ROOT} npce)
include(${NPCE_ROOT}/cmake/NpceGame.cmake)
npce_game(mygame SOURCES src/a.c src/b.c ASSETS data ICON icon.png TITLE "My Game")
target_link_libraries(mygame PRIVATE npce_songs npce_font npce_canvas)   # only those the game used
```

`ASSETS` is the folder packaged with the game: its files, sound files and saves' defaults, read with
`npce_asset_open`. `ICON` is one square PNG, made into each platform's icon by `tools/npce-icons` (it needs Python 3).
Then run this, or name another platform:

```bash
tools/npce-build macos path/to/game
```

Platforms: `headless`, `macos`, `ios`, `ios-simulator`, `android`, `windows` (Direct3D 12), `windows-vulkan`, `linux`.

## 8. Check

Run the game headless and look at what it shows and hear what it plays:

```bash
game --headless --updates 600 --input keys.txt --shots shots --sound out.raw
```

`keys.txt` gives the devices by update number (`api.md` section 7). Pictures are looked at, not compared with an
emulator's: the engine draws natively at the window's resolution.

A converted game's sound does not line up in time with its original's (it has no slow frames and no drive time), so it
is held to its voice events, recorded and replayed (plan, decision G). `tools/npce-check` does the part of that which
needs no particular game:

- `npce-check writes FILE` turns a recording of the PSG's register writes (a line each: the tick, the register 0-9, the
  value), as the original's driver made them, into the voice events it meant, in the scene player's format (`music HZ`
  and `@T psg_...` lines, `tests/scenes/player.c`).
- `npce-check compare A B` compares two such recordings by the state of every voice at every tick (its mode, wave,
  period, level, balance, noise, and the PSG's balance and modulation), and says the first tick and voice where they
  differ; `--offset N` shifts the second by N ticks.
- `npce-check play FILE OUT.raw` plays a recording through the engine headless, for listening and for the measures of
  `tests/scenes/sound.py`.

What it does not do: record anything from a game. The original's register writes come from the game's decompiled C run
as the record's checks run the card's (`tests/modules/record.c`), and the converted game's events from its music code
calls; each game's conversion builds those two recorders for its own driver, and `npce-check` compares and plays what
they write.
