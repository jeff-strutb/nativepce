# Second card writer's handover, 2026-11-28 (banks 04 and 17)

Branch `writer/card-b` (worktree `../rondo-card-b`). Rebase onto origin/main before work and before each push;
never merge main into it. After each batch, read every routine back against its assembly, run the gates, push,
and message the merger (local_0b8c3661-1e68-4627-bcac-1fd036770677): "ready writer/card-b <hash>: what it holds",
with any new symbols.csv rows.

## State

- Bank 04: 106 routines filed, 72.2%. Bank 17: 0%.
- Bank 04 (with 05-08 at $6000-$DFFF) is the card's CD player screen. Bank 17 (with 18-1B) is the other program,
  reached from bank 04's button 8 at $55E8; not yet read.

## How the typed C is written (`include/player.h`)

- `Held {a, x, y}`: every block move pushes Y, A and X, so a routine that makes one, or whose caller makes one
  later, takes or returns these.
- Flags only as a `bool` or a small struct, where some caller branches on them; the `abi_` wrapper sets only what
  a caller reads. Before dropping a register or flag, check every call site in the image, filed or not.
- `HELD_ABI(name)` for a routine that takes and returns Held. `held_after` lays a card routine's `CardExit` over it.
- `CALL(ret, statement)` is a JSR or BSR: ret is the address after it. Tail jumps get none.
- Where blocks of one routine are entered from others, each entry is its own `@card` routine; code only reached
  from inside is a static helper in C, headed `/* From $XXXX: ... */`.
- Assembly: `python3 syscard/tools/bankdraft.py OUT.s FILE.c name:bank:start:end ...` (it rewrites OUT.s whole, so
  give every routine of the file). A new address needs a symbols.csv row first; a field also a records.csv row.
  Check origin/main doesn't already name it.
- Gates: `ramnames.py`, `image.py` (PROCEDURE.md), `python3 -I tools/rondo/ccheck.py`, `cardmap.py --progress`
  (commit what it redraws, README.md at the root too). The worktree's `references` and `tools/toolchains/` are
  untracked links.

`cardmap.py --check` reports `player_type_scan_length` (04:493D) partly in found code: $4958-$497B is real
code the map misses because it takes $00 (CardPlayerCommand) as constant.

## What blocks the rest of bank 04

1. **ex_rnd takes the flags.** `ex_rnd` ($E0BA) uses C and pushes the flags byte, so $4BE6 and $4C26 must supply
   it. At those calls I and D are 0 and C is the last compare's. V is 0 after `ex_bcdbin` of a valid BCD byte;
   $4BE6 converts the disc's first and last track numbers first, so V is the entry's V only when both have a high
   digit of $A or more. From $409F that entry V comes through $4C99's arithmetic. Needs the maintainer's ruling.
2. **The reset is not filed** (bank 00, the other writer's): $4A09 ends `jmp $E000` or `txs; jmp $4006`, and
   $55E8 ends `jmp $E133`, inside the reset.

Left: $4000-$4091 (main loop), $4092-$40E1 (the two checks and the dispatch; table $40E2, 18 words, by the command
0 to $11), $4106-$4162 (play and $4154), $4301 (pause), $43DA-$448F (forward; split at $43DF and $43F9),
$44D6 (back), $45B6 (fast forward), $468F (rewind), $4710 (fade step), $4A09 (leave for the disc), $4BE6, $4C26
(shuffle) and $55E8. Each of these calls one of the blocked routines, or is one. The $4154 entry is jumped to from
$44CD and $4552.

## Commands

0 play ($4106), 1 pause ($4301), 2 stop ($435D, filed), 3 back ($44D6), 4 forward ($43DA), 5 rewind ($468F),
6 fast forward ($45B6), 7 leave for the disc ($4A09), 8 leave for bank 17 ($55E8), 9 time display ($4981, filed),
$A fade out, $B add to program, $C clear program, $D intro scan, $E repeat, $F A-B span, $10 play order,
$11 auto pause (all filed); $12-$1B the digits ($4BA9, filed).

## Next: bank 17 (nothing of it read yet)

Roots: $4000 (from the reset's `jmp $4000` at $E133), $4202 stored at $2202, $54D8 stored at $2200
(`cardmap.py`). 3,920 B of code.
