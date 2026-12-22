---
id: graphics-mod-hooks
kind: issue
title: "Hooks for graphics mods: ways to change what K2XPC draws"
state: open
opened: 2026-12-22
updated: 2026-12-22
cards: []
docs: []
---
## Now (2026-12-22)

From the fork's GitHub description (the user's words): "hooks for graphics mods, etc". Not started; what kinds of mod
(shader replacement, texture packs, post effects, overlays) is the user's to say.

Known from upstream's docs: every one of the game's 3,629 shader programs is translated from the player's copy
(README); shaders are packed into `programs.bin` (`docs\BUILD.md`) and the shipped pipeline list is `pipelines.k2x`
(`docs\K2XPC.md`); `KZ_SPV_DUMP=DIR` writes every shader module made. Upstream keeps the game
as the console drew it unless a setting says otherwise (STATUS.md on GitHub issue 57: "faithful by default"). A mod hook would have to keep that default.

Questions for the user: which mods first, and whether hooks are meant for upstream or for the fork only.

## Ruled out

None yet.

## Evidence

None yet.

## Timeline

- 2026-12-22: opened from the fork's description.
