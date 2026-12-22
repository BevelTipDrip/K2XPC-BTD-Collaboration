---
name: renderdoc-replay
description: Look inside K2XPC's frames - K2XPC's own recordings (KZ_CAPTURE, F9 with KZ_BUGS, replayed by rsxreplay and read with tools/rsxdump.py, rsxdraws.py, rsxstep.py) for the game's draws, and RenderDoc captures with the kb/tools/renderdoc scripts for our own Vulkan work (upscalers, frame generation, mod hooks). Includes the rule that colour channel order is checked, never assumed. Use before any capture or replay analysis.
---

# Frame recordings and RenderDoc replay (no game launch)

From MediEvil's renderdoc-replay skill (2026-11-19), rewritten for K2XPC on 2026-12-22. **Not run on K2XPC yet.**

## Which recording

- **The game's draws** (what the PS3 asked for, faithfulness, a wrong picture): K2XPC's own recordings first.
  `KZ_CAPTURE=file` (with `KZ_CAPTURE_FROM=flip`, `KZ_CAPTURE_FLIPS=n`) records the command stream and the memory it
  reads; F9 with `KZ_BUGS=dir` writes a picture, a two-frame recording and every colour surface. `rsxreplay FILE
  [--validate] [--shot PREFIX] [--until DRAW] [--surface EA,PITCH,W,H] [--scale N] [--window]` replays one without the
  engine; `tools/rsxdump.py`, `tools/rsxdraws.py`, `tools/rsxstep.py` read it; `tools/bench/replaycmp.sh HEIGHT`
  compares pictures with the reference build `build/ref/rsxreplay.exe` (`docs\RENDERER.md`, `docs\BUILD.md`).
  `KZ_DRAW_LOG=FIRST,LAST` logs each draw's state, numbered as `rsxreplay --until` counts them.
- **Our own Vulkan work** (an upscaler pass, frame generation, a mod hook, barriers around them): RenderDoc, with
  the scripts in `<workspace>\kb\tools\renderdoc\` (24 from MediEvil, unchanged).
- Recordings and captures hold game data: never in git, these docs or an upload.

## Before every replay

- **The game must not be running.** A replay loads the GPU for minutes and skews the user's run. Check right before
  each replay, not once per session: `Get-Process K2XPC, kz2 -ErrorAction SilentlyContinue` (PowerShell tool; empty =
  not running).
- Ask the user which recording shows what before guessing.

## Running a RenderDoc script

Each script runs inside qrenderdoc and takes its inputs from `RD_*` variables (header comment of each):

```bash
RD_CAPTURE='C:\...\x.rdc' RD_OUT='C:\...\scratchpad\x.txt' RD_EIDS=9318 \
  timeout 900 "/c/Program Files/RenderDoc/qrenderdoc.exe" --python '<workspace>\kb\tools\renderdoc\draw_io.py' >/dev/null 2>&1
```

Windows paths in the variables, output to the scratchpad. Python scripts of your own in the scratchpad go in a
subfolder (a stray `dis.py` once shadowed the standard library). `draw_io.py`'s `RD_SPV_DIR` expects shadPS4's cache
names; K2XPC's `KZ_SPV_DUMP=DIR` writes `HASH.vert.spv` and `HASH.frag.spv` instead.

| Question | Script |
|---|---|
| A draw's shaders, every bound image (view format and swizzle), buffers, targets, blend | `draw_io.py` (`RD_EIDS`) |
| Every draw with its shaders; a shader's draws | `shader_draws.py` (`RD_LIST=1`, or `RD_SHADERS`) |
| Which events touched a pixel, values before and after | `pixel_history.py` (`RD_PIXEL`, `RD_TARGET`) |
| Every use of one image or buffer | `resource_usage.py` (`RD_RESOURCE`) |
| A target after a draw, a texture a draw samples, raw bytes | `save_target.py`, `save_texture.py` |
| Pipeline state, samplers; render passes with pictures | `draw_state.py`; `pass_images.py` |
| Disassembly; per-instruction values at one pixel | `disasm.py`; `debug_pixel_values.py` |

## Channel order (MediEvil, 2026-11-19)

RenderDoc's pixel values, pixel history and saved PNGs show an image's **stored** channel order. Shaders often read
through views with a swizzle, so:

1. Read the swizzle: `draw_io.py` prints `fmt ... swizzle ...` per view and flags `<<< CHANNEL ORDER`.
2. A pass of ours that reads or writes a game image reads through the game's own view and writes in the order the
   game's shader writes.
3. Never claim an order from texel values or RenderDoc pictures: judge colours on screen or in the user's screenshots,
   and ask the user what a colour should be. Mixing maths on swapped channels shifts hues even when a pass-through
   looks right. K2XPC's own formats and swizzles: `docs\RENDERER.md`.
