# Killzone 2 native PC port - architecture

Approach: **static recompilation**. The shipped PPU (PowerPC) and SPU machine code is translated
ahead of time to C++ and compiled to x64. No interpreter or JIT runs the game's code. The original
engine logic is therefore preserved exactly. The console OS/library calls and the GPU command
stream are re-implemented natively (runtime/ and the Vulkan renderer).

No original game code or data belongs in source control: `generated/`, `gamedata/` and
`reference/` are derived locally from the user's own disc copy and are git-ignored.

## Inputs (never modify)
- Base target: `Killzone 2  BCES00081/PS3_GAME/USRDIR/EBOOT.elf` (v1.00, sha1 cae03c18..., self-contained
  with data_ps3.psarc). Update build `BCES00081/USRDIR/EBOOT.elf` (v1.29) comes second, since it also
  needs the .pspatch overlay.
- Main visual reference (supplied by the user 2026-12-14): `KILLZONE2_PS3.mp4`, 1920x1080, 240 min, 30 fps content doubled
  to 60. Decides effects, exposure, colour and 30 fps timing.
- Secondary: `KILLZONE2.MP4` (an emulator capture without visible motion blur, bloom or depth of field) for layout,
  materials and HUD only; the disc's `MOVIES/AttractMovie2..5` for effects. The shipped shaders outrank all footage.
  Evidence and limits: GRAPHICS.md section 6.

## v1.00 facts (verified)
- text 0x10230..0xBB5968; data segment VA 0xE50000 = file 0xE40000; entry OPD 0xE67E60
- OPD table 0xE67E50 size 0x42B08, 8-byte entries {code, toc}; a single TOC, 0xEB2958
- 237 `bctr`, GCC style jump tables placed right after the bctr: `lwzx r0,idx,tbl; extsw; add; mtctr; bctr`,
  with 32-bit offsets relative to the table address
- 23 embedded SPU ELFs, 342 imports over 23 libraries; SPURS jobs, Havok 5.0 SPU, EDGE, SCREAM
- Deferred renderer. SPU jobs named DeferredRenderingSPU and DeferredRenderingLightsSPU exist; whether they shade pixels
  or only build RSX command buffers is NOT verified (GRAPHICS.md section 4 argues for command buffers).

## Conventions
- Toolchain: clang-cl 19 + CMake + Ninja from VS 2022 BuildTools; C++20; baseline x86-64-v3 (AVX2/FMA, 2013+).
- Guest memory: 4 GB reservation, guest address = offset from `base`; contents stay big-endian.
- 128-bit registers are held fully byte-reversed, so lane arithmetic is native; guest word 0 = host lane 3.
- PPU functions: `void sub_XXXXXXXX(PPUContext& ctx, uint8_t* base)`. Tail calls use `[[clang::musttail]]`.
- PPU and SPU threads are real host threads; nothing is pinned to a fixed clock.
- An unimplemented instruction or import must fail loudly with its address or name. Never stub silently.

## Layout and ownership
| Path | What | Owner |
|---|---|---|
| tools/ppurecomp | PPU to C++ | native-recompiler |
| tools/spurecomp | SPU to C++ | native-recompiler |
| tools/psarc | archive reader | graphics-analyzer |
| tools/shaders | RSX program to SPIR-V | graphics-analyzer / native-recompiler |
| runtime/ | memory, threads, lv2, cell* libraries, renderer | native-recompiler / optimizer |
| docs/STATUS.md | verified state, known gaps | architect |

## Milestones
1. All PPU code recompiles and links; entry point runs natively up to the first imports
2. SPU programs recompile, verified against instruction semantics tests
3. lv2 + SPURS + file system: engine initialises and loads assets
4. RSX command stream to Vulkan; first frame, then menus, then in-game
5. Faithfulness pass against KILLZONE2.MP4
6. Resolution scaling, 60/120 fps (game-step audit), optimisation on low-end hardware

## Registers
`tools/ppurecomp/regs.cpp` keeps the registers of a PPU function in host variables (`L`); the context holds arguments, results and the stack pointer between functions. r14-r31 and their like in the context mean nothing outside the function that uses them. Runtime code that looks at such a register of a caller needs `[rN]` behind its line in hooks.txt. r2 and r13 always live in the context.
