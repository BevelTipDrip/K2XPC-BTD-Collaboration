// The geometry pass's list of commands written by two tasks. KZ_LIST_HALVES=1 (an experiment, off unless set). See halves.cpp.
#pragma once
#include "spu.h"

extern const u32 halves_on;                           // 0, or how many tasks (2 to 4)
// elf08 is loaded and about to run with these 16 bytes of arguments. More than 1: that many parts. all: the arguments of each, 16 bytes: the first's for this run, the others' for tasks to be added.
u32 halves_make(const u8* args, u8* all);
int halves_part(const u8* args);                      // part << 8 | number of parts, part from 1 on; 0: not one of ours
extern const u32 shadow_parts; u32 shadows_make(const u8* args, u8* all); // KZ_SHADOW_PARTS: the same for the sun's shadow maps (elf06)
bool shadows_later(const u8* args); constexpr int SHADOW_LATER = 1 << 20; // SpuThread::half of a part after the first
void halves_undo(const u8* all, u32 made, u32 parts); // only the first `made` tasks could be added: the last of them does the rest
