// KZ_SKIN_CARD: the graphics card works out the engine's skinned vertices (skin_card.h, glsl/skin.comp). On the console the SPUs did, and here the workers did it after them: 5 of 30 ms of a frame's work on a Steam Deck in
// a battle, and each vertex then went through the renderer's thread to the card once more. A mesh is made at the start of every batch that draws it, into the ring of the vertices: so nothing has to outlive a batch, and
// a mesh that the engine draws again later without a new job is made again from the same matrices.
#include "skinning.h"
#include "memory.h"
#include "../runtime.h"
#include "../rsx_backend.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace rsx {
#include "util_shaders.inc"
extern u64 stat_flips;
namespace {
constexpr u32 ROWS = 48u << 20; // bytes of matrices, some 1 MB a frame
VkDescriptorSetLayout set_layout; VkPipelineLayout layout; VkPipeline pipes[2]; VkDescriptorSet set; Buffer rows; SkinEntry* entries; // by a mesh's number, as skin_card.slots
std::unordered_map<u32, u32> places; u32 read;                              // KZ_SKIN_CARD=2: there are vertices where the mark would be, so meshes go by their address
struct Push { float scale[4], offset[4]; u32 src, dst, count, rows; };
struct Stats { u64 handed, made, vertices, lost; } stat, told; u64 compared, off_place, off_rest; float worst; int worst_rest;
float bits(u32 v) { float f; memcpy(&f, &v, 4); return f; } u32 bits(float f) { u32 v; memcpy(&v, &f, 4); return v; }
s32 whole(float v) { return (s32)(std::min(std::max(v, -1.f), 0.99999994f) * 2147483648.f); }
}

void skin_start(VkBuffer vertices, VkDeviceSize size) {
    const char* e = getenv("KZ_SKIN_CARD"); const int mode = e ? atoi(e) : 0; if (!mode) return;
    VkDescriptorSetLayoutBinding b[2]{}; for (u32 k = 0; k < 2; k++) b[k] = { k, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT };
    VkDescriptorSetLayoutCreateInfo li{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO }; li.bindingCount = 2; li.pBindings = b; VKC(vkCreateDescriptorSetLayout(vk.dev, &li, nullptr, &set_layout));
    VkPushConstantRange pc{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push) }; VkPipelineLayoutCreateInfo pi{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO }; pi.setLayoutCount = 1; pi.pSetLayouts = &set_layout; pi.pushConstantRangeCount = 1; pi.pPushConstantRanges = &pc; VKC(vkCreatePipelineLayout(vk.dev, &pi, nullptr, &layout));
    VkShaderModule m; VkShaderModuleCreateInfo mi{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO }; mi.codeSize = sizeof skin_comp; mi.pCode = skin_comp; VKC(vkCreateShaderModule(vk.dev, &mi, nullptr, &m));
    for (s32 k = 0; k < 2; k++) { VkSpecializationMapEntry me{ 0, 0, 4 }; VkSpecializationInfo sp{ 1, &me, 4, &k }; VkComputePipelineCreateInfo ci{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO }; ci.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO }; ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT; ci.stage.module = m; ci.stage.pName = "main"; ci.stage.pSpecializationInfo = &sp; ci.layout = layout; VKC(vkCreateComputePipelines(vk.dev, VK_NULL_HANDLE, 1, &ci, nullptr, &pipes[k])); }
    vkDestroyShaderModule(vk.dev, m, nullptr); rows = buffer_create(ROWS, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    VkDescriptorPoolSize ps{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2 }; VkDescriptorPoolCreateInfo dp{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO }; dp.maxSets = 1; dp.poolSizeCount = 1; dp.pPoolSizes = &ps; VkDescriptorPool pool; VKC(vkCreateDescriptorPool(vk.dev, &dp, nullptr, &pool));
    VkDescriptorSetAllocateInfo da{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO }; da.descriptorPool = pool; da.descriptorSetCount = 1; da.pSetLayouts = &set_layout; VKC(vkAllocateDescriptorSets(vk.dev, &da, &set));
    VkDescriptorBufferInfo bi[2] = { { vertices, 0, size }, { rows.b, 0, ROWS } }; VkWriteDescriptorSet w[2]; for (u32 k = 0; k < 2; k++) { w[k] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }; w[k].dstSet = set; w[k].dstBinding = k; w[k].descriptorCount = 1; w[k].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w[k].pBufferInfo = &bi[k]; } vkUpdateDescriptorSets(vk.dev, 2, w, 0, nullptr);
    entries = new SkinEntry[SkinCard::SLOTS]; skin_card.slots = new SkinCard::Slot[SkinCard::SLOTS]; skin_card.size = ROWS; skin_card.mode = mode; std::atomic_thread_fence(std::memory_order_release); skin_card.map = rows.mem.map;
    kz_log("KZ_SKIN_CARD=%d: the graphics card works out the skinned vertices%s", mode, mode == 2 ? ", and every 61st mesh is compared with the processor's" : mode == 3 ? ", by turns of two seconds" : "");
}

// The mesh with this number, if what belongs to it is still there: the last 16,000 meshes and 48 MB of matrices are, some 45 frames.
static SkinEntry* entry(u32 number, u32 base, u32 end, const u64 mark[2]) {
    SkinCard::Slot& s = skin_card.slots[number % SkinCard::SLOTS]; if (skin_card.handed.load(std::memory_order_acquire) - number > SkinCard::SLOTS - 512 || s.ready.load(std::memory_order_acquire) != number + 1) return nullptr;
    SkinEntry& e = entries[number % SkinCard::SLOTS]; if (e.number != number) { e.m = s.m; e.number = number; e.batch = 0; } return e.m.dst == base && !memcmp(e.m.mark, mark, 16) && base + e.m.count * 32 >= end && !skin_card.gone(e.m.rows) ? &e : nullptr;
}
SkinEntry* skin_find(u32 base, u32 end, bool& leave_out) {
    u64 mark[2]; memcpy(mark, g_mem + base, 16); u32 number;
    if (skin_card.mode != 2) { if (mark[0] >> 32 != SKIN_MARK || mark[1] != ~mark[0]) return nullptr; number = (u32)mark[0]; } // other vertices, or skinned by the processor
    else { for (u32 n = skin_card.handed.load(std::memory_order_acquire); read != n && skin_card.slots[read % SkinCard::SLOTS].ready.load(std::memory_order_acquire) == read + 1; read++) places[skin_card.slots[read % SkinCard::SLOTS].m.dst] = read; auto i = places.find(base); if (i == places.end()) return nullptr; number = i->second; }
    SkinEntry* const e = entry(number, base, end, mark); if (!e) { if (skin_card.mode != 2) { stat.lost++; leave_out = true; } return nullptr; }
    if (rsx_capturing()) { if (skin_card.mode != 2) skin_plain(e->m, g_mem + base); return nullptr; } // a recording has what is in memory: then the vertices, and no mark
    return e;
}
void skin_flip() {
    if (!skin_card.map) return; static u32 n; if (++n % 600) return; stat.handed = skin_card.handed.load();
    kz_log("KZ_SKIN_CARD: a frame %.0f meshes from the jobs, %.0f made by the card, %.0f thousand vertices; %llu draws left out so far, as what their mesh is made from was gone", (stat.handed - told.handed) / 600., (stat.made - told.made) / 600., (stat.vertices - told.vertices) / 6e5, stat.lost); told = stat;
    if (skin_card.mode == 2) kz_log("KZ_SKIN_CARD: %llu vertices compared: %llu off by more than 0.0001 in place (at most %.6f), %llu by more than 2 steps in the rest (at most %d)", compared, off_place, worst, off_rest, worst_rest);
}
void skin_made(const SkinRun& r) { cur->skins.push_back(r); stat.made++; stat.vertices += r.count; }

void skin_record(VkCommandBuffer cb, Batch& b) {
    if (b.skins.empty()) return;
    VkMemoryBarrier in{ VK_STRUCTURE_TYPE_MEMORY_BARRIER }; in.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; in.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &in, 0, nullptr, 0, nullptr);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set, 0, nullptr);
    for (u32 t = 0; t < 2; t++) { bool bound = false; for (auto& r : b.skins) if (r.type == t) { if (!bound) { vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipes[t]); bound = true; }
        Push p; memcpy(p.scale, r.scale, 32); p.src = r.src; p.dst = r.dst / 4; p.count = r.count; p.rows = (u32)(r.rows % ROWS / 16); vkCmdPushConstants(cb, layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof p, &p); vkCmdDispatch(cb, (r.count + 63) / 64, 1, 1); } }
    VkMemoryBarrier out{ VK_STRUCTURE_TYPE_MEMORY_BARRIER }; out.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT; out.dstAccessMask = VK_ACCESS_SHADER_READ_BIT; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, 0, 1, &out, 0, nullptr, 0, nullptr);
}

// The same on this side, one vertex after the other: for recordings, and what the tests compare with.
void skin_plain(const SkinMesh& m, u8* to) {
    const float* r = (const float*)(skin_card.map + m.rows % skin_card.size); const u8* v = g_mem + m.src; const u32 step = m.type ? 20 : 14;
    auto dot = [](const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    for (u32 i = 0; i < m.count; i++, v += step, to += 32) {
        float p[3], here[3], there[3], now[3][4], old[3][4]; for (u32 k = 0; k < 3; k++) p[k] = (float)(s16)(v[k * 2] << 8 | v[k * 2 + 1]) * m.scale[k] + m.offset[k];
        const float a = v[6] * (1.f / 255), b = v[7] * (1.f / 255), c = 1.f - (a + b); const float *x = r + v[11] * 24, *y = r + v[12] * 24, *z = r + v[13] * 24;
        for (u32 q = 0; q < 3; q++) for (u32 k = 0; k < 4; k++) { now[q][k] = x[q * 4 + k] * a + y[q * 4 + k] * b + z[q * 4 + k] * c; old[q][k] = x[12 + q * 4 + k] * a + y[12 + q * 4 + k] * b + z[12 + q * 4 + k] * c; }
        for (u32 q = 0; q < 3; q++) { here[q] = dot(now[q], p) + now[q][3]; there[q] = dot(old[q], p) + old[q][3]; st32(to + q * 4, bits(here[q])); st16(to + 12 + q * 2, (u16)(whole(here[q] - there[q]) >> 16)); }
        auto turned = [&](const u8* d, float* o) { float e[3]; for (u32 k = 0; k < 3; k++) e[k] = (s8)d[k] * 0.00787401571869850159f; for (u32 q = 0; q < 3; q++) o[q] = dot(now[q], e); const float l = 1.f / std::sqrt(std::max(dot(o, o), 1e-30f)); for (u32 q = 0; q < 3; q++) o[q] *= l; };
        float n[3]; turned(v + 8, n); for (u32 q = 0; q < 3; q++) st16(to + 18 + q * 2, (u16)(whole(n[q]) >> 16));
        for (u32 d = 0; d < 2; d++) { u32 w = 0; if (m.type) { turned(v + 14 + d * 3, n); w = (u32)whole(n[0] * 0.99951171875f) >> 21 | ((u32)whole(n[1] * 0.99951171875f) >> 10 & 0x3FF800) | ((u32)whole(n[2] * 0.9990234375f) & 0xFFC00000); } st32(to + 24 + d * 4, w); }
    }
}
void skin_compare(const u8* card, const u8* own, u32 count, u32 type) { // KZ_SKIN_CARD=2, and the tests
    for (u32 i = 0; i < count; i++, card += 32, own += 32) {
        u8 c[32]; memcpy(c, card, 32); float p = 0; int q = 0; for (u32 k = 0; k < 3; k++) p = std::max(p, std::fabs(bits(ld32(c + k * 4)) - bits(ld32((u8*)own + k * 4)))); for (u32 k = 0; k < 6; k++) q = std::max(q, std::abs((s16)ld16(c + 12 + k * 2) - (s16)ld16((u8*)own + 12 + k * 2)));
        if (type) for (u32 k = 0; k < 2; k++) { const u32 x = ld32(c + 24 + k * 4), y = ld32((u8*)own + 24 + k * 4); auto part = [](u32 v, int at, int n) { return (int)(v << (32 - n - at)) >> (32 - n); }; q = std::max({ q, std::abs(part(x, 0, 11) - part(y, 0, 11)), std::abs(part(x, 11, 11) - part(y, 11, 11)), std::abs(part(x, 22, 10) - part(y, 22, 10)) }); }
        compared++; off_place += !(p <= 1e-4f); off_rest += q > 2; worst = std::max(worst, p); worst_rest = std::max(worst_rest, q);
    }
}
u64 skin_differences() { return off_place + off_rest; } u64 skin_compared() { return compared; }
}
