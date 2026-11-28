# Card writer's handover, 2026-11-28

Branch `writer/card` (worktree `../rondo-card`), last commit before this file 8a031f50, reported to
the merger ("Rondo gates and runners cleanup", local_0b8c3661-1e68-4627-bcac-1fd036770677) as ready.
The card writer owns `syscard/config/symbols.csv` and `records.csv` (the merger's ruling): add rows
there, run `syscard/tools/ramnames.py`, and put each row's evidence in the commit message.

## Where M2 stands

Every filed routine's assembly is in names except `run_bank2_tasks` (00:E6CF): its `jsr $CD12` and
`jsr $C2EF` wait for those two routines to be filed with labels. `python3 syscard/tools/cardmap.py
--progress`: card M1 36.7%, M2 36.7%. The script `cardmap.unnamed()` lists what is left.

## Next: bank 02's two track steps (the to-do's step 2)

Both are Hudson's PSG BIOS player (bank 02 at $C000). Read `syscard/src/psg_driver.c`'s header for
the records (CardPsgMain, CardPsgSub, COLUMN, FIELD, NOISE_COL).

| | sub track | main track |
|---|---|---|
| step, called by run_bank2_tasks | $CD12 | $C2EF |
| start song (filed) | psg_sub_start_song $CD45 | psg_main_start_song $C330 |
| per channel: command interpreter | $CDF6 (dec LengthLeft, at 0 read the track) | $C3E7 |
| its jump table, command less $D0 doubled | $CE1D, 48 words | $C40E, 48 words |
| stack pointer tables (9 or 12 B a channel) | $D24B low, $D251 high, helper $D23A | (find from $C3E7's $E3/$E4 handlers) |
| tail | `jmp $C16C` psg_sstat | `jmp $C151` psg_mstat |

$CD12: psg_sub_start_song; skip all if bit 6 of CardPsgStatus; for CardPsgChannel 5 down to 0 with
CardPsgSubState not 0: $CDF6, psg_sub_slide_channel, psg_sub_percussion, psg_sub_volume_envelope,
psg_sub_pitch_effects; then psg_sub_fade_tick, psg_sub_write_channels, and jmp psg_sstat (A is the
mask of playing channels, which run_bank2_tasks tests for 0). $C2EF is the same for the main track,
but steps only when bit 7 of CardPsgStatus is clear and its low nibble, counted up each call, has
reached CardPsgDivider (then cleared).

The interpreter ($CDF6 sub): below $D0 a note (CE7D on: length from LengthUnit, gate from
Quantize, high nibble the note: 0 a rest, else the frequency from $D71A by Octave ($CF05 offsets),
Transpose; a percussion channel takes its stream from CardPsgPcTable). Commands (sub targets, from
$CE1D): D0 $CF68 length unit; D1-D7 $CF72 octave; D8 $CF7A octave up; D9 $CF83 down; DA $CF8C tie;
DB, E0, F9-FD $CE07 nothing; DC $CF94 volume; DD $CFA5 balance; DE $CFB4 quantize; DF $CFC4 volume
add; E1 $CFDB back to the loop point; E2 $CFE8 mark it; E3 $CFF5 repeat start (pushes the place and
a count); E4 $D024 repeat end; E5 $D050 waveform; E6 $D058 envelope; E7 $D0CB FM list; E8 $D0EC FM
delay; E9 $D0F4 effect octave; EA $D0FE pitch envelope list; EB $D11F its delay; EC $D127 detune;
ED $D12F sweep step; EE $D137 sweep time; EF $D13F jump; F0 $D151 call; F1 $D17E return; F2 $D1A2
transpose; F3 $D1AB transpose add; F4 $D1BB transpose on every playing channel; F5-F7 $D1D1,
$D1DC, $D1E7 the three slides; F8 $D1F2 kind (1 percussion); FE $D213 fade; FF $D22B end (state
2). Most end through $D231 (step the pointer, read the next command) or `jmp $CE07`.

The 21 entries at $FE2D (in Hudson's order) are also unfiled bank 02 code: psg_on $C000, psg_off
$C019, psg_init $C043, psg_bank $C0DB, psg_track $C0E6, psg_wave $C0F1, psg_env $C0FC, psg_fm $C107,
psg_pe $C112, psg_pc $C11D, psg_tempo $C128, psg_play $C142, psg_mstat $C151, psg_sstat $C16C,
psg_mstop $C185, psg_sstop $C1CA, psg_astop $C221, psg_mvoff $C24A, psg_cont $C27C, psg_fdout
$C2CD, psg_dcnt $C2E9. Bytes $C02A-$C041 are Hudson's text, not code. psg_init copies an 8-byte
stub (TIN to PsgWave, RTS) from $C0C7 to $22E3; $22E3-$22EA have no row yet.

Also unfiled in bank 00: the NMI ($E6A9) and timer ($E6B3) handlers; the timer's uses CardSoundBusy
and CardPsgState around `bsr run_bank2_tasks`.

## Tools made for this (scratch, not committed)

A cross reference of every found instruction's absolute operand was the fastest way to name RAM:
`cardmap.follow(rom)` gives `m.starts` (ROM offset to run addresses); decode each with `rom.decode`
and index by operand. Bank 03 uses zero page $E0-$E5 (unnamed).
