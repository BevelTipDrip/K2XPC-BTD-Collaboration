// The ray casts of the particles, natively, without a job around them (raycast_job.cpp): for the job itself, and for its pieces that other workers take (KZ_RAY_SPLIT, KZ_RAY_MEMORY; spurs.cpp)
#pragma once
#include "hle.h"
#include <immintrin.h>
#include <vector>

namespace raycast {
extern const bool on; // KZ_RAYCAST_NATIVE
struct Answer { // of one ray: what it met first
    __m128 normal; float t; u32 side, of, thing, name[8], named; bool hit = false, says; // side to named: see Found there. What is not set the program leaves as it lies in its local store, here it is 0
    void store(u8* to) const; // 80 bytes, as the program writes them
};
// n rays (64 bytes each) with the job's parameters (112 bytes). False: something in there is left to the program; then nothing has been written.
bool cast(const u8* parameters, const u8* rays, u32 n, std::vector<Answer>& answers);
}
