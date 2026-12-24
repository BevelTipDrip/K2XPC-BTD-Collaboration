// The geometry pass's list of commands written by two tasks. KZ_LIST_HALVES=1 (an experiment, off unless set). See halves.cpp.
#pragma once
#include "spu.h"

extern const bool halves_on;
// elf08 is loaded and about to run with these 16 bytes of arguments. True: there are two halves now. args: those of the first, for this run; second: those of the other, for a task to be added.
bool halves_make(const u8* args, u8* first, u8* second);
int halves_part(const u8* args);                      // 1, 2: a half; 0: not one of ours
void halves_undo(const u8* first);                    // the second task could not be added: the first does it all
