# Second card writer's handover, 2026-11-28 (banks 04 and 17)

Branch `writer/card-b` (worktree `../rondo-card-b`). Rebase onto origin/main before work and before each push;
never merge main into it. After each batch, read every routine back against its assembly, run the gates, push,
and message the merger (local_0b8c3661-1e68-4627-bcac-1fd036770677): "ready writer/card-b <hash>: what it holds",
with any new symbols.csv rows.

## State

- Bank 04: 107 routines filed, 73.3%. Bank 17: another writer's.
- Bank 04 (with 05-08 at $6000-$DFFF) is the card's CD player screen.
- Filed since the ruling: player_shuffle_draw (04:4BE6, player_shuffle.c), with ex_rnd(0) and the reason in its
  header. Named: zero page $0E CardPlayerShuffleWhilePaused, the command table $40E2 CardPlayerCommands
  (CardPlayerCommandsTable, 36 bytes).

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

Everything left reaches the command dispatch ($40BC), whose table ($40E2) holds $4A09 (command 7) and $55E8
(command 8); those two end in the reset ($E000 / $E133), which has C only on origin/writer/card (reset.c:
card_reset 00:E0F3, card_start_program17 00:E133), not yet on main. A callee with no typed function leaves its
caller unfinished, so:
- $40BC (dispatch) calls $4A09 and $55E8 through the table.
- $4C26 (the shuffle's drawing) calls $40BC at $4C66.
- $4106 play and $4154 call $4C26 ($4160); $4301 pause calls $4BE6 then $43F9; $43DA forward ($43DF, $43F9)
  calls $4C26 ($440F); $44D6 back calls $4154 ($4552); $45B6 fast forward and $468F rewind (through $4624) jump
  to $43DF; $4710 fade step calls $43DF; the main loop $4000-$4091 calls $4092/$40A3 (both call $43DF) and $40BC.
Once the reset is on main: $4A09 and $55E8 with calls to its C, then the rest from the bottom up ($4C26 with
$40BC's dispatch, forward, pause, play, back, the two scans, the fade step, the main loop).

What was read for them: in $4C26 bit 0 of $0E chooses between running the buttons (all but 3-6) and going on
while paused, or two seconds. $4A09 ends `ldx #$FF : txs : jmp $4006` (the main loop's second entry) or, when
for some track from the first to the last bit 2 is set in the fourth byte cd_dinfo (_AL 2) leaves at $204C
(`tst #$04` at $4A9C), `jmp $E000`.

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
