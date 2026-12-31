// Several particle systems in one job (KZ_PARTICLE_GROUPS; kb, particle-groups).
//
// An update of the particles is some 770 jobs: one for each part of each system (wws02), one for the light on each system (wws05), one for the vertices of each that has any (wws01). Done natively most of them take 1 to 3 us, and the job
// manager, which is still the translated program, takes 2.5 us from one job to the next. So the particles' manager (feeder.cpp) puts up to MOST parts on one job of wws02, and such a job does all that three kinds did:
//   1. the light on its systems, and each one's lock is given back   2. the updates   3. the count of what still runs goes down by as many: from here on the engine may take the update for finished   4. the vertices
// What is not known here in one of them gets the job that it would have had, as before.
//
// Such a job is a job of wws02 like any other (its first 48 bytes; the engine's own have 0 in the fourth word of their arguments, here it is where this lies). Behind it, all in the vertices' memory, as the jobs' commands always were:
//   +30 MAGIC, +34 how many, +38 the updates' list, +3C which one, +40 a light job without what is the system's own (B0 bytes), +F0 the list for light, +F4 which one
//   +100 for each part: where it was, where it is to go, its system if the light on that is to be worked out (else 0), 0, and the place of the system (16 bytes)
#pragma once
#include "native.h"

namespace particle_groups {
extern const u32 how; // 1: several in one job, and their light; 2: the vertices in the same job as the update. Both: 3
constexpr u32 MAGIC = 0x50475250, MOST = 16, HEAD = 0x30, LIGHT = 0x40, LIGHT_JOB = 0xB0, ENTRIES = 0x100, ENTRY = 32, SIZE = ENTRIES + MOST * ENTRY;
constexpr u32 PARTICLES = 256; // so many are enough for one job
// particle_vertices.cpp. known: is this one that is done natively, and is its light there? Nothing is written yet. It is kept under k (below MOST, for each worker) for make
bool vertices_known(native::Job& j, u32 k, u32 system, u32 view, u32 format);
void vertices_make(native::Job& j, u32 k);
}
