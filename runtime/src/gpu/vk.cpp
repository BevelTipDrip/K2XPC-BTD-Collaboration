// Vulkan device, memory, batches, recorder thread and swapchain. See vk.h for the threading rules.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../display_sync.h"
#include <windows.h>
#ifdef _WIN32
#include <psapi.h>
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include "vk.h"
#include "../cpus.h"
#include <cmath>
#include "../gcm.h"
#include "../runtime.h"
#include "../port_settings.h"
#include "counter.h"
#include "hdr.h"
#include "pipeline.h"
#include "watch.h"
#include <algorithm>
#include <array>
#include <map>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

#ifndef _WIN32
#include "sdl_start.h"
#include <SDL3/SDL_vulkan.h>
#endif
u64 gcm_frame_ns();
bool pace_on(); u64 pace_due(u64 world, u64 ready); void pace_note(u32 what, u64 value, u64 at = 0), pace_shown(u64 back, u64 held, u32 later, u64 starved); u32 pace_later(); extern std::atomic<bool> pace_short, pace_new_display; extern bool pace_hidden; // pacing.cpp
namespace rsx {
Device vk; std::atomic<u32> vk_errors{ 0 }; Batch* cur; Buffer ring, vmem; VkDeviceSize vmem_ring_base;
VkDescriptorSetLayout set_state, set_tex, set_capture; VkPipelineLayout pipe_layout; VkDescriptorSet state_set; u64 stat_waits, stat_wait_us;
static VkDebugUtilsMessengerEXT messenger;

static constexpr u32 RING_SIZE = 224u << 20, VRING_SIZE = 96u << 20, MIRROR_SIZE = 256u << 20, UBO_SLACK = 65536, BATCHES = 32;

// ---- memory: blocks per memory type, first fit. Images and buffers never share a block (bufferImageGranularity).
struct MemBlock { VkDeviceMemory m; u32 type; bool image; u8* map; VkDeviceSize size; std::map<VkDeviceSize, VkDeviceSize> free; };
static std::vector<MemBlock*> blocks; static std::mutex mem_mutex; static constexpr VkDeviceSize MEM_BLOCK = 64 << 20;
// One block for images is always there in advance, taken from the driver by a thread of its own: the driver is not asked for memory in the middle of a frame.
static std::thread spare; static std::atomic<bool> sparing{ false }, spare_refused{ false }; // refused: the card is full, and it is not asked again for something nobody needs yet
static void mem_spare(u32 type) { // with mem_mutex held. KZ_SPARE=0: without
    static const bool on = [] { const char* e = getenv("KZ_SPARE"); return !e || *e != '0'; }(); if (!on || spare_refused) return;
    for (auto* b : blocks) if (b->type == type && b->image && b->free.size() == 1 && b->free.begin()->second >= MEM_BLOCK) return; if (sparing.exchange(true)) return; if (spare.joinable()) spare.join();
    spare = std::thread([type] { VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; ai.allocationSize = MEM_BLOCK; ai.memoryTypeIndex = type; VkDeviceMemory m;
        if (vkAllocateMemory(vk.dev, &ai, nullptr, &m) == VK_SUCCESS) { std::lock_guard g(mem_mutex); blocks.push_back(new MemBlock{ m, type, true, nullptr, MEM_BLOCK, { { 0, MEM_BLOCK } } }); } else spare_refused = true; sparing = false; });
}
static Mem mem_take(const VkMemoryRequirements& r, VkMemoryPropertyFlags want, VkMemoryPropertyFlags prefer, bool image, bool may_fail = false) { // may_fail: nothing instead of the end of the game where the card is full
    std::lock_guard g(mem_mutex); u32 type = ~0u;
    for (int pass = 0; pass < 2 && type == ~0u; pass++) for (u32 i = 0; i < vk.mem.memoryTypeCount; i++) {
        auto f = vk.mem.memoryTypes[i].propertyFlags, need = pass ? want : want | prefer; if (r.memoryTypeBits >> i & 1 && (f & need) == need) { type = i; break; } }
    if (type == ~0u) kz_fatal(nullptr, "vulkan: no memory type with properties %X", want);
    auto fit = [&](MemBlock* b) -> Mem {
        for (auto [o, s] : b->free) {
            VkDeviceSize a = (o + r.alignment - 1) / r.alignment * r.alignment; if (a + r.size > o + s) continue;
            b->free.erase(o); if (a > o) b->free[o] = a - o; if (a + r.size < o + s) b->free[a + r.size] = o + s - a - r.size;
            return { b->m, a, r.size, b->map ? b->map + a : nullptr, b };
        }
        return {};
    };
    for (auto* b : blocks) if (b->type == type && b->image == image) if (Mem m = fit(b); m.block) { if (image) mem_spare(type); return m; }
    VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; ai.allocationSize = std::max(r.size, MEM_BLOCK); ai.memoryTypeIndex = type;
    VkDeviceMemory got = VK_NULL_HANDLE; if (const VkResult e = vkAllocateMemory(vk.dev, &ai, nullptr, &got); e != VK_SUCCESS) { if (may_fail) return {}; VKC(e); }
    auto* b = new MemBlock{ got, type, image, nullptr, ai.allocationSize, {} };
    if (want & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) if (const VkResult e = vkMapMemory(vk.dev, b->m, 0, VK_WHOLE_SIZE, 0, (void**)&b->map); e != VK_SUCCESS) { if (may_fail) { vkFreeMemory(vk.dev, got, nullptr); delete b; return {}; } VKC(e); }
    b->free[0] = b->size; blocks.push_back(b); return fit(b);
}
static void mem_give(Mem& m) {
    if (!m.block) return;
    std::lock_guard g(mem_mutex); auto& f = m.block->free; auto it = f.emplace(m.off, m.size).first;
    if (auto n = std::next(it); n != f.end() && it->first + it->second == n->first) { it->second += n->second; f.erase(n); }
    if (it != f.begin()) { auto p = std::prev(it); if (p->first + p->second == it->first) { p->second += it->second; f.erase(it); it = p; } }
    if (it->second == m.block->size && m.block->size > MEM_BLOCK) { vkFreeMemory(vk.dev, m.block->m, nullptr); blocks.erase(std::find(blocks.begin(), blocks.end(), m.block)); delete m.block; } // keep ordinary blocks for reuse
    m = {};
}
Buffer buffer_create(VkDeviceSize size, VkBufferUsageFlags usage, bool host, bool cached, bool both) {
    Buffer b; b.size = size; VkBufferCreateInfo ci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO }; ci.size = size; ci.usage = usage; VKC(vkCreateBuffer(vk.dev, &ci, nullptr, &b.b));
    VkMemoryRequirements r; vkGetBufferMemoryRequirements(vk.dev, b.b, &r);
    b.mem = mem_take(r, both ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT : host ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, cached ? VK_MEMORY_PROPERTY_HOST_CACHED_BIT : 0, false, both); if (!b.mem.block) { vkDestroyBuffer(vk.dev, b.b, nullptr); return {}; } // only with both
    VKC(vkBindBufferMemory(vk.dev, b.b, b.mem.m, b.mem.off)); return b;
}
void buffer_destroy(Buffer& b) { if (b.b) { vkDestroyBuffer(vk.dev, b.b, nullptr); mem_give(b.mem); } b = {}; }

static VkImageAspectFlags aspect_of(VkFormat f) {
    switch (f) { case VK_FORMAT_D16_UNORM: case VK_FORMAT_D32_SFLOAT: return VK_IMAGE_ASPECT_DEPTH_BIT;
    case VK_FORMAT_D24_UNORM_S8_UINT: case VK_FORMAT_D32_SFLOAT_S8_UINT: return VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT; default: return VK_IMAGE_ASPECT_COLOR_BIT; }
}
// A view in another format is wanted for one thing only: the same texels read or written as sRGB. An image made with VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT and nothing more may be viewed
// in every format of its size, and AMD's driver then cannot let the texture units read its compressed render targets (DCC): it has to unpack them at every change from target to
// texture. On an RX 6600 with driver 26.11.2 that step left blocks of 8x4 pixels with the contents from before the last draw (docs/RENDERER.md, 20 December 2026). Told which two
// formats there are, the driver treats the image as it does the render targets of every other program. The one other view the engine asks for, a colour surface read as two half
// floats, gets a copy in that format instead (surface_alias).
VkFormat format_twin(VkFormat f) {
    switch (f) { case VK_FORMAT_B8G8R8A8_UNORM: return VK_FORMAT_B8G8R8A8_SRGB; case VK_FORMAT_B8G8R8A8_SRGB: return VK_FORMAT_B8G8R8A8_UNORM; case VK_FORMAT_BC1_RGBA_UNORM_BLOCK: return VK_FORMAT_BC1_RGBA_SRGB_BLOCK; case VK_FORMAT_BC1_RGBA_SRGB_BLOCK: return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
    case VK_FORMAT_BC2_UNORM_BLOCK: return VK_FORMAT_BC2_SRGB_BLOCK; case VK_FORMAT_BC2_SRGB_BLOCK: return VK_FORMAT_BC2_UNORM_BLOCK; case VK_FORMAT_BC3_UNORM_BLOCK: return VK_FORMAT_BC3_SRGB_BLOCK; case VK_FORMAT_BC3_SRGB_BLOCK: return VK_FORMAT_BC3_UNORM_BLOCK; default: return VK_FORMAT_UNDEFINED; }
}
Image* image_create(const ImageDesc& d) {
    static std::atomic<u32> uid{ 1 }; auto* i = new Image; i->fmt = d.fmt; i->w = d.w; i->h = d.h; i->d = d.d; i->levels = d.levels; i->layers = d.layers; i->samples = d.samples; i->cube = d.cube; i->mutable_fmt = d.mutable_fmt; i->aspect = aspect_of(d.fmt); i->uid = uid++;
    VkImageCreateInfo ci{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO }; ci.imageType = d.d > 1 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D; ci.format = d.fmt; ci.extent = { d.w, d.h, d.d }; ci.mipLevels = d.levels; ci.arrayLayers = d.layers;
    ci.samples = (VkSampleCountFlagBits)d.samples; ci.usage = d.usage; ci.flags = (d.cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0) | (d.mutable_fmt ? VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT : 0);
    VkImageFormatListCreateInfo fl{ VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO }; VkFormat both[2] = { d.fmt, format_twin(d.fmt) };
    if (d.mutable_fmt && vk.view_lists && d.samples == 1) { i->listed = true; i->twin = both[1]; fl.viewFormatCount = both[1] ? 2 : 1; fl.pViewFormats = both; ci.pNext = &fl; if (!both[1]) ci.flags &= ~(VkImageCreateFlags)VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT; }
    const u32 fam[2] = { vk.family, vk.family ? 0u : 1u }; if (d.shared) { ci.sharingMode = VK_SHARING_MODE_CONCURRENT; ci.queueFamilyIndexCount = 2; ci.pQueueFamilyIndices = fam; }
    VKC(vkCreateImage(vk.dev, &ci, nullptr, &i->i)); VkMemoryRequirements r; vkGetImageMemoryRequirements(vk.dev, i->i, &r);
    i->mem = mem_take(r, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, true); VKC(vkBindImageMemory(vk.dev, i->i, i->mem.m, i->mem.off)); return i;
}
void image_destroy_now(Image* i) { for (auto& [k, v] : i->views) vkDestroyImageView(vk.dev, v, nullptr); vkDestroyImage(vk.dev, i->i, nullptr); mem_give(i->mem); delete i; }
VkImageView image_view(Image* i, VkImageViewType type, VkFormat fmt, VkImageAspectFlags aspect, u32 swizzle, u32 first, u32 levels) {
    if (!levels) levels = i->levels - first;
    u64 key = (u64)fmt << 32 | (u64)type << 28 | (u64)aspect << 24 | (u64)swizzle << 10 | first << 5 | levels; if (fmt != i->fmt && (!i->mutable_fmt || (i->listed && fmt != i->twin))) kz_fatal(nullptr, "view format %d of an image with format %d", fmt, i->fmt);
    if (i->view && i->view_key == key) return i->view; VkImageView& v = i->views[key]; i->view_key = key; if (v) return i->view = v;
    static const VkComponentSwizzle s[] = { VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_G, VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_A, VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_ONE };
    VkImageViewCreateInfo ci{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO }; ci.image = i->i; ci.viewType = type; ci.format = fmt; ci.subresourceRange = { aspect, first, levels, 0, i->layers };
    if (swizzle != SW_ID) ci.components = { s[swizzle & 7], s[swizzle >> 3 & 7], s[swizzle >> 6 & 7], s[swizzle >> 9 & 7] };
    VKC(vkCreateImageView(vk.dev, &ci, nullptr, &v)); return i->view = v;
}

// ---- batches
static Batch batches[BATCHES]; static u64 next_id = 1, finished = 0; static u64 ring_head, ring_tail, vring_head, vring_tail; static Buffer vstage;
// Where the processor can write straight into the card's memory, all of it ("Resizable BAR"), vertices, constants and indices are put there at once. Else they go through the computer's memory: the card copies the vertices at
// the start of each batch and draws nothing meanwhile (10 to 11 MB a frame in a fight), and fetches constants and indices from there while it draws. KZ_DIRECT=0: always the second way; 2: tests, on whatever card there is.
// From here on nothing may be read back from these buffers: a read takes some hundred times as long as from the computer's memory.
static bool direct;
u32 batch_least = [] { const char* e = getenv("KZ_PIECE"); return e ? (u32)atoi(e) : 160u; }(), batch_most = getenv("KZ_PIECE") ? batch_least : 512u;
// Each batch costs the card a stop of some 30 us at its seam, and at 100 draws each there were 40 of them in a frame of a fight: 1.2 ms. So one goes off when the card is about to run out of work, else draws are collected.
bool batch_wanted() { if (batch_least == batch_most) return true; batch_poll(); return cur->id - finished <= 3; } // two on their way to the card or in it: a third is made by the time the first is done
static std::deque<Batch*> work; static std::mutex work_mutex; static std::condition_variable work_cv, sent_cv; static std::thread recorder; static bool quit;
u64 batch_finished() { return finished; }
bool batch_busy() { return finished + 1 < cur->id; }
static void batch_open() { // next_id - 1 is the newest batch
    Batch& b = batches[next_id % BATCHES]; if (next_id > BATCHES) batch_wait(next_id - BATCHES);
    b.shown.wait(false); b.id = next_id++; b.cmds.clear(); b.draws.clear(); b.passes.clear(); b.fns.clear(); b.pre.clear(); b.uploads.clear(); b.set_writes.clear(); b.chores.clear(); b.chores_taken = b.chores_done = 0; b.pre_waits = false; b.query_count = 0; b.present = {}; b.submitted = false; b.ring_end = ring_head; b.vring_begin = b.vring_end = vring_head; cur = &b;
}
// ---- copies that are put off
static u64 settled;                                                    // all chores of the batches up to this one are done
static std::vector<u64> read_by;                                       // per 4 KB page of guest memory: the last batch with a chore that reads it
// On, for testing by the player (KZ_CHORES=0 turns it off). The engine may reuse memory as soon as the queue has read past a draw (the get pointer), without a label, and a copy put
// off until then could read what the engine has already written there. No such case has been seen (the white ground of 15 December was the IO mapping), and no gain was measurable either.
static bool chores_on = [] { const char* e = getenv("KZ_CHORES"); return !e || *e != '0'; }();
static void chores_run(Batch& b) { const u32 n = (u32)b.chores.size(); for (u32 k; (k = b.chores_taken.fetch_add(8, std::memory_order_relaxed)) < n;) { const u32 e = std::min(k + 8, n); for (u32 i = k; i < e; i++) b.chores[i].run(b.chores[i]); b.chores_done.fetch_add(e - k, std::memory_order_release); } }
static void chores_wait(const Batch& b) { const u32 n = (u32)b.chores.size(); for (u32 i = 0; b.chores_done.load(std::memory_order_acquire) < n; i++) if (i < 2000) _mm_pause(); else SwitchToThread(); }
// KZ_CHORE_CHECK=1: was the memory still what it was when the copy was put off? Says how late the copy came.
static const bool check = [] { const char* e = getenv("KZ_CHORE_CHECK"); return e && *e == '1'; }();
static void checked(const Chore& c) {
    static std::atomic<u64> all, wrong, worst; const double late = (gcm_time_ns() - c.when) / 1e6; all++; if ((u64)late > worst) worst = (u64)late;
    if (hash_bytes(c.src, c.n) != c.sum) { const u64 n = ++wrong; if (n <= 40 || n % 1000 == 0) kz_log("chores: %08llX, %u bytes (%s) changed before they were copied, %.1f ms late; %llu of %llu copies wrong", (unsigned long long)(c.src - g_mem), c.n, c.a ? "texture" : "vertices", late, (unsigned long long)n, (unsigned long long)all.load()); }
    else if (const u64 n = all; n % 200000 == 0) kz_log("chores: %llu copies, %llu wrong, at most %llu ms late", (unsigned long long)n, (unsigned long long)wrong.load(), (unsigned long long)worst.load());
    c.then(c);
}
void chore(const Chore& given) {
    // Pictures in memory that the game shares with the RSX (30000000 on: the frames of films) are copied at once: those pages cannot be protected (watch.cpp), so a new frame written over the old one goes unnoticed.
    const u64 src = (u64)(given.src - g_mem); if (!chores_on || (given.a && src >= 0x30000000 && src < 0xC0000000)) { given.run(given); return; }
    Chore c = given; if (check) { c.then = c.run; c.run = checked; c.sum = hash_bytes(c.src, c.n); c.when = gcm_time_ns(); }
    if (read_by.empty()) read_by.resize(1u << 20); const u64 at = (u64)(c.src - g_mem); for (u64 p = at >> 12; p <= (at + c.n - 1) >> 12; p++) read_by[p] = cur->id;
    cur->chores.push_back(c);
}
void chores_settle(u64 upto) {
    if (upto <= settled) return; const u64 end = upto < cur->id ? upto + 1 : cur->id; // not upto + 1 first: "all" is the largest number there is
    for (u64 id = std::max(settled, cur->id > BATCHES ? cur->id - BATCHES : 0) + 1; id < end; id++) { Batch& b = batches[id % BATCHES]; if (b.id == id && !b.submitted.load()) { chores_run(b); chores_wait(b); } }
    settled = std::max(settled, end - 1); if (upto < cur->id) return; for (auto& c : cur->chores) c.run(c); cur->chores.clear();
}
void chores_before_write(u32 ea, u32 size) { if (read_by.empty() || !size) return; for (u64 p = ea >> 12, e = ((u64)ea + size - 1) >> 12; p <= e; p++) if (read_by[p] > settled) { chores_settle(); return; } }
void (*batch_closing)();
void batch_submit() {
    if (batch_closing) batch_closing();
    cur->ring_end = ring_head; cur->vring_end = vring_head;
    { std::lock_guard g(work_mutex); work.push_back(cur); } work_cv.notify_one(); batch_open();
}
u64 stat_gpu_ns;
bool short_ways() { static const int way = [] { const char* e = getenv("KZ_SHORT_WAYS"); return e ? atoi(e) : 1; }(); return way == 1 || (way == 2 && !(gcm_time_ns() / 2000000000 & 1)); }
// KZ_GPU_PASSES=FROM,SECONDS[,FILE]: the GPU's time for each render pass and each group of copies (the time from the end of the one before), summed by target and size.
static constexpr u32 MARKS = 1024; static double marks_from, marks_for; static char marks_file[200] = "build/runs/passes.txt"; const bool marks_on = [] { const char* e = getenv("KZ_GPU_PASSES"); return e && sscanf(e, "%lf,%lf,%199s", &marks_from, &marks_for, marks_file) >= 2; }();
struct PassTime { u64 ns = 0; u32 n = 0, draws = 0; }; static std::map<std::array<u32, 5>, PassTime> pass_times; static u64 marks_t0 = gcm_time_ns(), marks_flips; static std::map<u32, const char*>* names;
static void marks_read(Batch& b) {
    extern u64 stat_flips; if (b.marks.empty()) return; const double now = (gcm_time_ns() - marks_t0) / 1e9; static u32 part; if (now < marks_from) { marks_flips = stat_flips; return; } // one file for each marks_for seconds: FILE, FILE.1, FILE.2 ..
    std::vector<u64> t(b.marks.size() + 2); if (vkGetQueryPoolResults(vk.dev, b.times, 0, (u32)t.size(), t.size() * 8, t.data(), 8, VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT) != VK_SUCCESS) return;
    u64 last = t[0]; for (size_t i = 0; i < b.marks.size(); i++) {
        const u64 m = b.marks[i]; std::array<u32, 5> key{ 0, 0, 0, 0, 0 }; u32 draws = 0; if (m >> 62 == 1) { auto& w = b.fn_names[m & 0xFFFF]; key[0] = w.second; static std::map<u32, const char*> seen; seen[w.second] = w.first; names = &seen; } else if (m >> 63) { const PassBegin& p = b.passes[m & 0xFFFF]; key = { p.target, p.depth, p.w, p.h, p.formats }; draws = (u32)(m >> 16 & 0xFFFF); }
        auto& q = pass_times[key]; q.ns += (u64)((std::max(t[i + 2], last) - last) * (double)vk.props.limits.timestampPeriod); q.n++; q.draws += draws; last = std::max(last, t[i + 2]); }
    if (now < marks_from + marks_for) return; const double frames = (double)(stat_flips - marks_flips); std::vector<std::pair<std::array<u32, 5>, PassTime>> v(pass_times.begin(), pass_times.end()); std::sort(v.begin(), v.end(), [](auto& x, auto& y) { return x.second.ns > y.second.ns; });
    const std::string file = std::string(marks_file) + (part ? "." + std::to_string(part) : ""); part++; marks_from += marks_for; marks_flips = stat_flips; pass_times.clear(); if (FILE* f = fopen(file.c_str(), "w")) { double all = 0; for (auto& [k, p] : v) all += p.ns; fprintf(f, "%.0f frames, %.3f ms a frame\n", frames, all / frames / 1e6); for (auto& [k, p] : v) if (!k[2] && k[0]) fprintf(f, "%7.3f ms  x%-6.2f  %s, line %u\n", p.ns / frames / 1e6, p.n / frames, names ? (*names)[k[0]] : "", k[0]); else fprintf(f, "%7.3f ms  x%-6.2f %7.1f draws  %s %08X depth %08X %ux%u, %u colour targets\n", p.ns / frames / 1e6, p.n / frames, p.draws / frames, k[2] ? "pass  " : "copies", k[0], k[1], k[2], k[3], k[4]); fclose(f); kz_log("gpu: pass times written to %s", file.c_str()); }
}
#ifndef _WIN32
static PFN_vkGetCalibratedTimestampsEXT calibrate;
#endif
static void retire_rest(Batch& b) {
    finished = b.id; ring_tail = b.ring_end; vring_tail = b.vring_end; auto d = std::move(b.done); b.done.clear(); for (auto& f : d) f();
}
static void retire(Batch& b) {
    if (marks_on) marks_read(b);
    if (u64 t[2]; vkGetQueryPoolResults(vk.dev, b.times, 0, 2, sizeof t, t, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) { b.times_were[0] = t[0]; b.times_were[1] = t[1]; u64 ns = (u64)((t[1] - t[0]) * (double)vk.props.limits.timestampPeriod); stat_gpu_ns += ns; timeline("gpu batch", (u32)(ns / 1000), (u32)b.id);
#ifndef _WIN32
        if (b.present.src && calibrate) { // when the screen could have this frame: the GPU's clock against the processor's, compared once a second (display_sync.cpp follows the screen with it)
            static u64 pair[2], next; if (const u64 now = gcm_time_ns(); now >= next) { next = now + 1000000000; VkCalibratedTimestampInfoEXT i[2]{ { VK_STRUCTURE_TYPE_CALIBRATED_TIMESTAMP_INFO_EXT, nullptr, VK_TIME_DOMAIN_DEVICE_EXT }, { VK_STRUCTURE_TYPE_CALIBRATED_TIMESTAMP_INFO_EXT, nullptr, VK_TIME_DOMAIN_CLOCK_MONOTONIC_EXT } }; u64 off; if (calibrate(vk.dev, 2, i, pair, &off) != VK_SUCCESS) { calibrate = nullptr; return retire_rest(b); } }
            const double done = pair[1] / 1e9 + (double)(s64)(t[1] - pair[0]) * vk.props.limits.timestampPeriod / 1e9; display_frame_done(done); if (static const bool log = getenv("KZ_PRESENT_LOG") != nullptr; log) kz_log("done %.6f", done); }
#endif
    }
    retire_rest(b);
}
void batch_wait(u64 id) {
    if (id >= cur->id) { if (id > cur->id) kz_fatal(nullptr, "waiting for a batch that does not exist"); batch_submit(); }
    while (finished < id) {
        Batch& b = batches[(finished + 1) % BATCHES];
        { std::unique_lock g(work_mutex); sent_cv.wait(g, [&] { return b.submitted.load(); }); }
        if (vkGetFenceStatus(vk.dev, b.fence) != VK_SUCCESS) {
            LARGE_INTEGER f, s, e; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&s); VkResult r = vkWaitForFences(vk.dev, 1, &b.fence, VK_TRUE, 10000000000ull);
            if (r != VK_SUCCESS) kz_fatal(nullptr, "vulkan: the GPU did not finish batch %llu (%d)", b.id, r);
            QueryPerformanceCounter(&e); stat_waits++; stat_wait_us += (e.QuadPart - s.QuadPart) * 1000000 / f.QuadPart;
        }
        retire(b);
    }
}
// Asked some 330 times a frame, and Mesa asks the system each time. The time stamp at the end of the batch is written just before the fence, and looking at that is a look at memory: only when it is there the fence is
// asked. (One left from the last use of the batch says yes too early: the fence has the last word.) KZ_ASK_FENCE=1: as before; 2: by turns, for measurements.
static bool may_be_done(const Batch& b) {
#ifdef _WIN32
    return true;                                                         // no call into the system there
#else
    static const int ask = [] { const char* e = getenv("KZ_ASK_FENCE"); return e ? atoi(e) : 0; }(); if (ask == 1 || (ask == 2 && gcm_time_ns() / 2000000000 & 1)) return true;
    u64 t; return vkGetQueryPoolResults(vk.dev, b.times, 1, 1, sizeof t, &t, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS;
#endif
}
void batch_poll() { while (finished + 1 < cur->id) { Batch& b = batches[(finished + 1) % BATCHES]; if (!b.submitted.load() || !may_be_done(b) || vkGetFenceStatus(vk.dev, b.fence) != VK_SUCCESS) return; retire(b); } }
// One batch more than it seems to need: a draw that is being put together may still carry the object into the next batch, if making room
// for its data submits the current one.
void release_later(std::function<void()> f) { cur->done.push_back([f = std::move(f)] { cur->done.push_back(f); }); }
void image_release(Image* i) { if (i) release_later([i] { image_destroy_now(i); }); }

static RingPtr take(Buffer& b, VkDeviceSize cap, u64& head, u64& tail, u32 size, u32 align, u32 phase) {
    u64 at = (head + align - 1) / align * align + phase; if (at % cap + size > cap) at = (at / cap + 1) * cap + phase;
    if (at + size - tail > cap) kz_fatal(nullptr, "gpu: upload ring overrun by %u bytes, ring_room() was not asked for enough", size);
    head = at + size; return { b.mem.map + at % cap, (u32)(at % cap) };
}
void ring_room(u64 bytes, u64 vertex_bytes) {
    // A draw may use what was put into a ring for an earlier one, if that is not far back (state.cpp, Put). So as much again behind the oldest batch in work stays as it is.
    constexpr u64 CAP = RING_SIZE - 2 * INDEX_AGAIN, VCAP = VRING_SIZE - 2 * VERTEX_AGAIN; if (bytes > CAP / 2 || vertex_bytes > VCAP / 2) kz_fatal(nullptr, "gpu: one operation needs %llu + %llu bytes of upload memory", bytes, vertex_bytes);
    auto fits = [](u64 head, u64 tail, u64 cap, u64 n, u64 most) { u64 at = head % cap + n > cap ? (head / cap + 1) * cap : head; return at + n - tail <= most; }; // counts the part lost by wrapping
    while (!fits(ring_head, ring_tail, RING_SIZE, bytes, CAP) || !fits(vring_head, vring_tail, VRING_SIZE, vertex_bytes, VCAP)) batch_wait(finished + 1);
    // The sum fits without wrapping or after one wrap, but single pieces may still straddle the end: skip the tail now.
    if (ring_head % RING_SIZE + bytes > RING_SIZE) ring_head = (ring_head / RING_SIZE + 1) * RING_SIZE;
    if (vring_head % VRING_SIZE + vertex_bytes > VRING_SIZE) vring_head = (vring_head / VRING_SIZE + 1) * VRING_SIZE;
}
RingPtr ring_alloc(u32 size, u32 align) { return take(ring, RING_SIZE, ring_head, ring_tail, size, align, 0); }
u64 vring_at() { return vring_head; } u64 ring_at() { return ring_head; }
RingPtr vring_alloc(u32 size, u32 phase) { RingPtr r = take(vstage, VRING_SIZE, vring_head, vring_tail, size, 4, phase); r.off += (u32)vmem_ring_base; if (direct) r.p = vmem.mem.map + r.off; return r; }

struct Use { VkPipelineStageFlags stage; VkAccessFlags read, write; };
static Use use_of(VkImageLayout l) {
    switch (l) {
    case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL: return { VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT };
    case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL: return { VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT };
    case VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL: return { VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT }; // the lights: depth read by the shaders and the test, stencil written
    case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL: case VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL: return { VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT, 0 };
    case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL: return { VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, 0 };
    case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL: return { VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_ACCESS_TRANSFER_WRITE_BIT };
    case VK_IMAGE_LAYOUT_GENERAL: return { VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT }; // written by a compute shader (post_hd.cpp)
    case VK_IMAGE_LAYOUT_UNDEFINED: return { VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, 0 };
    default: kz_fatal(nullptr, "image layout %d", l);
    }
}
static void barrier(VkCommandBuffer cb, VkImage i, VkImageAspectFlags a, VkImageLayout from, VkImageLayout to, VkImageLayout real_from, VkImageLayout real_to) { // real: what Vulkan is told (image_layout)
    Use f = use_of(from), t = use_of(to); VkImageMemoryBarrier b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER }; b.srcAccessMask = f.write; b.dstAccessMask = t.read | t.write; b.oldLayout = real_from; b.newLayout = real_to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.image = i; b.subresourceRange = { a, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS };
    vkCmdPipelineBarrier(cb, f.stage, t.stage, 0, 0, nullptr, 0, nullptr, 1, &b);
}
void image_use(Image* i, VkImageLayout to, bool will_write) {
    i->last_batch = cur->id; bool attachment = to == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL || to == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL || to == VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL;
    if (i->layout == to && (attachment || !(i->written || will_write))) { i->written |= will_write; return; } // attachments: the render pass has its own dependencies
    VkImage h = i->i; VkImageAspectFlags a = i->aspect; VkImageLayout from = i->layout; const VkImageLayout rf = image_layout(i, from), rt = image_layout(i, to); cmd_fn([=](VkCommandBuffer cb) { barrier(cb, h, a, from, to, rf, rt); }); i->layout = to; i->written = will_write;
}
static void upload_note(Image* i, Upload&& u) {
    u.i = i->i; u.aspect = i->aspect; u.from = i->layout; u.to = i->aspect & VK_IMAGE_ASPECT_DEPTH_BIT ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; u.waits = i->last_batch > finished;
    if (i->last_batch == cur->id) kz_fatal(nullptr, "gpu: upload to an image that this batch already uses");
    i->layout = u.to; i->written = false; cur->uploads.push_back(std::move(u));
}
void pre_upload(Image* i, std::vector<VkBufferImageCopy> regions) { Upload u{}; u.regions = std::move(regions); upload_note(i, std::move(u)); }
void pre_upload(Image* i, const VkBufferImageCopy& region) { Upload u{}; u.one = region; upload_note(i, std::move(u)); }

// ---- window and swapchain, owned by the recorder thread except for the message loop
static std::atomic<u32> win_size{ 0 }; static VkSurfaceKHR surface; static VkSwapchainKHR swap; static std::vector<VkImage> swap_images; static std::vector<VkSemaphore> sem_render; static VkSemaphore sem_acquire[BATCHES + 1]; static u32 swap_w, swap_h;
static bool fullscreen;
// The FPS counter is drawn over the picture in a pass of its own (counter.cpp): the swapchain's images are also attachments.
std::atomic<u32> present_height{ 0 }; static VkRenderPass over_rp; static std::vector<VkImageView> swap_views; static std::vector<VkFramebuffer> swap_fbs;
// DISPLAY MODE (PC SETTINGS > DISPLAY): a window, BORDERLESS (a window over the whole monitor, which Windows still composes; quick to switch away from) or FULLSCREEN (the same window, and the swapchain
// may take the monitor for itself: VK_EXT_full_screen_exclusive, ALLOWED; borderless is DISALLOWED). F11 and Alt+Enter switch between a window and the chosen kind for this run.
static std::atomic<int> window_mode{ 0 }; static std::atomic<bool> swap_again{ false }; static bool present_free; static bool exclusive_ok; static int exclusive_told = -1;
static PFN_vkGetPhysicalDeviceSurfaceCapabilities2KHR surface_caps2;
// The display driver may never come back from a call (GitHub issue 199, an RX 7900 XT, after it had stopped giving images back; K3XPC met the same on that PC, where it did once the window had been left). in_driver: until when a
// thread is given for the call it is in, 0: it is in none (the shower's, the recorder's). The window's thread looks; when one is late it minimises the window and brings it back, which takes the screen away from the driver and
// gives it back, as leaving the game by hand does.
static std::atomic<u64> in_driver[2]; static std::atomic<u32> window_away{ 0 }; static thread_local bool is_shower; struct InDriver { const u64 since = gcm_time_ns(); const char* what; InDriver(const char* name, u32 ms) : what(name) { in_driver[is_shower] = since + ms * 1000000ull; } ~InDriver() { in_driver[is_shower] = 0; if (const u64 took = gcm_time_ns() - since; took > 1000000000) { static std::atomic<u32> n; if (n++ < 20) kz_log("display: the driver took %.1f s for %s", took / 1e9, what); } } };
// HDR (hdr.cpp): the swapchain is HDR10 then, and the picture is drawn onto it with glsl/hdr.frag. With something laid over it (the FPS counter, trophies) both are put together first as without HDR, on `page`.
static bool swap_hdr, hdr_asked; static VkRenderPass hdr_rp, page_rp; static PFN_vkSetHdrMetadataEXT hdr_metadata; static bool colour_spaces; static float hdr_told; static struct { VkImage i; VkDeviceMemory m; VkImageView v; VkFramebuffer fb; VkDescriptorSet set; } page;
static bool lists_hdr() { if (!colour_spaces || !surface) return false; u32 n = 0; if (vkGetPhysicalDeviceSurfaceFormatsKHR(vk.phys, surface, &n, nullptr) || !n) return false; std::vector<VkSurfaceFormatKHR> f(n); if (vkGetPhysicalDeviceSurfaceFormatsKHR(vk.phys, surface, &n, f.data()) < 0) return false;
    for (auto& x : f) if (x.format == VK_FORMAT_A2B10G10R10_UNORM_PACK32 && x.colorSpace == VK_COLOR_SPACE_HDR10_ST2084_EXT) return true; return false; }
#ifdef _WIN32
HWND window;
static constexpr UINT WM_DISPLAY_MODE = WM_APP + 7, WM_PICTURE_SHAPE = WM_APP + 8, WM_AWAY = WM_APP + 9; constexpr UINT_PTR TIMER_LOOK = 71, TIMER_BACK = 72;
static void away_and_back(HWND h) { if (IsIconic(h)) return; window_away++; ShowWindow(h, SW_MINIMIZE); SetTimer(h, TIMER_BACK, 400, nullptr); }
static void driver_look(HWND h) {
    static u64 of, next; static u32 tries; const u64 now = gcm_time_ns(); u64 due = 0; for (auto& x : in_driver) if (const u64 d = x; d && now > d && (!due || d < due)) due = d; if (!due) return; if (of != due) { of = due; next = 0; tries = 0; }
    if (now < next || tries >= 5) return; next = now + 4000000000ull; tries++; kz_log("display: the driver does not come back from a call: the window goes away and comes back (%u)", tries); away_and_back(h);
}
static void set_fullscreen(HWND h, bool on);
static void apply_mode(HWND h, int m) { window_mode = m; set_fullscreen(h, m != 0); swap_again = true; kz_log("display: %s", m == 0 ? "a window" : m == 1 ? "borderless" : "fullscreen"); }
// A window takes the shape of the picture: its height stays, unless it would be wider than the screen.
static void window_shape(HWND h, int lines) {
    if (fullscreen || IsZoomed(h) || IsIconic(h)) return; MONITORINFO mi{ sizeof mi }; GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi); RECT c, r; GetClientRect(h, &c); GetWindowRect(h, &r); static int want, w0, h0; if (!lines) lines = want && c.right == w0 && c.bottom == h0 ? want : c.bottom; want = lines; // the height it had before a wide shape made it lower
    const float shape = picture_shape(); const int ex = (r.right - r.left) - c.right, ey = (r.bottom - r.top) - c.bottom, room = mi.rcWork.right - mi.rcWork.left - ex; int w = (int)(lines * shape + .5f); if (w > room) { w = room; lines = (int)(w / shape + .5f); }
    const int x = std::max((int)mi.rcWork.left, std::min((int)r.left, (int)mi.rcWork.right - w - ex)), y = std::max((int)mi.rcWork.top, std::min((int)r.top, (int)mi.rcWork.bottom - lines - ey)); SetWindowPos(h, nullptr, x, y, w + ex, lines + ey, SWP_NOZORDER | SWP_NOACTIVATE); GetClientRect(h, &c); w0 = c.right; h0 = c.bottom;
}
void picture_shape_post() { if (window) PostMessageW(window, WM_PICTURE_SHAPE, 0, 0); }
void display_mode_post() { if (window) PostMessageW(window, WM_DISPLAY_MODE, 0, 0); }
static void set_fullscreen(HWND h, bool on) { // a borderless window over the whole monitor
    static WINDOWPLACEMENT before{ sizeof before }; if (on == fullscreen) return; fullscreen = on;
    if (on) {
        MONITORINFO mi{ sizeof mi }; GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi); GetWindowPlacement(h, &before); SetWindowLongPtrW(h, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(h, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED);
    } else { SetWindowLongPtrW(h, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE); SetWindowPlacement(h, &before); SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED); }
}
std::atomic<bool> kz_bug_key{ false };                           // F9: record this moment for diagnosis (rsx_main.cpp)
bool (*kz_window_close)() = nullptr;                             // asks the game to quit; false when it cannot be asked yet
bool (*kz_window_message)(void* window, unsigned message, u64 w, s64 l, s64* result) = nullptr; // keyboard and mouse (kbm.cpp); true: dealt with
static LRESULT CALLBACK wnd_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if ((m == WM_KEYDOWN && w == VK_F11) || (m == WM_SYSKEYDOWN && w == VK_RETURN)) { if (!(l & 1 << 30)) { const int chosen = port_settings().display; apply_mode(h, fullscreen ? 0 : chosen ? chosen : 1); } return 0; }
    if (m == WM_DISPLAY_MODE) { apply_mode(h, port_settings().display); return 0; }
    if (m == WM_PICTURE_SHAPE) { window_shape(h, 0); return 0; }
    if (m == WM_AWAY) { away_and_back(h); return 0; }
    if (m == WM_TIMER && w == TIMER_LOOK) { driver_look(h); return 0; }
    if (m == WM_TIMER && w == TIMER_BACK) { KillTimer(h, TIMER_BACK); ShowWindow(h, SW_RESTORE); SetForegroundWindow(h); return 0; }
    if (m == WM_KEYDOWN && w == VK_F9) { if (!(l & 1 << 30)) kz_bug_key = true; return 0; }
    if (m == WM_SYSCHAR && w == VK_RETURN) return 0;             // no beep for Alt+Enter
    if (s64 r = 0; kz_window_message && kz_window_message(h, m, w, l, &r)) return r;
    if (m == WM_SETCURSOR && LOWORD(l) == HTCLIENT && fullscreen) { SetCursor(nullptr); return TRUE; }
    if (m == WM_SIZE) { win_size = (u32)l; return 0; }
    if (m == WM_CLOSE) { // the game gets five seconds to shut down in order; a second attempt ends it at once
        static bool asked; kz_log("window closed"); if (!asked && kz_window_close && kz_window_close()) { asked = true; std::thread([] { Sleep(5000); kz_log("the game did not quit in time"); fflush(nullptr); TerminateProcess(GetCurrentProcess(), 0); }).detach(); return 0; } fflush(nullptr); TerminateProcess(GetCurrentProcess(), 0); }
    if (m == WM_ERASEBKGND) return 1;
    return DefWindowProcW(h, m, w, l);
}
static void window_main(std::atomic<bool>* up) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); SetThreadDescription(GetCurrentThread(), L"window and input"); // the mouse and the keyboard come through here: the game's busy threads must not hold them up
    WNDCLASSW c{}; c.lpfnWndProc = wnd_proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"kz2"; c.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW); c.hIcon = LoadIconW(c.hInstance, MAKEINTRESOURCEW(1)); /* K2XPC's icon */
    if (!RegisterClassW(&c)) kz_log("window: RegisterClassW failed (%lu)", GetLastError());
    RECT r{ 0, 0, 1280, 720 }; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    window = CreateWindowExW(0, L"kz2", L"Killzone 2", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, nullptr, nullptr, c.hInstance, nullptr); if (!window) kz_fatal(nullptr, "window: the game window cannot be made (CreateWindowExW, %lu)", GetLastError()); display_window(window); window_shape(window, 720);
    const char* e = getenv("KZ_FOCUS"); ShowWindow(window, e && *e == '1' ? SW_SHOW : SW_SHOWNOACTIVATE); apply_mode(window, port_settings().display); SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED); SetTimer(window, TIMER_LOOK, 250, nullptr); *up = true; up->notify_all();
    MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
}
void set_window_title(const char* s) { if (window) SetWindowTextA(window, s); }
static void window_start(std::atomic<bool>* up) { std::thread(window_main, up).detach(); } static bool window_front() { return GetForegroundWindow() == window; }
static void window_leave() { const u32 away = window_away; PostMessageW(window, WM_AWAY, 0, 0); for (u32 i = 0; i < 100 && (window_away == away || IsIconic(window)); i++) Sleep(10); }
static void surface_make() { VkWin32SurfaceCreateInfoKHR si{ VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR }; si.hinstance = GetModuleHandleW(nullptr); si.hwnd = window; VKC(vkCreateWin32SurfaceKHR(vk.inst, &si, nullptr, &surface)); }
static void window_extensions(std::vector<const char*>& ext) { ext = { VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME }; }
#else
#include "window.inc"
static bool window_front() { return true; } static void window_leave() {}
#endif
// The driver may lose the window's surface (VK_ERROR_SURFACE_LOST_KHR). Vulkan's answer: a new surface for the same window and a new
// swapchain; the frame is skipped. (A surface lost every time meant no window at all: its class was not registered, see window_main.)
static std::atomic<int> surface_lost_in_a_row{ 0 };
// Pictures are shown by a thread of their own, so that each can go out at its time (pacing.cpp) without anybody waiting for it: the recorder hands over the image, the fence behind it says when the GPU is done.
// The queue may be used by one thread at a time (queue_lock), and the swapchain is the shower's. Whoever takes the swapchain away lets the shower finish first (show_all).
static std::mutex queue_lock, show_lock; static std::condition_variable show_cv; struct ToShow { u32 image; u64 world; Batch* b; u64 sent; /* how long its submit took, ns */ u32 later; bool here; /* handed over that much later on purpose (pacing.cpp); already done before the submit */ u64 starved; /* how long there was no image to draw into, ns */ }; static std::deque<ToShow> to_show; static bool show_busy, show_quit; static std::thread shower; static std::atomic<int> show_result{ 0 };
// It also asks for the images, one ahead: with a limit the display gives one back at a refresh, and the recorder, which asked itself, stood still that long.
struct Free { u32 image; VkSemaphore ready; VkFence came = VK_NULL_HANDLE; }; static std::deque<Free> free_images, coming; static bool fetch = false; static std::atomic<u32> acquire_at{ 0 }; static std::atomic<bool> in_turn{ false }; // in_turn: pictures wait for the refresh (FIFO)
// Until 31 Dec 2026 the graphics card itself waited (a semaphore) for the display to give the image back. When that never came, every later picture waited behind it, and the game ended after 10 s: "the GPU did not finish a picture"
// (issue 199). K3XPC's log from that PC shows the display stopping three times in an evening. So it answers to a fence, for which only the shower waits, and the recorder gets an image that is really free (`coming`: asked for, not free yet).
// None for a second: the shower makes a new swapchain. The old one is left alone, for waiting for it or taking it down may hang. The recorder does not wait meanwhile (stalled): frames are made and not shown, and the game goes on.
// From the second time in a row on the window goes away and comes back, and each frame is shown at once, without a queue in the driver (careful), until images have come for 10 s.
// by_semaphore: as before, on every card but AMD's for Windows. The trouble is not known elsewhere, and a fence costs a little (an image is ready 1 ms later with FIFO; 1 to 3 % at 500 frames a second). Intel's driver for Windows never signals it
// (K3XPC issue 35: black); one whose very first fence does not come within half a second goes over to semaphores.
// held: the recorder uses the swapchain (from looking at it until its picture is handed over), so nobody else may make a new one; taken: it has an image. making, rebuild: the shower is making one, or wants to. Under show_lock, but for
// failed (the next swapchain follows one that hung; whoever makes it reads it), careful and in_a_row (the shower's).
#ifdef _WIN32
static bool by_semaphore = false; // set before the shower starts, then the shower's
#else
static bool by_semaphore = true;
#endif
static std::vector<VkFence> spare_fences; static bool held = false, taken = false, making = false, rebuild = false, stalled = false, failed = false, careful = false, shower_gone = false; static std::atomic<u32> in_a_row{ 0 }; static std::vector<VkSwapchainKHR> left_alone; static std::atomic<u32> swap_count{ 0 };
// Tests: KZ_DISPLAY_DEAD=PICTURE,SECONDS,WHAT: from that picture on, for so long, WHAT (a sum) is dead: 2 the display gives no image back, 4 the driver does not come back from making the second swapchain after that until the window went away,
// 8 it never does, 16 as 4 but from showing a picture. KZ_GPU_WAITS=PICTURE: the graphics card waits for an image that never comes, as until 1.3.0. KZ_ACQUIRE_BY=fence or semaphore; KZ_FENCE_NEVER=1: a driver such as Intel's
static std::atomic<u32> pictures{ 0 };
static bool display_dead(int what) {
    static const char* const e = getenv("KZ_DISPLAY_DEAD"); if (!e) return false; static std::atomic<u64> from{ 0 }; static u32 at, parts = 2; static double secs; static const bool ok = sscanf(e, "%u,%lf,%u", &at, &secs, &parts) >= 2; if (!ok || !(parts & what) || pictures < at) return false;
    const u64 now = gcm_time_ns(); u64 none = 0; if (!from && from.compare_exchange_strong(none, now)) kz_log("test: the display is dead for %.0f s", secs); return (now - from) / 1e9 < secs;
}
static void test_hang(int what) { const u32 away = window_away; while (display_dead(8) || (display_dead(what) && window_away == away)) Sleep(1); }
// When a newer picture went out in place of what each image shows. Since pictures are held back for evenness (1.1.5) the next one is drawn soon after that, and a driver that calls an image free as it is replaced, not when the
// monitor has gone on, had us draw into what was still on the screen: specks and a dark line (GitHub issue 189, AMD). So the images that come back wait in line: SPARE of them are asked for ahead and the oldest is drawn into.
// On Linux the display's own driver is right and one ahead stays; so with FIFO, where more images would mean older pictures. KZ_SPARE=1: as before.
#ifdef _WIN32
static const u32 SPARE = [] { const char* e = getenv("KZ_SPARE"); return e ? std::clamp((u32)atoi(e), 1u, 4u) : 3u; }();
#else
static const u32 SPARE = 1;
#endif
static u32 ahead() { return in_turn ? 1 : SPARE; } static bool more = false; // under show_lock: there may be another one to be had. Asked for again after each picture shown, not all the time
static std::atomic<u64> replaced[16]; static u32 on_screen = ~0u; static std::atomic<u64> last_shown{ 0 };
static void (*test_wait)(u32); // tests: KZ_TEST_CAP=117q
// A driver with a frame limit of its own may take every picture at once and only give the images back at its rate (GitHub issue 198, AMD, 117 a second). Then all of them fill up with pictures that wait: with six images the screen was
// 71 ms behind, and nothing waits where pace_shown looks. So when there is hardly ever an image to draw into, a picture is handed over only when no more than `most` are out (the one on the screen and one that waits). Where that
// costs frames it is one more, then none of this. The wait counts as held back from outside, so that the engine finds the limit and keeps to its rhythm. KZ_GATE=0: as before.
static struct { u32 most, out, n, held; u32 hungry; u64 banned, ban = 10000000000ull, last; double before, sum; } gate; // the shower's; out: a bit for each image the display has
#ifdef _WIN32
static const bool gate_on = [] { const char* e = getenv("KZ_GATE"); return !e || *e != '0'; }();
#else
static constexpr bool gate_on = false; // not looked at there
#endif
static constexpr u32 MOST_ROOM = 4; static u32 room = 2; // how many the driver may have at least. A driver that keeps two for itself would give none back before it gets another, and each picture would wait in vain: then it is one more, and in the end none of this, until there is another swapchain
static void gate_seen(u64 now, u64 starved, u64 held) { // a picture went out
    const u64 took = now - gate.last; gate.last = now; if (!gate_on || in_turn) return; static u32 told; if (took > 150000000) { gate.n = gate.held = 0; gate.sum = 0; gate.hungry = 0; return; } // loading
    if (!gate.most && pace_short) { gate.n = gate.held = 0; gate.sum = 0; gate.hungry = 0; gate.before = 8e6; return; } // pacing.cpp looks after it
    gate.n++; gate.sum += (double)took; gate.held += held > 300000;
    if (!gate.most) {
        gate.hungry = gate.hungry << 1 | (starved > 300000); if (gate.n < 64) return; const double usual = gate.sum / gate.n; gate.n = gate.held = 0; gate.sum = 0;
        const double hz = present_free ? 0 : display_hz(); const bool monitor = hz > 0 && usual < 1.011e9 / hz; /* MAILBOX: more pictures than refreshes, and the images come back with those (menus, loading). That is no limit; 237 at 240 Hz can be one. Twice in a row, for a few long frames make the average of one look like that */ static double once; const bool again = std::fabs(once / usual - 1) < .01; once = std::popcount(gate.hungry) >= 28 && !monitor ? usual : 0;
        if (once > 0 && again && now > gate.banned && swap_images.size() >= 6) { gate.before = usual; gate.most = 2; if (told++ < 20) kz_log("display: finished pictures pile up in the driver at %.1f a second (a frame limit there?): no more than two are given to it", 1e9 / usual); }
        return;
    }
    if (gate.n == 16 && gate.sum >= 0) { gate.sum = -1; gate.n = gate.held = 0; return; } // the ones that were out already
    if (gate.n < 64) return; const double usual = (gate.sum + 1) / gate.n; const bool waits = gate.held > 32, slower = waits && usual > gate.before * 1.03; gate.n = gate.held = 0; gate.sum = -1;
    if (slower) { if (++gate.most > 3) { gate.most = 0; gate.banned = now + gate.ban; gate.ban = std::min<u64>(gate.ban * 4, 600000000000ull); } gate.sum = 0; if (told++ < 20) kz_log("display: that costs frames (%.1f a second): %s", 1e9 / usual, gate.most ? "one more" : "as many as it takes"); }
    else if (!waits) { gate.most = 0; gate.hungry = 0; gate.sum = 0; if (told++ < 20) kz_log("display: pictures no longer pile up"); }
}
static void shower_main(); static void show_all() { if (is_shower) return; std::unique_lock g(show_lock); fetch = false; show_cv.notify_all(); show_cv.wait(g, [] { return to_show.empty() && !show_busy; }); }
static u64 starved; // the recorder's: how long the last one took to come, when it was the display that had them. A graphics card that is too slow keeps them too, and that is no limit (issue 169)
static std::atomic<u32> with_display{ 0 }; // how many images it has
static VkResult next_image(u64 patience, VkSemaphore* ready, u32* image) {
    if (!pace_on()) { *ready = sem_acquire[acquire_at++ % (BATCHES + 1)]; const VkResult r = vkAcquireNextImageKHR(vk.dev, swap, patience, *ready, VK_NULL_HANDLE, image); if (test_wait && r >= 0) test_wait(*image); return r; }
    starved = 0; std::unique_lock g(show_lock); const u64 since = free_images.empty() && with_display * 2 > swap_count ? gcm_time_ns() : 0; show_cv.wait_for(g, std::chrono::nanoseconds(patience), [] { return !free_images.empty() || show_result || rebuild || stalled; }); if (since) starved = gcm_time_ns() - since;
    if (const int r = free_images.empty() ? show_result.exchange(0) : 0) return (VkResult)r; if (free_images.empty() || rebuild) return VK_TIMEOUT; taken = true; *ready = free_images.front().ready; if (free_images.front().came) spare_fences.push_back(free_images.front().came); *image = free_images.front().image; free_images.pop_front(); g.unlock(); show_cv.notify_all(); return VK_SUCCESS;
}
static void test_new();
static void early_drop() { // the images are about to go. The display may still signal the semaphore, so it is given up, not used again
    VkSemaphoreCreateInfo si{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO }; std::lock_guard g(show_lock); for (auto& f : free_images) if (f.came) spare_fences.push_back(f.came); else for (auto& x : sem_acquire) if (x == f.ready) VKC(vkCreateSemaphore(vk.dev, &si, nullptr, &x)); free_images.clear(); coming.clear(); stalled = false; // the fences still asked with are given up too
}
static void idle_wait() { std::lock_guard g(queue_lock); vkDeviceWaitIdle(vk.dev); }
// TEST, for the comparison with K2XPC BTD: when a picture was on the screen (VK_KHR_present_wait, Linux, with KZ_PACE_LOG), measured as there: record 20, value: when it was handed over
static PFN_vkWaitForPresentKHR test_shown; static std::mutex test_swap_m, test_ids_m; static std::condition_variable test_ids_cv; static std::deque<std::pair<u64, u64>> test_ids; static u64 test_id;
static void test_swap_gone(VkSwapchainKHR old) { std::lock_guard g(test_swap_m); vkDestroySwapchainKHR(vk.dev, old, nullptr); }
static void test_shown_main() { for (;;) { std::pair<u64, u64> w; { std::unique_lock g(test_ids_m); test_ids_cv.wait(g, [] { return !test_ids.empty(); }); w = test_ids.front(); test_ids.pop_front(); }
    std::lock_guard g(test_swap_m); if (swap && test_shown(vk.dev, swap, w.first, 100000000) == VK_SUCCESS) pace_note(20, w.second); } }
static void surface_again() {
    show_all();
    if (++surface_lost_in_a_row > 50) kz_fatal(nullptr, "vulkan: the window's surface was lost 50 times in a row; it cannot be shown");
    if (!failed) idle_wait(); early_drop(); if (swap) { if (failed) left_alone.push_back(swap); else test_swap_gone(swap); swap = VK_NULL_HANDLE; swap_images.clear(); swap_count = 0; } swap_w = swap_h = 0;
    vkDestroySurfaceKHR(vk.inst, surface, nullptr); surface = VK_NULL_HANDLE;
    surface_make();
    kz_log("vulkan: the window's surface was lost; made again (%d)", surface_lost_in_a_row.load());
}
static const char* screen_shot() { static const char* const p = getenv("KZ_SCREEN_SHOT"); return p; } // tests: what goes to the screen itself, every KZ_SCREEN_EVERY'th frame, as PREFIX<frame>_<hdr or sdr>_<w>x<h>.raw (4 bytes per pixel)
static void page_drop() { if (page.fb) vkDestroyFramebuffer(vk.dev, page.fb, nullptr); if (page.v) vkDestroyImageView(vk.dev, page.v, nullptr); if (page.i) vkDestroyImage(vk.dev, page.i, nullptr); if (page.m) vkFreeMemory(vk.dev, page.m, nullptr); const VkDescriptorSet keep = page.set; page = {}; page.set = keep; } // nothing uses it: swap_create has waited
static void page_make() { // as large as the swapchain's images; only once something is laid over an HDR picture
    VkImageCreateInfo ci{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO }; ci.imageType = VK_IMAGE_TYPE_2D; ci.format = VK_FORMAT_B8G8R8A8_UNORM; ci.extent = { swap_w, swap_h, 1 }; ci.mipLevels = ci.arrayLayers = 1; ci.samples = VK_SAMPLE_COUNT_1_BIT; ci.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT; VKC(vkCreateImage(vk.dev, &ci, nullptr, &page.i));
    VkMemoryRequirements r; vkGetImageMemoryRequirements(vk.dev, page.i, &r); VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; ai.allocationSize = r.size; u32 t = 0; while (t < vk.mem.memoryTypeCount && !(r.memoryTypeBits >> t & 1 && vk.mem.memoryTypes[t].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) t++; if (t == vk.mem.memoryTypeCount) t = (u32)__builtin_ctz(r.memoryTypeBits); ai.memoryTypeIndex = t; VKC(vkAllocateMemory(vk.dev, &ai, nullptr, &page.m)); VKC(vkBindImageMemory(vk.dev, page.i, page.m, 0));
    VkImageViewCreateInfo vc{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO }; vc.image = page.i; vc.viewType = VK_IMAGE_VIEW_TYPE_2D; vc.format = ci.format; vc.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }; VKC(vkCreateImageView(vk.dev, &vc, nullptr, &page.v)); VkFramebufferCreateInfo fc{ VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO }; fc.renderPass = page_rp; fc.attachmentCount = 1; fc.pAttachments = &page.v; fc.width = swap_w; fc.height = swap_h; fc.layers = 1; VKC(vkCreateFramebuffer(vk.dev, &fc, nullptr, &page.fb));
    static VkSampler sampler; if (!page.set) { VkDescriptorPoolSize ps{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 16 }; VkDescriptorPoolCreateInfo dp{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO }; dp.maxSets = 1; dp.poolSizeCount = 1; dp.pPoolSizes = &ps; VkDescriptorPool pool; VKC(vkCreateDescriptorPool(vk.dev, &dp, nullptr, &pool)); VkDescriptorSetAllocateInfo da{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO }; da.descriptorPool = pool; da.descriptorSetCount = 1; da.pSetLayouts = &set_tex; VKC(vkAllocateDescriptorSets(vk.dev, &da, &page.set)); VkSamplerCreateInfo sc{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO }; sc.addressModeU = sc.addressModeV = sc.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; VKC(vkCreateSampler(vk.dev, &sc, nullptr, &sampler)); }
    VkDescriptorImageInfo ii{ sampler, page.v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }; VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }; w.dstSet = page.set; w.descriptorCount = 1; w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = &ii; vkUpdateDescriptorSets(vk.dev, 1, &w, 0, nullptr);
}
static Buffer shot_buffer; static u64 shot_n; static bool shot_due; // tests: screen_shot
static void shot_copy(VkCommandBuffer cb, VkImage t) { // after the frame is drawn, before it is shown
    static const u64 every = getenv("KZ_SCREEN_EVERY") ? strtoull(getenv("KZ_SCREEN_EVERY"), nullptr, 10) : 60; if (!(shot_due = shot_n++ % every == 0)) return; static u64 size; const u64 want = (u64)swap_w * swap_h * 4; if (size != want) { if (size) buffer_destroy(shot_buffer); shot_buffer = buffer_create(want, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true, true); size = want; }
    VkImageMemoryBarrier m{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER }; m.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT; m.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT; m.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR; m.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL; m.srcQueueFamilyIndex = m.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; m.image = t; m.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &m); VkBufferImageCopy c{}; c.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; c.imageExtent = { swap_w, swap_h, 1 }; vkCmdCopyImageToBuffer(cb, t, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, shot_buffer.b, 1, &c);
    std::swap(m.oldLayout, m.newLayout); m.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT; m.dstAccessMask = 0; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &m);
}
static void shot_write(const Present& p) { if (!shot_due) return; shot_due = false; { std::lock_guard g(queue_lock); vkQueueWaitIdle(vk.queue); } char n[80]; snprintf(n, sizeof n, "%06llu_%s%s_%ux%u.raw", (unsigned long long)shot_n - 1, swap_hdr ? "hdr" : "sdr", p.scene ? "_scene" : "", swap_w, swap_h); if (FILE* f = fopen((std::string(screen_shot()) + n).c_str(), "wb")) { fwrite(shot_buffer.mem.map, 1, (size_t)swap_w * swap_h * 4, f); fclose(f); } }
static void swap_create() {
    show_all(); const InDriver guard("a new swapchain", failed || in_a_row ? 700 : 4000); { static u32 n; if (display_dead(4 | 8) && ++n > 1) test_hang(4); }
    if (!failed) idle_wait(); /* the card is through with these images either way: the shower waits for each picture before it shows it */ early_drop(); VkSurfaceCapabilitiesKHR c; VkResult cr = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vk.phys, surface, &c);
    if (cr == VK_ERROR_SURFACE_LOST_KHR) { surface_again(); cr = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vk.phys, surface, &c); }
    if (cr == VK_ERROR_SURFACE_LOST_KHR) { surface_again(); return; } // the next frame tries again (swap is none)
    VKC(cr); swap_w = c.currentExtent.width; swap_h = c.currentExtent.height;
    if (swap_w == ~0u) { const u32 s = win_size; swap_w = std::clamp(s & 0xFFFF, c.minImageExtent.width, c.maxImageExtent.width); swap_h = std::clamp(s >> 16, c.minImageExtent.height, c.maxImageExtent.height); } // Wayland: the window's size is ours to say
    if (!swap_w || !swap_h) return; // minimised
    u32 n = 0; vkGetPhysicalDeviceSurfacePresentModesKHR(vk.phys, surface, &n, nullptr); std::vector<VkPresentModeKHR> pm(n); vkGetPhysicalDeviceSurfacePresentModesKHR(vk.phys, surface, &n, pm.data()); if (static const bool fifo = getenv("KZ_FIFO") != nullptr; fifo) std::erase(pm, VK_PRESENT_MODE_MAILBOX_KHR); /* tests: as AMD's driver */
    VkSwapchainCreateInfoKHR ci{ VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR }; ci.surface = surface; ci.minImageCount = c.maxImageCount ? std::min(std::max(3u, c.minImageCount), c.maxImageCount) : std::max(3u, c.minImageCount); hdr_listed = lists_hdr(); swap_hdr = hdr_asked && hdr_listed; hdr_told = 0; const VkFormat format = swap_hdr ? VK_FORMAT_A2B10G10R10_UNORM_PACK32 : VK_FORMAT_B8G8R8A8_UNORM; ci.imageFormat = format; ci.imageColorSpace = swap_hdr ? VK_COLOR_SPACE_HDR10_ST2084_EXT : VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    { static bool told; if (told != swap_hdr) { told = swap_hdr; kz_log("display: %s", swap_hdr ? "HDR10" : "without HDR"); } }
    ci.imageExtent = { swap_w, swap_h }; ci.imageArrayLayers = 1; ci.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | (screen_shot() ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0); ci.preTransform = c.currentTransform; ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR; ci.clipped = VK_TRUE; ci.oldSwapchain = swap;
    // The engine paces itself on its own vertical blank, so the display must never hold the recorder back: newest image wins, without tearing. UNCAPPED shows each image at once
    // (it may tear): with MAILBOX NVIDIA's driver held a window to the monitor's refresh (144 of some 210 frames a second).
    auto has = [&](VkPresentModeKHR m) { return std::count(pm.begin(), pm.end(), m) != 0; }; present_free = port_settings().fps == -1;
    ci.presentMode = (present_free || careful) && has(VK_PRESENT_MODE_IMMEDIATE_KHR) ? VK_PRESENT_MODE_IMMEDIATE_KHR : has(VK_PRESENT_MODE_MAILBOX_KHR) ? VK_PRESENT_MODE_MAILBOX_KHR : VK_PRESENT_MODE_FIFO_KHR;
    in_turn = ci.presentMode == VK_PRESENT_MODE_FIFO_KHR; if (pace_on() && !in_turn) ci.minImageCount = c.maxImageCount ? std::min(std::max(3 + ahead(), ci.minImageCount), c.maxImageCount) : std::max(3 + ahead(), ci.minImageCount); /* one waits for its time (pacing.cpp) */ { static int told = -1; if (told != (int)ci.presentMode) { told = (int)ci.presentMode; kz_log("display: %s", told == 0 ? present_free ? "each frame is shown at once (UNCAPPED)" : "each frame is shown at once, for the display has stopped giving images back twice in a row" : told == 1 ? "the newest frame is shown at each refresh" : "frames wait for the refresh"); } }
#ifdef _WIN32
    VkSurfaceFullScreenExclusiveInfoEXT fe{ VK_STRUCTURE_TYPE_SURFACE_FULL_SCREEN_EXCLUSIVE_INFO_EXT }; VkSurfaceFullScreenExclusiveWin32InfoEXT fw{ VK_STRUCTURE_TYPE_SURFACE_FULL_SCREEN_EXCLUSIVE_WIN32_INFO_EXT };
    // The driver takes the monitor by itself while the window covers it and is in front (ALLOWED). Taking it explicitly (APPLICATION_CONTROLLED) was refused by NVIDIA's driver 621 with
    // VK_ERROR_INITIALIZATION_FAILED, also with the window at the monitor's size and in front.
    if (exclusive_ok && window_mode != 0) {
        fe.fullScreenExclusive = window_mode == 2 ? VK_FULL_SCREEN_EXCLUSIVE_ALLOWED_EXT : VK_FULL_SCREEN_EXCLUSIVE_DISALLOWED_EXT; fw.hmonitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST); fe.pNext = &fw; ci.pNext = &fe;
        if (window_mode == 2 && exclusive_told != 2) { VkPhysicalDeviceSurfaceInfo2KHR si{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SURFACE_INFO_2_KHR }; si.surface = surface; si.pNext = &fe; VkSurfaceCapabilitiesFullScreenExclusiveEXT fc{ VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_FULL_SCREEN_EXCLUSIVE_EXT }; VkSurfaceCapabilities2KHR c2{ VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_2_KHR }; c2.pNext = &fc;
            const VkFullScreenExclusiveEXT keep = fe.fullScreenExclusive; fe.fullScreenExclusive = VK_FULL_SCREEN_EXCLUSIVE_APPLICATION_CONTROLLED_EXT; if (surface_caps2 && surface_caps2(vk.phys, &si, &c2) == VK_SUCCESS) { exclusive_told = 2; kz_log("display: fullscreen; the driver %s", fc.fullScreenExclusiveSupported ? "can take the monitor for the game alone" : "cannot take the monitor for the game alone: it is borderless"); } fe.fullScreenExclusive = keep; }
    }
#endif
    on_screen = ~0u; for (auto& x : replaced) x = 0; test_new(); { const u64 b = gate.banned, w = gate.ban; gate = {}; room = 2; with_display = 0; gate.banned = b; gate.ban = w; pace_new_display = true; }
    VkSwapchainKHR old = swap; const VkResult sr = vkCreateSwapchainKHR(vk.dev, &ci, nullptr, &swap);
    if (sr == VK_ERROR_SURFACE_LOST_KHR) { swap = old; surface_again(); return; } VKC(sr); if (failed) { if (old) left_alone.push_back(old); sem_render.clear(); /* the display may still hold them */ } else if (old) test_swap_gone(old); failed = false;
    vkGetSwapchainImagesKHR(vk.dev, swap, &n, nullptr); swap_images.resize(n); vkGetSwapchainImagesKHR(vk.dev, swap, &n, swap_images.data()); swap_count = n;
    auto pass = [](VkRenderPass& rp, VkFormat f, VkImageLayout end) { if (rp) return; // after the blit to the display (PRESENT_SRC). Its dependencies are those of render_pass(), which the pipelines used in it are made with: they have to be the same
        VkAttachmentDescription a{}; a.format = f; a.samples = VK_SAMPLE_COUNT_1_BIT; a.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; a.storeOp = VK_ATTACHMENT_STORE_OP_STORE; a.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; a.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE; a.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; a.finalLayout = end;
        VkAttachmentReference r{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL }; VkSubpassDescription sd{}; sd.colorAttachmentCount = 1; sd.pColorAttachments = &r;
        const VkPipelineStageFlags st = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        const VkAccessFlags wr = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, rd = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
        VkSubpassDependency d[2] = { { VK_SUBPASS_EXTERNAL, 0, st, st, wr, wr | rd, 0 }, { 0, VK_SUBPASS_EXTERNAL, st, st, wr, wr | rd, 0 } };
        VkRenderPassCreateInfo rc{ VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO }; rc.attachmentCount = 1; rc.pAttachments = &a; rc.subpassCount = 1; rc.pSubpasses = &sd; rc.dependencyCount = 2; rc.pDependencies = d; VKC(vkCreateRenderPass(vk.dev, &rc, nullptr, &rp));
    }; pass(over_rp, VK_FORMAT_B8G8R8A8_UNORM, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR); if (swap_hdr) { pass(hdr_rp, VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR); pass(page_rp, VK_FORMAT_B8G8R8A8_UNORM, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); }
    for (auto f : swap_fbs) vkDestroyFramebuffer(vk.dev, f, nullptr); for (auto v : swap_views) vkDestroyImageView(vk.dev, v, nullptr); swap_fbs.clear(); swap_views.clear();
    for (VkImage im : swap_images) { VkImageViewCreateInfo vc{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO }; vc.image = im; vc.viewType = VK_IMAGE_VIEW_TYPE_2D; vc.format = format; vc.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }; VkImageView v; VKC(vkCreateImageView(vk.dev, &vc, nullptr, &v)); swap_views.push_back(v);
        VkFramebufferCreateInfo fc{ VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO }; fc.renderPass = swap_hdr ? hdr_rp : over_rp; fc.attachmentCount = 1; fc.pAttachments = &v; fc.width = swap_w; fc.height = swap_h; fc.layers = 1; VkFramebuffer fb; VKC(vkCreateFramebuffer(vk.dev, &fc, nullptr, &fb)); swap_fbs.push_back(fb); }
    page_drop();
    VkSemaphoreCreateInfo si{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO }; while (sem_render.size() < n) { VkSemaphore s; VKC(vkCreateSemaphore(vk.dev, &si, nullptr, &s)); sem_render.push_back(s); }
    if (pace_on()) { { std::lock_guard g(show_lock); fetch = more = true; rebuild = false; } show_cv.notify_all(); if (!is_shower && !shower.joinable()) shower = std::thread(shower_main); }
}

// ---- recorder
static void record_draws(VkCommandBuffer cb, Batch& b) {
    u32 pass_index = 0, draws_seen = 0, pass_draws = 0; auto mark = [&](u64 what) { if (b.marks.size() < MARKS - 2) { vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, b.times, 2 + (u32)b.marks.size()); b.marks.push_back(what); } }; if (marks_on) mark(0); // uploads and vertices
    VkPipeline pipe = VK_NULL_HANDLE; VkDescriptorSet tex = VK_NULL_HANDLE; u32 vs = ~0u, fs = ~0u; DrawState s; bool fresh = true; u32 ix_kind = 0, pass_w = 0, pass_h = 0; float vz0 = -1, vz1 = -1; bool in_pass = false;
    for (const Cmd& c : b.cmds) switch (c.type) {
    case Cmd::PASS: {
        const PassBegin& p = b.passes[c.index]; VkRenderPassBeginInfo bi{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO }; bi.renderPass = p.rp; bi.framebuffer = p.fb; bi.renderArea = { { 0, 0 }, { p.w, p.h } };
        vkCmdBeginRenderPass(cb, &bi, VK_SUBPASS_CONTENTS_INLINE); in_pass = true; pass_index = c.index; pass_draws = draws_seen; pass_w = p.w; pass_h = p.h; vz0 = -1; break; }
    case Cmd::END: vkCmdEndRenderPass(cb); in_pass = false; if (marks_on) mark(1ull << 63 | (u64)(draws_seen - pass_draws) << 16 | pass_index); break;
    case Cmd::FN: b.fns[c.index](cb); if (marks_on && !in_pass) mark(1ull << 62 | c.index); pipe = VK_NULL_HANDLE; tex = VK_NULL_HANDLE; vs = ~0u; fresh = true; vz0 = -1; break; // may have bound its own state
    case Cmd::QUERY: vkCmdBeginQuery(cb, b.queries, c.index, vk.feat.occlusionQueryPrecise ? VK_QUERY_CONTROL_PRECISE_BIT : 0); break;
    case Cmd::QUERY_END: vkCmdEndQuery(cb, b.queries, c.index); break;
    case Cmd::DRAW: {
        const DrawCmd& d = b.draws[c.index]; const DrawState& n = d.s; draws_seen++;
        VkPipeline p = d.pipe->ready.load(std::memory_order_acquire) ? d.pipe->p.load() : pipeline_wait(d.pipe);
        if (p != pipe) { vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p); pipe = p; }
        static_assert(SET_TEX == SET_STATE + 1); const bool other = d.tex && d.tex != tex; // both change with nearly every draw: one call for the two
        if (d.vs_off != vs || d.fs_off != fs) { u32 dyn[2] = { vs = d.vs_off, fs = d.fs_off }; if (other) tex = d.tex; const VkDescriptorSet both[2] = { state_set, tex }; vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_layout, SET_STATE, other ? 2 : 1, both, 2, dyn); }
        else if (other) vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_layout, SET_TEX, 1, &(tex = d.tex), 0, nullptr);
        auto differs = [&](auto& x, auto& y) { return fresh || memcmp(&x, &y, sizeof x); };
        if (n.z_min != vz0 || n.z_max != vz1) { VkViewport v{ 0, 0, (float)pass_w, (float)pass_h, vz0 = n.z_min, vz1 = n.z_max }; vkCmdSetViewport(cb, 0, 1, &v); }
        if (differs(n.scissor, s.scissor)) vkCmdSetScissor(cb, 0, 1, &n.scissor);
        if (fresh || n.bias_const != s.bias_const || n.bias_slope != s.bias_slope) vkCmdSetDepthBias(cb, n.bias_const, 0, n.bias_slope);
        if (differs(n.blend, s.blend)) vkCmdSetBlendConstants(cb, n.blend);
        if (vk.feat.depthBounds && (fresh || n.bounds_min != s.bounds_min || n.bounds_max != s.bounds_max)) vkCmdSetDepthBounds(cb, n.bounds_min, n.bounds_max);
        if (fresh || n.line_width != s.line_width) vkCmdSetLineWidth(cb, n.line_width);
        static const VkStencilFaceFlagBits face[2] = { VK_STENCIL_FACE_FRONT_BIT, VK_STENCIL_FACE_BACK_BIT };
        for (int k = 0; k < 2; k++) {
            if (fresh || n.st_cmp_mask[k] != s.st_cmp_mask[k]) vkCmdSetStencilCompareMask(cb, face[k], n.st_cmp_mask[k]);
            if (fresh || n.st_write_mask[k] != s.st_write_mask[k]) vkCmdSetStencilWriteMask(cb, face[k], n.st_write_mask[k]);
            if (fresh || n.st_ref[k] != s.st_ref[k]) vkCmdSetStencilReference(cb, face[k], n.st_ref[k]);
            if (vk.eds && (fresh || n.st_fail[k] != s.st_fail[k] || n.st_zfail[k] != s.st_zfail[k] || n.st_pass[k] != s.st_pass[k] || n.st_func[k] != s.st_func[k]))
                vk.SetStencilOp(cb, face[k], (VkStencilOp)n.st_fail[k], (VkStencilOp)n.st_pass[k], (VkStencilOp)n.st_zfail[k], (VkCompareOp)n.st_func[k]);
        }
        if (vk.eds) {
            if (fresh || n.cull != s.cull) vk.SetCullMode(cb, n.cull);
            if (fresh || n.front != s.front) vk.SetFrontFace(cb, (VkFrontFace)n.front);
            if (fresh || n.topology != s.topology) vk.SetPrimitiveTopology(cb, (VkPrimitiveTopology)n.topology);
            if (fresh || n.depth_test != s.depth_test) vk.SetDepthTestEnable(cb, n.depth_test);
            if (fresh || n.depth_write != s.depth_write) vk.SetDepthWriteEnable(cb, n.depth_write);
            if (fresh || n.depth_func != s.depth_func) vk.SetDepthCompareOp(cb, (VkCompareOp)n.depth_func);
            if (fresh || n.bounds_test != s.bounds_test) vk.SetDepthBoundsTestEnable(cb, n.bounds_test);
            if (fresh || n.stencil_test != s.stencil_test) vk.SetStencilTestEnable(cb, n.stencil_test);
        }
        s = n; if (fresh) ix_kind = 0; fresh = false;
        if (!d.index) vkCmdDraw(cb, d.count, 1, d.first, 0);
        else { if (ix_kind != d.index) { vkCmdBindIndexBuffer(cb, ring.b, 0, d.index == 2 ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32); ix_kind = d.index; } vkCmdDrawIndexed(cb, d.count, 1, d.index_off / d.index, 0, 0); }
        break; }
    }
    if (in_pass) kz_fatal(nullptr, "gpu: batch ends inside a render pass");
}
static bool free_empty() { std::lock_guard g(show_lock); return free_images.empty(); }
// Tests: a frame limit from outside, as RTSS and the drivers have it. KZ_TEST_CAP=60: it waits in the present, before the picture goes out; 60b: after; 60a: where an image is asked for; 60s: in the submit. A path: what that file says, also when it changes; there after it, in ms, what a present takes on its own and what the graphics card needs for a picture ("0 2 27")
// 117w, 117v: it lets KZ_TEST_BURST (5) pictures through at once and then none until their time is over, as the bursts in that player's log; v: it waits in the present itself
// An image comes back once its picture was on the screen; but the one on the screen only when the next one shows; KZ_TEST_KEEP=n: the newest n, 1 if not given
// 117q: as a driver that takes every picture at once and lets them onto the screen itself, so many a second: nothing waits in the present, the images come back late (issue 198)
static const double test_queue = [] { const char* e = getenv("KZ_TEST_CAP"); return e && *e && strchr("qwv", e[strlen(e) - 1]) ? atof(e) : 0.; }(); static const char test_kind = [] { const char* e = getenv("KZ_TEST_CAP"); return e && *e ? e[strlen(e) - 1] : 0; }(); static std::atomic<u64> test_back[16];
static void test_queued(u32 image, u64& shown) { static u64 next; if (!test_queue || image >= 16) return; static const u32 many = [] { const char* e = getenv("KZ_TEST_BURST"); return test_kind == 'q' ? 1u : e ? (u32)atoi(e) : 5u; }(); static u32 k; static u64 start; static const u64 until = gcm_time_ns() + (u64)([] { const char* e = getenv("KZ_TEST_UNTIL"); return e ? atof(e) : 1e9; }() * 1e9); if (gcm_time_ns() > until) { k = 0; next = 0; } /* lifted */ const u64 at = std::max<u64>(gcm_time_ns(), k ? start : next); if (!k) { start = at; next = at + (u64)(many * 1e9 / test_queue); } k = (k + 1) % many; if (test_kind == 'v') { while (gcm_time_ns() < at) YieldProcessor(); shown = at; return; } static const u32 keeps = [] { const char* e = getenv("KZ_TEST_KEEP"); return e ? std::min((u32)atoi(e), 5u) : 1u; }(); static u32 had[8], h; test_back[image] = keeps ? ~0ull : at; had[h % 8] = image; if (keeps && h >= keeps && had[(h - keeps) % 8] != image) test_back[had[(h - keeps) % 8]] = at; h++; shown = at; }
static void test_limit(char where) {
    static const char* const e = getenv("KZ_TEST_CAP"); if (!e || test_queue) return; static double hz = atof(e); static char at = e[strlen(e) - 1]; static u64 due; static u32 n; static std::atomic<float> cost{ 0 }, work{ 0 }; static auto until = [](u64 then) { while (gcm_time_ns() < then) { if ((s64)(then - gcm_time_ns()) > 4000000) Sleep(1); else YieldProcessor(); } };
    if (where == 'g') { static u64 done; until(done + (u64)(work * 1e6f)); done = gcm_time_ns(); return; } if (where == 'b') until(gcm_time_ns() + (u64)(cost * 1e6f));
    if (strchr(e, '/') && where == 'f' && n++ % 30 == 0) if (FILE* f = fopen(e, "r")) { char x[32] = ""; fgets(x, sizeof x, f); fclose(f); hz = atof(x); float c2 = 0, w2 = 0; sscanf(x, "%*s %f %f", &c2, &w2); cost = c2; work = w2; at = 'f'; for (char c : { 'a', 'b', 's' }) if (strchr(x, c)) at = c; }
    if (!(hz > 0) || where != (at == 'a' || at == 'b' || at == 's' ? at : 'f')) return; const u64 len = (u64)(1e9 / hz);
    while (gcm_time_ns() < due) { if ((s64)(due - gcm_time_ns()) > 4000000) Sleep(1); else YieldProcessor(); } const u64 now = gcm_time_ns(); due = now > due + 200000 ? now + len : due + len;
}
static void test_new() { for (auto& x : test_back) x = 0; if (test_queue) test_wait = [](u32 i) { while (i < 16 && gcm_time_ns() < test_back[i]) Sleep(0); }; }
static VkResult present_limited(const VkPresentInfoKHR& p, u64& at) { test_limit('f'); at = gcm_time_ns(); const InDriver guard("showing a picture", 1500); pictures++; if (display_dead(16)) { static bool once; if (!once) { once = true; test_hang(16); } } const VkResult r = vkQueuePresentKHR(vk.queue, &p); test_limit('b'); test_queued(p.pImageIndices[0], at); return r; }
static void show(u32 image, u64 world, bool theirs, u64 waited = 0, u32 later = 0, u64 starved = 0) { // theirs: from the shower, which leaves what follows from a failure to the recorder
    VkPresentInfoKHR p{ VK_STRUCTURE_TYPE_PRESENT_INFO_KHR }; p.waitSemaphoreCount = 1; p.pWaitSemaphores = &sem_render[image]; p.swapchainCount = 1; p.pSwapchains = &swap; p.pImageIndices = &image;
    VkPresentIdKHR test_p{ VK_STRUCTURE_TYPE_PRESENT_ID_KHR }; if (test_shown) { test_id++; test_p.swapchainCount = 1; test_p.pPresentIds = &test_id; p.pNext = &test_p; }
    u64 at = 0, t0, t1; VkResult r; { std::lock_guard g(queue_lock); t0 = gcm_time_ns(); r = present_limited(p, at); t1 = gcm_time_ns(); } pace_note(9, world, at); if (test_shown) { { std::lock_guard g(test_ids_m); test_ids.push_back({ test_id, at }); } test_ids_cv.notify_one(); } if (on_screen != image && on_screen < 16) replaced[on_screen] = t1; on_screen = image; last_shown = t1; if (theirs) { counter_shown(at); pace_shown(t1, t1 - t0 + waited, later, starved); }
    if (static const bool lat = getenv("KZ_LATENCY") != nullptr; lat) { LARGE_INTEGER q; QueryPerformanceCounter(&q); kz_log("lat present %lld", q.QuadPart); } // KZ_LATENCY: when each frame went to the screen
    if (r == VK_ERROR_SURFACE_LOST_KHR) { if (theirs) show_result = r; else surface_again(); } else if (r == VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT) swap_again = true; else if (r < 0 && r != VK_ERROR_OUT_OF_DATE_KHR) VKC(r); else if (r >= 0) surface_lost_in_a_row = 0;
}
// The two threads that hand pictures over go before the game's jobs. A limit on the frame rate from outside (RTSS, the driver) waits awake in the call that shows a frame, up to 3 ms of each; when geometry took its processors in that
// time, or a time slice ended, a picture that was ready stood without one for up to 1 ms. They have next to no work of their own. KZ_SHOW_FIRST=0: as before.
// ReShade draws into a picture in the call that shows it and reads the depth of its frame there. Up to then the card may already be at the next frame, which draws into the same depth image: effects that need depth went on and off
// (issue 197: wrong in one picture of seven without a limit). With ReShade in the process the next frame is handed to the card when the one before is shown. Without it nothing is different. KZ_RESHADE=0|1: as if it were not there, or were.
static bool reshade, reshade_early; static u32 unshown; // with show_lock: pictures handed to the shower and not shown yet
// The limit is not reached: the time of 60 pictures says so. Then the spacing has nothing to even out, and standing still cost 6 %: no standing for 5 s, and another look
static bool short_of_limit() { static u64 from, until; static u32 n; const u64 now = gcm_time_ns(), own = gcm_frame_ns(); if (now < until) return true; if (until || now - from > 2000000000) { until = 0; from = now; n = 0; return false; }
    if (++n == 60) { if (own && (now - from) / 60 > own + own / 50) until = now + 5000000000; from = now; n = 0; } return until != 0; }
static void reshade_look() {
#ifdef _WIN32
    HMODULE all[1024]; DWORD need = 0; if (K32EnumProcessModules(GetCurrentProcess(), all, sizeof all, &need)) for (u32 i = 0; i < std::min<u32>(need / sizeof *all, 1024) && !reshade; i++) reshade = GetProcAddress(all[i], "ReShadeVersion") != nullptr; // whatever its file is called
#endif
    if (const char* e = getenv("KZ_RESHADE")) { reshade = *e != '0'; reshade_early = *e == '2'; } if (reshade) kz_log("display: ReShade is in the game: each frame is begun on the card when the one before is shown");
}
static void show_first() { const char* e = getenv("KZ_SHOW_FIRST"); if (!e || *e != '0') SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); }
// A picture that is not done after 3 s: what the card has of each batch. Each writes the time when the card begins with it and when it is through. The first one not through was never begun: the card waits for something; begun: it is stuck in it.
static void stuck_told(const Batch& s) {
    kz_log("gpu: a picture is not done after 3 s: batch %llu, %u passes, window %s", (unsigned long long)s.id, (u32)s.passes.size(), window_front() ? "in front" : "not in front"); u32 told = 0;
    for (u64 id = finished + 1, n = 0; n < BATCHES && told < 6; id++, n++) { const Batch& b = batches[id % BATCHES]; if (b.id != id || !b.submitted.load() || vkGetFenceStatus(vk.dev, b.fence) == VK_SUCCESS) continue; told++; u64 t[2]{}; const bool begun = vkGetQueryPoolResults(vk.dev, b.times, 0, 1, 8, &t[0], 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS && t[0] != b.times_were[0], through = vkGetQueryPoolResults(vk.dev, b.times, 1, 1, 8, &t[1], 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS && t[1] != b.times_were[1];
        kz_log("gpu:   batch %llu, %u passes%s: %s", (unsigned long long)id, (u32)b.passes.size(), b.present.src ? ", shown" : "", through ? "through, but its end was not told" : begun ? "begun and not through" : "not begun, the card waits"); }
}
static void swap_make() { // the shower: a new swapchain after one that hung
    { std::lock_guard g(show_lock); making = true; rebuild = false; fetch = false; } const u64 t0 = gcm_time_ns(); swap_create(); kz_log("display: the new swapchain is there after %.1f ms%s", (gcm_time_ns() - t0) / 1e6, swap_w && swap_h ? "" : ": none, the window is minimised");
    if (!swap || !swap_w || !swap_h) swap_again = true; { std::lock_guard g(show_lock); making = false; } show_cv.notify_all(); // the recorder makes it then
}
static void shower_main() {
    is_shower = true; SetThreadDescription(GetCurrentThread(), L"gpu shower"); thread_critical(); show_first(); const HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS); // it sleeps nearly all the time
#ifdef _WIN32
    static const u64 spin = cpu_count() >= 12 ? 500000 : 150000; // ns
#else
    static const u64 spin = 100000;
#endif
    u64 asked = 0, waited = 0, came = 0; // since when an image is asked for; how long that took
    u64 dry = 0, dry_at = 0; bool one_came = false; static const bool never = getenv("KZ_FENCE_NEVER") != nullptr; // since when one is wanted and none comes; when that last ended in a new swapchain
    auto take = [&]() -> int { // an image that the display gives back: 1; 0: none now; -1: the swapchain is of no use any more
        static Free held_back[16]; static u32 backs; if (backs) { const u64 now = gcm_time_ns(); std::unique_lock g(show_lock); if (!fetch) { backs = 0; return 1; } // the tests' driver: each picture comes back at its own time, in whatever order the real one gave them
            for (u32 i = 0; i < backs; i++) if (now >= test_back[held_back[i].image]) { const auto h = held_back[i]; held_back[i] = held_back[--backs]; free_images.push_back(h); gate.out &= ~(1u << h.image); with_display = std::popcount(gate.out); return 1; } }
        auto have = [&](const Free& f) { gate.out &= ~(1u << (f.image & 31)); if (test_queue && f.image < 16 && test_back[f.image] > gcm_time_ns()) { gate.out |= 1u << f.image; held_back[backs++] = f; return 0; } with_display = std::popcount(gate.out); asked = 0; std::lock_guard g(show_lock); free_images.push_back(f); stalled = false; return 1; };
        auto free_now = [&](const Free& f) { const VkResult r = display_dead(2) || never ? VK_NOT_READY : vkGetFenceStatus(vk.dev, f.came); if (r < 0) VKC(r); return r == VK_SUCCESS; };
        Free f{ ~0u, VK_NULL_HANDLE }; const u64 t0 = gcm_time_ns(); if (!asked) asked = t0;
        if (!by_semaphore) { bool first = false; { std::lock_guard g(show_lock); if (!coming.empty()) { f = coming.front(); first = true; } }
            if (first && free_now(f)) { { std::lock_guard g(show_lock); coming.pop_front(); } one_came = true; if (in_turn) waited += gcm_time_ns() - asked; return have(f); }
            std::lock_guard g(show_lock); if (coming.size() >= ahead()) return 0; f = { ~0u, VK_NULL_HANDLE }; if (!spare_fences.empty()) { f.came = spare_fences.back(); spare_fences.pop_back(); } }
        if (by_semaphore) f.ready = sem_acquire[acquire_at % (BATCHES + 1)]; else if (f.came) VKC(vkResetFences(vk.dev, 1, &f.came)); else { VkFenceCreateInfo fi{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO }; VKC(vkCreateFence(vk.dev, &fi, nullptr, &f.came)); }
        VkResult r; const u64 t1 = gcm_time_ns(); { const InDriver guard("handing out an image", 1500); r = vkAcquireNextImageKHR(vk.dev, swap, 0, f.ready, f.came, &f.image); }
        if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) { test_limit('a'); const u64 now = gcm_time_ns();
            if (by_semaphore) { waited += now - (in_turn ? asked : t0); acquire_at++; return have(f); }
            if (!in_turn) waited += now - t1; bool alone; { std::lock_guard g(show_lock); alone = coming.empty(); if (!alone) coming.push_back(f); } if (!alone) return 0;
            if (free_now(f)) { one_came = true; if (in_turn) waited += gcm_time_ns() - asked; return have(f); } std::lock_guard g(show_lock); coming.push_back(f); return 0; }
        if (f.came) { std::lock_guard g(show_lock); spare_fences.push_back(f.came); } if (r == VK_TIMEOUT || r == VK_NOT_READY) return 0;
        asked = 0; if (r != VK_ERROR_OUT_OF_DATE_KHR && r != VK_ERROR_SURFACE_LOST_KHR && r != VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT) VKC(r); std::lock_guard g(show_lock); fetch = false; show_result = r; return -1; // the recorder makes a new swapchain
    };
    auto watch = [&] { // no image is there and none comes: has the display stopped?
        const u64 now = gcm_time_ns(); { std::lock_guard g(show_lock); if (taken) dry = 0; } if (!dry) { dry = now; return; } const u64 long_ = now - dry; if (by_semaphore || long_ < 250000000) return; bool waits; { std::lock_guard g(show_lock); waits = !coming.empty(); if (!stalled) { stalled = true; show_cv.notify_all(); } }
        auto again = [&] { failed = true; dry = asked = 0; std::lock_guard g(show_lock); fetch = false; rebuild = true; };
        if (!one_came && waits && long_ > 500000000) { by_semaphore = true; kz_log("display: this driver does not say when an image is free: the graphics card waits for it instead"); again(); return; }
        static const bool test = getenv("KZ_DISPLAY_DEAD") != nullptr; static bool front_then; const bool front = test || window_front(); if (!one_came || long_ < (in_a_row < 5 ? 1000000000ull : 10000000000ull) || (in_a_row >= 10 && front_then == front)) return; // each leaves the images of one behind: ten, then only when the window comes to the front or leaves it (a screen that is off for hours)
        static u32 told; front_then = front; in_a_row++; dry_at = now; const bool leave = front && in_a_row > 1 && in_a_row <= 5; if (front && in_a_row > 1) careful = true; if (++told <= 20 || told % 100 == 0) kz_log("display: it did not give an image back within %.0f s (%u, window %s): a new swapchain%s", long_ / 1e9, told, front ? "in front" : "not in front", leave ? ", and the window goes away and comes back" : "");
        if (leave) window_leave(); again();
    };
    auto good = [&] { dry = 0; if (!in_a_row || gcm_time_ns() - dry_at < 10000000000ull) return; in_a_row = 0; kz_log("display: images have come back for 10 s"); if (careful) { careful = false; swap_again = true; } if (left_alone.size() > 4) { const InDriver guard("taking old swapchains down", 1500); for (auto x : left_alone) vkDestroySwapchainKHR(vk.dev, x, nullptr); left_alone.clear(); } };
    auto nap = [&] { LARGE_INTEGER t; t.QuadPart = -1500; if (timer && SetWaitableTimer(timer, &t, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, INFINITE); else Sleep(1); }; // 0.15 ms
    for (;;) {
        auto wanted = [] { return fetch && !rebuild && (free_images.empty() || (more && free_images.size() < ahead())); };
        ToShow s; bool ask = false, make = false; { std::unique_lock g(show_lock); show_busy = false; show_cv.notify_all(); show_cv.wait(g, [&] { return show_quit || !to_show.empty() || (rebuild && !held) || wanted(); }); if (to_show.empty() && show_quit) { shower_gone = true; g.unlock(); show_cv.notify_all(); return; } show_busy = true; if (to_show.empty()) { make = rebuild && !held; ask = !make; } else { s = to_show.front(); to_show.pop_front(); } }
        if (make) { swap_make(); continue; }
        if (ask) { const int r = take(); if (r > 0) { good(); continue; } if (r < 0) { dry = 0; continue; } { std::lock_guard g(show_lock); more = false; if (!free_images.empty()) { asked = dry = 0; continue; } } watch();
#ifndef _WIN32
            std::unique_lock g(show_lock); show_cv.wait_for(g, std::chrono::milliseconds(1), [] { return show_quit || !to_show.empty() || !fetch; }); continue; // the Deck's processor has little to spare
#endif
            static const bool wait = [] { const char* e = getenv("KZ_FENCE_WAIT"); return !e || *e != '0'; }(); VkFence next = VK_NULL_HANDLE; if (wait && !by_semaphore && !never && !display_dead(2)) { std::lock_guard g(show_lock); if (!coming.empty()) next = coming.front().came; } // only this thread takes it out, or whoever has made this one finish (show_all)
            if (next) vkWaitForFences(vk.dev, 1, &next, VK_TRUE, 300000); else nap(); continue; }
        // With ReShade the card stands still from the end of this picture until it is shown. Without a limit it is shown at once then, still being drawn (the display waits for it): 188 fps were 299 again, as many as without ReShade's rule
        const bool early = reshade && (present_free || reshade_early || short_of_limit()); if (!early) for (u32 n = 1;; n++) { const VkResult r = vkWaitForFences(vk.dev, 1, &s.b->fence, VK_TRUE, 1000000000ull); if (r == VK_SUCCESS) break; if (r < 0) VKC(r); if (n == 3) stuck_told(*s.b); if (n == 10) kz_fatal(nullptr, "vulkan: the GPU did not finish a picture in 10 s"); }
        dry = 0; test_limit('g'); s.b->shown = true; s.b->shown.notify_all(); // its fence may be used again
        const u64 ready = gcm_time_ns(), due = early && present_free ? ready : std::max(pace_due(s.world, ready), s.later ? ready : 0) + (s.here ? 0 : s.later); pace_note(4, s.world);
        for (u64 now; (now = gcm_time_ns()) < due;) { const u64 left = due - now; if (left > spin + 100000 && timer) { LARGE_INTEGER t; t.QuadPart = -(LONGLONG)((left - spin) / 100); if (SetWaitableTimer(timer, &t, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, INFINITE); } else YieldProcessor(); }
        pace_note(5, gcm_time_ns() - ready); u64 held = 0;
        if (pace_short && gate_on && !in_turn) while (take() > 0) {} // all that are back by now: otherwise only as many as are wanted are asked for
        if (const u32 most = room > MOST_ROOM ? 0 : gate.most ? std::max(gate.most, room) : pace_short && gate_on ? room : 0; most && !in_turn) { const u64 t0 = gcm_time_ns(); while ((u32)std::popcount(gate.out) >= most && gcm_time_ns() - t0 < 100000000) { const int r = take(); if (r < 0) break; if (r) { came = gcm_time_ns(); continue; }
            const u64 now = gcm_time_ns(), next = came + (u64)gate.before; if (now + spin + 200000 < next || now > next + 2000000) nap(); else for (const u64 to = now + 20000; gcm_time_ns() < to;) YieldProcessor(); } held = gcm_time_ns() - t0; waited = 0;
            if (held >= 100000000 && (u32)std::popcount(gate.out) >= most) { static u32 told; room++; if (told++ < 20) kz_log("display: no picture came back in 100 ms: %s", room > MOST_ROOM ? "as many as it takes" : "one more is given to the driver"); } } // awake around the time the next one is due: the limit's rhythm is read from this
        pace_hidden = held > 300000; show(s.image, s.world, true, waited + held + s.sent, s.later, s.starved); gate.out |= 1u << (s.image & 31); with_display = std::popcount(gate.out); gate_seen(last_shown, s.starved, held); waited = 0; { std::lock_guard g(show_lock); more = true; unshown--; } if (reshade) show_cv.notify_all();
    }
}
static void record(Batch& b) {
    texture_sets_write(b); chores_run(b); chores_wait(b);
    VKC(vkResetCommandPool(vk.dev, b.pool, 0)); VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO }; bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VkCommandBuffer cb = b.pre_cb; VKC(vkBeginCommandBuffer(cb, &bi)); if (b.query_count) vkCmdResetQueryPool(cb, b.queries, 0, b.query_count); vkCmdResetQueryPool(cb, b.times, 0, marks_on ? MARKS : 2); b.marks.clear(); vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, b.times, 0);
    // Uploads run beside the pixels of earlier batches. Waiting for those at the start of every batch, 18 times a frame, left the GPU without work for a fifth of its time; what is
    // written here is not in use any more, except where marked.
    if (!b.uploads.empty()) {
        static std::vector<VkImageMemoryBarrier> in, out; in.clear(); out.clear(); bool waits = false;
        for (auto& u : b.uploads) {
            VkImageMemoryBarrier m{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER }; m.srcQueueFamilyIndex = m.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; m.image = u.i; m.subresourceRange = { u.aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS };
            m.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; m.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; m.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; in.push_back(m); waits |= u.waits; // all of it is written
            m.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; m.dstAccessMask = VK_ACCESS_SHADER_READ_BIT; m.oldLayout = m.newLayout; m.newLayout = u.to; out.push_back(m);
        }
        vkCmdPipelineBarrier(cb, waits ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, (u32)in.size(), in.data());
        for (auto& u : b.uploads) vkCmdCopyBufferToImage(cb, ring.b, u.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, u.regions.empty() ? 1 : (u32)u.regions.size(), u.regions.empty() ? &u.one : u.regions.data());
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, 0, 0, nullptr, 0, nullptr, (u32)out.size(), out.data());
    }
    if (!b.pre.empty() || (!direct && b.vring_end != b.vring_begin)) {
        VkMemoryBarrier m{ VK_STRUCTURE_TYPE_MEMORY_BARRIER }; m.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; m.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        if (b.pre_waits) vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &m, 0, nullptr, 0, nullptr);
        for (auto& f : b.pre) f(cb);
        if (!direct) for (u64 at = b.vring_begin; at < b.vring_end;) { u64 o = at % VRING_SIZE, n = std::min(b.vring_end - at, VRING_SIZE - o); VkBufferCopy c{ o, vmem_ring_base + o, n }; vkCmdCopyBuffer(cb, vstage.b, vmem.b, 1, &c); at += n; }
        m.dstAccessMask = VK_ACCESS_SHADER_READ_BIT; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, 0, 1, &m, 0, nullptr, 0, nullptr);
    }
    VKC(vkEndCommandBuffer(cb)); cb = b.cb; VKC(vkBeginCommandBuffer(cb, &bi)); record_draws(cb, b);
    VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO }; VkCommandBuffer cbs[2] = { b.pre_cb, b.cb }; si.commandBufferCount = 2; si.pCommandBuffers = cbs; u32 image = ~0u; VkSemaphore acquire = VK_NULL_HANDLE;
    if (b.present.src && surface) {
        bool mine; { std::lock_guard g(show_lock); mine = held = !rebuild && !making; } if (mine) { // else the shower is making a new swapchain: this frame is not shown
        if (pace_on() && free_empty()) if (const int r = show_result.exchange(0)) { if (r == VK_ERROR_SURFACE_LOST_KHR) surface_again(); else swap_again = true; } // what the shower met
        static u32 shown; u32 want = win_size; if (!swap || want != shown || swap_again.exchange(false) || b.present.hdr != hdr_asked || present_free != (port_settings().fps == -1)) { hdr_asked = b.present.hdr; swap_create(); shown = want; }
        if (swap_w && swap_h) {
            VkResult r = next_image(1000000000, &acquire, &image);
            if (static const bool log = getenv("KZ_IMAGE_AGE") != nullptr; log && image < 16) kz_log("image %u drawn into %.2f ms after it was replaced, %.2f after the last picture went out", image, (gcm_time_ns() - replaced[image]) / 1e6, (gcm_time_ns() - last_shown) / 1e6);
            if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT) { shown = ~0u; image = ~0u; } else if (r == VK_ERROR_SURFACE_LOST_KHR) { surface_again(); image = ~0u; } else if (r == VK_TIMEOUT || r == VK_NOT_READY) image = ~0u; else if (r < 0) VKC(r);
        } }
        if (image == ~0u) { { std::lock_guard g(show_lock); held = taken = false; } show_cv.notify_all(); }
    }
    if (image != ~0u) {
        VkImage t = swap_images[image]; VkImageMemoryBarrier m{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER }; m.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; m.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; m.srcQueueFamilyIndex = m.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; m.image = t; m.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &m);
        auto& r = b.present.rect; float k = std::min((float)swap_w / r.extent.width, (float)swap_h / r.extent.height); s32 w = (s32)(r.extent.width * k + .5f), h = (s32)(r.extent.height * k + .5f); if (r.extent.width * 9 != r.extent.height * 16 && w * 50 >= (s32)swap_w * 49 && h * 50 >= (s32)swap_h * 49) w = (s32)swap_w, h = (s32)swap_h; /* 21:9 is 2.37, 2.39 or 2.4: a bar of a few pixels helps nobody */ const s32 x = ((s32)swap_w - w) / 2, y = ((s32)swap_h - h) / 2; // keep the picture's shape
        const VkClearColorValue black{}; if (w < (s32)swap_w || h < (s32)swap_h) vkCmdClearColorImage(cb, t, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &m.subresourceRange); // the bars. Without them all of it is drawn over anyway
        m.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; m.oldLayout = m.newLayout; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &m);
        VkImageBlit bl{}; bl.srcSubresource = bl.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; bl.srcOffsets[0] = { r.offset.x, r.offset.y, 0 }; bl.srcOffsets[1] = { (s32)(r.offset.x + r.extent.width), (s32)(r.offset.y + r.extent.height), 1 }; bl.dstOffsets[0] = { x, y, 0 }; bl.dstOffsets[1] = { std::min(x + w, (s32)swap_w), std::min(y + h, (s32)swap_h), 1 };
        const bool hdr = swap_hdr && b.present.hdr && image < swap_fbs.size(), colours = (hdr || (!swap_hdr && b.present.colours != 1)) && image < swap_fbs.size(); if (!colours) vkCmdBlitImage(cb, b.present.src->i, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, t, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_LINEAR); present_height = (u32)h;
        const Image* counter = b.present.overlay; if (counter && (counter->w + 8 >= (u32)w || counter->h + 8 >= (u32)h)) counter = nullptr; const bool paged = hdr && (counter || !b.present.over.empty()); if (paged && !page.i) page_make(); const s32 x0 = std::max(x, 0), y0 = std::max(y, 0); const VkRect2D whole{ { x0, y0 }, { (u32)(std::min(x + w, (s32)swap_w) - x0), (u32)(std::min(y + h, (s32)swap_h) - y0) } };
        auto light = [&](VkDescriptorSet set, s32 px, s32 py, s32 pw, s32 ph, float sw, float sh, float saturation) { // HDR: the picture, or the page, onto the screen
            VkRenderPassBeginInfo bi{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO }; bi.renderPass = hdr_rp; bi.framebuffer = swap_fbs[image]; bi.renderArea = { { 0, 0 }, { swap_w, swap_h } }; m.image = t; m.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; m.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; m.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; m.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, nullptr, 0, nullptr, 1, &m);
            vkCmdBeginRenderPass(cb, &bi, VK_SUBPASS_CONTENTS_INLINE); VkViewport vp{ (float)px, (float)py, (float)pw, (float)ph, 0, 1 }; vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, b.present.hdr_pipe); vkCmdSetViewport(cb, 0, 1, &vp); vkCmdSetScissor(cb, 0, 1, &whole); vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_layout, SET_TEX, 1, &set, 0, nullptr);
            struct { s32 at[2], size[2]; float src[4], light[4]; } push{ { px, py }, { pw, ph }, { sw, sh, saturation, 0 }, { b.present.white, b.present.peak / b.present.white, b.present.scene ? 1.f : 0.f, (float)(b.id % 64) } }; vkCmdPushConstants(cb, pipe_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, &push); vkCmdDraw(cb, 3, 1, 0, 0); vkCmdEndRenderPass(cb); };
        if (hdr && hdr_metadata && hdr_told != b.present.peak) { hdr_told = b.present.peak; VkHdrMetadataEXT d{ VK_STRUCTURE_TYPE_HDR_METADATA_EXT }; d.displayPrimaryRed = { .708f, .292f }; d.displayPrimaryGreen = { .170f, .797f }; d.displayPrimaryBlue = { .131f, .046f }; d.whitePoint = { .3127f, .3290f }; d.maxLuminance = d.maxContentLightLevel = b.present.peak; d.maxFrameAverageLightLevel = b.present.white; hdr_metadata(vk.dev, 1, &swap, &d); }
        if (paged) { m.image = page.i; m.srcAccessMask = 0; m.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; m.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; m.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &m); vkCmdClearColorImage(cb, page.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &m.subresourceRange); m.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; m.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; }
        if (hdr && !paged) light(b.present.colours_set, x, y, w, h, (float)r.extent.width, (float)r.extent.height, b.present.colours);
        else if (colours || (!swap_hdr && (counter || !b.present.over.empty()) && image < swap_fbs.size())) { // the FPS counter, top right of the picture, and the trophies, all one to one
            const s32 margin = std::max(4, h * 3 / 100); VkRenderPassBeginInfo bi{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO }; bi.renderPass = paged ? page_rp : over_rp; bi.framebuffer = paged ? page.fb : swap_fbs[image]; bi.renderArea = { { 0, 0 }, { swap_w, swap_h } };
            m.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; m.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, nullptr, 0, nullptr, 1, &m);
            vkCmdBeginRenderPass(cb, &bi, VK_SUBPASS_CONTENTS_INLINE);
            if (colours) { // the whole picture, where the copy would have put it
                VkViewport vp{ (float)x, (float)y, (float)w, (float)h, 0, 1 }; const VkRect2D& sc = whole;
                vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, b.present.colours_pipe); vkCmdSetViewport(cb, 0, 1, &vp); vkCmdSetScissor(cb, 0, 1, &sc); vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_layout, SET_TEX, 1, &b.present.colours_set, 0, nullptr);
                UtilPush push; push.ax = x; push.ay = y; push.flags = w; push.bit = h; push.color[0] = (float)r.extent.width; push.color[1] = (float)r.extent.height; push.color[2] = b.present.colours; push.color[3] = b.present.scene ? 1.f : 0.f; vkCmdPushConstants(cb, pipe_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, &push); vkCmdDraw(cb, 3, 1, 0, 0); }
            if (counter || !b.present.over.empty()) vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, b.present.overlay_pipe);
            auto lay = [&](VkDescriptorSet set, s32 ox, s32 oy, s32 ow, s32 oh, s32 sx, s32 sy, float fade, s32 cx0, s32 cy0, s32 cx1, s32 cy1) { // cx0 ..: inside of this only
                cx0 = std::max({ cx0, ox, x, 0 }); cy0 = std::max({ cy0, oy, y, 0 }); cx1 = std::min({ cx1, ox + ow, x + w, (s32)swap_w }); cy1 = std::min({ cy1, oy + oh, y + h, (s32)swap_h }); if (cx1 <= cx0 || cy1 <= cy0) return;
                VkViewport vp{ (float)cx0, (float)cy0, (float)(cx1 - cx0), (float)(cy1 - cy0), 0, 1 }; VkRect2D sc{ { cx0, cy0 }, { (u32)(cx1 - cx0), (u32)(cy1 - cy0) } }; vkCmdSetViewport(cb, 0, 1, &vp); vkCmdSetScissor(cb, 0, 1, &sc);
                vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_layout, SET_TEX, 1, &set, 0, nullptr); UtilPush push; push.color[0] = (float)(ox - sx); push.color[1] = (float)(oy - sy); push.color[2] = fade; vkCmdPushConstants(cb, pipe_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, &push); vkCmdDraw(cb, 3, 1, 0, 0); };
            if (counter) lay(b.present.overlay_set, x + w - margin - (s32)counter->w, y + margin, (s32)counter->w, (s32)counter->h, 0, 0, 0, x, y, x + w, y + h);
            const float pk = std::min(w / 1280.f, h / 720.f), px = x + (w - 1280 * pk) / 2, py = y + (h - 720 * pk) / 2; auto at = [](float v) { return (s32)std::lround(v); };
            for (auto& o : b.present.over) if (o.page) lay(o.set, at(px + o.x * pk), at(py + o.y * pk), (s32)o.w, (s32)o.h, o.sx, o.sy, o.fade, at(px + o.cx0 * pk), at(py + o.cy0 * pk), at(px + o.cx1 * pk), at(py + o.cy1 * pk));
                else lay(o.set, x + w - margin - (s32)o.w + at(o.x), y + margin + (counter ? (s32)counter->h + margin / 2 : 0), (s32)o.w, (s32)o.h, o.sx, o.sy, o.fade, x, y, x + w, y + h);
            vkCmdEndRenderPass(cb); if (paged) { VkMemoryBarrier pb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER }; pb.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; pb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &pb, 0, nullptr, 0, nullptr); light(page.set, 0, 0, (s32)swap_w, (s32)swap_h, (float)swap_w, (float)swap_h, 1); }
        } else { m.dstAccessMask = 0; m.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; m.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &m); }
        if (screen_shot()) shot_copy(cb, t);
    }
    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, b.times, 1); VKC(vkEndCommandBuffer(cb)); static const VkPipelineStageFlags at = VK_PIPELINE_STAGE_TRANSFER_BIT;
    if (image != ~0u) { si.waitSemaphoreCount = acquire ? 1 : 0; si.signalSemaphoreCount = 1; si.pWaitSemaphores = &acquire; si.pWaitDstStageMask = &at; si.pSignalSemaphores = &sem_render[image]; }
    if (static const u32 from = [] { const char* e = getenv("KZ_GPU_WAITS"); return e ? (u32)atoi(e) : ~0u; }(); image != ~0u && acquire && pictures >= from) { // tests
        static VkSemaphore none; static const u64 one = 1; static VkTimelineSemaphoreSubmitInfo tl{ VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO }; if (!none) { VkSemaphoreTypeCreateInfo ty{ VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO }; ty.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE; VkSemaphoreCreateInfo n{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &ty }; VKC(vkCreateSemaphore(vk.dev, &n, nullptr, &none)); kz_log("test: the graphics card waits from here on"); }
        tl.waitSemaphoreValueCount = 1; tl.pWaitSemaphoreValues = &one; si.pNext = &tl; si.pWaitSemaphores = &none; }
    VKC(vkResetFences(vk.dev, 1, &b.fence)); u64 sent = 0; static u64 sent_before; const u32 later = image != ~0u && pace_on() ? pace_later() : 0; const bool here = later && sent_before > 600000; // where a limit from outside waits: in the submit, or later on
    if (here) for (const u64 to = gcm_time_ns() + later; gcm_time_ns() < to;) YieldProcessor();
    if (reshade) { std::unique_lock g(show_lock); show_cv.wait_for(g, std::chrono::milliseconds(200), [] { return !unshown; }); }
    { std::lock_guard g(queue_lock); const u64 t0 = gcm_time_ns(); if (image != ~0u) test_limit('s'); VKC(vkQueueSubmit(vk.queue, 1, &si, b.fence)); sent = gcm_time_ns() - t0; if (image != ~0u) sent_before = sent + (here ? later : 0); } if (screen_shot()) shot_write(b.present);
    if (static const bool log = getenv("KZ_PRESENT_LOG") != nullptr; log && image != ~0u) { LARGE_INTEGER q; QueryPerformanceCounter(&q); kz_log("present %lld", q.QuadPart); } // pacing measurements
    if (image != ~0u && !pace_on()) { { std::lock_guard g(show_lock); held = taken = false; } show(image, b.present.world, false); } else if (image != ~0u) { b.shown = false; { std::lock_guard g(show_lock); to_show.push_back({ image, b.present.world, &b, sent, later, here, starved }); unshown++; held = taken = false; } show_cv.notify_all(); }
}
void (*recorder_starts)(); // gcm.cpp: the renderer also stands alone, in tests
std::atomic<u64> stat_recorder_cycles{ 0 }; // KZ_SPEED_LOG: its work, with what it waits for in the driver
static void recorder_main() {
    SetThreadDescription(GetCurrentThread(), L"gpu recorder"); thread_critical(); show_first(); if (void (*f)() = recorder_starts) f();
    for (;;) {
        Batch* b; { std::unique_lock g(work_mutex); work_cv.wait(g, [] { return quit || !work.empty(); }); if (work.empty()) return; b = work.front(); work.pop_front(); }
        timeline("record", (u32)b->draws.size(), (u32)b->id); const u64 began = KZ_WATCHES ? __rdtsc() : 0; record(*b); if (KZ_WATCHES) stat_recorder_cycles += __rdtsc() - began; timeline("submitted", (u32)b->passes.size(), (u32)b->id); { std::lock_guard g(work_mutex); b->submitted = true; } sent_cv.notify_all();
    }
}

// ---- start-up
static VKAPI_ATTR VkBool32 VKAPI_CALL on_message(VkDebugUtilsMessageSeverityFlagBitsEXT s, VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* d, void*) {
    // With the checks of shader reads (VK_LAYER_SYNCVAL_SHADER_ACCESSES_HEURISTIC=1) the layer takes every draw to read the whole vertex buffer: copies into parts that no draw reads any more look like mistakes.
    if (strstr(d->pMessage, "WRITE_AFTER_READ") && strstr(d->pMessage, "vkCmdCopyBuffer (")) return VK_FALSE;
    if (s & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) vk_errors++;
    static std::atomic<u32> shown; if (shown++ < 40) kz_log("vulkan %s: %s", s & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT ? "ERROR" : "warning", d->pMessage);
    return VK_FALSE;
}
void vk_init(const InitOptions& o) {
    std::vector<const char*> ext, layers; u32 n = 0;
    bool caps2 = false; { u32 k = 0; vkEnumerateInstanceExtensionProperties(nullptr, &k, nullptr); std::vector<VkExtensionProperties> e(k); vkEnumerateInstanceExtensionProperties(nullptr, &k, e.data()); for (auto& x : e) { caps2 |= !strcmp(x.extensionName, VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME); colour_spaces |= o.window && !strcmp(x.extensionName, VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME); } }
    if (o.window) { std::atomic<bool> up{ false }; window_start(&up); up.wait(false); window_extensions(ext); if (caps2) ext.push_back(VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME); if (colour_spaces) ext.push_back(VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME); }
    if (o.validate) {
        vkEnumerateInstanceLayerProperties(&n, nullptr); std::vector<VkLayerProperties> l(n); vkEnumerateInstanceLayerProperties(&n, l.data()); bool have = false; for (auto& x : l) have |= !strcmp(x.layerName, "VK_LAYER_KHRONOS_validation");
        if (!have) kz_fatal(nullptr, "vulkan: validation was asked for, but the layer is not installed");
        layers.push_back("VK_LAYER_KHRONOS_validation"); ext.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }
    VkApplicationInfo ai{ VK_STRUCTURE_TYPE_APPLICATION_INFO }; ai.apiVersion = VK_API_VERSION_1_1; ai.pApplicationName = "kz2";
    VkInstanceCreateInfo ii{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO }; ii.pApplicationInfo = &ai; ii.enabledExtensionCount = (u32)ext.size(); ii.ppEnabledExtensionNames = ext.data(); ii.enabledLayerCount = (u32)layers.size(); ii.ppEnabledLayerNames = layers.data();
    VkValidationFeatureEnableEXT on[] = { VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT }; VkValidationFeaturesEXT vf{ VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT }; vf.enabledValidationFeatureCount = 1; vf.pEnabledValidationFeatures = on; if (o.validate) ii.pNext = &vf;
    VKC(vkCreateInstance(&ii, nullptr, &vk.inst));
    if (o.validate) {
        VkDebugUtilsMessengerCreateInfoEXT m{ VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT }; m.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT; m.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT; m.pfnUserCallback = on_message;
        VKC(((PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(vk.inst, "vkCreateDebugUtilsMessengerEXT"))(vk.inst, &m, nullptr, &messenger));
    }
    if (o.window) surface_make();

    vkEnumeratePhysicalDevices(vk.inst, &n, nullptr); std::vector<VkPhysicalDevice> pd(n); vkEnumeratePhysicalDevices(vk.inst, &n, pd.data()); int best = -1;
    for (auto p : pd) {
        VkPhysicalDeviceProperties q; vkGetPhysicalDeviceProperties(p, &q); if (q.apiVersion < VK_API_VERSION_1_1) continue;
        u32 m = 0; vkGetPhysicalDeviceQueueFamilyProperties(p, &m, nullptr); std::vector<VkQueueFamilyProperties> f(m); vkGetPhysicalDeviceQueueFamilyProperties(p, &m, f.data());
        for (u32 i = 0; i < m; i++) { VkBool32 can = VK_TRUE; if (surface) vkGetPhysicalDeviceSurfaceSupportKHR(p, i, surface, &can); int score = q.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 2 : 1; if (can && f[i].queueFlags & VK_QUEUE_GRAPHICS_BIT && score > best) { best = score; vk.phys = p; vk.family = i; vk.props = q; } }
    }
    if (best < 0) kz_fatal(nullptr, "no graphics card with Vulkan 1.1 or later was found");
    vkGetPhysicalDeviceMemoryProperties(vk.phys, &vk.mem); VkPhysicalDeviceFeatures have; vkGetPhysicalDeviceFeatures(vk.phys, &have); auto& f = vk.feat; f = {};
    if (!have.textureCompressionBC || !have.independentBlend) kz_fatal(nullptr, "%s lacks BC textures or independent blending", vk.props.deviceName);
    if (vk.props.limits.maxStorageBufferRange < MIRROR_SIZE + VRING_SIZE) kz_fatal(nullptr, "%s: storage buffers are limited to %u bytes", vk.props.deviceName, vk.props.limits.maxStorageBufferRange);
    f.textureCompressionBC = f.independentBlend = VK_TRUE; f.depthClamp = have.depthClamp; f.samplerAnisotropy = have.samplerAnisotropy; f.occlusionQueryPrecise = have.occlusionQueryPrecise; f.fillModeNonSolid = have.fillModeNonSolid; f.depthBounds = have.depthBounds; f.sampleRateShading = have.sampleRateShading; f.logicOp = have.logicOp; f.wideLines = have.wideLines; f.largePoints = have.largePoints; f.vertexPipelineStoresAndAtomics = have.vertexPipelineStoresAndAtomics; f.depthBiasClamp = VK_FALSE;
    std::vector<VkExtensionProperties> ep; vkEnumerateDeviceExtensionProperties(vk.phys, nullptr, &n, nullptr); ep.resize(n); vkEnumerateDeviceExtensionProperties(vk.phys, nullptr, &n, ep.data());
    auto has = [&](const char* s) { for (auto& e : ep) if (!strcmp(e.extensionName, s)) return true; return false; }; ext.clear(); if (o.window) ext.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME); const bool metadata = colour_spaces && has(VK_EXT_HDR_METADATA_EXTENSION_NAME); if (metadata) ext.push_back(VK_EXT_HDR_METADATA_EXTENSION_NAME); hdr_listed = lists_hdr();
#ifdef _WIN32
    if (o.window && caps2 && has(VK_EXT_FULL_SCREEN_EXCLUSIVE_EXTENSION_NAME)) { ext.push_back(VK_EXT_FULL_SCREEN_EXCLUSIVE_EXTENSION_NAME); exclusive_ok = true; }
#endif
    VkPhysicalDeviceExtendedDynamicStateFeaturesEXT ed{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_FEATURES_EXT }; VkPhysicalDeviceFeatures2 f2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 }; const char* no = getenv("KZ_NO_EDS");
#ifndef _WIN32
    const bool test_tells = getenv("KZ_PACE_LOG") && has(VK_KHR_PRESENT_ID_EXTENSION_NAME) && has(VK_KHR_PRESENT_WAIT_EXTENSION_NAME); if (test_tells) { ext.push_back(VK_KHR_PRESENT_ID_EXTENSION_NAME); ext.push_back(VK_KHR_PRESENT_WAIT_EXTENSION_NAME); }
    const bool clocks = has(VK_EXT_CALIBRATED_TIMESTAMPS_EXTENSION_NAME); if (clocks) ext.push_back(VK_EXT_CALIBRATED_TIMESTAMPS_EXTENSION_NAME);
#endif
    if (has(VK_EXT_EXTENDED_DYNAMIC_STATE_EXTENSION_NAME) && !(no && *no == '1')) { f2.pNext = &ed; vkGetPhysicalDeviceFeatures2(vk.phys, &f2); vk.eds = ed.extendedDynamicState; } if (vk.eds) ext.push_back(VK_EXT_EXTENDED_DYNAMIC_STATE_EXTENSION_NAME);
    VkPhysicalDeviceConditionalRenderingFeaturesEXT cr{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CONDITIONAL_RENDERING_FEATURES_EXT }; const char* nc = getenv("KZ_NO_CONDITIONAL");
    if (has(VK_EXT_CONDITIONAL_RENDERING_EXTENSION_NAME) && !(nc && *nc == '1')) { f2.pNext = &cr; vkGetPhysicalDeviceFeatures2(vk.phys, &f2); vk.conditional = cr.conditionalRendering; cr.inheritedConditionalRendering = VK_FALSE; cr.pNext = nullptr; } if (vk.conditional) ext.push_back(VK_EXT_CONDITIONAL_RENDERING_EXTENSION_NAME);
    const char* vl = getenv("KZ_VIEW_LISTS"); if ((vl ? *vl == '1' : vk.props.vendorID == 0x1002) && has(VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME)) { vk.view_lists = true; ext.push_back(VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME); } // AMD: see image_create
    const char* dg = getenv("KZ_DEPTH_GENERAL"); vk.depth_general = dg ? *dg == '1' : vk.props.vendorID == 0x1002; // AMD: see image_layout in vk.h
    VkFormatProperties fp; vkGetPhysicalDeviceFormatProperties(vk.phys, VK_FORMAT_D24_UNORM_S8_UINT, &fp); const char* d32 = getenv("KZ_D32"); bool d24 = fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT && fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT && !(d32 && *d32 == '1'); vk.depth24 = d24 ? VK_FORMAT_D24_UNORM_S8_UINT : VK_FORMAT_D32_SFLOAT_S8_UINT;

    float prio = 1; VkDeviceQueueCreateInfo qi{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO }; qi.queueFamilyIndex = vk.family; qi.queueCount = 1; qi.pQueuePriorities = &prio;
    // Mesa on AMD cuts packHalf2x16 off where the RSX rounds to the nearest (every step a little too dark); its conversion to a real 16-bit number rounds as it should, so its shaders use that
    VkPhysicalDeviceShaderFloat16Int8Features f16{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES }; if (vk.props.apiVersion >= VK_API_VERSION_1_2) {
        VkPhysicalDeviceDriverProperties by{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES }; VkPhysicalDeviceProperties2 q{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 }; q.pNext = &by; vkGetPhysicalDeviceProperties2(vk.phys, &q);
        if (by.driverID == VK_DRIVER_ID_MESA_RADV) { f2.pNext = &f16; vkGetPhysicalDeviceFeatures2(vk.phys, &f2); vk.real_half = f16.shaderFloat16; f16.shaderInt8 = VK_FALSE; f16.pNext = nullptr; vk.depth_direct = true; } }
    // D32S8 as well with Mesa's driver (on a Steam Deck the copies took 2.2 of 20 ms). AMD's own driver keeps the copy: it has read this depth wrongly on several cards (depth_test.cpp).
    vk.depth_direct |= d24; if (const char* e = getenv("KZ_MS_DEPTH")) vk.depth_direct = *e != '0';
    VkDeviceCreateInfo di{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO }; di.queueCreateInfoCount = 1; di.pQueueCreateInfos = &qi; di.enabledExtensionCount = (u32)ext.size(); di.ppEnabledExtensionNames = ext.data(); di.pEnabledFeatures = &f; void* chain = nullptr; if (vk.real_half) chain = &f16; if (vk.eds) { ed.pNext = chain; chain = &ed; } if (vk.conditional) { cr.pNext = chain; chain = &cr; } di.pNext = chain;
    VkPhysicalDeviceTimelineSemaphoreFeatures tl{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES }; if (getenv("KZ_GPU_WAITS")) { tl.timelineSemaphore = VK_TRUE; tl.pNext = (void*)di.pNext; di.pNext = &tl; } // tests
#ifndef _WIN32
    VkPhysicalDevicePresentIdFeaturesKHR test_i{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR }; VkPhysicalDevicePresentWaitFeaturesKHR test_w{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR }; if (test_tells) { test_i.presentId = test_w.presentWait = VK_TRUE; test_i.pNext = &test_w; test_w.pNext = (void*)di.pNext; di.pNext = &test_i; }
#endif
    VKC(vkCreateDevice(vk.phys, &di, nullptr, &vk.dev));
#ifndef _WIN32
    if (test_tells && (test_shown = (PFN_vkWaitForPresentKHR)vkGetDeviceProcAddr(vk.dev, "vkWaitForPresentKHR"))) std::thread(test_shown_main).detach();
#endif
#ifndef _WIN32
    if (clocks) calibrate = (PFN_vkGetCalibratedTimestampsEXT)vkGetDeviceProcAddr(vk.dev, "vkGetCalibratedTimestampsEXT");
#endif
    vkGetDeviceQueue(vk.dev, vk.family, 0, &vk.queue); reshade_look(); if (metadata) hdr_metadata = (PFN_vkSetHdrMetadataEXT)vkGetDeviceProcAddr(vk.dev, "vkSetHdrMetadataEXT");
    if (exclusive_ok) surface_caps2 = (PFN_vkGetPhysicalDeviceSurfaceCapabilities2KHR)vkGetInstanceProcAddr(vk.inst, "vkGetPhysicalDeviceSurfaceCapabilities2KHR");
    if (vk.conditional) { vk.BeginConditional = (PFN_vkCmdBeginConditionalRenderingEXT)vkGetDeviceProcAddr(vk.dev, "vkCmdBeginConditionalRenderingEXT"); vk.EndConditional = (PFN_vkCmdEndConditionalRenderingEXT)vkGetDeviceProcAddr(vk.dev, "vkCmdEndConditionalRenderingEXT"); }
#define FN(x) vk.x = (PFN_vkCmd##x##EXT)vkGetDeviceProcAddr(vk.dev, "vkCmd" #x "EXT")
    if (vk.eds) { FN(SetCullMode); FN(SetFrontFace); FN(SetPrimitiveTopology); FN(SetDepthTestEnable); FN(SetDepthWriteEnable); FN(SetDepthCompareOp); FN(SetDepthBoundsTestEnable); FN(SetStencilTestEnable); FN(SetStencilOp); }
#undef FN
    // The number is packed in the maker's own way; the driver's text, where there is one, says what its installer calls it ("26.1.1 (AMD proprietary)")
    char number[48]; const u32 dv = vk.props.driverVersion; if (vk.props.vendorID == 0x10DE) snprintf(number, sizeof number, "%u.%u", dv >> 22, dv >> 14 & 255); else snprintf(number, sizeof number, "%u.%u.%u", dv >> 22, dv >> 12 & 1023, dv & 4095);
    VkPhysicalDeviceDriverProperties dp2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES }; if (vk.props.apiVersion >= VK_API_VERSION_1_2) { VkPhysicalDeviceProperties2 p2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 }; p2.pNext = &dp2; vkGetPhysicalDeviceProperties2(vk.phys, &p2); }
    vk.maker_driver = dp2.driverID == VK_DRIVER_ID_AMD_PROPRIETARY; vkGetPhysicalDeviceQueueFamilyProperties(vk.phys, &vk.families, nullptr);
    kz_log("vulkan: %s%s, driver %s%s%s%s, API %u.%u, %s%s, %s%s%s", vk.props.deviceName, vk.props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? " (integrated)" : "", number, *dp2.driverInfo ? " (" : "", dp2.driverInfo, *dp2.driverInfo ? ")" : "", VK_API_VERSION_MAJOR(vk.props.apiVersion), VK_API_VERSION_MINOR(vk.props.apiVersion), vk.eds ? "dynamic state" : "no dynamic state", vk.conditional ? ", conditional rendering" : "", d24 ? "D24S8" : "D32S8", vk.view_lists ? ", view formats named" : "", vk.depth_general ? ", depth kept readable" : "");

    for (auto& b : batches) {
        VkCommandPoolCreateInfo pi{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO }; pi.queueFamilyIndex = vk.family; pi.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT; VKC(vkCreateCommandPool(vk.dev, &pi, nullptr, &b.pool));
        VkCommandBuffer cb[2]; VkCommandBufferAllocateInfo ci{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO }; ci.commandPool = b.pool; ci.commandBufferCount = 2; VKC(vkAllocateCommandBuffers(vk.dev, &ci, cb)); b.pre_cb = cb[0]; b.cb = cb[1];
        VkFenceCreateInfo fi{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO }; VKC(vkCreateFence(vk.dev, &fi, nullptr, &b.fence)); VkQueryPoolCreateInfo qp{ VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO }; qp.queryType = VK_QUERY_TYPE_OCCLUSION; qp.queryCount = QUERIES_PER_BATCH; VKC(vkCreateQueryPool(vk.dev, &qp, nullptr, &b.queries)); { VkQueryPoolCreateInfo tq{ VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO }; tq.queryType = VK_QUERY_TYPE_TIMESTAMP; tq.queryCount = marks_on ? MARKS : 2; VKC(vkCreateQueryPool(vk.dev, &tq, nullptr, &b.times)); }
    }
    VkSemaphoreCreateInfo si{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO }; for (auto& s : sem_acquire) VKC(vkCreateSemaphore(vk.dev, &si, nullptr, &s));
    vmem_ring_base = MIRROR_SIZE; u64 open_ = 0, all_ = 0; for (u32 i = 0; i < vk.mem.memoryTypeCount; i++) { const auto& t = vk.mem.memoryTypes[i]; const u64 size = vk.mem.memoryHeaps[t.heapIndex].size; if (!(t.propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) continue; all_ = std::max(all_, size); constexpr VkMemoryPropertyFlags need = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT; if ((t.propertyFlags & need) == need) open_ = std::max(open_, size); }
    const char* de = getenv("KZ_DIRECT"); direct = open_ >= (3ull << 30) && vk.props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU && !(de && *de == '0'); if (de && *de == '2') direct = open_ > 0;
    // The size of the card's memory says nothing about what is left of it: other programs have some, and on a card of 4 GB the game itself needs most of the rest. So the driver is asked how much there is for this program, and 3 GB
    // of it must be free; and where it refuses the buffers all the same, they go into the computer's memory as before. KZ_DIRECT_FREE=megabytes: tests, as if so much were free.
    u64 free_ = ~0ull; if (direct) {
        bool told = false; u32 n = 0; vkEnumerateDeviceExtensionProperties(vk.phys, nullptr, &n, nullptr); std::vector<VkExtensionProperties> ep(n); vkEnumerateDeviceExtensionProperties(vk.phys, nullptr, &n, ep.data()); for (auto& e : ep) told |= !strcmp(e.extensionName, VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
        if (told) { VkPhysicalDeviceMemoryBudgetPropertiesEXT mb{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT }; VkPhysicalDeviceMemoryProperties2 m2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2, &mb }; vkGetPhysicalDeviceMemoryProperties2(vk.phys, &m2); free_ = 0;
            for (u32 i = 0; i < vk.mem.memoryHeapCount; i++) if (vk.mem.memoryHeaps[i].size == open_ && vk.mem.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) free_ = std::max<u64>(free_, mb.heapBudget[i] - std::min(mb.heapBudget[i], mb.heapUsage[i])); }
        if (const char* e = getenv("KZ_DIRECT_FREE")) free_ = strtoull(e, nullptr, 10) << 20; if (free_ < (3ull << 30) && !(de && *de == '2')) direct = false; }
    if (direct) { ring = buffer_create(RING_SIZE + UBO_SLACK, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true, false, true); vmem = buffer_create(MIRROR_SIZE + VRING_SIZE, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false, false, true);
        if (!ring.b || !vmem.b) { buffer_destroy(ring); buffer_destroy(vmem); direct = false; kz_log("gpu: the card has no room for the buffers of the vertices and constants"); } }
    kz_log("gpu: %llu MB of memory on the card, %llu MB of it open to the processor, %lld MB free: vertices and constants are %s", (unsigned long long)(all_ >> 20), (unsigned long long)(open_ >> 20), free_ == ~0ull ? -1ll : (long long)(free_ >> 20), direct ? "written straight into it" : "copied by the card");
    if (!direct) { ring = buffer_create(RING_SIZE + UBO_SLACK, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
        vstage = buffer_create(VRING_SIZE, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true); vmem = buffer_create(MIRROR_SIZE + VRING_SIZE, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false); }

    auto layout = [](std::vector<VkDescriptorSetLayoutBinding> b) { VkDescriptorSetLayoutCreateInfo ci{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO }; ci.bindingCount = (u32)b.size(); ci.pBindings = b.data(); VkDescriptorSetLayout l; VKC(vkCreateDescriptorSetLayout(vk.dev, &ci, nullptr, &l)); return l; };
    set_state = layout({ { B_VERTEX, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT }, { B_VS, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT }, { B_FS, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_FRAGMENT_BIT } });
    std::vector<VkDescriptorSetLayoutBinding> t; for (u32 i = 0; i < 16; i++) t.push_back({ i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT }); set_tex = layout(t);
    set_capture = layout({ { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT } });
    VkDescriptorSetLayout sl[] = { set_state, set_tex, set_capture }; VkPushConstantRange pc{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, 64 }; VkPipelineLayoutCreateInfo pl{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO }; pl.setLayoutCount = 3; pl.pSetLayouts = sl; pl.pushConstantRangeCount = 1; pl.pPushConstantRanges = &pc; VKC(vkCreatePipelineLayout(vk.dev, &pl, nullptr, &pipe_layout));
    VkDescriptorPoolSize ps[] = { { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1 }, { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 2 } }; VkDescriptorPoolCreateInfo dp{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO }; dp.maxSets = 1; dp.poolSizeCount = 2; dp.pPoolSizes = ps; VkDescriptorPool pool; VKC(vkCreateDescriptorPool(vk.dev, &dp, nullptr, &pool));
    VkDescriptorSetAllocateInfo da{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO }; da.descriptorPool = pool; da.descriptorSetCount = 1; da.pSetLayouts = &set_state; VKC(vkAllocateDescriptorSets(vk.dev, &da, &state_set));
    VkDescriptorBufferInfo bi[3] = { { vmem.b, 0, MIRROR_SIZE + VRING_SIZE }, { ring.b, 0, 16384 }, { ring.b, 0, 16384 } }; VkWriteDescriptorSet w[3]; for (u32 i = 0; i < 3; i++) { w[i] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }; w[i].dstSet = state_set; w[i].dstBinding = i; w[i].descriptorCount = 1; w[i].descriptorType = i ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w[i].pBufferInfo = &bi[i]; } vkUpdateDescriptorSets(vk.dev, 3, w, 0, nullptr);
#ifdef _WIN32
    { const char* e = getenv("KZ_ACQUIRE_BY"); by_semaphore = e ? *e == 's' : vk.props.vendorID != 0x1002; if (!by_semaphore && o.window) kz_log("display: the graphics card never waits for the display"); }
#endif
    quit = false; recorder = std::thread(recorder_main); batch_open();
}
void vk_shutdown() {
    batch_wait(cur->id); { std::lock_guard g(work_mutex); quit = true; } work_cv.notify_all(); recorder.join();
    if (shower.joinable()) { bool gone; { std::unique_lock g(show_lock); fetch = rebuild = false; show_quit = true; show_cv.notify_all(); gone = show_cv.wait_for(g, std::chrono::seconds(4), [] { return shower_gone; }); }
        if (!gone) { if (spare.joinable()) spare.join(); kz_log("display: the driver has not come back; the game ends without waiting for it"); shower.detach(); return; } shower.join(); } vkDeviceWaitIdle(vk.dev); if (spare.joinable()) spare.join();
}
}
void display_mode_changed() { rsx::display_mode_post(); } void picture_shape_changed() { rsx::picture_shape_post(); }

// Before the settings are read, long before vk_init: will the game run on graphics built into the processor? The same choice as there (a card of its own goes first), with an
// instance of its own that is gone again afterwards. KZ_INTEGRATED=1 or 0: tests.
bool gpu_integrated() {
    if (const char* e = getenv("KZ_INTEGRATED")) return *e == '1';
    VkApplicationInfo ai{ VK_STRUCTURE_TYPE_APPLICATION_INFO }; ai.apiVersion = VK_API_VERSION_1_1; VkInstanceCreateInfo ii{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO }; ii.pApplicationInfo = &ai;
    VkInstance inst; if (vkCreateInstance(&ii, nullptr, &inst) != VK_SUCCESS) return false; // vk_init says what is wrong
    uint32_t n = 0; vkEnumeratePhysicalDevices(inst, &n, nullptr); std::vector<VkPhysicalDevice> pd(n); vkEnumeratePhysicalDevices(inst, &n, pd.data()); pd.resize(n); bool own = false, built_in = false;
    for (auto p : pd) { VkPhysicalDeviceProperties q; vkGetPhysicalDeviceProperties(p, &q); if (q.apiVersion < VK_API_VERSION_1_1) continue; own |= q.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU; built_in |= q.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU; }
    vkDestroyInstance(inst, nullptr); return built_in && !own;
}
