# Readiness: what a first conversion starts from

**2026-11-30, API 1.2; now 1.3 (2026-12-29). NativePCE is ready for a first game to be converted onto it.** This page is the baseline for
that conversion: what the statement rests on, and what it does not mean. Converting a game is not this project's work
(the maintainer, 2026-11-30: "It's not nativepce's domain to do it"); it is done in the game's own repository, and what
it finds wrong or missing here comes back here.

## What it rests on

- **Every engine stage of the plan is built** ([native-engine-plan.md](native-engine-plan.md)): the picture with the
  SuperGrafx's second set, windows and orders; changes by line; the drawing pipeline; the PSG; ADPCM and the sample
  voices; music from WAV and FLAC files; input; saves; inspection.
- **What a game written for a System Card needs is written down:** [system-card.md](system-card.md) has every one of
  the card's 119 entries and commands with what replaces it, and each area converted before and after;
  [conversion-guide.md](conversion-guide.md) maps the hardware a game touched itself; `tools/npce-find-hardware` lists
  both in a game's C. Three optional modules stand for the card's shared code, each taking its data from the game.
- **Every call is held.** All 146 functions declared in the public headers are defined, and each is held by a check
  that fails on a fault planted for it (`tests/audit/audit.py`, part `api`).
- **The console's rules are held to the reference where the reference can be trusted:** 84 scenes, 56 COMPARE, 4
  DOCUMENT and 24 WITNESS ([checks.md](checks.md)).
- **It has been built and checked off the machine it was written on:** macOS on Metal and on Vulkan; Windows on
  Direct3D 12 and on Vulkan; Linux on a software driver and on a real graphics card; seen on the iOS Simulator and the
  Android emulator. The table of what was run on each is in the [README](../README.md).
- **It has been audited** against the plan's twelve principles ([audit.md](audit.md)), six of the findings closed and
  every decision the audit left ruled on by the maintainer.
- **The maintainer has listened** to both example games.

- **1.3 only adds.** A game written for 1.2 builds and plays the same; the scenes, held byte for byte, did not change. Its
  additions were run on this project's Mac alone (the README's table says what is still to run elsewhere).

## What it does not mean

- **No real game has run on it.** The two examples are small and were written for it. A conversion is its first true
  test and should be expected to find gaps: nativeshvc's API went through fifteen revisions as its two games were
  brought across, and this engine's first two example games found a whole part of the API declared and never built.
- **83 matters rest on a choice not yet settled** by a source or by the maintainer ([open.md](open.md)): rules the
  documents leave silent or dispute, and the engine's readings where they do. The maintainer has a real console and will
  test later; what is most worth running on it first is [console-tests.md](console-tests.md). Where the engine follows a
  document against the reference emulator, a real console may overturn it.
- **Timing within a line is the conversion's business,** by design. The engine draws what a game's table of values by
  line says; which line and column a console write reached is for the game's conversion to say.
- **Not run at all:** a real phone, a real controller, touch or a mouse on a device, a real machine's frame rate, a
  window on the Linux machine with the real graphics card, and Vulkan's validation layers.
- **Two things seen once and not explained:** the iOS Simulator showing black at stage 9, which has not recurred and
  whose cause was not found; and one Direct3D 12 run at stage 9 that ran long on a loaded virtual machine and passed
  when run alone.
- **Speed is measured, not guaranteed.** An idle picture meets the target taken from nativeshvc; for a busy picture the
  figures measured on one fast machine are accepted as they are (the plan, stage 16). Nothing has been measured on a
  slow machine.

## What a conversion should send back

Anything in a game that cannot be said through the API; any call that is awkward or surprising; any picture or sound
the engine gets wrong, with the smallest case that shows it; and any rule the game's own code proves about the
hardware. The engine is changed for every game, never for one: a gap found by a conversion is filled in the API,
properly, under [contract.md](contract.md).
