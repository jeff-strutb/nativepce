# Bank 17 writer's handover, 2026-11-28

Branch `writer/card-17` (worktree `../rondo-card-17`, with `references` and `tools/toolchains/cc65` linked as
untracked inputs). Rebase onto origin/main before work and before each push; never merge main into it.

## State

- Bank 17 is a CD+G player (banks 17-1B at $4000, from $E133, which the CD player's command 8 reaches). Every routine
  the code map finds in it is filed, assembly and typed C: 121 blocks, M1 and M2 100% of 6,564 B. No
  call_original_at is left in bank 17.
- Files: `player17_start` (start, set-up, main loop), `player17_irq` (VDC handler), `player17_subcode` (CD handler,
  the ring, the Q subchannel, the deinterleave), `player17_decode` (P and Q parity, the instruction dispatch, the
  memory preset), `player17_tiles` (border preset, colour loads, tile blocks), `player17_scroll` (scroll preset and
  copy), `player17_menu` (the menu, the drive, the sprites); `include/player17.h`.
- Bank 00 entries split for bank 17's calls: `sat_put_sprite` (00:E643, inside ex_sprput) and `card_start_player`
  (00:E12C, inside card_reset). `card_start_program17` goes to `cdg_start`.
- Names: `CardCdg*` (symbols.csv), records `CardCdgZeroPage` (its record row is first in records.csv so its names are
  claimed before CardZeroPage's wide fields are checked; its pointers are byte pairs), `CardCdgTileRam`, `CardCdgRam`,
  `CardCdgTables`, `CardCdgSpriteTilesTable`. $3FBB/$3FC0 are bank 4's pad repeat bytes, same use.
- cardmap (by ruling): a pointer loaded from a table with an unknown index is read in entries as wide as the run of
  columns loaded with an index (the $4E8D list: key and word, to a key with bit 7 set); a call_original_at whose
  jump the map follows to card code from a ROM table leaves its routine unfinished.

## Open

- Jumps through the RAM user vectors in bank 00 (jump_user_irq1 and the like) still count as the program's: the map
  roots the values the card stores there (bank 17's $4202, $54D8; bank 4's $4FC1, $5008) separately, not as targets of
  those jumps. Whether those should count as card code is a question for a ruling.

## How it is filed

- Typed C as bank 04's, without Held: block moves (`cdg_move_up`, `cdg_move_alternate`) do not push the registers
  (stack bytes nothing reads: Jeff, 2026-11-28). An X a cd_* call only pushes is passed as 0 unless the code holds it.
- The assembly is drafted by a copy of `bankdraft.py` that prefers `CardCdg` names where an address has several,
  takes per-routine names ($0E is CardCdgVdcList in cdg_setup, CardCdgTileNumber in cdg_make_map, CardCdgPackTo
  elsewhere), and names a label outside its routine's block after the routine that reaches it. bankdraft.py itself
  takes the first name of an address, which for bank 17 is often bank 4's.
- A place another routine reaches is its own `@card` routine (5698, 56A1, 58C8, 59FF, 5AB0, 5B83, 5C81, 5D0E);
  a place only its own routine reaches lies in the block before it as a label (554A, 569E, 5BAC).
- $591C and $5922 are bank 4's player_bcd_increment and decrement byte for byte: filed as assembly only, for the
  labels; the C calls bank 4's.
