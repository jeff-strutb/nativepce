# The System Card records

`cards/` holds the PC Engine's System Cards as decompiled records: one folder a card, and the tools that read and
check them in `cards/tools`. A record is the evidence for what each of a card's entries did. It is what the
[System Card guide](system-card.md) is written from and what the optional modules are held to; it is not the shape of
anything native, and no part of the engine or a module reads a card or its image.

Today there is one: [`cards/super-3.0-j`](../cards/super-3.0-j), the Japanese Super CD-ROM² System 3.0, complete. Its
README holds what is particular to it: its banks and roots, its status, and which module call comes from which routine.
This document is the standard every record is held to, how a routine is filed, the tools, and how a further card is
added.

## Terms

No ownership of the reconstructed cards is claimed. Their code and data belong to their rights holders; the assembly
and C are a reconstruction of their work, recovered so that they rebuild the original bytes, kept for preservation. The
GNU Affero General Public License that covers the rest of the repository does not apply under `cards/`. What is the
maintainer's own there (the names, comments and notes in the records, and the tools in `cards/tools`) is dedicated to
the public domain under CC0 1.0 (`cards/LICENSE`). The full notice: [`cards/NOTICE`](../cards/NOTICE).

No card image ships. You supply your own, in `references/`, which is not tracked:

```
references/[BIOS] Super CD-ROM System (Japan) (En) (v3.0).pce
    SHA-1  79f5ff55dd10187c7fd7b8daab0b3ffbd1f56a2c     262,144 bytes
```

The image is needed only to check a record (its image gate and code map) and to hold a module to the record's own C
(`tests/modules`); the checks that need it say so and skip without it. The assembler is cc65's `ca65` and `ld65` at a
pinned commit, which `./setup.sh` fetches and builds into `tools/toolchains/`, installing nothing on the host. Changing
the pin means rebuilding every card image byte exact, so it changes deliberately and nowhere else.

## The standard

A card was written in assembly, so it has two decompilations, each exact in its own sense:

| | Exact when |
|---|---|
| **Assembly: byte exact** | the filed assembly, assembled in place, rebuilds the card's image: `cards/tools/image.py` gives 0 differing bytes |
| **C: behaviour exact** | the C does exactly what the assembly does, as its callers and the hardware see it |

A record is **done** when every routine the card's code map finds is filed to both. Cycle exactness is not the
standard: the C carries no instruction timing.

**Behaviour exact** means:

- Every RAM read and write, every hardware access, every push and pull, and every `TAM`, `CSL` and `CSH` the assembly
  makes, the C makes, where the assembly makes it, in its order and number. A compare reads its operand once. No value
  is kept in a C variable across a point where the assembly reads memory again. A read through a zero-page pointer
  reads the pointer each time the assembly does. Two memory reads never share one C expression.
- The registers and flags a caller can see when the routine returns are the assembly's.
- Every call the assembly makes, the C makes, to the callee's C, with the return address the assembly's call leaves.
- The C runs no original code of the card. A call into card code that has no C yet means the caller is not finished.
- A clock a routine leaves (`CSL`, `CSH`) and the interrupt flag are part of its behaviour.

**Proper C,** not instruction steps: typed parameters and return values, named fields, ordinary `if`, loops and calls.
Registers and flags appear only where a value really passes through them (a caller reads them, or a routine is entered
with them) and in the routine's `abi_` wrapper. Two rulings shape what is carried: a stack byte nothing reads is not
state (a register a routine only pushes and pulls back need not be carried, and its header says so), and an original
bug that would wreck the machine (a return through bytes left on the stack) is documented in the header, not
reproduced, while a bug that only gives odd but defined results is kept.

**No trial and error.** The writer knows the assembly and the C are right as they are written, because they are
written to the standard: the assembly is drafted from the image's own bytes, so its bytes are the original's by
construction, and the C is written from the assembly, each instruction's effect placed. A differing byte in the image
gate is a mistake in the filing (a wrong place or operand size), found from the listing and changed once.

## Measuring a record

- **The image gate** (`cards/tools/image.py`): every routine block under the card's `asm/` is assembled at its ROM
  offset and run address, every other byte is taken from the image, and the result must equal the image byte for byte.
  `--plant` changes one instruction and must fail.
- **The code map** (`cards/tools/cardmap.py`), worked out from the image alone, nothing run. Roots: the jump table's
  entries and the vectors (and, for 3.0, the code addresses the card itself stores in a RAM vector it jumps through).
  From them every branch, call and jump is followed, and jumps through tables in the ROM, read to the bound the code
  gives their index. The follower keeps what is known of the registers, the carry, a small stack, values at fixed RAM
  addresses and every MPR, so a jump into a bank window goes to the bank the code mapped there; it decodes stubs the
  card writes into RAM and runs. A byte is data when code reads it or no code path reaches it as an instruction; an
  opcode the HuC6280 does not define does not occur in code. `--check` compares every filed routine with the map.
- **M1** is the share of the card's code, every copy counted once, in routines whose C is finished: it reaches no code
  of the card through `call_orig` or `call_original_at` (a jump into the program the card runs, a constant in work RAM
  or a vector read from RAM at run time is the card's interface by design). **M2** is the share in routines that also
  have their assembly filed in names (no operand a raw address, and none a symbol named by its own address) and whose C
  file compiles. `cardmap.py --progress` measures both by bank, compiling each C file on its own, over the map's code
  and every filed routine, and redraws the card's progress pictures. So its total can exceed the map's own count of code
  found by the bytes a filed routine holds that the map misses: for 3.0, 31,965 B against the map's 31,956 B.
- **Copies are counted once.** Routines with the same bytes (at the same run address, where their code depends on it)
  are one: a later copy counts as done when the first is. The 3.0 card's copies are listed in its README.

## How a routine is filed

**Its place.** A routine is named by where it lies in the card's ROM: `@card BB:AAAA name`, the ROM bank and the
address it runs at. A card's code runs from ROM at fixed windows, so the bank and run address name it once.

**Its header,** the same above the assembly and above the C:

```
@card 03:CD3A mul_u8
WHAT IT DOES: what it is for, in the card's terms
HOW: how it does it
WAITS: no, or what it waits on and how deep its stack is there
Entry: what it reads in registers and zero page. Exit: what it leaves, the flags a caller can read included.
```

A routine nothing is known to reach says so, and is filed all the same.

**Its names.** Names are Hudson's where public notes give them, confirmed only by what the code does; otherwise they
say what the code proves. A name given by a public note that the code does not confirm is not used (3.0's $E066 is
`vec_return_only`, since the entry goes to an `RTS`). Every RAM address, port and ROM table has one name in the card's
one list, `config/symbols.csv`; `config/records.csv` says which names are fields of a record (an object table, a
channel, a parameter block). `cards/tools/ramnames.py` writes from them the assembly's include (`asm/include/ram.inc`),
the C's names (`cards/super-3.0-j/include/card_ram.h`) and one struct per record (`cards/super-3.0-j/include/card_ramtypes.h`, each member checked at
compile time to sit at its symbol's address). None of the three is edited by hand. A name made of its own address
(`CardZpE6`) is a placeholder, and a routine using one is not M2.

**The typed access layer** (`cards/super-3.0-j/include/card_access.h`). The C never writes an address. It names a field of a record,
and a macro makes exactly the reads and writes the assembly makes, in the order the macro names:

- `RD8(field)`, `RDS8`, `WR8(field, value)`: one access of a one-byte field (a wide field or a whole column does not
  compile);
- `INC8`, `DEC8`, `RMW8`, `LSR8`, `ASL8`, `ROR8`, `ROL8`: a read then a write of one byte;
- `RD16_LH`, `RD16_HL`, `WR16_LH`, `RD24_LMH` and their kin: a wide field, in the byte order the assembly accesses it
  (there is none without an order), and `RD16_LH2(lo, hi)` for two fields a routine treats as a pair;
- `RD8_PTR`, `RD8_PTR_Y`, `WR8_PTR_Y`: through a zero-page pointer, its bytes read where the assembly reads them;
- `COL(column)`, `RD8_IDX(base, slot)`, `WR8_IDX`: a body shared by several columns; `ADDR_OF(field)`: an address as a
  value, not an access.

A record is a struct laid at its original address, never instantiated or dereferenced. What the macros cannot catch:
the order a wide macro names must be the assembly's, a value kept in a variable is a missed read, and an index must be
a plain variable. A ROM table the code reads gets a symbol and a record of one member, read with `RD8_IDX(COL(...))`.

**The machine the C sees** (`cards/super-3.0-j/include/card.h`): `rd8` and `wr8` on logical addresses, `st0` to `st2`, `tma` and `tam`,
`cli`, `csl` and `csh`, an emulated stack at $2100 + S, `call_orig` and `call_original_at` for a call or jump into code
the card does not hold (the program it runs). Registers (`Cpu cpu`) are touched only by `abi_` wrappers and `_shim`
functions, where the C meets the assembly's calling convention. The card's public header, `cards/super-3.0-j/include/syscard.h`, is its
entries as typed functions, named as Hudson names them; a caller reaches the card only through it. For a native port
only the bodies of `RD8` and `WR8` change.

**Shapes the code takes, and how each is filed:**

- A call is a typed C function between frame helpers with the return address the assembly's call leaves
  (`CALL(ret, statement)` in the CD player's C); a tail jump gets no frame.
- `JMP (table,X)`: the C reads the word, low then high, and dispatches on its value, the table's last entry the
  default.
- An entry that falls into the next routine is filed as two, and the first's C returns the second's without a frame.
  A place another routine enters is its own `@card` routine; a block only its own routine reaches is a static helper,
  headed `/* From $XXXX: ... */`.
- Code that jumps back into a loop: the handler's body returns how it ended, and the loop is one C function (so
  holding a button does not deepen the C stack).
- A routine whose registers no caller reads is `void`, its `abi_` wrapper only calling it; flags are a `bool` or a
  small struct only where some caller branches on them. Before a register or flag is dropped, every call site in the
  image is checked, filed or not.
- Block moves the card builds in RAM have no ROM bytes of their own: the code that writes them is what is filed.
- Two routines with the same bytes: one is filed in assembly for its labels and its C calls the other's.

**Drafting.** `cards/tools/draft.py` and `cards/tools/bankdraft.py` draft a routine's assembly from the image with
operands named from the symbols, calls from the `@card` tags and branch targets as `name_atN`; an operand with no name
stops the draft until it has one. The C is written by hand, first, with its headers; the draft copies them above the
assembly. After drafting, the C is read back against the assembly. Then the image gate (0 differing bytes),
`cardmap.py --check`, and `cardmap.py --progress`, whose redrawn pictures are committed with the work.

## The tools

| Tool | What it does |
|---|---|
| `cards/tools/huc.py FILE --org ADDR [--offset N] [--len N]` | Decodes HuC6280 code into a listing for reading: the 65C02's instructions, the Rockwell bit instructions and Hudson's own; an opcode the chip does not define decodes as `.db` |
| `cards/tools/cardmap.py` | The static code map from the image alone; `--check` the filed routines against it; `--progress` M1 and M2 by bank, the pictures and the README's progress block |
| `cards/tools/image.py --image CARD --cc65 DIR --out DIR` | The image gate: the filed assembly in place against the image, 0 differing bytes or a failure; `--plant` must fail |
| `cards/tools/draft.py SPEC` | Drafts assembly blocks of given routines from the image with names, and the headers from the C's `//@@name` lines |
| `cards/tools/bankdraft.py OUT.s FILE.c name:bank:start:end ...` | Drafts the assembly of a C file's routines in a bank whose programs run from RAM windows, naming a call into a window by the routine filed there |
| `cards/tools/ramnames.py` | Writes `ram.inc`, `card_ram.h` and `card_ramtypes.h` from `symbols.csv` and `records.csv` |
| `cards/tools/typedrec.py` | The records file's format and its checks, and the C structs written from it (used by `ramnames.py`) |

## Adding a card

1. Place its image in `references/` and pin its SHA-1 in its README.
2. Make `cards/<card>/` with the same folders as 3.0's: `asm/` (with `include/`), `src/`, `include/`, `config/`,
   `docs/`, and a README holding what is particular to it.
3. Make its map: its jump table and vectors as roots, its banks and windows from its own reset. The tools take 3.0's
   folder today (`cards/tools/cardmap.py`'s `CARD`, `ramnames.py`'s `TOP`, `bankdraft.py`'s paths), so a second card
   first needs them to take the card's folder and image as an argument.
4. File every routine the map finds, to both standards, and measure it as above until M1 and M2 are 100% and the image
   gate gives 0 differing bytes.
5. Where its shared code differs from 3.0's in what a module carries, read the difference from the two records and
   settle it in the module (the plan, stage 11). The Japan and USA 3.0 cards, for one, differ in 11,210 bytes, in banks 00,
   01, 03, 04, 16 and 17 (hexadecimal, as the record numbers banks), so card code is card specific.

The cards the plan names to follow: CD-ROM² System 1.0, 2.0 and 2.1, the USA Super System Card 3.0, and the Arcade
Card's if its image differs from 3.0's. None has been begun, and none needs to be (the maintainer, 2026-11-30): System
Card 3.0 ran the earlier cards' games, the later cards add and do not replace, the Arcade Card is a 3.0 with more
memory, and the native equivalents are the engine's capabilities. Adding another card is optional preservation, done
by the steps above if it is ever wanted; no game's conversion waits on it ([`system-card.md`](system-card.md), the
other System Cards).
