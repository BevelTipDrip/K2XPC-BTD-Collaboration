// The rays of the sounds, of the game's logic and of the physics: elf04 (KdTreeSpu, Havok's), natively. KZ_KDTREE_NATIVE=1 (native.h; kb, kdtree-native).
//
// elf04 is a task: it takes jobs from the physics' queue until that is empty, and sleeps on a line in between. The queue, its lock and the waiting are left as they are translated. What is done here is what lies between: a whole job
// each, called from the program where it calls its own function for it. The local store sees nothing of it: the job reads and writes the game's memory where it lies.
//   04A58   casts rays. The job is that of the particles, word for word, so raycast_job.cpp does it. New are rays that want several answers (bullets: up to 4)
#include "native.h"
#include "raycast_job.h"
#include "hle.h"
#include <atomic>
using namespace kz;
using native::Call;

namespace {
bool cast(Call& a) { // r3: the job, in the local store. Its first 112 bytes are what raycast_job.cpp calls the parameters
    u8* const job = a.at(a.word(3)); const u32 rays = ld32(job + 20); const s32 n = (s32)ld32(job + 24), packets = (s32)ld32(job + 32); if (packets > 0 || n > 0x10000 || rays & 15) return false;
    if (n <= 0) return true; static thread_local std::vector<raycast::Answer> answers;
    if (!raycast::cast(job, g_mem + rays, (u32)n, answers, true)) { static std::atomic<u32> told{ 0 }; if (told.load(std::memory_order_relaxed) < 4 && told++ < 4) kz_log("KZ_KDTREE_NATIVE: a job of %d rays is left to the program", n); return false; }
    native::Job j(a.t, 0); raycast::write(j, rays, (u32)n, answers); return true;
}
const native::Add mine[] = { native::Function{ "elf04", 0x4A58, "KZ_KDTREE_NATIVE", "the world's rays, a job", cast } };
}
