# The contract

`docs/api.md` is the contract between a game and the engine. `NPCE_VERSION_MAJOR`, `_MINOR` and `_PATCH` in `npce/npce.h`
say which version a build is; this one is 1.1: 1.0 with `npce_save_space` and `npce_save_list` added (`api.md` 8).

- A **major** release is the only one that may change or remove anything a game uses.
- A **minor** release may only add calls, settings, or fields at the end of a struct that a zeroed struct leaves off.
- A **patch** release fixes where the engine differs from what `docs/api.md` describes.

Every struct a game fills is zeroed to mean the default, and every default is the PC Engine's own look and sound, with
no limits. Every rule the API carries is stated in `docs/hardware-rules.md` with its source; a call never names a
register, an address, a port, a System Card entry or a disc.
