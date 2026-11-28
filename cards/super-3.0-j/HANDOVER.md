# Card writer's handover, 2026-11-28 (third)

Branch `writer/card` (worktree `../rondo-card`), reported to the merger ("Rondo gates and runners cleanup",
local_0b8c3661-1e68-4627-bcac-1fd036770677). The card writer owns `syscard/config/symbols.csv` and `records.csv`: add
rows, run `syscard/tools/ramnames.py`, and put each row's evidence in the commit message.

## Where it stands

`python3 syscard/tools/cardmap.py --progress`: card M1 49.3%, M2 49.3%. Banks 01 and 02 100%, bank 00 98.3%, bank 03
8.5%, banks 04 and 17 0%. 392 routines, image 0 differing, ccheck 0 failed.

## What is left

The merger has narrowed this area (2026-11-28) to banks 00, 01 and 03. Banks 04 and 17 belong to a second card writer on
`writer/card-b`: file no routines there. Both writers add rows to `syscard/config`: before adding one, check that
origin/main does not already name that address. The bank 00 routines that jump into banks 04 and 17 wait on that
writer's C.

- Bank 03 less its math (`math.c`, $CD10-$CEDC, done): the code ranges $C03C-$CD10, $CF78-$D06C, $D078-$D0C2, then
  pieces from $D2E7 to $DA50. It is entered by the reset (`JMP $CF78`) and by the entry at $FE57 (17 commands, a table
  at $FE70). It uses zero page $E0-$E5, which has no rows yet.
- Bank 00, filed last because each calls or jumps into the above: the reset $E0F3-$E139, cd_exec $EBEC-$EC04 (on a
  failed read it jumps to the reset), bank 3's entry $FE57-$FE6F (the same shape as psg_bios, but it restores no X or Y
  and A ends as the MPR6 bank pulled), and the jump table's $E000, $E00F and $E0DB.

## The rule for C, relayed by the merger after the work above

"No instruction-step code. Write typed C: parameters and return values, named fields, ordinary ifs and loops, with
registers and flags only in the abi_ wrapper where a caller uses them." Bank 3's math in `math.c` (MathRegs and flag
bytes passed through the bodies) was written before it and does not meet it; nor, likely, do other filed bodies that
follow registers and flags. None of that has been rewritten or surveyed. Check the rule against
docs/rondo/PLAN.md and PROCEDURE.md on origin/main before writing more C.

## How it is filed

- `syscard/tools/draft.py` drafts assembly from the image with names and puts the same headers into the C. Write the C
  first with `//@@name` lines, then run it. After drafting, read the C back against the assembly.
- A ROM table the code reads gets a symbols.csv row and a one-member record, read in C with RD8_IDX(COL(...)). Where the
  code indexes from below the table, the operand is written `Table-1,x`.
- A JMP (table,X): the C reads the word, low then high, and dispatches on its value (`psg_bios`).
- An entry that falls into the next routine is filed as two, and the first's C returns the second's without a frame.
- Code that jumps back into a loop: the handler's body returns how it ended, and the loop is one C function.
- BIT #imm sets N and V from the operand on the HuC6280 (MAME h6280: $89 uses the same bit()).
- `cardmap.py --progress` rewrites the root README's progress block and the two SVGs: commit them with the work.
