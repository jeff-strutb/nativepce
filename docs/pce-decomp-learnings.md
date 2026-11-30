# PC Engine decompilation playbook

What decompiling for the PC Engine taught, written for whoever decompiles the next game for this machine and converts
it to NativePCE. The lessons come from two decompilations: the System Card 3.0 (Japan), which is in this repository
([`cards.md`](cards.md)), and a Super CD-ROM² game, Konami's *Akumajou Dracula X: Chi no Rondo* (Rondo of Blood), done
in a repository of its own, within which the card was first decompiled. Nothing of that game's code or data is here:
only the method, and what the hardware and the tools showed while it was used. It is only as long as that material
supports; where a lesson is the SNES's too, nativeshvc's own playbook says it at more length.

## 1. The standard: two decompilations

A PC Engine game was written in assembly, so it gets two decompilations, and each proves something different.

| | Exact when | What it proves |
|---|---|---|
| **Assembly: byte exact** | the filed assembly reassembles to the original (the disc's data track, or the card's image), 0 differing bytes | that every byte of the program is accounted for, with names, and that the reading of what is code and where it runs is right |
| **C: behaviour exact** | the C does exactly what the assembly does, as its callers and the hardware see it | what each routine means, in a form that can leave the machine |

**Done** is every routine of the program decompiled to both. There is nothing else: no tiers, gates, runners or
ledgers. Where the assembly and the C disagree, the assembly and the original bytes are right.

**No trial and error.** Nothing runs afterwards to tell the writer whether the assembly or the C is right, and no
emulator is run to find out. The assembly is drafted from the original's own bytes by the decoder, so its bytes are the
original's by construction; names and comments change no byte. The C is written from the assembly, each instruction's
effect placed: a writer who cannot say, for each instruction, where its effect is in the C has not finished the
routine. A differing byte in the image build is a mistake in the filing, found from the listing (a wrong place, run
address or operand size) and changed once. When analysis cannot settle something, the writer stops and asks.

Settle this standard before anything is timed or run. A standard that is a ladder of gates and runners invites a writer
to try things until a runner passes; one that says what exact means invites them to read.

## 2. The HuC6280 and its mapper

- **The processor** is a 65C02 with the Rockwell bit instructions (`RMB`, `SMB`, `BBR`, `BBS`) and Hudson's own: register
  swaps (`SXY`, `SAX`, `SAY`), clears (`CLA`, `CLX`, `CLY`), stores to the video controller (`ST0`, `ST1`, `ST2`), mapper
  transfers (`TAM`, `TMA`), block moves (`TII`, `TDD`, `TIN`, `TIA`, `TAI`), `TST`, `BSR`, `CSL`, `CSH` and `SET`. It
  defines 234 opcodes; the other 22 run as no-ops, so code does not use them, and a decode that meets one is reading
  data.
- **Flags that differ from the 65C02's:** `BIT` with an immediate operand sets N and V from the operand's bits 7 and 6,
  as `BIT` from memory does (the WDC 65C02 sets only Z); MAME's h6280 core is the witness (`$89` calls the same `bit()`).
  `CLA`, `CLX` and `CLY` leave the flags, so a routine ending in one shows the flags of the instruction before it. `TRB`
  and `TSB` set Z from the memory with A, and N and V from bits 7 and 6 of the memory as read.
- **The mapper:** eight MPRs map 8 KB banks of a 2 MB physical space into the 64 KB the processor sees. The I/O page is
  bank $FF, normally at MPR0 ($0000-$1FFF); work RAM is bank $F8, normally at MPR1, with the zero page at $2000 and the
  stack at $2100. On a CD system the CD unit's RAM is banks $80-$87 (64 KB) and the Super System Card's banks $68-$7F
  (192 KB); both 3.0 cards hold the first of each at $FFF4 and $FFF5 of their ROM, where a program reads them. A run
  address therefore names nothing on its own: the bank mapped into its window at that moment does.
- **The clock is state.** `CSL` and `CSH` switch the processor's speed, and a routine that changes it leaves it changed
  for its caller (the card's backup memory routines do). Treat it as you treat the interrupt flag: part of behaviour.
- **The assembler** is cc65's `ca65` and `ld65` (`.setcpu "huc6280"`), pinned, with a control program showing it encodes
  every one of the instruction forms exactly (910, agreeing with the project's own decoder). Its traps: a constant
  branch target in a relocatable segment is refused, so branches go to labels; `z:` and `a:` are needed everywhere to
  fix an operand's size except on `BBR` and `BBS`, which take none; `TMA` takes only a single MPR bit or 0, so any other
  `TMA` is written as bytes; an absolute `.include` never opens, so includes are relative to a root given with `-I`.

## 3. A CD game: code on a disc, at run addresses that overlap

A HuCard's code sits in ROM at fixed windows; a CD game's does not. The System Card reads the disc's first sectors and
runs the game's boot program from RAM, and the game's own loader reads everything else into RAM banks through the
card's read entries. Pieces of the program are read into the same banks at different times.

- **Name a routine by where it lies on the disc** (its sector and offset) and say where it runs (bank and address). A
  run address alone is ambiguous. Calls into an overlay window go to the routine resident there, settled from the
  loader's calls, not to one file's copy.
- **What loads where** is read from the loader, not observed: each read names its sector, count and destination, and
  the tables that feed those reads give every piece's run address. Reading the boot program's and loader's calls by
  hand, then confirming once against the machine's memory, was enough.
- **The image is the data track's user data,** 2,048 bytes a sector. The sector layer (sync, header, EDC, parity) adds
  nothing; re-encoding every sector rebuilds the track byte for byte, so the bit-exact target is the user data. A disc
  may hold a second data track that copies the first: rebuild both from one.
- **Code is copied across the disc.** A CD game with little RAM keeps the same code in many places and loads whichever
  copy it needs; in the game this playbook comes from, about half the code-bearing chunks were copies. Before a routine
  is written, search for a finished match and reuse it: the same bytes at the same run address are the same routine;
  at a different run address only if none of its absolute operands point inside itself; the same instructions with
  absolute operands moved by the load address are one routine filed at two origins, one C, its assembly assembled at
  each so both copies stay byte exact. Count progress by distinct bytes, never by sectors.
- **Code built in RAM** (a block-move stub written and then called) has no bytes on the disc: file the code that writes
  it.
- **The drive takes time,** which the original may wait on. NativePCE has no drive at all (the plan, decision B): a
  converted game's data is its packaged files and its music is sound files, so the waits go with the reads.

## 4. Finding code by analysis, never by running

The code is found by analysing the image, not by running the game. A static code map does it for the whole program:

- **Roots:** the load's jump target, the vectors, the entries a jump table opens with, handler pointers the program
  gives the card, and, for a card, the code addresses it stores in a RAM vector it jumps through.
- **Follow every path:** branches, `BSR`, `JSR`, `JMP`, and `JMP (abs)` and `JMP (abs,X)` through tables in the image,
  read to the bound the code puts on the index. Keep what is known of the registers, the carry, a small stack, values
  at fixed RAM addresses and every MPR, so a jump into a window goes to the bank the code mapped there
  (`LDA #k : TAM`), and a call continues with the MPRs the callee leaves.
- **Decide code and data by use:** a byte is data when code reads it or sends it to a port, or when no path reaches it
  as an instruction. On every followed path there should be no undefined opcode, no `BRK`, and no instruction starting
  inside another: each is a sign the map has gone wrong.
- **Stubs the program writes into RAM** and runs are decoded from what the follower knows of their bytes.
- **Unreached code is still code.** Every routine is decompiled whether or not anything is known to reach it; the
  header says nothing is known to.
- **Measure two things:** M1, the share of code (each copy once) in routines whose C is finished, running no original
  code; and M2, those whose assembly is also filed in names and whose C compiles. Draw them by bank or disc area, so
  what is left is seen.

## 5. Filing a routine

1. **Check for a finished copy first** (section 3).
2. **Read it:** list the bytes at the run address with the decoder, and the code reachable from its entry. Write down
   what it does, its entry contract (registers, zero page, the MPR banks it expects) and its exits, before any C.
3. **File the assembly** in names, drafted from the image: every operand a symbol or a named base plus an offset, never
   a bare address. A byte with no name gets a name proposed, with its evidence, to the one owner of the list.
4. **Write the C** to the standard (sections 6 and 7), with the same header as the assembly: its place and run address,
   `WHAT IT DOES`, `HOW`, `WAITS` (no, or what it waits on and how deep its stack is there), its entry and exit.
5. **Build the image:** 0 differing bytes. **Compile every C file:** a file that does not compile cannot do what its
   assembly does; the errors and warnings that mean a fault (no declaration, no return value, an integer and a pointer
   mixed, a variable read unset) fail it, and so does anything one file uses that no file defines.
6. Read the C back against its assembly before it is merged.

**Names** are proven from the code, one name a use of an address. Public notes' names (Hudson's entry names) are used
where the code confirms them, and dropped where it does not. A name made of its own address is a placeholder; a routine
that uses one is not finished in names.

## 6. The access-order rule

On this machine an access is behaviour: reading a port changes the hardware, and a value in RAM may be changed by an
interrupt between two reads. So the C makes every access where the assembly makes it:

- every RAM read, write, push and pull in the assembly's order and number, hardware accesses the same;
- one read per compare: a `CMP` or `BIT` reads its operand once, and the C does not read it again for the branch;
- no value kept in a C variable across a point where the original reads memory again;
- two memory reads never in one C expression, whose order C leaves unspecified;
- a read through a zero-page pointer reads the pointer's bytes each time the assembly does, and `JMP [zp]` reads its
  pointer from RAM;
- the value a register holds at a store decides what is written: check the width and the source at each one.

A typed access layer makes this hard to get wrong: RAM is named as fields of records laid over the original layout,
and each macro makes exactly one access, or a read then a write, or a wide field's bytes in an order the macro names
(there is none without an order). The three mistakes it cannot catch are the order of a wide access (both orders
compile), a value kept across a re-read, and an index argument with an effect. [`cards.md`](cards.md) gives the macros.

## 7. The C's shape

- **Proper C,** not instruction steps: typed parameters and return values, named fields, ordinary `if`, loops and calls.
  A body written one call per instruction, or as a register file stepped instruction by instruction, says nothing a
  native port can use. Registers and flags appear only where a value really passes through them, and in the routine's
  `abi_` wrapper.
- **Calls** go to the callee's typed C between frame helpers, with the return address taken from the original's bytes,
  never counted. A tail jump gets no frame. A routine that drops its return address says so; its caller still frames
  the call.
- **A stack byte nothing reads is not state.** A register a routine only pushes and pulls back, or pushes where nothing
  reads it, need not be carried; the header says so. If anything is later found to read it, the ruling falls for that
  reader.
- **Bugs:** one that would wreck the machine (a return through bytes left on the stack) is documented in the header and
  not reproduced; one that only gives odd but defined results is kept.
- **Shaped for the native target:** records (an object slot, a sound channel, a save file) have their own types; tables
  in the image are read through one typed data layer, the bank a table is read in settled from the code that maps it
  before the read; each routine says whether it can wait.

## 8. The System Card is its own project

A CD game calls the System Card through a table of jumps at $E000, with arguments in eight bytes of zero page and the
registers. The card is not the game's, so it was decompiled as a project of its own, held to the same standard against
its own image, and the game reached it only through one interface header. That separation paid three times: the card's
record could move here whole; its routines are named once, by their place in its ROM (`@card BB:AAAA`), for every game
that calls them; and the guide that replaces it ([`system-card.md`](system-card.md)) is written from its code, not
from public notes. Card code is card specific: the Japanese and American 3.0 cards differ in 11,210 bytes over six
banks, so a game's record names the card it was decompiled against, and other cards are records of their own.

NativePCE keeps no card's interface. The record is the evidence for what each entry meant; a converted game calls the
engine's own capabilities, and only the card's real shared code (its PSG song player, font lookup and drawing) became
modules, held to the record's own C.

## 9. Converting the C to NativePCE

The decompilation's C still talks to the machine: `rd8` and `wr8` on the I/O page, `st0` to `st2`, `tam` and `tma`, the
card's entries, a register file and typed access to console addresses. Converting it is the
[conversion guide](conversion-guide.md)'s work:

1. `tools/npce-find-hardware` lists every hardware touch and every card call in the game's C, each with the row of the
   guide that replaces it.
2. Each hardware touch becomes the engine call that says what it meant: tiles, maps, sprites, the palette and changes
   by line for the video controller and colour encoder; voices for the PSG; the music code's tick for the timer
   interrupt; devices for the pad.
3. Each card call becomes what the [System Card guide](system-card.md) gives: an engine call, a module call, ordinary C,
   or nothing. A sector read becomes a packaged file; CD audio becomes the music player over sound files.
4. The sound driver, which already ran from an interrupt, becomes the game's music code on the audio thread.
5. The register file, the `abi_` wrappers, the flag helpers, the typed access macros and data at console addresses
   become ordinary C in the same pass; the bank switching goes, since memory is ordinary memory.
6. Speed that came from how long the work took, or from the drive, is set in the game's own code: the engine has no
   console speed.
7. The sound is held to the original's by voice events, recorded from both and compared (`tools/npce-check`), because
   the converted game's timing will not line up with the original's.

## 10. How the work was run

- One owner for each list of names and records; a writer who needs a row asks for it, with its evidence, and does not
  edit the list.
- Writers in their own worktrees and branches, never touching the same file; work that meets the standard is merged,
  and work that does not waits on its branch.
- Every ruling recorded with its date and its words, where the next writer will read it.
- A handover note after every batch: what is done, what is next, what was learned. Folded into the record's documents
  once the work is done.
- Claim nothing not done; commit messages say what changed and why, and nothing else.
