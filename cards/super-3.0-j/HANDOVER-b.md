# Second card writer's handover, 2026-11-28 (banks 04 and 17)

Branch `writer/card-b` (worktree `../rondo-card-b`). Rebase onto origin/main before work and before each push;
never merge main into it. After each batch, read every routine back against its assembly, run the gates, push,
and message the merger (local_0b8c3661-1e68-4627-bcac-1fd036770677): "ready writer/card-b <hash>: what it holds".

## State

- Bank 04: 66 routines filed, 44.2%. Their C was lifted to typed C (f2c693c4, reported ready). Bank 17: 0%.
- Bank 04 (with 05-08 at $6000-$DFFF) is the card's CD player screen. Bank 17 (with 18-1B) is the other program,
  reached from bank 04's button 8 at $55E8; not yet read.

## How the typed C is written (`include/player.h`)

- `Held {a, x, y}`: every block move pushes Y, A and X, so a routine that makes one, or whose caller makes one
  later, takes or returns these. Work out per routine which are really needed; many need none (the vertical sync
  handler's drawing routines are `void`).
- Flags only as a `bool`, where some caller branches on them; the `abi_` wrapper sets only what a caller reads.
  Before dropping a register or flag, check every call site in the image, filed or not.
- `HELD_ABI(name)` for a routine that takes and returns Held. `held_after` lays a card routine's `CardExit` over it.
- Every `jsr`/`bsr` is `jsr_push(ret)`, the call, `jsr_pop()`; tail jumps get none.
- Assembly: `python3 syscard/tools/bankdraft.py OUT.s FILE.c name:bank:start:end ...` (it rewrites OUT.s whole, so
  give every routine of the file). A new address needs a symbols.csv row first; an array also a records.csv row.
  Check origin/main doesn't already name it. The `CardVecXxx` rows give way to a label where the JMP is filed.
- Gates: `ramnames.py`, `image.py` (PROCEDURE.md), `python3 -I tools/rondo/ccheck.py`, `cardmap.py --progress`
  (commit what it redraws). The worktree's `references` and `tools/toolchains/` are untracked links.

## ex_rnd takes the flags

`ex_rnd` ($E0BA) uses C and pushes the flags byte, so its callers ($4BE6, $4C26) must supply it. At those calls
I is 0 (every path runs a widget paint's CLI), D is 0, and C is the last compare's. V is 0 after `ex_bcdbin` of
a valid BCD byte; $4BE6 converts the disc's first and last track numbers first, so V is the entry's V only when
both have a high digit of $A or more. A widget paint leaves V 0. Settle how that case is carried before filing
those two; if it needs V followed back through $4C99's arithmetic, ask the maintainer.

## Left in bank 04

Found code not filed: the main loop $4000-$4091, the command dispatch $4092-$40E1 (table $40E2, 18 words, by the
command less 0 to $11), the command handlers $4106-$4225, $4291-$458F, $45B6-$4C76, $4CAC-$4D65, $4F0B-$4F23 and
$4F35-$4F44, the drive helpers $42BF-$4300, and $55C5-$5614.

- A good first batch, mostly leaves: $42BF (drive result), $421A, $48CE, $4291, $4299, $4355, $43C7, $49A8,
  $49B3, $4B56, $4B6B, $4C8A, $4C99/$4CAC/$4CD8/$4CE9, $4F0B, $4F35.
- $4958-$497B is real code inside $493D that the map misses (it takes $00 as constant); file it with $493D.
- Entries fall into one another all over $43DF-$45A8 and $4CD8-$4D65: split at each entry and call the next
  block's function as a tail, as `player_msf_*` do.
- $4A3D-$4AC8 resets the stack (`ldx #$FF`, `txs`) and jumps to $4006, and $560F does the same before `jmp $E133`.
- The commands, from what their code does: 0 play ($4106), 1 pause ($4301), 2 stop ($435D), 3 back ($44D6),
  4 forward ($43DA), 5 rewind ($468F), 6 fast forward ($45B6), 7 leave for the disc ($4A09), 8 leave for bank 17
  ($55E8), 9 time display ($4981), $A fade out ($46F0), $B add to program ($4AC9), $C clear program ($4B76),
  $D intro scan ($48E0), $E repeat ($47AD), $F A-B span ($47C2), $10 play order ($4777), $11 auto pause ($49F8);
  $12-$1B are the digits ($4BA9). Confirm each as you write it.
- Still without rows: zero page $0E, $0F (flags the play paths test), $18-$19 (intro scan and seek seconds),
  $1D, $1F, $23, $3B, $49-$4B (cd_subq's status, control, track), $59, $67-$6C (the A-B span's two times);
  the VDC data at $E8E3 is `cd_reset`.
