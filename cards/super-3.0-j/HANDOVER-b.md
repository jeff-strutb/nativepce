# Second card writer's handover, 2026-11-28 (banks 04 and 17)

Branch `writer/card-b` (worktree `../rondo-card-b`). Rebase onto origin/main before work and before each push;
never merge main into it. After each batch, read every routine back against its assembly, run the gates, push,
and message the merger (local_0b8c3661-1e68-4627-bcac-1fd036770677): "ready writer/card-b <hash>: what it holds",
with any new symbols.csv rows.

## State

- Bank 04: 100% filed (every routine of the CD player's program in assembly and typed C). Bank 17: another
  writer's.
- Files: player_main.c ($4000 start and $4006 main loop, the two end checks, the dispatch through
  CardPlayerCommands), player_skip.c (pause, forward with its entries $43DF and $43F9, back, fast forward, $4624,
  rewind, the fade's step), player_shuffle.c (the draw $4BE6 and the drawing $4C26, ex_rnd(0) with the reason in
  their headers), player_command.c (play $4106 and $4154; player_play_current split at its entries $416E and
  $4195; $4A09 to the disc or the reset, $55E8 to bank 17 through card_start_program17).
- Fast forward and rewind hand over to each other by JMP while I is held; the C runs that as a loop
  (seek_run in player_skip.c) so that holding the button does not deepen the C stack.
- bankdraft.py: a call into a window another bank was just mapped into (bank 04's `tam #$40` of bank 1, then
  `jsr $CB30`) is named by the one filed routine at that address in another bank.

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

## Left

- reset.c: card_reset's JMP to $4000 calls player_main (done). card_start_program17's JMP to $4000 of bank 17
  keeps call_original_at(0xE137, $4000) until bank 17's $4000 has C (bank 17's writer).
- Nothing else is left in bank 04.

## Commands

0 play ($4106), 1 pause ($4301), 2 stop ($435D, filed), 3 back ($44D6), 4 forward ($43DA), 5 rewind ($468F),
6 fast forward ($45B6), 7 leave for the disc ($4A09), 8 leave for bank 17 ($55E8), 9 time display ($4981, filed),
$A fade out, $B add to program, $C clear program, $D intro scan, $E repeat, $F A-B span, $10 play order,
$11 auto pause (all filed); $12-$1B the digits ($4BA9, filed).

## Bank 17 belongs to another writer (writer/card-17)

## Ruling: ex_rnd's V (Jeff, 2026-11-28: "Not game state")

At 04:4BE6 and 04:4C26 the caller's V reaches only the flags byte ex_rnd pushes; it lies below the stack pointer
after the call and nothing reads it. A stack byte nothing reads is not game state (the same ruling as the block
moves' pushed registers), so V is not threaded through the main loop: the C passes V clear, and the routine's
header says that V is not carried and why. If you find anything that does read that byte, from the bytes, the
ruling falls and V is threaded to that reader.
