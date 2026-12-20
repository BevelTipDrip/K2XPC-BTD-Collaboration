free_trace.cpp: tests that found the Landing Bay crash of The Cruiser above 30 fps (docs/STATUS.md, 19 December 2026). Not built.
To use it: copy it to runtime/src, apply free_trace_runtime.patch (spu.cpp, spu.h, spurs.cpp, runtime.cpp, runtime.h, fs.cpp, gpu/texture.cpp) and
free_trace_hooks.patch (tools/ppurecomp/hooks.txt, runtime/game/k2xpc_game.def, exe_exports.txt) with `patch -p1` in port/, run the recompiler,
`cmake build/svc`, build kz2 and k2xpc_game, and run with KZ_FREE_TRACE=1. Undo all of it before a release: the hooks would reach players.

What it does:
- every block of the engine's main heap gets the time it was handed out and freed (per 16 bytes) and, when freed, the guest stack;
- 32 guard bytes behind every block, checked when it is freed and at a FATAL: says which blocks were overrun and who asked for them;
- every DMA of an SPU into main memory goes into a ring per SPU thread; one into a block handed out after the job began is logged at once;
- KZ_QUARANTINE=ms keeps freed blocks back that long (slow: about 15 fps);
- KZ_POSE_GUARD=1 puts the joints and matrices of poses at the end of pages (guest 0x10000000..0x18000000) with a page behind that cannot be
  written, so an overrun stops the game at the writer;
- when an SPU stops on a write: the steps of the animation batch that last sent matrices there (pose pushed, blend, joints stored, matrices,
  with joint counts and guest stacks), that batch's command list decoded, the SPU's last job starts, ends and large transfers, where the address
  is kept in its local store and in main memory, and dumps of local store, registers, the list and its skeletons in build/runs/dump_<pid>_*.
What it showed: no double free, no write into a freed block; the pose buffers overrun by the animation job wws24, which worked with the skeleton
of the job before because the job manager kept that input by the address of the list (fixed in runtime/src/game_fixes.cpp).
