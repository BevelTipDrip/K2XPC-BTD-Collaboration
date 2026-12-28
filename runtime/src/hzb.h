// What lies behind something else is not drawn. The engine can hide only with volumes placed in a level, and only 2 of the game's 231 level files have any: in front of a wall 93 % of the solid draws were behind it.
// Here an object's box is held against the depth of a frame just drawn (gpu/farthest.cpp), seen from that frame's camera; that is two or three frames back, as the processor is ahead of the card.
// OCCLUSION CULLING in PC SETTINGS > GRAPHICS turns it on and off, at once. KZ_HZB=0, 1: the same for a run. KZ_HZB_CHECK=1 holds all that was left out against the depth of its own frame and logs what could have been seen.
#pragma once
#include "spu.h"
#include <immintrin.h>

namespace hzb {
bool on();
struct Camera { unsigned long long at = 0; /* when it was taken (ns) */ u32 frame = 0; float pos[3], f[3], r[3], u[3], tx, ty, nearest, inverse; }; // f, r, u: forward, right, up; tx, ty: tangents of half the angles of view; inverse: (far - near) / far
struct Hide { // everything needed to test the boxes of one frame
    u32 frame = 0, from = 0; Camera c; const float *level[5], *front[5]; const int* arms = nullptr; /* where the weapon is: first and last column and row */ int margin = 0; float walks = 0, moved = 0, turned = 0; /* since then: how far the eye has come, as cells for something one metre away; how far the view has turned, in cells */ bool left = false, right = false, bottom = false, top = false; // the sides where the new view shows more than the old one did
    bool hidden(__m128 lo, __m128 hi, int* cells = nullptr) const;
    bool hidden(const float (&box)[4][3], int* cells = nullptr) const; // its middle and the ways from there to three of its sides: a box that need not stand upright
};
void view(u8* block);                              // the block an elf13 is started with: if it is for the picture, its camera is kept and the frame's Hide made ready
const Hide* find(u32 frame);                       // null: hide nothing
void gone(const Hide& h, __m128 lo, __m128 hi); void gone(const Hide& h, const float (&box)[4][3]);    // KZ_HZB_CHECK=1: remembered, and held against the depth of its own frame when that comes
void tested(u32 boxes, u32 hidden, u32 parts);
}
