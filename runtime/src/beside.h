// The second thread of geometry and of the particle manager, and the third of geometry (Ash01Live; beside.cpp, spu_native.h: Halves, ParticleHalves).
#pragma once
#include "spu.h"
// While it lives, the program that starts on `t` may give parts of its work away. wanted: 0 no, 1 geometry (elf08), 2 the particle manager (wws03)
struct Second { bool mine = false; SpuThread& on; Second(SpuThread& t, int wanted); ~Second(); };
void second_log();                                                     // how it went in the last 600 frames
