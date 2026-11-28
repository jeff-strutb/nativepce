# Card writer's handover, 2026-11-28 (second)

Branch `writer/card` (worktree `../rondo-card`), last code commit f75b47a1, reported to the merger ("Rondo gates and
runners cleanup", local_0b8c3661-1e68-4627-bcac-1fd036770677) as ready. The card writer owns
`syscard/config/symbols.csv` and `records.csv`: add rows, run `syscard/tools/ramnames.py`, and put each row's evidence
in the commit message.

## Where it stands

`python3 syscard/tools/cardmap.py --progress`: card M1 46.8%, M2 46.8%; bank 02 100%. 302 routines, image 0 differing,
ccheck 0 failed. Every filed routine is M2; nothing filed is waiting on another routine.

## What is left (python3 of a scratch gap list: found code less filed blocks, by bank)

- Bank 00 (424 B): the jump table's JMPs at $E000-$E0DE, the reset $E0E1-$E13A, the NMI and timer handlers
  $E6A9-$E6CF (the timer's uses CardSoundBusy and CardPsgState around `bsr run_bank2_tasks`), $EBEC-$EC05 (the jump
  through $2282), $FDBF, $FDCD-$FE2D (it holds psg_bios at $FE0C: PHX, PHY, MPR6 to bank 2, `_DH` ($FF) below $15 doubled
  into X, A from `_AL`, JSR to `JMP ($FE2D,X)` at $FE2A, A out through TAY/TYA), and $FE57-$FE70 (bank 3's entry, the same
  shape, table $FE70, 17 words).
- Bank 01: 12 B at $CB03.
- Banks 03 (5,371 B), 04 (5,868 B), 17 (3,920 B): the programs. Bank 03 is entered by the reset (`JMP $CF78`) and
  $FE57's 17 commands; it uses zero page $E0-$E5, which has no rows yet. Banks 04 and 17 run at $4000 with banks 05-08 and
  18-1B mapped above them.

## How bank 02 was done (reuse it)

- Scratch drafter: decode a range with huc.decode, label branch targets `name_atN`, put names on operands from
  ram.inc (exact match, else flag), and carry the known routine labels from every `@card` tag. Write the C, then copy each
  C header into the assembly over its `; @card` line, so the two are the same text.
- A ROM table the code reads gets a symbols.csv row and a one-member record (`aos`, base, size), read in C with
  RD8_IDX(COL(...)). Where the code indexes from below the table (octave 1 first, tempo $23 first), the operand is written
  `Table-1,x` or `Table-$23,x`, as `CardPsgSubNoise-4,x` is.
- A JMP (table,X): the C reads the word, low then high, and dispatches on its value.
- Code that jumps back into a loop (the commands' `jmp $CE07`): the handler's body returns how it ended, the loop is
  one C function, and each handler's public C runs its body and then that loop.
- BIT #imm sets N and V from the operand on the HuC6280 (MAME h6280: $89 uses the same bit()).
- `cardmap.py --progress` rewrites the root README's progress block and the two SVGs: commit them with the work.
