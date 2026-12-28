#include "indices.h"
#include "memory.h"
#include "../runtime.h"
#include <vector>

namespace rsx {
extern u64 stat_flips;
Buffer kept_indices;
// The buffer has two halves. One is filled from its start to its end; then the other begins anew, once the card is done with what it holds, and all that was in it is forgotten. So nothing is ever written where the card may still read.
static constexpr u32 HALF = 16u << 20, SLOTS = 1 << 16, WAYS = 8, TIRED = 12;
struct Entry { u64 key, pages, seen; IndexKept k; u32 turn; u8 half, kept, stores; }; // pages: sum of the generations of its pages when it was read; seen: the last frame that asked. A table of fixed size: one that grows does so in the middle of a draw
static Entry* table; static Entry* wanted; static u64 wanted_pages, used[2]; static u32 turn[2] = { 1, 1 }, now, pos; static std::vector<VkBufferCopy> copies;

void indices_init() { if (!index_keep) return; kept_indices = buffer_create(2ull * HALF, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false); table = new Entry[SLOTS]{}; }

const IndexKept* indices_kept(const IndexAsk& a) {
    wanted = nullptr;
    const u64 key = hash_bytes(&a, sizeof a) | 1; const u32 size = a.count * (a.wide ? 4 : 2); Entry* e = &table[(key >> 40) & (SLOTS - 1) & ~(WAYS - 1)], *old = e;
    for (u32 i = 0;; i++) { if (i == WAYS) { *old = {}; old->key = key; old->seen = stat_flips; return nullptr; } if (e[i].key == key) { e += i; break; } if (e[i].seen < old->seen) old = &e[i]; }
    const u64 before = e->seen; e->seen = stat_flips; bool hot;
    if (e->kept && e->turn == turn[e->half] && watch_arm(a.ea, size) && watch_sum(a.ea, size, false, hot) == e->pages && !hot) { used[e->half] = cur->id; return &e->k; }
    if (before == stat_flips || e->stores >= TIRED || !watch_arm(a.ea, size)) return nullptr;    // the first frame that asks, a list that keeps changing, or memory that is written all the time
    wanted_pages = watch_sum(a.ea, size, false, hot); if (!hot) wanted = e; return nullptr;      // (taken before it is read: a write from now on shows)
}
void indices_keep(u32 ring_off, const IndexKept& k) {
    Entry* const e = wanted; wanted = nullptr; if (!e || !k.bytes) return; const u32 n = (k.count * k.bytes + 3) & ~3u;
    if (pos + n > HALF) { const u32 o = now ^ 1; if (n > HALF || used[o] > batch_finished()) return; turn[o]++; now = o; pos = 0; } // (the card still reads there: again in a later frame)
    e->k = k; e->k.off = now * HALF + pos; e->half = (u8)now; e->turn = turn[now]; e->pages = wanted_pages; e->kept = 1; e->stores++; pos += n; used[now] = cur->id; copies.push_back({ ring_off, e->k.off, k.count * k.bytes });
}
void indices_closing() {
    if (copies.empty()) return;
    cur->pre.push_back([c = std::move(copies)](VkCommandBuffer cb) {
        vkCmdCopyBuffer(cb, ring.b, kept_indices.b, (u32)c.size(), c.data()); VkMemoryBarrier m{ VK_STRUCTURE_TYPE_MEMORY_BARRIER }; m.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; m.dstAccessMask = VK_ACCESS_INDEX_READ_BIT;
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0, 1, &m, 0, nullptr, 0, nullptr); });
    copies.clear();
}
}
