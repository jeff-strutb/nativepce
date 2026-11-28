# Card writer's handover, 2026-11-28 (fourth)

Branch `writer/card` (worktree `../rondo-card`), reported to the merger ("Rondo gates and runners cleanup",
local_0b8c3661-1e68-4627-bcac-1fd036770677). The card writer owns `syscard/config/symbols.csv` and `records.csv`: add
rows, run `syscard/tools/ramnames.py`, and put each row's evidence in the commit message.

## Where it stands

Card M1 63.7%, M2 63.7%: banks 01 and 02 100%, bank 00 98.3%, bank 03 38.5% (banks 04 and 17 are the second writer's).
486 routines, image 0 differing, ccheck 0 failed. Bank 3's backup memory manager is filed as typed C
(`bm_manager.c`, $CF9A-$DA4F).

## What is left

Before adding a symbols.csv row, check origin/main doesn't already name the address: both card writers add rows.

- **Bank 3's graphics routines, $C03C-$CD0F** (about 3,200 B). Entered only through $FE57: MPR6 saved, bank 3 mapped,
  `_DH` below $11 indexes the table at $FE70 through `JSR`/`JMP (table,X)`, MPR6 pulled. The pull overwrites A, N and Z,
  so a function's caller outside sees its X, Y, C and V (PLAN section 2: they are the original's).
  The table by number, from a first reading, not yet verified routine by routine: 0 $CAF3 set the map base
  ($2616-$2617) and a buffer pointer ($E4-$E5); 1 $CB07 forget the cached tile ($DE-$DF = $FF; inside 0); 2 $CBED give
  the base and buffer back; 3 $CAB2 a dot's VRAM address; 4 $C529 clear $4000 words from the base; 5 $C1A8 set a dot;
  6 $C2A2 read a dot's colour; 7 $C085 a straight or sloped line; 8 $C03C box outline; 9 $C067 box filled; 10 $C390
  and 11 $C448 flood fills (stack of coordinates through ($E4)); 12 $CB14 fill the background map; 13 $CB0E set the
  mode byte $2618; 14 $C7F4 and 15 $C6F0 draw a character (ex_getfnt through $CC1C, glyph at $2619); 16 $CC71 sets up
  and draws text from bank $1F at $BAE1. Shared: $C64F plot into a cached tile row, $C5D9 run of rows, $CA0E one
  character row's plane write, $CC00 and $CC0E sort the corners.
  Zero page $DC-$DF and $E0-$E5 and RAM $2616-$2645 need rows. Tables: $C000-$C03B (bit masks and row offsets).
- **The manager's main loop, $CF78-$CF99**: ends `JMP $E000`, so it is filed with the reset.
- **Bank 00**, last: the reset $E0F3-$E139, cd_exec $EBEC-$EC04, the graphics entry $FE57-$FE6F, and the jump table's
  $E000, $E00F and $E0DB. The reset jumps into banks 04 and 17, so it waits on the second writer's C.
- **Lifting filed C to the typed-C rule** (below): `math.c`, and bodies in banks 00-02 that follow registers and flags.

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
- A routine whose registers no caller reads is `void`; its abi_ wrapper only calls it. Where a block move pushes a
  register, the routine takes it as an argument (`bm_load_graphics`).
- `JMP (table,X)` on a value only the card writes: the C switches on the table's word, its last entry the default.
- An entry that falls into the next routine is filed as two, and the first's C returns the second's without a frame.
- Code that jumps back into a loop: the handler's body returns how it ended, and the loop is one C function.
- BIT #imm sets N and V from the operand on the HuC6280 (MAME h6280: $89 uses the same bit()).
- `cardmap.py --progress` rewrites the root README's progress block and the two SVGs: commit them with the work.
