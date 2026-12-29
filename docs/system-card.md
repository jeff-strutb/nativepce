# The System Card, and why NativePCE has none

A PC Engine CD game was written against a System Card: a HuCard whose ROM held the code every CD game shared. A game
called it through a table of jumps, gave it arguments in eight bytes of zero page and in the processor's registers, and
read its answers back the same way. NativePCE has no System Card. This guide says why, lists every entry the card
offered with what replaces it, and shows, area by area, how a game written for the card is converted.

It is written from the card's own record, the decompiled System Card 3.0 (Japan) in
[`cards/super-3.0-j`](../cards/super-3.0-j): its assembly rebuilds the card's ROM byte for byte, and its C does what the
assembly does. Every "what it did" below is read from the header and C of the routine the entry reaches, not from
memory of public notes. The [conversion guide](conversion-guide.md) covers the hardware a game touched itself;
[`api.md`](api.md) is the engine's contract.

Contents: [1. Why there is no System Card](#1-why-there-is-no-system-card-here) ·
[2. Reading the tables](#2-reading-the-tables) · [3. Every entry](#3-every-entry-of-the-card) ·
[4. How to convert, by area](#4-how-to-convert-by-area) · [5. What a game must bring](#5-what-a-game-must-bring) ·
[6. Differences a game will notice](#6-differences-a-game-will-notice) · [7. How this guide is checked](#7-how-this-guide-is-checked) ·
[8. The modules](#8-the-modules)

## 1. Why there is no System Card here

### What the card was

The System Card was a BIOS. Plugged into the console with a CD unit attached, it was the first code to run, and it
stayed for the whole game: the game called it for most of what touched the CD unit and much of what touched the rest of
the machine. System Card 3.0's record shows what it held:

- **Drivers for the CD unit:** reading sectors into memory or video memory, seeking, playing CD audio between two
  places, pausing, reading the drive's position, its table of contents and its subcode, and the fader (`cd_*`).
- **Drivers for ADPCM:** moving samples from the disc or from memory into the CD unit's 64 KB of sample memory, playing a
  length of it at a rate, repeating, stopping and reading the unit's status (`ad_*`).
- **A file system in backup memory:** 2 KB of battery-backed memory on the CD interface, formatted with a header and
  files of a name, a length and a checksum, read, written, deleted and listed by name (`bm_*`).
- **A pad reader** run at every vertical blank, which also made run and select together a soft reset (`ex_joysns`).
- **Video set-up:** the screen's size and dot clock, the map's size, the video controller's control bits, its raster
  compare, sprite table helpers and colour uploads (`ex_*`).
- **A music player:** Hudson's PSG player in bank 2, with its own built-in waves and envelopes, driven by the timer or
  the vertical blank (`psg_bios` and its 21 commands).
- **A font:** 16 x 16 and 12 x 12 glyphs by Shift-JIS code, in its banks 8 to $1F (`ex_getfnt`).
- **Drawing routines** in bank 3 on a bitmap in video memory: dots, lines, boxes, fills, characters (`grp_bios` and its
  17 commands).
- **Math:** multiplies, divides, a square root, sine, cosine and arctangent, and BCD conversions (`ma_*`, `ex_*`).
- **The boot:** the start screen, the backup memory manager, loading and running the disc's boot program, its own CD
  player and CD+G player, and the interrupt handlers that did the vertical blank's work for a game.

### Why its entry points are not kept

NativePCE could have provided a library with the card's entry points (`cd_read`, `ad_play`, `ex_joysns` and the rest)
whose bodies did the same work natively. It does not, because that is how an emulator works: it keeps the old
interface alive and answers it, so the game goes on believing it runs on the old machine. NativePCE's direction is the
opposite. A converted game runs on the engine and says what it means in the engine's own terms, as a converted SNES game
on nativeshvc stopped writing registers (`docs/native-engine-plan.md`, section 2, decision 2, and principle 12: "No
BIOS. The engine has no System Card entry, name or version in it, and neither does a converted game.").

### Why its calls cannot be kept

The card's calls are not just old names for things the engine also does. Their arguments and answers describe the old
machine:

- **They name sectors, tracks and disc times.** `cd_read` takes a sector number, `cd_play` a track or a minute, second
  and frame, `ad_cplay` a run of sectors. There is no disc: a game's data is its packaged files and its music is sound
  files (plan, section 4). A sector number means nothing to the engine.
- **They name memory the engine does not have.** Reads go "to VRAM at $2000", "through the MPR numbered _DH", "to
  banks from _BL on"; ADPCM plays "from address _BX" of a 64 KB memory. The engine has tile sets, maps and samples as
  objects, and the game's memory is ordinary C memory.
- **They take and give registers and zero page.** Arguments go in `_AL` to `_DH` (zero page $20F8 to $20FF) and in A,
  X and Y; answers come back in A, X, Y and the carry, and some calls leave other flags a caller tested. Keeping that is
  keeping a processor.
- **They wait on hardware.** `ex_vsync` waits for the vertical blank; the CD and ADPCM calls wait on the drive and the
  unit. The engine owns the loop and nothing in a game waits (`api.md` section 1).
- **They assume interrupts the card ran.** The vertical blank interrupt read the pads, wrote the scroll and colours,
  counted frames and stepped the music player; the timer interrupt stepped the music player. The engine has no
  interrupts: its `update`, `draw` and the game's music code are where that work goes.

So each call is converted, by what it was for, into the engine's call that does that (section 3 gives every one).

### Why no card image is needed

Nothing in the engine or its modules reads a System Card image or holds anything of one: "We don't need system card
images if we are providing equivalent native functionality" (the maintainer, 2026-11-30). What the card did is done by
the engine's own code; where the card held data a game used (its font, its built-in waves and envelopes), the game now
supplies that data, as it supplies its own art (section 5). An image is used in this repository only to check the
card's record against itself and to hold the modules to the record's own C ([checks.md](checks.md) section 6).

### What was kept, as optional modules, and why only those

Most of the card drove hardware the engine replaces outright: the CD unit, ADPCM, backup memory, the pads, the video
controller. That code has nothing to become. Three parts of the card were different: real shared code that did work a
game wanted for its own sake, whose results a game's look or sound depend on, and which the engine does not do. Each was
converted into a module, a library of its own that a game links only if it used that code, that calls only the engine's
public API (`npce.h`), names no card, entry address, register or bank, and takes all its data from the game:

| Module | From the card | Why it was kept |
|---|---|---|
| `npce_songs` (`npce/songs.h`) | The PSG player, `psg_bios` and the player under it in bank 2 | A game's music is songs in Hudson's format; only this player plays them as they sounded |
| `npce_font` (`npce/font.h`) | `ex_getfnt` and its lookup | A game drew text glyph by glyph by code; the module keeps that lookup over a font the game supplies |
| `npce_canvas` (`npce/canvas.h`) | `grp_bios` and its drawing routines in bank 3 | A game's drawn pictures depend on what those routines drew, including their quirks |

The rest of the card was left out: its drivers have nothing to drive; its math is a line of C each; its boot, start
screen, backup memory manager, CD player and CD+G player are the card's own programs, not services a game called.

### What stays as the record

The card's decompilation stays in [`cards/super-3.0-j`](../cards/super-3.0-j) as a preservation record and the evidence
for what each entry meant: the assembly that rebuilds the ROM, the C that does what it does, `cardmap.py`, which finds
the card's code from the image, and the image gate. No ownership of it is claimed and none of it is linked into the
engine or a module ([cards/NOTICE](../cards/NOTICE)).

### The other System Cards

The other cards do not need decompiling (the maintainer, 2026-11-30). System Card 3.0 ran the earlier cards' games; the
later cards add to what came before and do not replace it; the Arcade Card is a 3.0 with more memory; and what a game
needed of any of them, the engine gives as its own capabilities. So this guide, written from 3.0's record, covers a game
written for any card. Recording the others (the plan's stage 11) would be preservation only, optional and not required
for any game to be converted ([`cards.md`](cards.md)).

## 2. Reading the tables

- **Addresses** are the jump table's, in bank 0 at $E000: a game called `JSR $E009` for `cd_read`. The PSG player's
  and bank 3's commands were reached through one entry each, with the command's number in `_DH`.
- **Names** are Hudson's where public notes give them. The record files each entry as `vec_` and the name (`vec_cd_read`
  at $E009, jumping to `cd_read`); a game's decompiled C may call either. Where the record names an entry differently, or
  could not confirm a public name, the row says so as the record does.
- **`_AL` to `_DH`** are the card's eight argument bytes, zero page $20F8 to $20FF: `_AX` is `_AL` and `_AH`, `_BX` is
  `_BL` and `_BH`, and so on. A, X, Y and C are the processor's registers and carry.
- **"Given; read back"** is what a caller put in and took out, from the routine's header in the record. Every exit
  register and flag is in the record; this column has those a caller used.
- **"Replaced by"** names the engine's or a module's call, or says *Ordinary C* (the game's own code does it) or
  *Nothing* (the work is gone). "Why, and what a game does" gives the reason and the game's part.

## 3. Every entry of the card

System Card 3.0's jump table has 81 entries, $E000 to $E0F0, three bytes apart. Two of them dispatch further: the PSG
player's entry `psg_bios` ($E0D8) to 21 commands, and bank 3's graphics entry `grp_bios` ($E0DB) to 17. All 119 are
here, one row each.

### 3.1 The jump table

<!-- table:jump -->
| Address | Entry | What it did (the record) | Given; read back | Replaced by | Why, and what a game does |
|---|---|---|---|---|---|
| $E000 | `cd_boot` (the record: `vec_cd_boot`, reaching `card_reset`) | The card's reset: started the card, showed the start screen, ran the backup memory manager on select, else loaded and ran the disc's boot program, or the CD player with no data track | Y; never returned | Nothing | The engine owns the loop and starts the game itself: `npce_run` calls the game's `init`, then `update` and `draw` (section 4.11). There is no boot program to load: the game's code is compiled in |
| $E003 | `cd_reset` | Reset the CD unit by pulsing its reset line | Nothing; A, X, Y as the port left them | Nothing | There is no drive. A game's call to it is removed |
| $E006 | `cd_base` | Set the disc address reads count from: a sector, a minute, second and frame, or a track's start (`_BH`), into one or both of two bases (`_CL`) | `_AL`, `_AH`, `_BL`, `_BH`, `_CL` | Nothing | There are no sectors. The data a read found from the base is a file of the game's package (section 4.1) |
| $E009 | `cd_read` | Read sectors from the disc: `_DH` 0 `_AX` bytes to memory at `_BX`, 1 `_AL` sectors to `_BX`, 2-6 sectors through the MPR it names, $FE bytes to video memory, $FF sectors to video memory | `_CL`, `_CH`, `_DL` the sector (high first), `_DH`, `_AL` or `_AX`, `_BX`; A 0 when well, else an error | `npce_asset_open`, `npce_asset_read`, `npce_asset_close`; for video memory, then `npce_tiles_write` or `npce_map_write_pce` | The sectors become a file the game's build cut from the disc; what went to video memory goes to the tile set or map it was for (sections 4.1, 4.6) |
| $E00C | `cd_seek` | Moved the drive to a sector, by reading one and throwing it away | `_CL`, `_CH`, `_DL`; A 0 when well | Nothing | There is no drive and no seek time. A game's call to it is removed |
| $E00F | `cd_exec` | Read as `cd_read`, then jumped to what it read at `_BX`; a failed read reset the card | `cd_read`'s arguments; never returned | Nothing | The program it loaded is C in the game's build. Its data, if any, is read with `npce_asset_read`; the jump is a call of the game's own function (section 4.11) |
| $E012 | `cd_play` | Played CD audio from a start to an end, seeking first unless `_BH` bit 0 asked to stop after the seek; the end's mode in `_DH`, a mode 2 left to an interrupt | `_AX`, `_BL` the start, `_BH` its kind; `_CX`, `_DL` the end, `_DH` its mode; A 0 when well | `npce_track_open`, `npce_track_play` | Each track the game played is a WAV or FLAC file its build ripped. The start becomes `from`, in the file's sample frames; a play that repeats becomes `loop` with `loop_from` (section 4.2) |
| $E015 | `cd_search` | Moved the drive to a place on the disc, ready to play from it; with `_BH` bit 0 it returned at once and an interrupt reported the end | `_AX`, `_BL` the place, `_BH` its kind; A 0 when well | Nothing | There is no seek. The game keeps the place and gives it as `from` to `npce_track_play` when it plays (section 4.2) |
| $E018 | `cd_pause` | Paused the drive if it was playing | X; A 0 | `npce_track_pause` | `npce_track_pause(1)`; the play goes on from the same frame with `npce_track_pause(0)` |
| $E01B | `cd_stat` | With A 0, read the drive's busy bit; otherwise tested the unit | A; A the bit or the test's answer | Nothing | The engine has no drive to be busy. A loop that waited on it ends at once and is removed |
| $E01E | `cd_subq` | Read the drive's ten bytes of position to `_BX` | `_BX`; A 0 when well | `npce_track_read` | The frame being heard and the file's rate, and whether it plays, is paused or has ended: a time is `frame / rate` seconds into the file (section 4.2) |
| $E021 | `cd_dinfo` | Read a piece of the disc's table of contents (`_AX` what) to `_BX` | `_AX`, `_BX`; A 0 when well | Nothing | The tracks are the game's files. A count, a track's place or a length the game read is data its build writes from the disc |
| $E024 | `cd_contnts` | Read the disc's first and last tracks and its length, and kept them | `_AH`; A 0 when well | Nothing | As `cd_dinfo` |
| $E027 | `cd_subrd` | Read a subcode byte, if one was waiting | Nothing; A the byte and C clear, or C set | Nothing | Subcode is part of the disc. A game that drew CD+G graphics or read subcode brings that as data from its build |
| $E02A | `cd_pcmrd` | Latched a sample of the CD audio playing and read its two bytes | A; X the low byte, Y the high | Nothing | No call reads the music player's samples: none is added until a game needs one, and a read on the game thread of what the audio thread is playing would differ from run to run, as a voice's would (section 6). A game that showed a level from them works the level out in its build and keeps it as data, or shows none |
| $E02D | `cd_fade` | Started or stopped the fade of CD audio and ADPCM: the low nibble of A to the fade port | A the fade's kind | `npce_track_fade`, `npce_voice_fade` | The music player's and the voices' volume, evenly over a time the game gives in milliseconds; Hudson's manual gives the fader's two times as 6.0 s and 2.5 s (`hardware-rules.md` A-7, OPEN) |
| $E030 | `ad_reset` | Reset the ADPCM unit: stopped its play and any transfer, set its rate to 0 | Nothing | `npce_voice_stop` | There is no unit to reset; stopping the voice is what remains |
| $E033 | `ad_trans` | Read sectors from the disc into ADPCM memory at `_BX` | `_AL` sectors, `_BX`, `_CL`, `_CH`, `_DL`, `_DH`; A 0 when well, 4 while a transfer ran | `npce_asset_read`, `npce_sample_load` | The sectors are a file of the game's package; loaded as an `NPCE_SAMPLE_ADPCM` sample, they are played by handle, and the ADPCM address becomes a place in that sample (section 4.3) |
| $E036 | `ad_read` | Read `_AX` bytes of ADPCM memory from `_CX` to memory, video memory or banks | `_AX`, `_BX`, `_CX`, `_DH`, `_BL` | Ordinary C | There is no ADPCM memory to read back. The game keeps the bytes it loaded and copies them itself |
| $E039 | `ad_write` | Wrote `_AX` bytes to ADPCM memory at `_CX` from memory, video memory or banks | `_AX`, `_BX`, `_CX`, `_DH`, `_BL`; A 0 when written | `npce_sample_load` | The bytes become a sample (section 4.3) |
| $E03C | `ad_play` | Played `_AX` bytes of ADPCM from `_BX` at rate `_DH`; `_DL` bit 7 repeated it; nothing while already playing | `_AX`, `_BX`, `_DL`, `_DH`; A 0 when played | `npce_voice_play` | From the game's music code (`api.md` 6.4): the sample, `start` and `length` in codes (two a byte), `adpcm_rate` the rate, `end` `NPCE_END_LOOP` for the repeat. The game thread sends the music code a message to play (section 4.3) |
| $E03F | `ad_cplay` | Played ADPCM straight from the disc: loaded its first sectors, then kept loading more from the unit's interrupts while it played | `_AX`, `_BL` the sectors, `_CL`, `_CH`, `_DL` the first, `_DH` the rate | `npce_sample_load`, `npce_voice_play` | The whole run of sectors is one sample of the game's package, loaded whole and played as one voice: there is no 64 KB limit unless the game sets one (section 4.3) |
| $E042 | `ad_stop` | Stopped ADPCM and forgot what was playing | Nothing | `npce_voice_stop` | From the music code |
| $E045 | `ad_stat` | Said whether ADPCM was busy and whether it was playing | Nothing; X busy, A playing | `npce_voice_read` | `playing`, `ended`, `half` and what is left, from the music code. Nothing is busy: there is no transfer. The game thread has no read of it (section 6): a game that waited on it counts the play's length in updates from the length and rate it asked for (section 4.3) |
| $E048 | `bm_format` | Formatted backup memory, given its eleven-byte password: a header and no files | `_AX` the password; A 0, or 1 for a wrong password | `npce_save_delete` | There is no card file system to format. A game that cleared its saves deletes each by its name (section 4.4) |
| $E04B | `bm_free` | Gave how many bytes of backup memory were free for another file, less a file's header | Nothing; `_CX` the bytes | `npce_save_space` | The bytes a new save may hold under the limit `npce_save_limit_set` set, the saves the game has asked for counted as written; `UINT32_MAX` with no limit. No file header is taken from it: a save has none (section 4.4) |
| $E04E | `bm_read` | Read `_CX` bytes at offset `_DX` of the file named at `_AX` into `_BX`, checking its checksum | `_AX`, `_BX`, `_CX`, `_DX`; A 0, 1 no such file, 2 a bad checksum, $FF not formatted | `npce_save_read` | A save is a native file by name, read whole: the bytes read, or -1 for none. No checksum: a write is whole or not made (section 4.4) |
| $E051 | `bm_write` | Wrote `_CX` bytes from `_BX` at offset `_DX` of the file named at `_AX`, making or growing it | `_AX`, `_BX`, `_CX`, `_DX`; A 0, 1 no room | `npce_save_write` | The whole save, by name: 0 taken, -1 refused (the limit). A game that wrote part of a file keeps the whole record and writes it |
| $E054 | `bm_delete` | Deleted the file named at `_AX` | `_AX`; A 0, 1 no such file | `npce_save_delete` | By name |
| $E057 | `bm_files` | Gave the name and size of backup file number `_AL` | `_AL`, `_BX`; A 0, 1 none | `npce_save_list` | The game's saves by index, in the order of their names' bytes, each name and size, and how many there are; the card's number was a place in its directory. Only this game's saves: another game's are not seen (section 4.4) |
| $E05A | `ex_getver` | Gave the card's version, 3.00 | Nothing; X the major, Y the minor | Nothing | There is no card version (section 6). A game that chose code by it keeps the branch for the card it was written for |
| $E05D | `ex_setvec` | Set a handler the card's interrupts called: `A` which (IRQ2, IRQ1, the timer, NMI, the vertical and horizontal sync, the soft reset) | A, X and Y the address | Nothing | There are no interrupts. The vertical sync handler's work goes in `update` and `draw`, a raster handler's in `npce_line`, a timer handler's music in the game's `npce_music` code (section 4.11) |
| $E060 | `ex_getfnt` | Copied the glyph of the Shift-JIS code `_AX` to `_BX`: 16 x 16, or 12 x 12 with `_DH` bit 0, 32 bytes | `_AX`, `_BX`, `_DH`; A 0, or 1 for no glyph | `npce_font_glyph` | From a font the game supplies (sections 4.8, 5) |
| $E063 | `ex_joysns` | Read the five pads, worked out what each had newly pressed, and made select pressed with run held a soft reset | the mask of pads at $2227; the pads' buttons and new presses in RAM | `npce_input` | `update` is given every device; the game makes its pad bytes from them (section 4.5) |
| $E066 | `vec_return_only` (public notes give `ex_joyrep`; the record finds nothing that confirms it) | Nothing: a jump to the `RTS` that ends `check_boot_disc` | Nothing; every register as it was | Nothing | It did nothing; a call to it is removed |
| $E069 | `ex_scrsiz` | Set the background map's size: A's three bits to the memory width register | A | `npce_map_create` | A map is made at the size the game needs (section 4.6) |
| $E06C | `ex_dotmod` | Set the memory width register's video memory and sprite reading widths | A | `npce_layer`, `npce_sprite` | Their `planes`, where the setting gave four-colour tiles or sprites (`hardware-rules.md` V-7, V-17); the reading widths themselves were timing, and are gone |
| $E06F | `ex_scrmod` | Set the screen: A bit 0 the faster dot clock, bit 2 the encoder's bit 2, X columns of tiles, Y rows; a size it could not show set its fallback (32 by 30) | A, X, Y | `npce_screen_set` | `width` columns x 8, `height` rows x 8, `pixel_width` by the clock; bit 2 is retired (`api.md` 12, C-9) (section 4.6) |
| $E072 | `ex_imode` | Set how far the video memory address moved after each access: 1, 32, 64 or 128 words | A | Ordinary C | The game's own loop writes the words where they go (section 4.6) |
| $E075 | `ex_vmode` | Set the address step for a vertical run of the map | Nothing | Ordinary C | As `ex_imode` |
| $E078 | `ex_hmode` | Set the address step to one word | Nothing | Ordinary C | As `ex_imode` |
| $E07B | `ex_vsync` | Waited for the next vertical blank, turning its interrupt on | Nothing | Nothing | The engine owns the loop: the code before the wait is the end of `update`, the code after it the start of the next (section 4.11) |
| $E07E | `ex_rcron` | Turned the raster compare interrupt on | Nothing | `npce_line` | The changes the handler made are given by line (section 4.11) |
| $E081 | `ex_rcroff` | Turned the raster compare interrupt off | Nothing | Nothing | With no change given by line, nothing changes mid-picture |
| $E084 | `ex_irqon` | Turned the vertical blank interrupt on | Nothing | Nothing | `update` and `draw` always run |
| $E087 | `ex_irqoff` | Turned the vertical blank interrupt off | Nothing | Nothing | As `ex_irqon` |
| $E08A | `ex_bgon` | Turned the background on, at the next write of the control register | Nothing | `npce_layer` | `enabled` 1 in the next `npce_layer_set` |
| $E08D | `ex_bgoff` | Turned the background off, at the next write | Nothing | `npce_layer` | `enabled` 0 |
| $E090 | `ex_spron` | Turned the sprites on, at the next write | Nothing | `npce_sprites_show` | `npce_sprites_show(0, 1)` |
| $E093 | `ex_sproff` | Turned the sprites off, at the next write | Nothing | `npce_sprites_show` | `npce_sprites_show(0, 0)` |
| $E096 | `ex_dspon` | Turned the sprites and the background on, at the next write | Nothing | `npce_layer`, `npce_sprites_show` | Both of the above |
| $E099 | `ex_dspoff` | Turned the sprites and the background off, at the next write | Nothing | `npce_screen` | `blank` 1 shows the border colour for a whole picture, as the console with both off; or the two calls above |
| $E09C | `ex_dmamod` | Set the video controller's DMA control register from A's low five bits | A | Nothing | There is no DMA; the copies it set up are the game's own (section 4.6) |
| $E09F | `ex_sprdma` | Gave the video controller the sprite table's address for its copy | the table's address in RAM | `npce_sprites_set` | The sprite list set in `draw` is the picture's |
| $E0A2 | `ex_satclr` | Cleared the sprite table in video memory, 256 words from its address, and the card's sprite flag (`CardSatFlag` in the record) | the table's address in RAM | `npce_sprites_set` | The game empties its own list; the next `npce_sprites_set` shows it (section 4.6) |
| $E0A5 | `ex_sprput` | Added the sprite in RAM to the sprite table, if it held fewer than 64 | the sprite at its place in RAM, Y | `npce_sprite` | One more entry of the game's list (section 4.6) |
| $E0A8 | `ex_setrcr` | Set the raster compare register to A, X | A, X | `npce_line` | The line is the compare less 64 (`api.md` 3.6) |
| $E0AB | `ex_setred` | Set the video memory read address to A, X | A, X | Ordinary C | There is no video memory to read back: the game keeps what it wrote |
| $E0AE | `ex_setwrt` | Set the video memory write address to A, X, the data port selected | A, X | `npce_tiles_write`, `npce_map_write_pce` | The words written next go to the tile set or map their address was in (section 4.6) |
| $E0B1 | `ex_setdma` | Started a copy within video memory: `_BX` from, `_DX` to, `_CX` words | `_BX`, `_CX`, `_DX` | `npce_tiles_write`, `npce_map_write_pce` | The game writes the copy from its own data |
| $E0B4 | `ex_binbcd` | Turned a byte below 100 into two BCD digits; 100 or more came back with C set | A; A, C | Ordinary C | Section 4.10 |
| $E0B7 | `ex_bcdbin` | Turned two BCD digits into a byte; a digit of ten or more came back with C set | A; A, C | Ordinary C | Section 4.10 |
| $E0BA | `ex_rnd` | Gave a pseudo-random byte from three bytes of state, which the vertical blank also counted up | the state; A | Ordinary C | Section 4.10 gives the same sequence in plain C |
| $E0BD | `ma_mul8u` | Multiplied `_AL` by `_BL`, unsigned | `_AL`, `_BL`; `_CX` | Ordinary C | Section 4.10 |
| $E0C0 | `ma_mul8s` | Multiplied `_AL` by `_BL`, signed | `_AL`, `_BL`; `_CX` | Ordinary C | Section 4.10 |
| $E0C3 | `ma_mul16u` | Multiplied `_AX` by `_BX`, unsigned, for 32 bits | `_AX`, `_BX`; `_CX`, `_DX` | Ordinary C | Section 4.10 |
| $E0C6 | `ma_div16s` | Divided `_AX` by `_BX`, signed; the remainder takes the dividend's sign | `_AX`, `_BX`; `_CX` the quotient, `_DX` the remainder | Ordinary C | Section 4.10, with what a divisor of 0 gave |
| $E0C9 | `ma_div16u` | Divided `_AX` by `_BX`, unsigned; a divisor of 0 gave a quotient of 0 and left `_DX` | `_AX`, `_BX`; `_CX`, `_DX` | Ordinary C | Section 4.10 |
| $E0CC | `ma_sqrt` | The square root of `_AX` | `_AX`; `_CL` | Ordinary C | Section 4.10 |
| $E0CF | `ma_sin` | The sine of A degrees in 256ths, from a table, for 0 to 86 degrees; 87 or more came back with C set | A; A, C | Ordinary C | Section 4.10 |
| $E0D2 | `ma_cos` | The cosine of A degrees, as the sine of 90 less it | A; A, C | Ordinary C | Section 4.10 |
| $E0D5 | `ma_atni` | The angle in degrees whose tangent is X 64ths, from a table | X; A | Ordinary C | Section 4.10 |
| $E0D8 | `psg_bios` | The PSG player's entry: ran the command `_DH` names (table 3.2) with A the caller's `_AL` | `_DH`, `_AL`, and each command's own | `npce_songs_reset` and the rest of `npce/songs.h` | Each command's row in 3.2. From the game's music code (section 4.7) |
| $E0DB | `grp_bios` | Bank 3's graphics entry: ran the command `_DH` names (table 3.3) | `_DH`, and each command's own | `npce_canvas_dot` and the rest of `npce/canvas.h` | Each command's row in 3.3 (section 4.9) |
| $E0DE | `ex_memopen` | Found the card's extra RAM (the Super System Card's or the Arcade Card's) and the bank it starts at | Nothing; X the bank and C clear, or C set | Ordinary C | Memory is the game's own arrays, of any size (conversion guide, the memory mapper) |
| $E0E1 | `run_bank2_tasks` (the record's own name; it gives no public name for this entry) | Stepped the PSG player: the sub track, then the main track; then, when the player ran on the timer, loaded the timer's count from the tempo once | Nothing | `npce_songs_step`, `npce_songs_tick` | The music code steps the player itself (section 4.7) |
| $E0E4 | `ex_colorcmd` | Wrote the colours a command in RAM asked for to the colour encoder (or read them back): the background's from colour 0, the sprites' from 256, 16 a palette | the command, the counts and the colours' address in RAM | `npce_palette_write` | Section 4.6 |
| $E0E7 | `ad_trans_begin` (the record's own name; it gives no public name for this entry) | Set up a read of `_AL` sectors from the disc into ADPCM memory at `_BX`, for `ad_trans_step` to carry out a step a call | `_AL`, `_BX`, `_CL`, `_CH`, `_DL` | `npce_asset_read`, `npce_sample_load` | As `ad_trans`: done at once, there being no drive |
| $E0EA | `ad_trans_step` (the record's own name; it gives no public name for this entry) | Took one step of the read `ad_trans_begin` set up; the caller called it until C was set | Nothing; C set at the end | Nothing | The load was done whole at `ad_trans_begin`'s place; a loop calling it is removed |
| $E0ED | `ma_mul16s` | Multiplied `_AX` by `_BX`, signed, for 32 bits | `_AX`, `_BX`; `_CX`, `_DX` | Ordinary C | Section 4.10 |
| $E0F0 | `ma_div8u` | Divided `_AL` by `_BL`, unsigned | `_AL`, `_BL`; `_CL` the quotient, `_DL` the remainder | Ordinary C | Section 4.10, with what a divisor of 0 gave |

### 3.2 The PSG player's commands (`psg_bios`, $E0D8)

The command's number in `_DH`, its A in `_AL`. Every module call is the music code's (`npce/songs.h`; `api.md` 6.2):
from the game's `npce_music` tick, on the audio thread.

<!-- table:psg -->
| `_DH` | Command | What it did (the record) | Given; read back | Replaced by | Why, and what a game does |
|---|---|---|---|---|---|
| 0 | `psg_on` | Turned the player on: stepped by the vertical blank (`_AL` bit 0 set) or the timer, which it started; stopped until `psg_play` | `_AL` | `npce_songs_on` | `by_picture` 1: the game calls `npce_songs_step` once a picture; 0: `npce_songs_tick` times the steps from the music code's own rate |
| 1 | `psg_off` | Stopped every voice and the timer | Nothing | `npce_songs_off` | As it was |
| 2 | `psg_init` | Set the player up for a mode: 0 the main track, 1 the sub track, 2 both, 3-5 both with the mode's own divider and tempo; every voice given wave 0 and turned off | A the mode | `npce_songs_reset` | `tracks` 0, 1 or 2, and the divider and tempo the mode had, given by the game |
| 3 | `psg_bank` | Gave the player the two banks the game's song data lay in | `_AL`, `_AH` | `npce_songs_data` | The bytes themselves, each region with the address its pointers had |
| 4 | `psg_track` | Gave the player the song list | `_AX` | `npce_songs_set_tables` | `songs` |
| 5 | `psg_wave` | Gave the player the game's own waves, numbered from 45 | `_AX` | `npce_songs_wave` | Every wave the songs select, the card's 0-44 included, is the game's (section 5) |
| 6 | `psg_env` | Gave the player the game's own volume envelopes, numbered from 16 | `_AX` | `npce_songs_envelope` | Every envelope, the card's 0-15 included, is the game's (section 5) |
| 7 | `psg_fm` | Gave the player the frequency modulation lists | `_AX` | `npce_songs_set_tables` | `modulations` |
| 8 | `psg_pe` | Gave the player the pitch envelope lists | `_AX` | `npce_songs_set_tables` | `pitch_envelopes` |
| 9 | `psg_pc` | Gave the player the percussion sounds | `_AX` | `npce_songs_set_tables` | `percussion` |
| 10 | `psg_tempo` | Set the tempo: the timer's count for a tempo number ($23 and up), from a table | A | `npce_songs_tempo` | The count is computed by a formula; 5 tempos differ from the card's table by one count (section 6) |
| 11 | `psg_play` | Played a song from the player's next step | A the song, `_AH` a wave for a header that asks for one | `npce_songs_play` | As it was |
| 12 | `psg_mstat` | Said which of the main track's voices played | Nothing; A the mask, $80 with no main track | `npce_songs_playing` | Track 0, to the music code; the game thread counts its song's length itself (section 4.7) |
| 13 | `psg_sstat` | Said which of the sub track's voices played | Nothing; A the mask | `npce_songs_playing` | Track 1, as `psg_mstat` |
| 14 | `psg_mstop` | Stopped main track voices, or with bit 7 every voice and the track | A the mask | `npce_songs_stop` | Track 0 |
| 15 | `psg_sstop` | Stopped sub track voices, or the whole sub track | A the mask | `npce_songs_stop` | Track 1 |
| 16 | `psg_astop` | Stopped both tracks and the player | Nothing | `npce_songs_stop_all` | As it was |
| 17 | `psg_mvoff` | Paused main track voices | A the mask | `npce_songs_pause` | As it was |
| 18 | `psg_cont` | Let paused tracks play on: 0 the main, 1 the sub, 2 both | A | `npce_songs_resume` | As it was |
| 19 | `psg_fdout` | Faded the main track out by a step | A | `npce_songs_fade` | As it was |
| 20 | `psg_dcnt` | Set the main track's divider, 0-7 | A | `npce_songs_divider` | As it was |

### 3.3 Bank 3's graphics commands (`grp_bios`, $E0DB)

The command's number in `_DH`. A dot was `_AL` its row and `_AH` its column (a second dot `_BL`, `_BH`), the colour
`_DL`. The bitmap is now a `npce_canvas` the game holds, and each call takes it (`npce/canvas.h`).

<!-- table:grp -->
| `_DH` | Command | What it did (the record) | Given; read back | Replaced by | Why, and what a game does |
|---|---|---|---|---|---|
| 0 | `grp_set_base` | Set where the bitmap lay in video memory and where flood fills kept their stack | `_AX`, `_BX` | Nothing | The canvas is an object, not a place in video memory; its tiles go to a tile set with `npce_canvas_write` |
| 1 | `grp_forget_dot` | Forgot the word whose planes were held, so the next dot read video memory | Nothing | `npce_canvas_forget` | As it was |
| 2 | `grp_get_base` | Gave back the bitmap's and the stack's addresses | Nothing; `_AX`, `_BX` | Nothing | As `grp_set_base` |
| 3 | `grp_dot_address` | Gave the video memory address of a dot and its column in the tile | `_AX`; `_AX`, `_BH` | Nothing | There is no video memory address |
| 4 | `grp_clear` | Cleared the bitmap: $4000 words of zero | Nothing | `npce_canvas_clear` | As it was |
| 5 | `grp_dot` | Drew the dot at `_AX` in colour `_DL` | `_AX`, `_DL` | `npce_canvas_dot` | As it was |
| 6 | `grp_point` | Gave the colour of the dot at `_AX` | `_AX`; A | `npce_canvas_point` | Returned |
| 7 | `grp_line` | Drew a line from `_AX` to `_BX` | `_AX`, `_BX`, `_DL` | `npce_canvas_line` | A vertical line stops a dot short of its far end, as the card's did |
| 8 | `grp_box` | Drew a box's outline | `_AX`, `_BX`, `_DL` | `npce_canvas_box` | As it was |
| 9 | `grp_fill_box` | Filled a box | `_AX`, `_BX`, `_DL` | `npce_canvas_fill_box` | As it was |
| 10 | `grp_paint` | Flood filled from a dot over its colour | `_AX`, `_DL` | `npce_canvas_paint` | A fill reaching row 0 crashed the card; the module returns and says so |
| 11 | `grp_paint_border` | Flood filled from a dot up to a set of border colours | `_AX`, `_BX` the borders, `_DL` | `npce_canvas_paint_border` | As it was |
| 12 | `grp_map_fill` | Filled a rectangle of the background map with the bitmap's tiles | `_AX`, `_BX`, `_CX`, `_DL` | `npce_canvas_map` | Into an engine map |
| 13 | `grp_set_mode` | Set the character mode: 12-dot glyphs, or glyphs from the caller | `_AL` | `npce_canvas_char` | The mode's bits are the character calls' arguments: `twelve`, and the glyph itself |
| 14 | `grp_char` | Drew a character, its glyph fetched by `ex_getfnt` or given | `_AX`, `_BX`, `_CL`, `_DL` | `npce_canvas_char` | The glyph from `npce_font_glyph`, or the game's own (section 4.9) |
| 15 | `grp_char_dots` | Drew a character enlarged, each dot a box | `_AX`, `_BX`, `_CX`, `_DL` | `npce_canvas_char_dots` | As it was |
| 16 | `grp_show_text` | Drew the card's own text from its own ROM on a bitmap it set up | Nothing | Nothing | It was the card's message, from its ROM; a game that showed it draws its own |

## 4. How to convert, by area

Each area has a **before**, written as a game's decompiled C for the card would have it, in the record's own style (the
argument bytes written through `WR8(CZP->...)`, the entry called through its `vec_` name, the answer read from what it
returned), and an **after** that uses only the engine and its modules. The befores are not compiled; every after is
(section 7). Names such as `stage_load` are the example's own.

### 4.1 Reading data

The card read sectors; the engine reads the game's packaged files. The game's build (not the engine) cuts the disc into
files: each run of sectors the game read becomes a file named for what it holds, and `npce_asset_open` finds it in the
package on every platform (`api.md` 8). What a read sent to video memory goes to the tile set or map it was for; what
it sent to memory or to banks goes to the game's own arrays.

```c
/* before: reading data */
void stage_load(uint8_t stage)
{
    uint32_t sector = stage_sectors[stage];          /* the stage's tiles, 16 sectors */

    WR8(CZP->c.lo, (uint8_t)(sector >> 16));         /* _CL, _CH, _DL: the sector, high first */
    WR8(CZP->c.hi, (uint8_t)(sector >> 8));
    WR8(CZP->d.lo, (uint8_t)sector);
    WR8(CZP->a.lo, 16);                              /* _AL: 16 sectors */
    WR8(CZP->b.lo, 0x00);                            /* _BX: video memory word $2000 */
    WR8(CZP->b.hi, 0x20);
    WR8(CZP->d.hi, 0xFF);                            /* _DH $FF: sectors to video memory */
    while (cd_read_result(vec_cd_read(cpu.a, cpu.x)) != 0)
        ;                                            /* tried again until the drive read it */
    sector += 16;                                    /* then its data, 4 sectors, to the banks at $8000 */
    WR8(CZP->c.lo, (uint8_t)(sector >> 16));
    WR8(CZP->c.hi, (uint8_t)(sector >> 8));
    WR8(CZP->d.lo, (uint8_t)sector);
    WR8(CZP->a.lo, 4);
    WR8(CZP->b.lo, 0x00);
    WR8(CZP->b.hi, 0x80);
    WR8(CZP->d.hi, 0x01);                            /* _DH 1: sectors to memory at _BX */
    while (cd_read_result(vec_cd_read(cpu.a, cpu.x)) != 0)
        ;
}
```

```c
/* after: reading data */
#include <stdint.h>
#include <stdio.h>

#include "npce/npce.h"

uint8_t stage_data[4 * 2048];           /* what the read put at $8000: the game's own array now */
npce_tiles stage_tiles;
static uint8_t tile_bytes[16 * 2048];

/* the two runs of sectors are files the game's build cut from the disc */
int stage_load(unsigned stage)
{
    char path[64];
    npce_asset a;
    uint32_t n;

    snprintf(path, sizeof path, "stage%u/tiles.bin", stage);
    a = npce_asset_open(path);
    if (a.id == 0)
        return -1;
    n = npce_asset_read(a, tile_bytes, sizeof tile_bytes);
    npce_asset_close(a);
    if (stage_tiles.id == 0)
        stage_tiles = npce_tiles_create(8, 2048, 1);
    /* video memory word $2000 is tile $2000 / 16 = 512: a tile is 16 words */
    npce_tiles_write(stage_tiles, 0x2000 / 16, tile_bytes, n / 32, NPCE_TILES_PLANAR);

    snprintf(path, sizeof path, "stage%u/data.bin", stage);
    a = npce_asset_open(path);
    if (a.id == 0)
        return -1;
    npce_asset_read(a, stage_data, sizeof stage_data);
    npce_asset_close(a);
    return 0;
}
```

The read cannot fail part-way and takes no drive time, so the retry loops go. A game that showed a loading screen
while the drive read may keep it for its own reasons; the engine needs none.

### 4.2 CD audio

Each track the game played is a sound file (WAV or FLAC, `api.md` 6.6), ripped by the game's build. A place on the disc
becomes a sample frame of the file: a disc time of minutes, seconds and frames (75 a second) from the track's start is
`(m * 60 + s) * 44100 + f * 588` frames into a file ripped at the disc's 44,100 Hz. One track plays at a time, as the
drive played one.

```c
/* before: CD audio */
void music_play(uint8_t track, uint8_t mode)
{
    WR8(CZP->a.lo, track);                           /* _AL: the start's track */
    WR8(CZP->b.hi, 0x80);                            /* _BH: the start is a track number */
    WR8(CZP->c.lo, (uint8_t)(track + 1));            /* _CL: the end, the next track's start */
    WR8(CZP->d.hi, mode);                            /* _DH: the end's mode, repeat or play once */
    (void)cd_play_result(vec_cd_play(cpu.a, cpu.x));
}

void music_wait_end(void)
{
    WR8(CZP->b.lo, 0x00);                            /* _BX: where cd_subq puts its ten bytes */
    WR8(CZP->b.hi, 0x30);
    do {
        (void)vec_cd_subq(cpu.a, cpu.x);
        (void)vec_ex_vsync();
    } while (RD8(game->subq[0]) == 0);               /* the drive's status byte: playing */
}

void music_fade(void)
{
    (void)vec_cd_fade(fade_kind);                    /* the fade's kind, to the fade port */
}
```

```c
/* after: CD audio */
#include <stdint.h>

#include "npce/npce.h"

enum { FIRST_TRACK = 2, TRACKS = 8 };
static npce_track tracks[TRACKS];

/* in init: the game's tracks 2 to 9, as files its build ripped */
void music_open(void)
{
    static const char *const names[TRACKS] = {
        "music/02.flac", "music/03.flac", "music/04.flac", "music/05.flac",
        "music/06.flac", "music/07.flac", "music/08.flac", "music/09.flac",
    };
    for (int i = 0; i < TRACKS; i++)
        tracks[i] = npce_track_open(names[i]);
}

/* cd_play from a track's start to its end: once, or repeating from loop_from (a frame of the file) */
void music_play(unsigned track, int repeat, uint64_t loop_from)
{
    npce_track_play(tracks[track - FIRST_TRACK], 0, repeat, loop_from);
}

/* cd_search and then cd_play from a disc time inside the track: the time as a frame of the file */
void music_play_from(unsigned track, unsigned m, unsigned s, unsigned f)
{
    uint64_t from = (uint64_t)(m * 60 + s) * 44100 + (uint64_t)f * 588;
    npce_track_play(tracks[track - FIRST_TRACK], from, 0, 0);
}

void music_pause(int on) { npce_track_pause(on); }                 /* cd_pause, and the play going on */
void music_fade(void) { npce_track_fade(0, 6000); }               /* cd_fade: Hudson's long fade, 6.0 s (A-7) */

/* the drive's end of play, which a game polled with cd_subq or took from an interrupt: read in update */
int music_ended(void)
{
    return npce_track_read().ended;
}

/* cd_subq's place, as seconds into the file */
double music_seconds(void)
{
    npce_track_state s = npce_track_read();
    return s.rate ? (double)s.frame / s.rate : 0.0;
}
```

The `_DH` end modes were passed to the drive; the record names no meaning for their values beyond mode 2's interrupt.
The game's own code says which of its plays repeat, and that is `loop`. A play that ended at a place inside a track is
best ripped as a file that ends there.

### 4.3 ADPCM

ADPCM memory becomes samples: the bytes a game moved into it, from the disc or from memory, are loaded with
`npce_sample_load` as `NPCE_SAMPLE_ADPCM` (two 4-bit codes a byte, the high first, decoded by the chip's rule, `api.md`
6.4). An ADPCM address becomes a place in a sample, counted in codes, two a byte. Voices play from the music code on the
audio thread, so the game thread sends its music code a message to play, as a game on the console set up a play the
unit then ran on its own.

```c
/* before: ADPCM */
void voices_load(void)
{
    WR8(CZP->a.lo, 32);                              /* _AL: 32 sectors */
    WR8(CZP->b.lo, 0x00);                            /* _BX: ADPCM address 0 */
    WR8(CZP->b.hi, 0x00);
    WR8(CZP->c.lo, 0x00);                            /* _CL, _CH, _DL: the first sector */
    WR8(CZP->c.hi, 0x12);
    WR8(CZP->d.lo, 0x40);
    WR8(CZP->d.hi, 0x00);                            /* _DH 0: set the address */
    (void)ad_trans_result(vec_ad_trans(cpu.a, cpu.x));
}

void voice_say(uint16_t address, uint16_t bytes)
{
    while (vec_ad_stat().playing)                    /* wait for the last to end */
        (void)vec_ex_vsync();
    WR8(CZP->b.lo, (uint8_t)address);                /* _BX: from */
    WR8(CZP->b.hi, (uint8_t)(address >> 8));
    WR8(CZP->a.lo, (uint8_t)bytes);                  /* _AX: how many bytes */
    WR8(CZP->a.hi, (uint8_t)(bytes >> 8));
    WR8(CZP->d.lo, 0x00);                            /* _DL: play once */
    WR8(CZP->d.hi, 0x0E);                            /* _DH: the rate */
    (void)vec_ad_play();
}
```

```c
/* after: ADPCM */
#include <stdint.h>

#include "npce/npce.h"

#define UPDATE_HZ 60                    /* the game's npce_game.update_hz */

enum { VOICE = 0, ADPCM_PLAY = 1, ADPCM_STOP = 2 };
typedef struct { uint8_t kind, repeat; uint32_t rate_mhz, start, length; } adpcm_message;

static npce_sample voices;              /* what the game put in ADPCM memory, from address 0 */
static uint8_t voice_bytes[32 * 2048];
static uint64_t voice_ends;             /* the update by which the last play has ended, by the game's own count */

/* ad_trans: the 32 sectors are a file of the game's package (game thread) */
int voices_load(void)
{
    npce_asset a = npce_asset_open("sound/voices.adpcm");
    uint32_t n;

    if (a.id == 0)
        return -1;
    n = npce_asset_read(a, voice_bytes, sizeof voice_bytes);
    npce_asset_close(a);
    voices = npce_sample_load(voice_bytes, n, NPCE_SAMPLE_ADPCM);
    return voices.id ? 0 : -1;
}

/* ad_stat's playing, on the game thread: the game's own count, the same on every run */
int voice_playing(void)
{
    return npce_updates() < voice_ends;
}

/* ad_play: _BX the address, _AX the bytes, _DH the rate, _DL bit 7 the repeat (game thread). The rate is given in
   thousandths of a hertz, so the count below and what is heard agree exactly */
void voice_say(uint16_t address, uint16_t bytes, uint8_t rate, int repeat)
{
    uint32_t rate_mhz = NPCE_ADPCM_BASE_MHZ / (16u - (rate & 15u));   /* the engine's own base (api.md 6.4) */
    adpcm_message m = { ADPCM_PLAY, (uint8_t)repeat, rate_mhz, address * 2u, bytes * 2u };
    uint64_t codes = bytes * 2ull;

    npce_music_send(&m, sizeof m);
    /* codes x 1,000 / rate_mhz seconds, in whole updates rounded up; a repeat never ends */
    voice_ends = repeat ? UINT64_MAX : npce_updates() + (codes * 1000u * UPDATE_HZ + rate_mhz - 1) / rate_mhz;
}

void voice_stop(void)
{
    adpcm_message m = { ADPCM_STOP, 0, 0, 0, 0 };
    npce_music_send(&m, sizeof m);
    voice_ends = 0;
}

/* the music code (audio thread): each message as it comes */
void adpcm_message_take(const adpcm_message *m)
{
    if (m->kind == ADPCM_PLAY) {
        npce_voice v = { 0 };
        v.sample = voices;
        v.start = m->start;
        v.length = m->length;
        v.rate_mhz = m->rate_mhz;
        v.end = m->repeat ? NPCE_END_LOOP : NPCE_END_STOP;
        npce_voice_play(VOICE, &v);
    } else if (m->kind == ADPCM_STOP) {
        npce_voice_stop(VOICE);
    }
}
```

A play replaces the voice's last. **Waiting for a play to end** (`ad_stat` in a loop with `ex_vsync`) becomes the game's
own count: a play of `length` codes at `rate_mhz` lasts length x 1,000 / `rate_mhz` seconds, so the game works out, when
it asks for the play, the update by which it has ended, and its `update` goes on once `voice_playing()` is 0. The voice
itself is the audio thread's, and the game thread has no read of it (section 6): when the music code takes a message is
a matter of the threads' timing, so a read of the voice would differ from run to run, where the count is the same on
every run. The sound starts when the music code takes the message, a few milliseconds after the update that sent it,
so it may still be heard for that long after the count says it has ended. The rate is given as `rate_mhz` from the base
rate the engine plays `adpcm_rate` by, `NPCE_ADPCM_BASE_MHZ` in `npce.h` (1.2), so the count and the sound agree exactly,
and go on agreeing if the base, which is OPEN (A-3), is settled at another value: a game never copies the number. In the
music code, `npce_voice_read(VOICE)` is the voice as it plays, for music code that keeps its own queue of plays and starts
the next when `playing` is 0. `ad_cplay`'s long play from the disc is one sample of the whole run, loaded whole.
`npce_sound_limits_set` with `sample_bytes` 65,536 holds the game's ADPCM to the console's memory, if it wants that; it
counts ADPCM samples alone, so the game's other samples (16-bit, or a PSG voice's steps) are not held to it.

### 4.4 Backup memory

A save is a native file by name (`api.md` 8, decision C): no format, no header, no checksum, no password. A write is
whole or not made. The console's 2 KB is a limit the game may set; a write past it is refused, as a full backup memory
refused a file.

```c
/* before: backup memory */
static const uint8_t save_name[12] = "GAME SAVE 01";

uint8_t save_game(void)
{
    WR8(CZP->a.lo, (uint8_t)SAVE_NAME_ADDR);         /* _AX: the file's name */
    WR8(CZP->a.hi, (uint8_t)(SAVE_NAME_ADDR >> 8));
    WR8(CZP->b.lo, (uint8_t)RECORD_ADDR);            /* _BX: the record */
    WR8(CZP->b.hi, (uint8_t)(RECORD_ADDR >> 8));
    WR8(CZP->c.lo, sizeof(save_record));             /* _CX: its bytes */
    WR8(CZP->c.hi, 0);
    WR8(CZP->d.lo, 0);                               /* _DX: from the file's start */
    WR8(CZP->d.hi, 0);
    return bm_write_result(vec_bm_write(cpu.a));     /* 0 written, 1 no room, $FF not formatted */
}

uint8_t load_game(void)
{
    /* the same arguments */
    return bm_read_result(vec_bm_read(cpu.a));       /* 0 read, 1 none, 2 a bad checksum */
}
```

```c
/* after: backup memory */
#include <stdint.h>
#include <string.h>

#include "npce/npce.h"

typedef struct { uint8_t stage, lives; uint16_t score; uint8_t flags[16]; } save_record;

/* in init, for a game that wants the console's room: its saves together kept to 2 KB */
void saves_init(void)
{
    npce_save_limit_set(2048);
}

/* bm_write: 0 taken, -1 refused (the limit) */
int save_game(const save_record *r)
{
    return npce_save_write("game-save-01", r, sizeof *r);
}

/* bm_read: 0 read; -1 none (or not whole), the record cleared as a new game's */
int load_game(save_record *r)
{
    if (npce_save_read("game-save-01", r, sizeof *r) != (int)sizeof *r) {
        memset(r, 0, sizeof *r);
        return -1;
    }
    return 0;
}

/* bm_delete */
void erase_game(void)
{
    npce_save_delete("game-save-01");
}

/* bm_free: the bytes a new save may hold under the limit */
uint32_t save_room(void)
{
    return npce_save_space();
}

/* bm_files, for a load screen: the saves' names, in the order of their bytes; returns how many were given */
uint32_t save_names(char names[][128], uint32_t max)
{
    uint32_t i, n = npce_save_list(0, NULL, 0, NULL);

    for (i = 0; i < n && i < max; i++)
        npce_save_list(i, names[i], 128, NULL);
    return i;
}
```

The card's file name becomes the save's name. A game that read or wrote part of a file at an offset keeps the whole
record in its own memory and writes it whole. "Not formatted" and "bad checksum" have no equivalent and their branches
go. The room left (`bm_free`) and the list of saves (`bm_files`) answer for the saves as they will be once every write
and delete the game has asked for is done, a write still being made counted as made (`api.md` 8), so a load screen
shows the save just written, and the same at the same update on every run. A save written again may hold the room left
and its own size. The card's file number was a place in its directory; a save is found by its name.

### 4.5 The pad

The engine gives `update` every device as it is (`api.md` 7) and maps nothing. The game makes the console's pad byte
from them, so the rest of its code reads what it read before. The card's byte, from `ex_joysns`'s two reads: bit 0 I,
1 II, 2 select, 3 run, 4 up, 5 right, 6 down, 7 left (`hardware-rules.md` I-1), held and newly pressed for each of five
pads.

```c
/* before: the pad */
void player_input(void)
{
    uint8_t held = RD8(CRAM->pad_now[0]);            /* what ex_joysns left at the vertical blank, pad 1 */
    uint8_t pressed = RD8(CRAM->pad_pressed[0]);

    if (pressed & 0x01)                              /* I */
        player_jump();
    if (held & 0x80)                                 /* left */
        player_walk(-1);
}
```

```c
/* after: the pad */
#include <stdint.h>

#include "npce/npce.h"

enum { PAD_I = 0x01, PAD_II = 0x02, PAD_SELECT = 0x04, PAD_RUN = 0x08,
       PAD_UP = 0x10, PAD_RIGHT = 0x20, PAD_DOWN = 0x40, PAD_LEFT = 0x80, PADS = 5 };
uint8_t pad_now[PADS], pad_pressed[PADS];

/* the game's own controls: a controller's buttons, and the keyboard for the first pad */
static uint8_t pad_of(const npce_input *in, unsigned c)
{
    uint16_t b = in->controller[c].on ? in->controller[c].buttons : 0;
    uint8_t p = 0;

    if (b & NPCE_CTL_EAST) p |= PAD_I;
    if (b & NPCE_CTL_SOUTH) p |= PAD_II;
    if (b & NPCE_CTL_BACK) p |= PAD_SELECT;
    if (b & NPCE_CTL_MENU) p |= PAD_RUN;
    if (b & NPCE_CTL_UP) p |= PAD_UP;
    if (b & NPCE_CTL_RIGHT) p |= PAD_RIGHT;
    if (b & NPCE_CTL_DOWN) p |= PAD_DOWN;
    if (b & NPCE_CTL_LEFT) p |= PAD_LEFT;
    if (c == 0) {
        if (NPCE_KEY_HELD(in, 0x58)) p |= PAD_I;          /* X */
        if (NPCE_KEY_HELD(in, 0x5A)) p |= PAD_II;         /* Z */
        if (NPCE_KEY_HELD(in, 0x10)) p |= PAD_SELECT;     /* Shift */
        if (NPCE_KEY_HELD(in, 0x0D)) p |= PAD_RUN;        /* Return */
        if (NPCE_KEY_HELD(in, 0x26)) p |= PAD_UP;
        if (NPCE_KEY_HELD(in, 0x27)) p |= PAD_RIGHT;
        if (NPCE_KEY_HELD(in, 0x28)) p |= PAD_DOWN;
        if (NPCE_KEY_HELD(in, 0x25)) p |= PAD_LEFT;
    }
    return p;
}

/* first in update: what ex_joysns did at each vertical blank */
void pad_read(const npce_input *in)
{
    for (unsigned c = 0; c < PADS; c++) {
        uint8_t now = pad_of(in, c);
        pad_pressed[c] = (uint8_t)(now & ~pad_now[c]);
        pad_now[c] = now;
    }
}

/* the card's soft reset, kept by a game that wants it: select newly pressed while run is held */
int pad_soft_reset(unsigned c)
{
    return pad_pressed[c] == PAD_SELECT && pad_now[c] == (PAD_SELECT | PAD_RUN);
}
```

Which key or button is I and which II is the game's to decide; a game that offers rebinding keeps its choices in a
save. The six-button pad, the multitap and the mouse are made the same way from a controller's other buttons, more
controllers and the pointer (`api.md` 7).

### 4.6 Video set-up

The card's video calls set registers. The game now gives the screen, its layer and its sprites as objects in `draw`
(`api.md` 3), and writes its tiles and maps when they change. Video memory's layout becomes which object each part
was: a word address in the map's range is a map entry, one in a tile range is a tile (word address / 16), one in the
sprite cells' range a cell (word address / 64).

```c
/* before: video set-up */
void video_setup(void)
{
    (void)vec_ex_scrmod(0, 32, 28);                  /* 256 pixels: 32 columns of tiles, 28 rows */
    (void)vec_ex_scrsiz(1);                          /* the map 64 x 32 */
    WR8(CRAM->color_command, 1);                     /* the colours, at the next vertical blank */
    (void)vec_ex_setwrt(0x00, 0x10);                 /* write from video memory word $1000 */
    for (unsigned i = 0; i < 16 * 256; i++) {
        st1((uint8_t)font_tiles[i]);                 /* low byte, then high */
        st2((uint8_t)(font_tiles[i] >> 8));
    }
    (void)vec_ex_satclr();
    for (unsigned i = 0; i < actors; i++) {
        write_sprite_ram(&actor[i]);                 /* y, x, pattern, attributes at the card's sprite */
        (void)vec_ex_sprput(0);
    }
    vec_ex_dspon();
}
```

```c
/* after: video set-up */
#include <stdint.h>

#include "npce/npce.h"

enum { MAP_W = 64, MAP_H = 32, SPRITES = 64 };
npce_tiles bg_tiles, sprite_cells;
npce_map bg_map;
uint16_t bg_colours[256], sprite_colours[256];
static npce_sprite sprites[SPRITES];
static uint32_t sprite_count;
int32_t scroll_x, scroll_y;
uint8_t layer_on = 1, sprites_on = 1;

/* in init */
void video_init(void)
{
    bg_tiles = npce_tiles_create(8, 2048, 1);         /* every tile of video memory's 64 KB */
    sprite_cells = npce_tiles_create(16, 512, 1);
    bg_map = npce_map_create(MAP_W, MAP_H);            /* ex_scrsiz 1 */
}

/* ex_setwrt and the words the data port took: the map at word 0, tiles from word $1000 */
void vram_write(uint16_t address, const uint16_t *words, uint32_t count)
{
    if (address < MAP_W * MAP_H) {
        for (uint32_t i = 0; i < count; i++) {
            uint32_t at = address + i;
            npce_map_write_pce(bg_map, at % MAP_W, at / MAP_W, 1, 1, &words[i]);
        }
    } else {
        npce_tiles_write(bg_tiles, address / 16u, words, count / 16, NPCE_TILES_PLANAR);
    }
}

/* ex_satclr, and ex_sprput for each sprite: the list for the next picture; x and y as the console's table had them */
void sprites_clear(void)
{
    sprite_count = 0;
}

void sprite_put(int32_t x, int32_t y, uint16_t cell, uint16_t width, uint16_t height, uint8_t palette, uint8_t front)
{
    npce_sprite *s;

    if (sprite_count == SPRITES)                      /* as the card's: 64 at most */
        return;
    s = &sprites[sprite_count++];
    *s = (npce_sprite){ 0 };
    s->x = x - 32;                                    /* the console's (32, 64) is the picture's top left (V-11) */
    s->y = y - 64;
    s->width = width;
    s->height = height;
    s->tiles = sprite_cells;
    s->cell = cell;
    s->palette = palette;
    s->in_front = front;
}

/* in draw: ex_scrmod's screen, ex_colorcmd's colours, the layer and the sprites, ex_dspon's switches */
void video_draw(void)
{
    npce_screen screen = { 0 };
    npce_layer layer = { 0 };

    screen.width = 32 * 8;
    screen.height = 28 * 8;
    screen.pixel_width = NPCE_PIXEL_256;              /* ex_scrmod's A bit 0 clear: the slower dot clock */
    npce_screen_set(&screen);
    npce_palette_write(0, 256, bg_colours);
    npce_palette_write(256, 256, sprite_colours);
    layer.enabled = layer_on;
    layer.tiles = bg_tiles;
    layer.map = bg_map;
    layer.scroll_x = scroll_x;
    layer.scroll_y = scroll_y;
    npce_layer_set(0, &layer);
    npce_sprites_set(0, sprites, sprite_count);
    npce_sprites_show(0, sprites_on);
}
```

A palette or a map written whole each picture costs little; a game may also write only what changed. A screen with the
faster clock (`ex_scrmod` A bit 0 set) is `NPCE_PIXEL_341`, its width the columns x 8.

### 4.7 The PSG player

The card's player is the module `npce_songs` (`npce/songs.h`; section 8.1). It plays the same songs step
for step on the engine's PSG voices, from the game's music code on the audio thread. What the game supplies: its song
data as bytes with the addresses its pointers had, the four tables' places, and every instrument its songs select, the
waves and envelopes that were the card's included (section 5). The game thread loads them and tells the music code they
are ready; the music code sets the player up, takes the game's commands and ticks it.

```c
/* before: the PSG player */
void sound_start(void)
{
    WR8(CZP->d.hi, 2);                               /* _DH 2: psg_init */
    WR8(CZP->a.lo, 2);                               /* both tracks */
    (void)psg_bios(cpu.x, cpu.y);
    WR8(CZP->d.hi, 3);                               /* psg_bank: the song data's banks */
    WR8(CZP->a.lo, 0x84);
    WR8(CZP->a.hi, 0x85);
    (void)psg_bios(cpu.x, cpu.y);
    WR8(CZP->d.hi, 4);                               /* psg_track: the song list at $8000 */
    WR8(CZP->a.lo, 0x00);
    WR8(CZP->a.hi, 0x80);
    (void)psg_bios(cpu.x, cpu.y);
    WR8(CZP->d.hi, 0);                               /* psg_on: stepped by the timer */
    WR8(CZP->a.lo, 0);
    (void)psg_bios(cpu.x, cpu.y);
}

void sound_play(uint8_t song)
{
    WR8(CZP->d.hi, 11);                              /* psg_play */
    WR8(CZP->a.lo, song);
    (void)psg_bios(cpu.x, cpu.y);
}
```

```c
/* after: the PSG player */
#include <stdint.h>

#include "npce/npce.h"
#include "npce/songs.h"

enum { MUSIC_HZ = 1000, WAVES = 64, ENVELOPES = 32 };
enum { SONGS_READY = 1, SONGS_PLAY = 2, SONGS_STOP = 3 };
typedef struct { uint8_t kind, song, wave; } songs_message;

static uint8_t song_bytes[0x4000];        /* the banks psg_bank named, as their pointers saw them from $8000 */
static uint8_t waves[WAVES][32];          /* every wave the songs select, by number */
static uint8_t envelopes[ENVELOPES][64];  /* every envelope, as Hudson's lists had them */
static uint32_t envelope_size[ENVELOPES];

static uint32_t read_all(const char *path, void *to, uint32_t size)
{
    npce_asset a = npce_asset_open(path);
    uint32_t n;

    if (a.id == 0)
        return 0;
    n = npce_asset_read(a, to, size);
    npce_asset_close(a);
    return n;
}

/* game thread, in init: the songs and instruments from the game's package, then a word to the music code */
void sound_load(void)
{
    songs_message m = { SONGS_READY, 0, 0 };

    read_all("sound/songs.bin", song_bytes, sizeof song_bytes);
    read_all("sound/waves.bin", waves, sizeof waves);
    for (uint32_t i = 0; i < ENVELOPES; i++) {
        char path[32] = "sound/envelope-00.bin";
        path[15] = (char)('0' + i / 10);
        path[16] = (char)('0' + i % 10);
        envelope_size[i] = read_all(path, envelopes[i], sizeof envelopes[i]);
    }
    npce_music_send(&m, sizeof m);
}

/* game thread: psg_play */
void sound_play(uint8_t song)
{
    songs_message m = { SONGS_PLAY, song, 0 };
    npce_music_send(&m, sizeof m);
}

/* the music code, MUSIC_HZ times a second on the audio thread */
static void music_tick(void)
{
    songs_message m;

    while (npce_music_receive(&m, sizeof m) == sizeof m) {
        if (m.kind == SONGS_READY) {
            static const npce_songs_region region = { 0x8000, sizeof song_bytes, song_bytes };
            static const npce_songs_tables tables = { 0x8000, 0x8200, 0x8300, 0x8400 };
            for (uint32_t i = 0; i < WAVES; i++)
                npce_songs_wave((uint8_t)i, waves[i]);
            for (uint32_t i = 0; i < ENVELOPES; i++)
                if (envelope_size[i])
                    npce_songs_envelope((uint8_t)i, envelopes[i], envelope_size[i]);
            npce_songs_data(&region, 1);
            npce_songs_reset(2, 0, 38);               /* both tracks; the divider and tempo psg_init's mode had */
            npce_songs_set_tables(&tables);
            npce_songs_on(0);                         /* stepped by its own timing, as psg_on with the timer */
        } else if (m.kind == SONGS_PLAY) {
            npce_songs_play(m.song, m.wave);
        } else if (m.kind == SONGS_STOP) {
            npce_songs_stop_all();
        }
    }
    npce_songs_tick(MUSIC_HZ);
}

/* the game's npce_game.music */
const npce_music game_music = { .hz = MUSIC_HZ, .tick = music_tick, .queue_bytes = 1024 };
```

A game whose player was stepped by the vertical blank (`psg_on` with `_AL` 1) calls `npce_songs_on(1)` and
`npce_songs_step()` once a picture instead, by a message from `update`. The playing mask (`psg_mstat`, `psg_sstat`) is
read in the music code; the game thread has no read of it (section 6). A game whose logic waited for a song to end
counts the song's length in updates itself, as it does an ADPCM play's (section 4.3): the song is the game's own data,
and its length in the player's steps is what the game's build measures once, by playing it (a song that loops never
ends).

### 4.8 Text

`ex_getfnt` gave a glyph by Shift-JIS code from the card's font. Now the game supplies a font (section 5) in the module's
plain form (`npce/font.h`): glyphs of up to 16 x 16, two bytes a row, and a table from each code to its glyph. The
glyph comes back in the same 32 bytes, and `npce_font_tiles` does what a game did with them by hand: four 8 x 8 tiles.

```c
/* before: text */
void text_put(uint16_t vram, const uint16_t *codes, unsigned n)
{
    for (unsigned i = 0; i < n; i++) {
        WR8(CZP->a.lo, (uint8_t)codes[i]);           /* _AX: the Shift-JIS code */
        WR8(CZP->a.hi, (uint8_t)(codes[i] >> 8));
        WR8(CZP->b.lo, (uint8_t)GLYPH_ADDR);         /* _BX: 32 bytes for the glyph */
        WR8(CZP->b.hi, (uint8_t)(GLYPH_ADDR >> 8));
        WR8(CZP->d.hi, 0);                           /* _DH 0: 16 x 16 */
        if (vec_ex_getfnt().a != 0)                  /* A 1: no glyph */
            continue;
        glyph_to_tiles(vram + i * 64);               /* the game's own planar copy into video memory */
    }
}
```

```c
/* after: text */
#include <stdint.h>

#include "npce/npce.h"
#include "npce/font.h"

enum { GLYPHS = 4096 };
static uint8_t glyph_bits[GLYPHS * 32];
static uint16_t glyph_codes[GLYPHS];
static uint32_t glyph_of[GLYPHS];
npce_font font16;

/* the game's own font, from its package: a count (two bytes, low first), the codes rising, then 32 bytes a glyph */
int font_load(void)
{
    npce_asset a = npce_asset_open("font/16.bin");
    uint8_t count_bytes[2];
    uint32_t count;

    if (a.id == 0)
        return -1;
    npce_asset_read(a, count_bytes, 2);
    count = (uint32_t)(count_bytes[0] | count_bytes[1] << 8);
    if (count > GLYPHS)
        count = GLYPHS;
    for (uint32_t i = 0; i < count; i++) {
        uint8_t code[2];
        npce_asset_read(a, code, 2);
        glyph_codes[i] = (uint16_t)(code[0] | code[1] << 8);
        glyph_of[i] = i;
    }
    npce_asset_read(a, glyph_bits, count * 32);
    npce_asset_close(a);
    font16 = (npce_font){ 16, 16, count, glyph_bits, count, glyph_codes, glyph_of };
    return 0;
}

/* ex_getfnt, then the copy into video memory: each character four tiles from `first`, shown at (x, y) of the map */
void text_put(npce_tiles tiles, npce_map map, uint32_t first, uint32_t x, uint32_t y, const uint16_t *codes, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        uint8_t glyph[32];
        uint32_t t = first + 4 * i;
        npce_map_entry top[2], bottom[2];

        if (!npce_font_glyph(&font16, codes[i], glyph))   /* the card's A 1 */
            continue;
        npce_font_tiles(tiles, t, glyph, 15, 0);
        top[0] = (npce_map_entry){ (uint16_t)t, 1 };
        top[1] = (npce_map_entry){ (uint16_t)(t + 1), 1 };
        bottom[0] = (npce_map_entry){ (uint16_t)(t + 2), 1 };
        bottom[1] = (npce_map_entry){ (uint16_t)(t + 3), 1 };
        npce_map_write(map, x + 2 * i, y, 2, 1, top);
        npce_map_write(map, x + 2 * i, y + 1, 2, 1, bottom);
    }
}
```

A 12 x 12 font is a second `npce_font` with `width` and `height` 12, where the card's `_DH` bit 0 chose it.

### 4.9 The canvas

The card's drawing routines drew into a bitmap in video memory. The module `npce_canvas` draws the same dots into a
bitmap of its own (`npce/canvas.h`), which the game writes into a tile set and shows through a map, as the card's
bitmap was itself tiles in video memory. Each call takes the canvas, and a dot is (x, y) where the card took `_AL` the
row and `_AH` the column.

```c
/* before: the canvas */
void picture_draw(void)
{
    WR8(CZP->a.lo, 0x00); WR8(CZP->a.hi, 0x10);      /* _AX: the bitmap at word $1000 */
    WR8(CZP->b.lo, 0x00); WR8(CZP->b.hi, 0x3E);      /* _BX: the fill's stack */
    WR8(CZP->d.hi, 0); (void)vec_grp_bios();         /* grp_set_base */
    WR8(CZP->d.hi, 4); (void)vec_grp_bios();         /* grp_clear */
    WR8(CZP->a.lo, 8); WR8(CZP->a.hi, 8);            /* _AL row, _AH column */
    WR8(CZP->b.lo, 119); WR8(CZP->b.hi, 247);
    WR8(CZP->d.lo, 15);                              /* _DL: the colour */
    WR8(CZP->d.hi, 8); (void)vec_grp_bios();         /* grp_box */
    WR8(CZP->a.lo, 20); WR8(CZP->a.hi, 200);
    WR8(CZP->d.lo, 3);
    WR8(CZP->d.hi, 10); (void)vec_grp_bios();        /* grp_paint */
}
```

```c
/* after: the canvas */
#include <stdint.h>

#include "npce/npce.h"
#include "npce/canvas.h"
#include "npce/font.h"

static npce_canvas canvas;              /* zeroed, as canvas.h asks */
static npce_tiles canvas_tiles;
static npce_map canvas_map;

/* in init: the tiles and map that show it (grp_set_base's place, and grp_map_fill) */
void picture_init(void)
{
    canvas_tiles = npce_tiles_create(8, 1024, 1);
    canvas_map = npce_map_create(32, 32);
    npce_canvas_map(&canvas, canvas_map, 0, 0, 32, 32, 0, 0, 2, 0);
}

/* grp_clear, grp_box, grp_paint: (x, y) where the card took the row in _AL and the column in _AH */
void picture_draw(void)
{
    npce_canvas_clear(&canvas);
    npce_canvas_box(&canvas, 8, 8, 247, 119, 15);
    npce_canvas_paint(&canvas, 200, 20, 3);
}

/* grp_char with a glyph from the game's font (ex_getfnt's part) */
void picture_text(const npce_font *font, uint8_t x, uint8_t y, uint16_t code)
{
    uint8_t glyph[32];

    if (npce_font_glyph(font, code, glyph))
        npce_canvas_char(&canvas, x, y, glyph, 0, 15, 0, NPCE_CANVAS_NO_PAPER);
}

/* in draw: the changed tiles, and the layer that shows them */
void picture_show(void)
{
    npce_layer layer = { 0 };

    npce_canvas_write(&canvas, canvas_tiles, 0);
    layer.enabled = 1;
    layer.tiles = canvas_tiles;
    layer.map = canvas_map;
    npce_layer_set(0, &layer);
}
```

What the card's routines did that a careful reader would not expect is kept, so a game's pictures come out the same:
`canvas.h` says it at each call.

### 4.10 Math

The math entries become a line of C each. The card's sine and arctangent were tables in its ROM; the tables below give
the same values, and are arithmetic: the sine is `round(256 sin d)` for 0 to 86 degrees, the arctangent
`round(atan(x / 64))` in degrees for x 0 to 64 (both checked against the card's own tables, section 7). The square root
is the whole root, rounded down. A divisor of 0 gave what the card's rounds made of it, kept here.

```c
/* before: math */
int16_t speed_x(uint8_t angle, uint8_t speed)
{
    MathRegs r = { 0 };

    r.a = angle;
    r = ma_cos(r);                                   /* A: the cosine in 256ths, C set past its range */
    WR8(CZP->a.lo, r.a);
    WR8(CZP->b.lo, speed);
    (void)vec_ma_mul8u(cpu.a, cpu.p);                /* _CX: the product */
    return (int16_t)(RD8(CZP->c.lo) | RD8(CZP->c.hi) << 8) >> 8;
}
```

```c
/* after: math */
#include <stdint.h>

/* ma_mul8u, ma_mul8s, ma_mul16u, ma_mul16s: the product */
uint16_t mul8u(uint8_t a, uint8_t b) { return (uint16_t)(a * b); }
int16_t mul8s(int8_t a, int8_t b) { return (int16_t)(a * b); }
uint32_t mul16u(uint16_t a, uint16_t b) { return (uint32_t)a * b; }
int32_t mul16s(int16_t a, int16_t b) { return (int32_t)a * b; }

/* ma_div8u: a divisor of 0 gave a quotient of $FF and the dividend as the remainder */
void div8u(uint8_t a, uint8_t b, uint8_t *quotient, uint8_t *remainder)
{
    *quotient = b ? (uint8_t)(a / b) : 0xFF;
    *remainder = b ? (uint8_t)(a % b) : a;
}

/* ma_div16u: a divisor of 0 gave a quotient of 0 and left the remainder as it was */
void div16u(uint16_t a, uint16_t b, uint16_t *quotient, uint16_t *remainder)
{
    if (b == 0) {
        *quotient = 0;
        return;
    }
    *quotient = (uint16_t)(a / b);
    *remainder = (uint16_t)(a % b);
}

/* ma_div16s: toward zero, the remainder the dividend's sign; a divisor of 0 gave -1 (1 for a negative dividend)
   and the dividend as the remainder */
void div16s(int16_t a, int16_t b, int16_t *quotient, int16_t *remainder)
{
    if (b == 0) {
        *quotient = (int16_t)(a < 0 ? 1 : -1);
        *remainder = a;
        return;
    }
    *quotient = (int16_t)((int32_t)a / b);
    *remainder = (int16_t)((int32_t)a % b);
}

/* ma_sqrt: the whole square root, rounded down */
uint8_t sqrt16(uint16_t n)
{
    uint32_t root = 0;

    for (uint32_t bit = 128; bit; bit >>= 1)
        if ((root + bit) * (root + bit) <= n)
            root += bit;
    return (uint8_t)root;
}

/* ma_sin: 0 to 86 degrees in 256ths; -1 where the card set C (87 and up) */
static const uint8_t sine[87] = {
    0, 4, 9, 13, 18, 22, 27, 31, 36, 40, 44, 49, 53, 58, 62, 66, 71, 75, 79, 83, 88, 92, 96, 100, 104, 108, 112, 116,
    120, 124, 128, 132, 136, 139, 143, 147, 150, 154, 158, 161, 165, 168, 171, 175, 178, 181, 184, 187, 190, 193, 196,
    199, 202, 204, 207, 210, 212, 215, 217, 219, 222, 224, 226, 228, 230, 232, 234, 236, 237, 239, 241, 242, 243, 245,
    246, 247, 248, 249, 250, 251, 252, 253, 254, 254, 255, 255, 255,
};
int sin256(uint8_t degrees) { return degrees < 87 ? sine[degrees] : -1; }

/* ma_cos: the sine of 90 less the angle, as a byte; so 0 to 3 degrees, and past 90, came back with C set */
int cos256(uint8_t degrees) { return sin256((uint8_t)(90 - degrees)); }

/* ma_atni: the angle in degrees whose tangent is x 64ths, x 0 to 64 (past 64 the card read the bytes after its table) */
static const uint8_t arctangent[65] = {
    0, 1, 2, 3, 4, 4, 5, 6, 7, 8, 9, 10, 11, 11, 12, 13, 14, 15, 16, 17, 17, 18, 19, 20, 21, 21, 22, 23, 24, 24, 25,
    26, 27, 27, 28, 29, 29, 30, 31, 31, 32, 33, 33, 34, 35, 35, 36, 36, 37, 37, 38, 39, 39, 40, 40, 41, 41, 42, 42,
    43, 43, 44, 44, 45, 45,
};
int atan64(uint8_t x) { return x <= 64 ? arctangent[x] : -1; }

/* ex_binbcd and ex_bcdbin: -1 where the card set C and gave the byte back */
int bin_to_bcd(uint8_t v) { return v < 100 ? (v / 10) << 4 | v % 10 : -1; }
int bcd_to_bin(uint8_t v) { return (v >> 4) < 10 && (v & 15) < 10 ? (v >> 4) * 10 + (v & 15) : -1; }

/* ex_rnd: three bytes of state, low first; the card's vertical blank counted the low byte up each picture */
uint8_t random_state[3];

uint8_t random_byte(void)
{
    uint8_t in = (uint8_t)(((random_state[1] >> 6) ^ random_state[0]) & 1);
    uint8_t low = (uint8_t)(random_state[2] ^ random_state[0]);
    uint8_t middle = (uint8_t)(random_state[1] ^ random_state[0]);

    random_state[0] = (uint8_t)(low << 1 | in);
    random_state[1] = (uint8_t)(middle << 1 | low >> 7);
    return (uint8_t)(random_state[1] ^ random_state[0]);
}

void random_picture(void) { random_state[0]++; }     /* once an update, where the vertical blank came */
```

A game whose logic depends on `ex_rnd`'s sequence keeps both: `random_byte` where it called the entry, and
`random_picture` once an update, as the card's vertical blank counted it.

### 4.11 The boot and interrupts

On the console the card started, loaded the game's boot program and jumped to it; the game set its interrupt handlers
with `ex_setvec`, ran a main loop that waited with `ex_vsync`, and the card's vertical blank interrupt read the pads,
wrote the scroll and the colours, counted the frame and stepped the music player before calling the game's own handler.
Natively the engine owns the loop (`api.md` 1). The game gives it an `npce_game`: `init` once, `update` at a fixed rate
(the main loop's body, from one `ex_vsync` to the next, and the vertical blank handler's game logic), `draw` once a
picture (what the handler wrote to the video controller and the colour encoder), and its music code (the timer
handler's driver). A raster handler's writes become changes by line (`api.md` 3.6): the line is the raster compare's
value less 64 (V-23; which line a write reached is OPEN there, and the conversion says where it showed).

```c
/* before: the boot and interrupts */
void game_start(void)                                /* where cd_exec jumped */
{
    (void)vec_ex_setvec(4, 0x00, 0x40, cpu.p);       /* the vertical sync handler: game_vsync at $4000 */
    (void)vec_ex_setvec(5, 0x80, 0x40, cpu.p);       /* the horizontal sync handler: game_hsync at $4080 */
    (void)vec_ex_setrcr(64 + 160, 0);                /* the raster compare at the picture's line 160 */
    (void)vec_ex_rcron();
    for (;;) {
        game_frame();                                /* the game's work for a frame */
        (void)vec_ex_vsync();
    }
}

void game_vsync(void) { frames++; }                  /* after the card's own vertical blank work */

void game_hsync(void)                                /* line 160: the lower half scrolls on its own */
{
    WR8(CRAM->raster_scroll_x.lo, (uint8_t)scroll_bottom);
    WR8(CRAM->raster_scroll_x.hi, (uint8_t)(scroll_bottom >> 8));
}
```

```c
/* after: the boot and interrupts */
#include <stdint.h>

#include "npce/npce.h"

enum { SPLIT_LINE = 160, MUSIC_HZ = 120 };
static npce_tiles tiles;
static npce_map map;
static int32_t scroll_top, scroll_bottom;
static uint32_t frames;

static void init(void)                               /* the boot program's set-up */
{
    tiles = npce_tiles_create(8, 2048, 1);
    map = npce_map_create(64, 32);
}

static void update(const npce_input *in)             /* the main loop's body, and the vertical sync handler's logic */
{
    (void)in;
    frames++;
    scroll_top += 1;
    scroll_bottom += 2;
}

static void draw(float between)                      /* what the handlers wrote to the video controller */
{
    npce_layer layer = { 0 };

    (void)between;
    layer.enabled = 1;
    layer.tiles = tiles;
    layer.map = map;
    layer.scroll_x = scroll_top;
    npce_layer_set(0, &layer);
    npce_line(SPLIT_LINE, NPCE_LINE_SCROLL_X + 0, scroll_bottom);   /* the raster handler at compare 64 + 160 */
}

static void music_tick(void)                         /* the timer handler's driver: 6,991 / (n + 1) times a second */
{
}

int main(int argc, char **argv)
{
    static const npce_game game = {
        .title = "Example", .id = "example", .update_hz = 60, .init = init, .update = update, .draw = draw,
        .music = { .hz = MUSIC_HZ, .tick = music_tick, .queue_bytes = 256 },
    };
    return npce_run(&game, argc, argv);
}
```

Code that waited for a picture inside a longer piece of work (a fade written as a loop around `ex_vsync`) becomes
state carried from one `update` to the next. The soft reset (run and select) is the game's own code if it keeps it
(section 4.5). The card's start screen and backup memory manager are not part of a converted game.

## 5. What a game must bring

The card held data in its ROM that a game used as if it were its own. A converted game supplies it, as it supplies its
art and its sound files; no part of NativePCE holds or reads any of it.

- **A font**, for `ex_getfnt` and the canvas's characters: every glyph the game shows, at each size it used (16 x 16,
  12 x 12), in `npce/font.h`'s form, with a table from each code the game uses to its glyph. Where the codes are
  Shift-JIS as the card's were, the table can be made by the card's own rules (section 8.2, and the record's
  `font.c`).
- **The instruments its songs select**, for `npce_songs`: every wave (32 steps of 0-31) and every volume envelope
  (Hudson's list bytes) by number, the card's built-in waves 0-44 and envelopes 0-15 included where its songs use them.
  A wave or envelope a song selects and the game did not give is silent and counted (`npce_songs_read().missing`), never
  replaced (section 8.1).
- **The reset's divider and tempo** for a song player converted from `psg_init`'s modes 3 to 5, which took them from
  the card's own tables.
- **Its CD audio, data and ADPCM** as files of its package: its build rips and cuts them.

How its build gets them is the game's own business. It may draw or license its own font and instruments; or its build
may take them from a source its user supplies (the game's own disc, or a card image the user owns), as a converted
game's build takes its art from its disc. NativePCE ships no tool that reads a card image for a game, and the engine and
modules take the data only as the game hands it to them.

## 6. Differences a game will notice

- **No drive time.** A read, a seek, a play's start and an ADPCM load take no time: each is done when the call returns.
  A game whose pacing or a cutscene's timing came from the drive's delays sets that time in its own code (conversion
  guide, pacing). There is no "busy" and no failed read to retry.
- **No card versions.** There is one engine. `ex_getver` has no equivalent, and nothing differs by card: a game keeps
  the code it ran on the card it was written for. Its RAM checks (`ex_memopen`) go: memory is the game's own.
- **Saves by name.** A save is a native file named by the game, written whole or not at all, in the system's save folder
  or the game's own (`api.md` 8). No format, password, checksum or header. Another game's saves are not visible.
  `npce_save_list` lists them and `npce_save_space` gives the room left under the limit (`bm_files`, `bm_free`).
- **Limits are settings.** The 2 KB of backup memory (`npce_save_limit_set`), 64 KB of ADPCM memory and one ADPCM voice
  (`npce_sound_limits_set`), six PSG voices, and 16 sprite cells a line (`npce_limits_set`) hold only when the game
  sets them. By default there are none.
- **The song player's pitch and tempo.** `npce_songs` computes a note's period and a tempo's count by formula where the
  card read two tables. They agree but for 9 of the card's 85 notes and 5 of its tempos, each by one count: the largest
  is note 66 (F#6), period 76 against the card's 75, 22.93 cents flat (section 8.1 gives every one).
  Past the card's table (note 85 on) the card read the bytes after it; the formula goes on.
- **The music player is the CD.** One track at a time, from a frame, looped from a frame, paused, faded; its place in
  frames. No track numbers, disc times, subcode or samples to read (`cd_pcmrd`).
- **Sound runs on its own thread.** Voices and the song player are driven from the music code; the game thread talks to
  it by messages, one way (`api.md` 6.5's queue runs from the game to the music code only). A game that read ADPCM's
  status or the song player's playing mask from its main logic counts the play's or the song's length in updates itself
  (sections 4.3 and 4.7). No call reads them back: the sound runs on the device's own clock, so when the music code
  takes a message, and so what a voice is doing at an update, is a matter of the threads' timing, and a game's state
  never is (`api.md` 2). A read would give a run a different answer each time it played.
- **No interrupts.** No vertical blank, raster, timer or CD interrupt runs game code. Their work is in `update`, `draw`,
  changes by line and the music code.

## 7. How this guide is checked

`tests/kit/kit.py` ([checks.md](checks.md) section 7) holds this guide to the record and the engine, each check shown able to fail:

- Every entry the record files in the jump table ($E000 to $E0F0, the 81 of `cardmap.py`'s `TABLE` and `TABLE_COUNT`,
  each by its `@card 00:XXXX` name), every command of `psg_bios` and of `grp_bios` (from the record's own dispatch, and
  with the card's image their numbers from its tables), has exactly one row here, and no row names an entry the record
  does not have.
- Every `npce_` name in a row's "Replaced by" is declared in `npce.h` or a module's header, and a row that names none
  says *Nothing* or *Ordinary C*.
- Every "after" in this guide and the conversion guide is compiled with warnings as errors and linked against the engine
  and the modules, extracted from the documents themselves.
- The math after's functions against the record's own math routines for their inputs, and its tables against the card's
  (with the card's image; without it the tables are held to their formulas).
- `tools/npce-find-hardware` finds every entry in a file that calls each, prints its row, and finds nothing in the
  engine's `src` or in the afters.

## 8. The modules

A game written for a System Card called the card's routines by its jump table; NativePCE has no card and keeps none of
its entries (the plan, principle 12). Where the card held real shared code that a game may have used for itself, a
module does the same work natively: a library of its own that a game links only if it used that code, calling only the
engine's API, as a game does, and taking every byte of data it needs from the game, as the engine takes a game's art and
sound files. None needs a card image. Each header says, above each call, which of the card's routines it stands for,
what the game gave that routine and read back, and what it gives and gets now. Each is held to the card's own code
([checks.md](checks.md) section 6). Those header comments naming the card's entry and registers each call replaces stay
(the maintainer, 2026-11-30): they are documentation for the person converting a game, as this guide is; no code names
them.

### 8.1 The PSG song player (`npce/songs.h`, library `npce_songs`)

**What it is for.** A game whose music and sound effects were songs in Hudson's PSG format, played by the card's PSG
player (its psg_ routines) from the timer or the vertical blank. The module plays the same songs on the engine's PSG
voices, step for step as the card's player did: two tracks, notes and the 48 commands, envelopes, slides, modulation,
percussion, noise, fades. It is music code: every call is from the game's music tick, on the audio thread.

**What the game supplies.**

- Its songs, as they were: the bytes of its song data (the song list, the headers, the tracks, the frequency modulation,
  pitch envelope and percussion lists) as regions (`npce_songs_data`: each region's bytes and the value its pointers
  have at its first byte), and the four tables' places (`npce_songs_set_tables`). Hudson's format holds 16-bit
  pointers, so the game gives the bytes with the addresses they had.
- Its instruments, every one its songs select, by number (`npce_songs_wave`: 32 steps of 0-31; `npce_songs_envelope`:
  the envelope's bytes as Hudson's lists had them). The card held waves 0-44 and envelopes 0-15 in its ROM and the game
  only its own (waves from 45, envelopes from 16): now the game gives all of them, the card's numbers included, from
  wherever it gets them, as it supplies its art. The module holds none, and has no defaults. Wave 0 is given to every
  voice at a reset; envelope 0 is every song's until it selects one.
- At a reset, the divider and tempo to start with. The card took them from its mode (0 to 5); a game converted from
  modes 3, 4 or 5 gives the values its mode had (the maintainer's to confirm: [`api.md`](api.md) section 13).

An instrument not given is never replaced by anything: a wave not given leaves its voice silent until a given wave is
selected; an envelope not given holds its voice at level 0, silent; each is counted in `npce_songs_read().missing`.

**Computed, not supplied.** Each note's period and each tempo's step are worked out by a formula (`songs.h`), where the
card read two tables. The formulas reproduce the card's tables but for these entries, each by one count (a check reads
the card's tables and holds the differences to exactly this list):

| Note n | Note | The card's period | The module's | The module against the card |
|---|---|---|---|---|
| 2 | D1 | 3,047 | 3,048 | -0.57 cents |
| 8 | G#1 | 2,154 | 2,155 | -0.80 cents |
| 12 | C2 | 1,711 | 1,710 | +1.01 cents |
| 13 | C#2 | 1,615 | 1,614 | +1.07 cents |
| 17 | F2 | 1,282 | 1,281 | +1.35 cents |
| 20 | G#2 | 1,077 | 1,078 | -1.61 cents |
| 33 | A3 | 508 | 509 | -3.40 cents |
| 37 | C#4 | 403 | 404 | -4.29 cents |
| 66 | F#6 | 75 | 76 | -22.93 cents |

| Tempo | The card's count | The module's | The module's step against the card's |
|---|---|---|---|
| 43 | 101 | 102 | +0.98% |
| 76 | 58 | 57 | -1.69% |
| 92 | 48 | 47 | -2.04% |
| 94 | 47 | 46 | -2.08% |
| 131 | 34 | 33 | -2.86% |

Notes are numbered from the card's octave 1's C (n = 12 (octave - 1) + the note); A4 is n 45. Past the card's table (n
85 on, which only a song transposed past its last octave reaches) the card read the bytes after it, and the module's
formula goes on. Letting a game give its own pitches or tempos in place of the formulas is a possible addition, not
made.

**Before and after.** On the card, a game set the player up and started a song through the PSG BIOS entry, its
function in _DH:

```
_AL = 2: psg_init (both tracks)          _AX = songs: psg_track          _AL = 0: psg_on (by the timer)
A = song, _AH = wave: psg_play           and the timer interrupt stepped the player
```

Now, in the game's music code:

```c
npce_songs_wave(0, wave0);  /* and every wave and envelope its songs use */
npce_songs_envelope(0, env0, sizeof env0);
npce_songs_data(regions, 1);
npce_songs_reset(2, 0, 38);
npce_songs_set_tables(&tables);
npce_songs_on(0);
npce_songs_play(song, wave);
/* and in every tick of the music code, at its own rate: */
npce_songs_tick(music_hz);
```

**Not provided, and why.** The banks (`psg_bank`): there is no memory map; the game gives its bytes. The card's timer
and its vertical-blank stepping: the module times its own steps from the music code's ticks (`npce_songs_tick`), or the
game steps it once a picture. The wave and envelope tables (`psg_wave`, `psg_env`): they are instruments. The card's
built-in instruments: they were the card's, and no part of NativePCE reads a card. Reading the playing mask from the
game's own thread: the music code can read it, but `api.md` 6.5's queue runs one way, from the game to the music code,
so nothing carries it back (the maintainer's to settle: [`api.md`](api.md) section 13).

### 8.2 The font (`npce/font.h`, library `npce_font`)

**What it is for.** A game that drew Japanese text with the card's font, through ex_getfnt (a Shift-JIS code to a
16 x 16 or 12 x 12 glyph), or through the card's graphics calls that fetched it.

**What the game supplies.** A font: its glyphs' width and height (up to 16 x 16), the glyphs (each a row of two bytes,
bit 7 of the first the leftmost dot) and a table from a code to a glyph, in rising order of code. One font for each size.
The card's own glyphs are not provided: where a game's font comes from is its business. A table for Shift-JIS codes
can be made by the card's rules: the first byte gives two JIS rows and the second the column and which of the two;
rows 0x21 to 0x27 and the kanji rows 0x30 to 0x4F hold glyphs; in the alphanumeric, Greek and Cyrillic rows (0x23,
0x26, 0x27) the unused columns are closed up; first bytes 0xC1 to 0xDF are read as 0x81 to 0x9F (`cards/super-3.0-j/src/font.c`
has the rules exactly).

**Before and after.** `_AX = code, _BX = buffer, _DH = 1: ex_getfnt` became `npce_font_glyph(&font12, code, glyph)`;
the glyph is the same 32 bytes. `npce_font_tiles` writes a glyph into a tile set as four 8 x 8 tiles, which a game did
by hand into video memory.

**Not provided, and why.** The card's font and its Shift-JIS rules as code: they were the card's font's layout, and a
game's own table says the same for its own font. This module is thin: a lookup and a copy.

### 8.3 The canvas (`npce/canvas.h`, library `npce_canvas`)

**What it is for.** A game that drew with the card's graphics calls (grp_bios): dots, lines, boxes, filled boxes, flood
fills, characters and enlarged characters on a 256 x 256 bitmap of 16 colours, and a map of the bitmap's tiles.

**What the game supplies.** Nothing but its calls: the canvas is an object it holds (zeroed), and the module's tables
are arithmetic. Glyphs for characters come from the font module, or the game's own.

**Before and after.** `_AL = y, _AH = x, _BL = y1, _BH = x1, _DL = colour: grp_line` became
`npce_canvas_line(&canvas, x, y, x1, y1, colour)`; the bitmap is shown by writing it into a tile set
(`npce_canvas_write`) and a map of it (`npce_canvas_map`) on a layer.

**Kept as the card drew, though unexpected:** a vertical line stops a dot short of its far end; the planes of the word
last drawn are reused for a dot in that word, and are not renewed by a horizontal line or a clear; the flood fill keeps
128 seeds at most and scans the row below a span from the column equal to that row's number. **Not kept:** a fill
reaching row 0 made the card return through bytes left on its stack (it would crash); the module returns, and says so.
The canvas keeps the card routines' quirks (the maintainer, 2026-11-30): a game's drawn pictures are what those routines
drew, quirks included.

**Not provided, and why.** grp_set_base, grp_get_base and grp_dot_address: places in video memory, which there is not.
grp_show_text: the card's own message, from its own ROM.
