---
id: dev-game-paths
kind: issue
title: "Upstream's dev scripts find the game by fixed European names beside the checkout"
state: open
opened: 2026-12-22
updated: 2026-12-22
cards: []
docs:
  - building-and-tools.md
---
## Now (2026-12-22)

Found 2026-12-22: 35 of upstream's scripts (the Play `.cmd` files, `run.sh`, the suites in `tests\`, `tools\bench`,
`tools\package\make_package.sh`, `tools\spurecomp\run.sh`) open `../BCES00081/USRDIR/EBOOT.elf`, upstream's own European
update, relative to the code checkout; six also open the disc as `../Killzone 2  BCES00081` (two spaces). Only a few
take an override (`EBOOT` in `tests/ppu` and `tests/longjmp`, `KZ_DISC` in `tests/text`). The runtime itself needs no
such names (`fs_init` goes by the title ID in `PARAM.SFO`), and the package's launcher scans any folder names.

The user, 2026-12-22, on the game folders: "if this is unintuitive, reducing friction here is a potential win".

Meanwhile: two junctions with those names point at our USA copy ([building-and-tools](../docs/building-and-tools.md#game-files)),
so every upstream script runs unchanged.

Proposal, not started: the scripts take the update's `EBOOT.elf` (and the disc, where named) from one setting, with
upstream's path as the default, so a USA or Asian copy, or another layout, needs no renames or junctions. Small, the
same in every file, and a candidate for upstream ([upstream-contributions](upstream-contributions.md)). Before coding:
the user's go, and the name of the setting (`KZ_EBOOT` is not used by the runtime today; `KZ_DISC` already is).

## Ruled out

None yet.

## Evidence

- `grep -rln BCES00081` over `*.py *.sh *.cmd *.ps1` of the code at `f6c7467`: 35 files; `../BCES00081/USRDIR/EBOOT.elf`
  23 times.

## Timeline

- 2026-12-22: opened while laying out the game files; junctions made as the stopgap.
