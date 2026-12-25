// KZ_PARTICLE_VERTEX=1 (an experiment, off unless set): the vertices of the particles, made natively
#pragma once
#include "spu.h"
constexpr u32 PARTICLE_VERTEX = 0x50F8; // of wws01
bool particle_vertex(kz::SpuContext& c, SpuThread& t);
