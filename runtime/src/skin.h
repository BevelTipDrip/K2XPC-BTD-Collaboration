// The engine's skinning (wws23, "Anim.Skinning"), done natively. KZ_SKIN=1. The job's own program still asks the job manager for its room and says at the end that it is done; at its last call before the work
// (+0x44 of the job's context) the work is done here and the program is left with nothing to do.
#pragma once
#include "spu.h"
#include <atomic>

struct SkinJob {
    SpuThread& s; u32 cx = 0, room[6] = {}; std::vector<u8> made; std::vector<std::pair<u32, u32>> parts; // KZ_SKIN_CHECK: what this makes, and where the program will put the same (address, size)
    SkinJob(SpuThread& s, const kz::SpuProgram& p, u32 offset);
    ~SkinJob();                                    // KZ_SKIN_CHECK: compares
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
extern const int skin_mode;
struct SkinNote { u32 dst, src, count, type, morphs, bones, job; u64 head[4], tail[4]; }; extern SkinNote skin_notes[1 << 16]; extern std::atomic<u32> skin_noted; // TEST
