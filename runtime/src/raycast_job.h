// The ray casts of the particles, natively, without a job around them (raycast_job.cpp): for the job itself, and for its pieces that other workers take (KZ_RAY_SPLIT, KZ_RAY_MEMORY; spurs.cpp)
#pragma once
#include "hle.h"
#include <immintrin.h>
#include <vector>

namespace native { struct Job; }
namespace raycast {
extern const bool on; // KZ_RAYCAST_NATIVE
struct Answer { // of one ray: what it met first
    __m128 normal; float t; u32 side, of, thing, name[8], named; bool says; // side to named: see Found there. What is not set the program leaves as it lies in its local store, here it is 0
    u32 hit = 0, most = 1, more = 0; // of the ray: how many answers it has, how many it wants; its first one is this, where the others are counts from here
    void store(u8* to) const; // 80 bytes, as the program writes them
};
// n rays (64 bytes each) with the job's parameters (112 bytes). False: something in there is left to the program; then nothing has been written. several: rays that want up to 16 answers are done, too; else they are left to the program.
bool cast(const u8* parameters, const u8* rays, u32 n, std::vector<Answer>& answers, bool several = false);
void write(native::Job& j, u32 rays, u32 n, const std::vector<Answer>& answers); // each ray's answers where it wants them, and then how many there are
}
