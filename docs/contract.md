# The contract

`docs/api.md` is the contract between a game and the engine. `NPCE_VERSION_MAJOR`, `_MINOR` and `_PATCH` in `npce/npce.h`
say which version a build is; this one is 1.3. 1.2 was 1.1 (1.0 with `npce_save_space` and `npce_save_list`, `api.md` 8) with
`NPCE_ADPCM_BASE_MHZ` (6.4) and a replay's places in the picture's pixels (7) added, two corrections of the engine to
the document (`sample_bytes` counting ADPCM alone, 6.1; typed text kept only while text input is on, 7), and what the
document had left unsaid of `npce_pause` (1) and `npce_sprites_events` (3.4) said. 1.3 adds what nativeshvc gained up to its 6.41.3 and the PC Engine
has a use for: picture shaders with Cathode, run-ahead, the local network, lists drawn into images, pictures of lists
alone, smooth shades, the game's own sound, controllers' presses, and the rest `api.md` section 11 lists.

- A **major** release is the only one that may change or remove anything a game uses.
- A **minor** release may only add calls, settings, or fields at the end of a struct that a zeroed struct leaves off.
- A **patch** release fixes where the engine differs from what `docs/api.md` describes.

Every struct a game fills is zeroed to mean the default, and every default is the PC Engine's own look and sound, with
no limits. Every rule the API carries is stated in `docs/hardware-rules.md` with its source; a call never names a
register, an address, a port, a System Card entry or a disc.
