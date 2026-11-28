# Second card writer's handover, 2026-11-28 (banks 04 and 17)

Branch `writer/card-b` (worktree `../rondo-card-b`). Reported ready to the merger
(local_0b8c3661-1e68-4627-bcac-1fd036770677) at 08c5fbe1: 66 routines of bank 04, origin/main merged in, image 0
differing, card ccheck 0 failed. Bank 04 is at 44.2%, bank 17 at 0%.

## What the two programs are

Bank 04 (with 05-08 at $6000-$DFFF) is the card's CD player screen. Bank 17 (with 18-1B) is the other program,
reached from bank 04's button 8 at $55E8 (`tam`, `jsr $CB30`, `jmp $E133`); not yet read.

## Since then

The merger fast-forwarded main to 08c5fbe1. It asks: do not merge origin/main into this branch, rebase onto it
(its merge rebases, and a merge commit gave it a conflict in the generated `asm/include/ram.inc`). It also asked
for bank 04 to be carried on; the writer had already stopped at this handover.

## Rule for C, relayed by the merger session after the batch was filed

No instruction-step code: typed C with parameters and return values, named fields, ordinary ifs and loops, and
registers and flags only in the `abi_` wrapper where a caller uses them.

The filed `player_*.c` files do not meet it: they pass a register file (`Regs`) through every routine and step
it with per-instruction helpers. They need rewriting; do not copy their style. Block moves push Y, A and X onto the
stack, so a rewrite has to settle how those values reach them without a register file.

## Conventions of the filed batch

- `include/player.h`: every routine takes and returns the register file (`Regs`: a, x, y, n, v, z, c), because the
  player passes registers all through and every block move pushes Y, A and X. Helpers there make each instruction's
  flags (`lda`, `compare`, `adc_decimal`, `tii`, `tia`, `take` for a card routine's `CardExit`). `PLAYER_ABI(name)` is the
  only place that meets `cpu`.
- A `jsr` to the jump table ($E0xx) is the target's typed C between `jsr_push`/`jsr_pop`; the assembly names the
  entry `CardVecXxx` (rows in symbols.csv), or `vec_xxx` where the bank 00 writer has filed the JMP. Check whether
  that writer has since filed more of them: a `CardVec` row then gives way to their label.
- Assembly: `python3 syscard/tools/bankdraft.py OUT.s FILE.c name:bank:start:end ...` (see its docstring; it rewrites
  OUT.s whole, so give every routine of the file; the extents are the `@card` address to the next routine or data).
  A new ROM or RAM address needs a symbols.csv row first; an array also a records.csv row, so `Name+n` resolves.
- Gates: `ramnames.py`, `image.py` (see PROCEDURE.md), `python3 -I tools/rondo/ccheck.py syscard/src/*.c`,
  `cardmap.py --progress` and commit what it redraws. The worktree's `references` and `tools/toolchains/cc65` are
  untracked links to the main checkout.

## Left in bank 04

Found code not filed: the main loop $4000-$4091, the command dispatch $4092-$40E1 (table $40E2, 18 words, by the
command less 0 to $11), the command handlers $4106-$4225, $4291-$458F, $45B6-$4C76, $4CAC-$4D65, $4F0B-$4F23 and
$4F35-$4F44, the drive helpers $42BF-$4300, and $55C5-$5614.

- $4958-$497B (36 B) is real code inside $493D that the map misses (it takes $00 as constant); file it with $493D.
- Entries fall into one another all over $43DF-$45A8 and $4CD8-$4D65: split at each entry and call the next block's
  function as a tail, as `player_msf_*` do.
- The commands, from what their code does: 0 play ($4106), 1 pause ($4301), 2 stop ($435D), 3 back ($44D6),
  4 forward ($43DA), 5 rewind ($468F), 6 fast forward ($45B6), 7 leave for the disc ($4A09), 8 leave for bank 17
  ($55E8), 9 time display ($4981), $A fade out ($46F0), $B add to program ($4AC9), $C clear program ($4B76),
  $D intro scan ($48E0), $E repeat ($47AD), $F A-B span ($47C2), $10 play order ($4777), $11 auto pause ($49F8);
  $12-$1B are the digits ($4BA9). Confirm each as you write it.
- Still without rows: zero page $0E, $0F (flags the play paths test), $13 is named, $18-$19 (intro scan and seek
  seconds), $1D, $1F, $23, $3B, $49-$4B (cd_subq's status, control, track), $59; $3FB8/$3FB9 are named
  (CardPlayerSkipTrack, SkipPlace); the VDC data at $E8E3 is `cd_reset`.
