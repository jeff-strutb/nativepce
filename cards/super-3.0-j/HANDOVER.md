# Card writer's handover, 2026-11-28 (fourth)

Branch `writer/card` (worktree `../rondo-card`), reported to the merger ("Rondo gates and runners cleanup",
local_0b8c3661-1e68-4627-bcac-1fd036770677). The card writer owns `syscard/config/symbols.csv` and `records.csv`: add
rows, run `syscard/tools/ramnames.py`, and put each row's evidence in the commit message.

## Where it stands

Card M1 80.8%: banks 01, 02 and 03 100%, bank 00 99.1% (banks 04 and 17 belong to other writers). 568 routines, image
0 differing, ccheck 0 failed. Everything in banks 00, 01 and 03 that the code map finds is filed, with the reset
(`reset.c`), cd_exec, the manager's loop and the jump table's $E000 and $E00F.

## What is left

- **`card_reset` and `card_start_program17` are not finished C**: each ends in a JMP to $4000, written as
  `call_original_at`. When the CD player's main (bank 4, $4000) and the bank $17 program's have C, replace the call
  at $E130 and the one at $E137 with them. `card_reset(y)` is what $E000 and a JMP into the reset call;
  `card_start_program17()` is $E133.
- **Lifting filed C to the typed-C rule** (below): `math.c`, and bodies in banks 00-02 that follow registers and flags.

## The rule for C, relayed by the merger after the work above

"No instruction-step code. Write typed C: parameters and return values, named fields, ordinary ifs and loops, with
registers and flags only in the abi_ wrapper where a caller uses them." Bank 3's math in `math.c` (MathRegs and flag
bytes passed through the bodies) was written before it and does not meet it; nor, likely, do other filed bodies that
follow registers and flags. None of that has been rewritten or surveyed. Check the rule against
docs/rondo/PLAN.md and PROCEDURE.md on origin/main before writing more C.

## How it is filed

- `syscard/tools/draft.py` now labels JMP and JSR targets inside a routine as it does branches.
- `syscard/tools/draft.py` drafts assembly from the image with names and puts the same headers into the C. Write the C
  first with `//@@name` lines, then run it. After drafting, read the C back against the assembly.
- A ROM table the code reads gets a symbols.csv row and a one-member record, read in C with RD8_IDX(COL(...)). Where the
  code indexes from below the table, the operand is written `Table-1,x`.
- A JMP (table,X): the C reads the word, low then high, and dispatches on its value (`psg_bios`).
- A routine whose registers no caller reads is `void`; its abi_ wrapper only calls it. Where a block move pushes a
  register, the routine takes it as an argument (`bm_load_graphics`).
- `JMP (table,X)` on a value only the card writes: the C switches on the table's word, its last entry the default.
- An entry that falls into the next routine is filed as two, and the first's C returns the second's without a frame.
- Code that jumps back into a loop: the handler's body returns how it ended, and the loop is one C function.
- BIT #imm sets N and V from the operand on the HuC6280 (MAME h6280: $89 uses the same bit()).
- `cardmap.py --progress` rewrites the root README's progress block and the two SVGs: commit them with the work.
