// KZ_SKIN_CARD: see skinning.cpp and ../skin_card.h.
#pragma once
#include "vk.h"
#include "../skin_card.h"

namespace rsx {
struct SkinEntry { SkinMesh m; u32 number = ~0u, off = 0; u64 batch = 0; }; // off: added to an address of the mesh, its place in the vertex memory, while batch is the one that is being filled
void skin_start(VkBuffer vertices, VkDeviceSize size);
void skin_flip();
SkinEntry* skin_find(u32 base, u32 end, bool& leave_out);               // the mesh that begins at base; null: vertices like any others. leave_out: it was one, but what it is made from is gone
void skin_made(const SkinRun& r);                                       // the current batch makes it
void skin_record(VkCommandBuffer cb, Batch& b);
void skin_plain(const SkinMesh& m, u8* to);
void skin_compare(const u8* card, const u8* own, u32 count, u32 type); u64 skin_differences(), skin_compared();
}
