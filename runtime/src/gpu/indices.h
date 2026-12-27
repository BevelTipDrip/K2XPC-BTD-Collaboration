// Indices that stay in video memory (KZ_INDEX_KEEP=1). The level's index lists never change, yet in every frame each was read, turned round (they are big-endian), searched for its lowest and highest index, and sent to the card
// again: 1.8 million of them in a heavy view, 99.7 % the same as in the frames before. Here the finished list stays on the card, with what was found out about it, until the game writes to the memory it came from (watch.h).
// A list is kept from the second frame on that asks for it: what is made anew each frame comes from another place each time and never gets here. KZ_INDEX_CHECK=1: each list used again is also made anew and compared.
#pragma once
#include "vk.h"
#include "watch.h"

namespace rsx {
struct IndexAsk { u32 ea, count, stop, base, prim, wide, restart; };   // plain words, compared by their hash. ea: the first index; stop, restart: the index that begins a new strip; base: added to each
struct IndexKept { u32 lo, hi, count, off, from; u8 bytes, topo; u64 sum; }; // sum: of the indices, with KZ_INDEX_CHECK; lo, hi: before anything is subtracted; from: what is not in the stored numbers but in the addresses (lo, or the base); off: in kept_indices
extern Buffer kept_indices;
void indices_init();
const IndexKept* indices_kept(const IndexAsk& a);                       // null: not there; then indices_keep, if it is to be there from now on
void indices_keep(u32 ring_off, const IndexKept& k);                    // right after indices_kept has returned null for this list: it lies in the ring as it is to be kept
void indices_closing();                                                 // the batch is handed over: its copies go with it
void indices_checked(bool same);                                        // KZ_INDEX_CHECK
extern const bool index_check;
}
