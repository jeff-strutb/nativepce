# System Card 3.0

The Japanese Super CD-ROM² System 3.0 HuCard's BIOS, decompiled as its own project. It was
written inside the Rondo of Blood decompilation (rondoofblood) and brought here, to NativePCE's
`cards/`, with its history. It is held to that decompilation's standard (rondoofblood's
`docs/rondo/PLAN.md`): assembly that reassembles to the card's image byte for byte, and C that
does exactly what the assembly does. No ownership of it is claimed ([../NOTICE](../NOTICE)).

## Keeping it separate

- Everything of the card's lives under `cards/super-3.0-j/`: its source, assembly, names and docs.
  The tools that read and check it are in `cards/tools/`.
- Nothing here names or includes anything of a game's. Rondo is one caller among many.
- A game reaches the card only through one interface header, typed functions named as
  Hudson names the entries.

## Filing

Symbolic assembly under `cards/super-3.0-j/asm/`, byte exact against the card's own image
(`cards/tools/image.py`), and proper C under `cards/super-3.0-j/src/`, behaviour exact.

A routine is named by where it lies in the card's ROM, not on any disc: `@card BB:AAAA name`,
the ROM bank and the address it runs at, then `WHAT IT DOES:` and `HOW:`. The header is the same
above the C and above the assembly. Names are Hudson's where public notes give them, confirmed
only by what the code does.

## What is known

Measured by the card's static code map, `cards/tools/cardmap.py` (nothing is run): `python3 cards/tools/cardmap.py`
for the map, `--check` for the filed routines against it, `--progress` for the pictures below.

- 262,144 B with no header, 32 banks of 8 KB. Bank 0 runs at $E000 and opens with a table of 81 `JMP`s.
  The vectors at $FFF6-$FFFF: IRQ2 and BRK $E736, IRQ1 $E870, timer $E6B3, NMI $E6A9, reset $E0F3.
- The reset maps the I/O ports at MPR0 ($FF) and work RAM at MPR1 ($F8) ($E0F9-$E0FE); the map
  enters every table entry with the same.
- Roots: the 81 entries, the 5 vectors, and 7 code addresses the card itself stores in a RAM vector
  that it jumps through: $E8D8, $E8E2 and bank 17's $54D8 at $2200, bank 17's $4202 at $2202, bank
  04's $4FC1 at $2204 and $5008 at $2208, and $E000 at $2284.
- 31,956 B of code are found, in six banks, at the windows the code maps them to:

  | Bank | Code | Runs at | Mapped by |
  |---|---|---|---|
  | 00 | 7,697 B | $E000 | the CPU (MPR7) |
  | 01 | 785 B | $C000 | the reset, `LDA #$01 : TAM #$40` at $E102 and $E11F |
  | 02 | 5,631 B | $C000 | the entry at $FE0C (21 commands, a table at $FE2D) and run_bank2_tasks ($E6CF), which the timer and IRQ1 handlers call |
  | 03 | 5,399 B | $C000 | the reset ($E111, then `JMP $CF78`) and the entry at $FE57 (17 commands, a table at $FE70) |
  | 04 | 5,868 B | $4000 | the reset: banks 04-08 at $4000-$DFFF ($E12C, then `JMP $4000`) |
  | 17 | 6,576 B | $4000 | $E133: banks 17-1B at $4000-$DFFF, then `JMP $4000`; reached from bank 04's `JMP $E133` at $5612 |

  No code is reached in banks 05-16 or 18-1F, though 05-08 and 18-1B are mapped with the two
  programs at $4000.
- Not placed, because the program sets them at run time: jumps through the RAM vectors $2200-$220A
  (the program's IRQ2, IRQ1, timer, NMI, vertical and horizontal sync handlers), $2282 (where
  $EBEC jumps, to the address it was given in _BX) and $2284 (the soft reset). The card runs RAM
  stubs it builds at $2286 (a block move) and $228E (a `TAM` or `TMA`), calls the boot program at
  $2B26, and bank 04 runs one at $3FB0.
- Jump tables with an index the code bounds are read to that bound: $FE2D (21 words), $FE70 (17),
  bank 04's $40E2 (18), and the two sound players' command tables at $C40E and $CE1D (48 each: the
  command less $D0, doubled). A table whose word the code loads into a pointer with an index it does not
  know is read in entries as wide as the run of its columns the code loads with an index: bank 17's CD+G
  instructions at $4E8D, a key and a word each, to the key with bit 7 set (8 words). The rest end where their
  words reach one of their own targets.
- A routine counts towards M1 only when its C reaches no code the map finds through `call_orig` or
  `call_original_at`: a jump through RAM whose targets the map places (from a table in the ROM) is the card's
  code, not the program's.
- On every followed path: no undefined opcode and no `BRK`, and no instruction starts inside
  another found instruction.
- Copies, counted once: psg_sub_wave_offset and psg_main_wave_offset (14 B, the same bytes), two 6-byte
  decimal steps that banks 04 and 17 both hold, and one lone `RTS`: 27 B.
- E05D reads the flags on entry (`PHP`, to restore them on the way out). Some entries leave flags
  alone: E02D (`AND`, `STA`, `RTS`) leaves C and V as they were on entry, so a caller's exit can
  show those flags.
- The CD and ADPCM entries drive the hardware at $1800 directly and may wait on it.

## The records the modules are held to

NativePCE's optional modules are converted from this card's shared code (the plan, stage 10), and checked against it:
`tests/modules` runs this record's own C on a machine of its own, with the user's image supplying the ROM, and compares.
No module takes anything from the image: a module's data is the game's, the card's built-in instruments and font
included. The image is used there only to run the record and to give the modules what a game converted from the card
would give them.

Which module call comes from which routine:

- The PSG song player (`npce/songs.h`): psg_init as reset, psg_bank as data, psg_track, psg_fm, psg_pe and psg_pc as
  set_tables, psg_on and psg_off as on and off, psg_play, psg_mstat and psg_sstat as playing, psg_mstop and psg_sstop as
  stop, psg_astop as stop_all, psg_mvoff as pause, psg_cont as resume, psg_fdout as fade, psg_dcnt as divider, psg_tempo
  as tempo, and run_bank2_tasks with psg_main_step and psg_sub_step (and every routine under them: start_song,
  read_track, note, note_tone, the 48 command handlers, slide_channel, percussion, volume_envelope, pitch_effects with
  scale_amount and add_pitch, fade_tick, write_channels, wave_offset, stack_top, skip_byte) as step and tick. psg_wave and
  psg_env: their tables became the game's instruments. Data: PsgWaves and PsgEnvelopeList with its lists (the game
  supplies its instruments), PsgNoteFreqs and PsgTempos (computed by formula: 9 and 5 entries differ, documented),
  PsgMain/SubOctaves (computed), PsgModeDividers and PsgModeTempos (the game gives the reset's divider and tempo).
  Dropped: psg_bios (the entry), the stub copied to RAM, the MPR and timer set-up.
- The font (`npce/font.h`): ex_getfnt as glyph, with sjis_to_font_index and expand_12dot_glyph becoming the game's table
  and glyphs; put_font_byte a detail of the copy. Data: FontRowStarts and the glyphs in banks 8 to $1F: the game's.
- The canvas (`npce/canvas.h`): the canvas's dot from grp_dot (and grp_dot_cached, grp_dot_read), point from grp_point,
  line from grp_line (grp_hline, grp_vline, grp_line_sloped), box from grp_box, fill_box from grp_fill_box
  (grp_fill_rows, grp_fill_tiles), paint from grp_paint (grp_paint_scan), paint_border from grp_paint_border
  (grp_paint_border_scan, grp_border_colors), char from grp_char (grp_char_plane, grp_load_glyph), char_dots from
  grp_char_dots, clear from grp_clear, forget from grp_forget_dot, map from grp_map_fill. Not converted: grp_set_base,
  grp_get_base and grp_dot_address (video memory places), grp_set_mode (its bits are the character calls' arguments),
  grp_show_text (the card's own screen and text) and the entry grp_bios. Data: CardGraphicsTables (bit masks and
  multiples: computed).

## The card's machine, as its C sees it

`include/card.h`: `rd8` and `wr8` on logical addresses, `tma` and `tam`, `cli`, and `csl` and
`csh` for the CPU's clock, which the backup memory's routines change and leave changed for their
caller. Registers and flags appear only in `abi_` wrappers and `_shim` functions, and in bank 3's math, which passes
them as MathRegs.

## Status, 2026-11-29

- Every routine the card's code map finds is filed: 713 in assembly across banks 00, 01, 02, 03, 04 and 17, and
  711 in C. The other two, bank 17's $591C and $5922, are bank 04's player_bcd_increment and decrement byte for
  byte: they are filed as assembly for their labels, and the C calls bank 04's. The card's image rebuilds with
  all of them in place, 0 differing bytes, and every C file compiles (`cards/tools/cardmap.py --progress` compiles each on its own).
- Bank 00: the 81-entry jump table, the reset (`reset.c`), cd_exec, the interrupt handlers and the BIOS calls
  under them. Bank 01: what the reset maps at $C000.
- Bank 02, Hudson's PSG BIOS player: its 21 entries at $FE2D (psg_on to psg_dcnt, in Hudson's order,
  `psg_bios.c`), the two tracks' steps (psg_sub_step $CD12, psg_main_step $C2EF), readers, notes and command handlers
  (`psg_track.c`), and the channel routines (`psg_driver.c`). The two tracks keep the same code twice; their C is one body
  for both. $C02A-$C042 is Hudson's text, not code.
- Bank 03: the math ($CD10-$CEDC) and the ten math entries over it (`math.c`): each routine takes and gives the
  registers and flags as MathRegs. Decimal mode is taken as clear.
- Bank 04: the CD player (`player_*.c`, `include/player.h`), from its start at $4000 through every command of
  its main loop.
- Bank 17: the CD+G player (banks 17-1B at $4000, reached from the CD player's command 8 through $E133;
  `player17_*.c`, `include/player17.h`).
- What still jumps to original code (`call_original_at`) goes to the program the card runs, not to the card: the
  loaded program at cd_exec's end, the program's interrupt vectors and soft reset in RAM, and one RTS-made return.
- On the HuC6280, BIT with an immediate operand sets N and V from the operand's bits 7 and 6, as BIT does from memory (MAME's
  h6280 core: opcode $89 calls the same `bit()`); the WDC 65C02 sets only Z. psg_mstop, psg_sstop, psg_fdout and command $FE
  leave V 1 by it.
- The jump table's $E066 goes to an RTS. Public notes give that entry as ex_joyrep; nothing in this card's code confirms
  it, so it is `vec_return_only`.
- Open: the jumps through the RAM user vectors in bank 00 still count as the program's; the map roots the values
  the card stores there separately. Whether those count as card code is a question for a ruling.
- The writers' handover notes, with how each bank was filed, are in the history (removed after commit 74fcd88).

## Progress

<!-- progress:start -->
![Progress by ROM bank](docs/progress.svg)

**M1 100.0%, M2 100.0%** of 31,965 B of distinct code found by the card's static code map (every copy counted once). Generated by `cards/tools/cardmap.py --progress`.

![Every routine of the card by ROM bank, coloured by status](docs/progress-map.svg)

Every box is one routine, sized by its code bytes and grouped by ROM bank: dark blue M2, light blue M1 only, amber assembly filed but C not finished, grey not filed yet. Hover a box for its name and place.
<!-- progress:end -->
