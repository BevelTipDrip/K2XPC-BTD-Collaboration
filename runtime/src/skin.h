// The engine's skinning (wws23, "Anim.Skinning"), done natively (KZ_SKIN=0: by its own program). The job's own program still asks the job manager for its room and says at the end that it is done; at its last call before the work
// (+0x44 of the job's context) the work is done here and the program is left with nothing to do.
#pragma once
#include "spu.h"

struct SkinJob {
    SpuThread& s; u32 cx = 0, room[6] = {};
    SkinJob(SpuThread& s, const kz::SpuProgram& p, u32 offset);
    bool on() const { return cx; }
    // The program calls the job manager at `target`; run() does it.
    template <class F> u32 call(u32 target, F run) {
        if (!cx) return run();
        if (target == ls32(s, cx + 0x34)) { const u32 k = kz::spu_word0(s.c.r[4]); const u32 r = run(); if (k < 6) room[k] = (u32)_mm_extract_epi32(s.c.r[3], 2) >> 16 << 2; return r; }
        if (target == ls32(s, cx + 0x44)) work();
        return run();
    }
private:
    void work();
};
