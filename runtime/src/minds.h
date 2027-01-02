// The minds of the AI soldiers, spread over the frames between two ticks of the game's logic (minds.cpp, KZ_MIND_PIECES); tick.cpp says when.
#pragma once
#include "runtime.h"
#include <kz/ppu_context.h>
extern int kz_mind_frames;                              // in how many frames the part that starts now may be done, this one included (1: all at once)
bool minds_apart();                                     // it is switched on, for this tick
extern u64 kz_mind_start;                               // so long after the tick they start, ns (KZ_MIND_START); 0: in the next frame
void minds_tick();                                      // a tick begins (KZ_MIND_TURNS: its turn to be as it was, or not)
bool minds_left();                                      // soldiers of this tick still have to be done
void minds_go(PPUContext& ctx, u8* base, int pieces);   // the next of so many pieces; 1: all that is left
void minds_start();
