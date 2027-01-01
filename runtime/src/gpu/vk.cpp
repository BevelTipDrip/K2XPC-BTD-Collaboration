// Vulkan device, memory, batches, recorder thread and swapchain. See vk.h for the threading rules.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../display_sync.h"
#include <windows.h>
#ifdef _WIN32
#include <tlhelp32.h>
#endif
#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#ifndef _WIN32
#include <cerrno>
#include <csignal>
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif
#include "vk.h"
#include "skinning.h"
#include "indices.h"
#include <cmath>
#include "../gcm.h"
#include "../audit.h"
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
namespace rsx {
Device vk; std::atomic<u32> vk_errors{ 0 }; Batch* cur; Buffer ring, vmem; VkDeviceSize vmem_ring_base, vmem_main_base;
VkDescriptorSetLayout set_state, set_tex, set_capture; VkPipelineLayout pipe_layout; VkDescriptorSet state_set; u64 stat_waits, stat_wait_us;
static VkDebugUtilsMessengerEXT messenger;

static constexpr u32 RING_SIZE = 192u << 20, VRING_SIZE = 64u << 20, MIRROR_SIZE = 256u << 20, UBO_SLACK = 65536, BATCHES = 32;

// ---- memory: blocks per memory type, first fit. Images and buffers never share a block (bufferImageGranularity).
struct MemBlock { VkDeviceMemory m; u32 type; bool image; u8* map; VkDeviceSize size; std::map<VkDeviceSize, VkDeviceSize> free; };
static std::vector<MemBlock*> blocks; static std::mutex mem_mutex;
// KZ_MEMORY_AHEAD=1: the next ordinary block of a kind is asked for by a thread of its own as soon as less than half a block of it is free. On the Steam Deck the driver takes 7 to 10 ms for one, and asked for in the middle of a frame, when
// something new comes into view, that was a missed refresh each time. Costs up to one block a kind that is in use. If the driver has none left, nobody asks ahead again, and the draw that needs one does it as before.
struct Asked { u32 type; bool image, none; }; static std::vector<Asked> asked; static std::condition_variable asked_done; static constexpr VkDeviceSize BLOCK = 64 << 20;
static const bool ask_ahead = [] { const char* e = getenv("KZ_MEMORY_AHEAD"); return e && *e == '1'; }();
static Asked* asked_for(u32 type, bool image) { for (auto& a : asked) if (a.type == type && a.image == image) return &a; return nullptr; }
static void ask_next(u32 type, bool image, bool map) { // under mem_mutex
    if (!ask_ahead || asked_for(type, image)) return; VkDeviceSize left = 0; for (auto* b : blocks) if (b->type == type && b->image == image) for (auto& f : b->free) left += f.second; if (left >= BLOCK / 2) return;
    asked.push_back({ type, image, false }); std::thread([=] {
        SetThreadDescription(GetCurrentThread(), L"card memory"); VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; ai.allocationSize = BLOCK; ai.memoryTypeIndex = type; auto* b = new MemBlock{ VK_NULL_HANDLE, type, image, nullptr, BLOCK, {} };
        const u64 t0 = gcm_time_ns(); bool ok = vkAllocateMemory(vk.dev, &ai, nullptr, &b->m) == VK_SUCCESS; if (ok && map && vkMapMemory(vk.dev, b->m, 0, VK_WHOLE_SIZE, 0, (void**)&b->map) != VK_SUCCESS) { vkFreeMemory(vk.dev, b->m, nullptr); ok = false; }
        kz_log("gpu: 64 MB more of the card's memory ahead of time (type %u%s), %s, %.2f ms", type, image ? ", images" : "", ok ? "there" : "none left", (gcm_time_ns() - t0) / 1e6);
        std::lock_guard g(mem_mutex); if (ok) { b->free[0] = b->size; blocks.push_back(b); asked.erase(asked.begin() + (asked_for(type, image) - asked.data())); } else { delete b; asked_for(type, image)->none = true; } asked_done.notify_all();
    }).detach();
}
static Mem mem_take(const VkMemoryRequirements& r, VkMemoryPropertyFlags want, VkMemoryPropertyFlags prefer, bool image) {
    std::unique_lock g(mem_mutex); u32 type = ~0u;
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
    const bool map = want & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT; auto look = [&]() -> Mem { for (auto* b : blocks) if (b->type == type && b->image == image) if (Mem m = fit(b); m.block) { if (r.size < BLOCK) ask_next(type, image, map); return m; } return {}; };
    if (Mem m = look(); m.block) return m;
    if (auto* a = asked_for(type, image); a && !a->none && r.size < BLOCK) { asked_done.wait(g, [&] { auto* now = asked_for(type, image); return !now || now->none; }); if (Mem m = look(); m.block) return m; } // on its way already
    VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; ai.allocationSize = std::max<VkDeviceSize>(r.size, 64 << 20); ai.memoryTypeIndex = type;
    auto* b = new MemBlock{ VK_NULL_HANDLE, type, image, nullptr, ai.allocationSize, {} }; const u64 t0 = gcm_time_ns(); { audit::Span asks(audit::CARD_MEMORY, (u32)(ai.allocationSize >> 20), type); VKC(vkAllocateMemory(vk.dev, &ai, nullptr, &b->m)); }
    if (want & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) VKC(vkMapMemory(vk.dev, b->m, 0, VK_WHOLE_SIZE, 0, (void**)&b->map));
    kz_log("gpu: %llu MB more of the card's memory (type %u%s), %.2f ms, thread %lu", (unsigned long long)(ai.allocationSize >> 20), type, image ? ", images" : "", (gcm_time_ns() - t0) / 1e6, GetCurrentThreadId());
    b->free[0] = b->size; blocks.push_back(b); return fit(b);
}
static void mem_give(Mem& m) {
    if (!m.block) return;
    std::lock_guard g(mem_mutex); auto& f = m.block->free; auto it = f.emplace(m.off, m.size).first;
    if (auto n = std::next(it); n != f.end() && it->first + it->second == n->first) { it->second += n->second; f.erase(n); }
    if (it != f.begin()) { auto p = std::prev(it); if (p->first + p->second == it->first) { p->second += it->second; f.erase(it); it = p; } }
    if (it->second == m.block->size && m.block->size > 64 << 20) { vkFreeMemory(vk.dev, m.block->m, nullptr); blocks.erase(std::find(blocks.begin(), blocks.end(), m.block)); delete m.block; } // keep ordinary blocks for reuse
    m = {};
}
Buffer buffer_create(VkDeviceSize size, VkBufferUsageFlags usage, bool host, bool cached) {
    Buffer b; b.size = size; VkBufferCreateInfo ci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO }; ci.size = size; ci.usage = usage; VKC(vkCreateBuffer(vk.dev, &ci, nullptr, &b.b));
    VkMemoryRequirements r; vkGetBufferMemoryRequirements(vk.dev, b.b, &r);
    b.mem = mem_take(r, host ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, cached ? VK_MEMORY_PROPERTY_HOST_CACHED_BIT : 0, false);
    VKC(vkBindBufferMemory(vk.dev, b.b, b.mem.m, b.mem.off)); return b;
}
void buffer_destroy(Buffer& b) { if (b.b) { vkDestroyBuffer(vk.dev, b.b, nullptr); mem_give(b.mem); } b = {}; }
// A buffer the CPU writes and the GPU reads, in video memory the CPU can write through the PCIe BAR (KZ_RING_VRAM, KZ_VERTEX_VRAM; experiments, off unless set):
// the bytes cross the bus as they are written, and the GPU reads them from its own memory instead of fetching them from system memory while it draws or copies.
// Only with resizable BAR: the memory type must be device-local, host-visible and coherent in a heap of at least 2 GB; a card without it has a 256 MB window, too
// small for the rings. The memory is write-combined: never read through the mapping. false: not possible here, out is untouched.
bool buffer_create_bar(Buffer& out, VkDeviceSize size, VkBufferUsageFlags usage, const char* what) {
    constexpr VkMemoryPropertyFlags want = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    Buffer b; b.size = size; VkBufferCreateInfo ci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO }; ci.size = size; ci.usage = usage; VKC(vkCreateBuffer(vk.dev, &ci, nullptr, &b.b));
    VkMemoryRequirements r; vkGetBufferMemoryRequirements(vk.dev, b.b, &r); u32 type = ~0u;
    for (u32 i = 0; i < vk.mem.memoryTypeCount && type == ~0u; i++) if (r.memoryTypeBits >> i & 1 && (vk.mem.memoryTypes[i].propertyFlags & want) == want) type = i; // the type mem_take() will choose
    const VkDeviceSize heap = type == ~0u ? 0 : vk.mem.memoryHeaps[vk.mem.memoryTypes[type].heapIndex].size;
    if (type == ~0u || heap < (2ull << 30) || vk.mem.memoryTypes[type].propertyFlags & (VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT | VK_MEMORY_PROPERTY_PROTECTED_BIT | 0xC0 /* AMD device coherent, uncached */)) {
        vkDestroyBuffer(vk.dev, b.b, nullptr); kz_log("gpu: %s stays in system memory: no device-local, host-visible memory type in a heap of 2 GB or more (resizable BAR off?)", what); return false; }
    b.mem = mem_take(r, want, 0, false); VKC(vkBindBufferMemory(vk.dev, b.b, b.mem.m, b.mem.off));
    kz_log("gpu: %s in video memory written through the BAR (memory type %u, heap of %llu MB)", what, type, (unsigned long long)(heap >> 20)); out = b; return true;
}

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
u32 image_uid() { static std::atomic<u32> uid{ 1 }; return uid++; }
Image* image_create(const ImageDesc& d) {
    auto* i = new Image; i->fmt = d.fmt; i->w = d.w; i->h = d.h; i->d = d.d; i->levels = d.levels; i->layers = d.layers; i->samples = d.samples; i->cube = d.cube; i->mutable_fmt = d.mutable_fmt; i->aspect = aspect_of(d.fmt); i->uid = image_uid();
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
    VkImageView& v = i->views[key]; if (v) return v;
    static const VkComponentSwizzle s[] = { VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_G, VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_A, VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_ONE };
    VkImageViewCreateInfo ci{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO }; ci.image = i->i; ci.viewType = type; ci.format = fmt; ci.subresourceRange = { aspect, first, levels, i->layer, i->layers };
    if (swizzle != SW_ID) ci.components = { s[swizzle & 7], s[swizzle >> 3 & 7], s[swizzle >> 6 & 7], s[swizzle >> 9 & 7] };
    VKC(vkCreateImageView(vk.dev, &ci, nullptr, &v)); return v;
}

// ---- batches
static Batch batches[BATCHES]; static u64 next_id = 1, finished = 0; static u64 ring_head, ring_tail, vring_head, vring_tail; static Buffer vstage;
static bool vertex_direct;                                             // KZ_VERTEX_VRAM: vstage is no buffer of its own but the ring part of vmem, mapped; nothing to copy
static std::deque<Batch*> work; static std::mutex work_mutex; static std::condition_variable work_cv, sent_cv; static std::thread recorder; static bool quit;
// KZ_CARD_WATCH=1: which batches is the card done with? The queue thread asked for the fence every 16 draws, at each label and each tick, some 200 times a frame, and NVIDIA's driver for Windows asks the system each time: 0.2 ms a frame. Now a thread
// waits for the fences, one after the other, and writes down how far the card is; asking is a look at memory. Nobody else may take a batch back before that thread has let go of its fence (batch_wait waits for it as well).
static const bool watched = [] { const char* e = getenv("KZ_CARD_WATCH"); return e && *e == '1'; }(); static std::atomic<u64> sent_id{ 0 }, done_id{ 0 }; static std::atomic<u32> waiting{ 0 };
static void card_watch() {
    SetThreadDescription(GetCurrentThread(), L"card watch"); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    for (u64 id = 1;; id++) {
        for (u64 s; (s = sent_id.load(std::memory_order_acquire)) < id;) sent_id.wait(s, std::memory_order_acquire); u32 seconds = 0;
        for (VkResult r; (r = vkWaitForFences(vk.dev, 1, &batches[id % BATCHES].fence, VK_TRUE, 1000000000)) != VK_SUCCESS;) { seconds = waiting.load() ? seconds + 1 : 0; if (r != VK_TIMEOUT || seconds >= 10) kz_fatal(nullptr, "vulkan: the GPU did not finish batch %llu (%d)", (unsigned long long)id, r); }
        done_id.store(id, std::memory_order_release); done_id.notify_all();
    }
}
static void card_sent(u64 id) { if (!watched) return; static const bool started = (std::thread(card_watch).detach(), true); (void)started; sent_id.store(id, std::memory_order_release); sent_id.notify_one(); } // the recorder, after each submit
u64 batch_finished() { return finished; }
bool batch_busy() { return finished + 1 < cur->id; }
static void batch_open() { // next_id - 1 is the newest batch
    Batch& b = batches[next_id % BATCHES]; if (next_id > BATCHES) batch_wait(next_id - BATCHES);
    b.id = next_id++; b.cmds.clear(); b.draws.clear(); b.passes.clear(); b.fns.clear(); b.pre.clear(); b.uploads.clear(); b.pieces.clear(); b.pieces_new.clear(); b.skins.clear(); b.chores.clear(); b.chores_taken = b.chores_done = 0; b.pre_waits = false; b.query_count = 0; b.present = {}; b.submitted = false; b.ring_end = ring_head; b.vring_begin = b.vring_end = vring_head; cur = &b;
}
// ---- copies that are put off
static u64 settled;                                                    // all chores of the batches up to this one are done
static std::vector<u64> read_by;                                       // per 4 KB page of guest memory: the last batch with a chore that reads it
// On, for testing by the player (KZ_CHORES=0 turns it off). The engine may reuse memory as soon as the queue has read past a draw (the get pointer), without a label, and a copy put
// off until then could read what the engine has already written there. No such case has been seen (the white ground of 15 December was the IO mapping), and no gain was measurable either.
static bool chores_on = [] { const char* e = getenv("KZ_CHORES"); return !e || *e != '0'; }();
bool chores_late() { return chores_on; } u32 chores_settled;
static void chores_run(Batch& b) { const u32 n = (u32)b.chores.size(); struct Timed { u64 t0 = audit::on ? audit::now() : 0, n = 0; ~Timed() { if (n && audit::on) audit::count(audit::CHORE_NS, audit::now() - t0, n); } } timed; for (u32 k; (k = b.chores_taken.fetch_add(8, std::memory_order_relaxed)) < n;) { const u32 e = std::min(k + 8, n); for (u32 i = k; i < e; i++) b.chores[i].run(b.chores[i]); b.chores_done.fetch_add(e - k, std::memory_order_release); timed.n += e - k; } }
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
void chores_settle() {
    chores_settled++;
    for (u64 id = std::max(settled, cur->id > BATCHES ? cur->id - BATCHES : 0) + 1; id < cur->id; id++) { Batch& b = batches[id % BATCHES]; if (b.id == id && !b.submitted.load()) { chores_run(b); chores_wait(b); } }
    for (auto& c : cur->chores) c.run(c); cur->chores.clear(); settled = cur->id - 1;
}
void chores_before_write(u32 ea, u32 size) { if (read_by.empty() || !size) return; for (u64 p = ea >> 12, e = ((u64)ea + size - 1) >> 12; p <= e; p++) if (read_by[p] > settled) { chores_settle(); return; } }
void (*batch_closing)();
void batch_submit(const char* who) {
    if (audit::on) { const u64 t = audit::now(); audit::put(audit::CLOSE, t, t, (u32)cur->id, (u32)cur->draws.size(), 0, who); }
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
// KZ_WAITS: the card's clock against ours (VK_EXT_calibrated_timestamps), compared anew every 32 batches
static PFN_vkGetCalibratedTimestampsEXT calibrated; static u64 clock_card, clock_ours;
static void audit_times(Batch& b) {
    static u32 n; if (n++ % 32 == 0) {
        VkCalibratedTimestampInfoEXT i[2]{ { VK_STRUCTURE_TYPE_CALIBRATED_TIMESTAMP_INFO_EXT }, { VK_STRUCTURE_TYPE_CALIBRATED_TIMESTAMP_INFO_EXT } }; i[0].timeDomain = VK_TIME_DOMAIN_DEVICE_EXT; i[1].timeDomain = VK_TIME_DOMAIN_QUERY_PERFORMANCE_COUNTER_EXT;
        u64 t[2], off; LARGE_INTEGER f; QueryPerformanceFrequency(&f); if (calibrated(vk.dev, 2, i, t, &off) == VK_SUCCESS) { clock_card = t[0]; clock_ours = t[1] / f.QuadPart * 1000000000ull + t[1] % f.QuadPart * 1000000000ull / f.QuadPart; } }
    u64 t[3]; if (!clock_card || vkGetQueryPoolResults(vk.dev, b.times, 0, 3, sizeof t, t, 8, VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) return; audit::count(audit::DOWN_TIMES, 24, 3);
    auto ours = [](u64 v) { return clock_ours + (u64)(s64)((double)(s64)(v - clock_card) * vk.props.limits.timestampPeriod); }; bool waits = false; for (auto& u : b.uploads) waits |= u.waits;
    audit::put(audit::GPU_COPIES, ours(t[0]), ours(t[2]), (u32)b.id, waits | (u32)b.pre_waits << 1, vertex_direct ? 0 : b.vring_end - b.vring_begin); audit::put(audit::GPU_DRAWS, ours(t[2]), ours(t[1]), (u32)b.id); audit::put(audit::RETIRE, b.sent_ns, audit::now(), (u32)b.id);
}
static void retire(Batch& b) {
    if (marks_on) marks_read(b); else if (calibrated) audit_times(b);
    if (u64 t[2]; vkGetQueryPoolResults(vk.dev, b.times, 0, 2, sizeof t, t, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) { u64 ns = (u64)((t[1] - t[0]) * (double)vk.props.limits.timestampPeriod); stat_gpu_ns += ns; timeline("gpu batch", (u32)(ns / 1000), (u32)b.id);
#ifndef _WIN32
        if (b.present.src && calibrate) { // when the screen could have this frame: the GPU's clock against the processor's, compared once a second (display_sync.cpp follows the screen with it)
            static u64 pair[2], next; if (const u64 now = gcm_time_ns(); now >= next) { next = now + 1000000000; VkCalibratedTimestampInfoEXT i[2]{ { VK_STRUCTURE_TYPE_CALIBRATED_TIMESTAMP_INFO_EXT, nullptr, VK_TIME_DOMAIN_DEVICE_EXT }, { VK_STRUCTURE_TYPE_CALIBRATED_TIMESTAMP_INFO_EXT, nullptr, VK_TIME_DOMAIN_CLOCK_MONOTONIC_EXT } }; u64 off; if (calibrate(vk.dev, 2, i, pair, &off) != VK_SUCCESS) { calibrate = nullptr; return retire_rest(b); } }
            const double done = pair[1] / 1e9 + (double)(s64)(t[1] - pair[0]) * vk.props.limits.timestampPeriod / 1e9; display_frame_done(done); if (static const bool log = getenv("KZ_PRESENT_LOG") != nullptr; log) kz_log("done %.6f", done); }
#endif
    }
    retire_rest(b);
}
void batch_wait(u64 id, const char* who) {
    audit::Span waits(audit::GPU_WAIT, (u32)id, 0, who, 2000);
    if (id >= cur->id) { if (id > cur->id) kz_fatal(nullptr, "waiting for a batch that does not exist"); batch_submit(who); }
    while (finished < id) {
        Batch& b = batches[(finished + 1) % BATCHES];
        { std::unique_lock g(work_mutex); sent_cv.wait(g, [&] { return b.submitted.load(); }); }
        if (watched) { if (u64 d = done_id.load(std::memory_order_acquire); d < b.id) { const u64 t0 = gcm_time_ns(); waiting++; for (; d < b.id; d = done_id.load(std::memory_order_acquire)) done_id.wait(d, std::memory_order_acquire); waiting--; stat_waits++; stat_wait_us += (gcm_time_ns() - t0) / 1000; } }
        else if (vkGetFenceStatus(vk.dev, b.fence) != VK_SUCCESS) {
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
void batch_poll() { if (watched) { while (finished + 1 < cur->id && done_id.load(std::memory_order_acquire) > finished) retire(batches[(finished + 1) % BATCHES]); return; } while (finished + 1 < cur->id) { Batch& b = batches[(finished + 1) % BATCHES]; if (!b.submitted.load() || !may_be_done(b) || vkGetFenceStatus(vk.dev, b.fence) != VK_SUCCESS) return; retire(b); } }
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
    if (bytes > RING_SIZE / 2 || vertex_bytes > VRING_SIZE / 2) kz_fatal(nullptr, "gpu: one operation needs %llu + %llu bytes of upload memory", bytes, vertex_bytes);
    auto fits = [](u64 head, u64 tail, u64 cap, u64 n) { u64 at = head % cap + n > cap ? (head / cap + 1) * cap : head; return at + n - tail <= cap; }; // counts the part lost by wrapping
    while (!fits(ring_head, ring_tail, RING_SIZE, bytes) || !fits(vring_head, vring_tail, VRING_SIZE, vertex_bytes)) batch_wait(finished + 1);
    // The sum fits without wrapping or after one wrap, but single pieces may still straddle the end: skip the tail now.
    if (ring_head % RING_SIZE + bytes > RING_SIZE) ring_head = (ring_head / RING_SIZE + 1) * RING_SIZE;
    if (vring_head % VRING_SIZE + vertex_bytes > VRING_SIZE) vring_head = (vring_head / VRING_SIZE + 1) * VRING_SIZE;
}
u64 stat_ring_bytes, stat_vring_bytes; // everything written for the GPU through host memory: the ring (read in place or copied) and the vertex ring
RingPtr ring_alloc(u32 size, u32 align) { stat_ring_bytes += size; return take(ring, RING_SIZE, ring_head, ring_tail, size, align, 0); }
const u8* vertex_mapped(u32 off) { return vertex_direct ? vmem.mem.map + off : nullptr; }
RingPtr vring_alloc(u32 size, u32 phase) { stat_vring_bytes += size; RingPtr r = take(vstage, VRING_SIZE, vring_head, vring_tail, size, 4, phase); r.off += (u32)vmem_ring_base; return r; }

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
    if (audit::on) { const auto any = f.stage | t.stage; audit::count(any & VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT ? audit::BAR_COMPUTE : any & VK_PIPELINE_STAGE_TRANSFER_BIT ? audit::BAR_TRANSFER : f.stage == VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT ? audit::BAR_COLOR_READ : f.stage & VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT ? audit::BAR_DEPTH_READ : audit::BAR_OTHER); }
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
static const int pace_lock = [] { const char* e = getenv("KZ_LOCK"); return e ? std::clamp(atoi(e), 0, 3) : 0; }(); /* so many frames are with the screen at a time, 2: the next one is there a whole refresh early */ // KZ_LOCK=1 (Linux): the screen is the only clock. A frame goes out when the one before it has been shown, so it comes with the next refresh; one done frame stays in reserve (presenter_for_limiter), and the game runs into that
static std::mutex shown_mutex, to_wait_mutex; static std::condition_variable to_wait_cv; static std::deque<std::pair<u64, u32>> to_wait; static std::atomic<u64> present_id{ 0 }, shown_to{ 0 }; // shown_mutex: held while it waits, and by whoever makes the swapchain anew
static const bool own_pace = [] { const char* e = getenv("KZ_EVEN_PACE"); return e && *e == '1'; }(), limiter_paces = !own_pace && [] { const char* e = getenv("KZ_PRESENT_THREAD"); return e && *e == '1'; }(), even_pace = own_pace || limiter_paces; // see "an even pace"; even_pace: a thread of its own presents
static bool no_beat() { const int f = port_settings().fps; return f == -1 || f == FPS_VRR; } // the engine keeps no rate: each picture is shown at once
static u32 spare_wanted() { const int p = frame_reserve(); return limiter_paces && p != 0 && p != -1; } static u32 swap_spare; // KZ_PRESENT_THREAD: may a done frame stand behind the one that is being presented (FRAME RESERVE)? Then the swapchain has an image more. Without, all but a frame's last batch goes to the card meanwhile
// The FPS counter is drawn over the picture in a pass of its own (counter.cpp): the swapchain's images are also attachments.
std::atomic<u32> present_height{ 0 }; static VkRenderPass over_rp; static std::vector<VkImageView> swap_views; static std::vector<VkFramebuffer> swap_fbs;
// DISPLAY MODE (PC SETTINGS > DISPLAY): a window, BORDERLESS (a window over the whole monitor, which Windows still composes; quick to switch away from) or FULLSCREEN (the same window, and the swapchain
// may take the monitor for itself: VK_EXT_full_screen_exclusive, ALLOWED; borderless is DISALLOWED). F11 and Alt+Enter switch between a window and the chosen kind for this run.
static std::atomic<int> window_mode{ 0 }; static std::atomic<bool> swap_again{ false }; static bool present_free; static int swap_way; static int way_wanted() { static const char* const how = getenv("KZ_PRESENT_MODE"); /* mailbox, fifo, immediate: whatever the menu says */ return how && *how ? *how == 'f' ? 2 : *how == 'm' ? 1 : *how == 'i' ? 3 : 0 : gfx_now(GFX_PRESENT); } /* PRESENT MODE */ static bool exclusive_ok; static int exclusive_told = -1;
static PFN_vkGetPhysicalDeviceSurfaceCapabilities2KHR surface_caps2;
// HDR (hdr.cpp): the swapchain is HDR10 then, and the picture is drawn onto it with glsl/hdr.frag. With something laid over it (the FPS counter, trophies) both are put together first as without HDR, on `page`.
static bool swap_hdr, hdr_asked; static VkRenderPass hdr_rp, page_rp; static PFN_vkSetHdrMetadataEXT hdr_metadata; static bool colour_spaces; static float hdr_told; static struct { VkImage i; VkDeviceMemory m; VkImageView v; VkFramebuffer fb; VkDescriptorSet set; } page;
static bool lists_hdr() { if (!colour_spaces || !surface) return false; u32 n = 0; if (vkGetPhysicalDeviceSurfaceFormatsKHR(vk.phys, surface, &n, nullptr) || !n) return false; std::vector<VkSurfaceFormatKHR> f(n); if (vkGetPhysicalDeviceSurfaceFormatsKHR(vk.phys, surface, &n, f.data()) < 0) return false;
    for (auto& x : f) if (x.format == VK_FORMAT_A2B10G10R10_UNORM_PACK32 && x.colorSpace == VK_COLOR_SPACE_HDR10_ST2084_EXT) return true; return false; }
#ifdef _WIN32
HWND window;
static constexpr UINT WM_DISPLAY_MODE = WM_APP + 7, WM_PICTURE_SHAPE = WM_APP + 8;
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
    if (m == WM_KEYDOWN && w == VK_F9) { if (!(l & 1 << 30)) kz_bug_key = true; return 0; }
    if (m == WM_SYSCHAR && w == VK_RETURN) return 0;             // no beep for Alt+Enter
    if (s64 r = 0; kz_window_message && kz_window_message(h, m, w, l, &r)) return r;
    if (m == WM_SETCURSOR && LOWORD(l) == HTCLIENT && fullscreen) { SetCursor(nullptr); return TRUE; }
    if (m == WM_SIZE) { win_size = (u32)l; return 0; }
    if (m == WM_CLOSE) { // the game gets five seconds to shut down in order; a second attempt ends it at once
        static bool asked; kz_log("window closed"); if (!asked && kz_window_close && kz_window_close()) { asked = true; std::thread([] { Sleep(5000); kz_log("the game did not quit in time"); if (kz_at_exit) kz_at_exit(); fflush(nullptr); TerminateProcess(GetCurrentProcess(), 0); }).detach(); return 0; } if (kz_at_exit) kz_at_exit(); fflush(nullptr); TerminateProcess(GetCurrentProcess(), 0); }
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
    const char* e = getenv("KZ_FOCUS"); ShowWindow(window, e && *e == '1' ? SW_SHOW : SW_SHOWNOACTIVATE); apply_mode(window, port_settings().display); SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED); *up = true; up->notify_all();
    MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
}
void set_window_title(const char* s) { if (window) SetWindowTextA(window, s); }
static void window_start(std::atomic<bool>* up) { std::thread(window_main, up).detach(); }
static void surface_make() { VkWin32SurfaceCreateInfoKHR si{ VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR }; si.hinstance = GetModuleHandleW(nullptr); si.hwnd = window; VKC(vkCreateWin32SurfaceKHR(vk.inst, &si, nullptr, &surface)); }
static void window_extensions(std::vector<const char*>& ext) { ext = { VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME }; }
#else
#include "window.inc"
#endif
// The driver may lose the window's surface (VK_ERROR_SURFACE_LOST_KHR). Vulkan's answer: a new surface for the same window and a new
// swapchain; the frame is skipped. (A surface lost every time meant no window at all: its class was not registered, see window_main.)
static int surface_lost_in_a_row;
static void surface_again() {
    if (++surface_lost_in_a_row > 50) kz_fatal(nullptr, "vulkan: the window's surface was lost 50 times in a row; it cannot be shown");
    vkDeviceWaitIdle(vk.dev); if (swap) { vkDestroySwapchainKHR(vk.dev, swap, nullptr); swap = VK_NULL_HANDLE; swap_images.clear(); } swap_w = swap_h = 0;
    vkDestroySurfaceKHR(vk.inst, surface, nullptr); surface = VK_NULL_HANDLE;
    surface_make();
    kz_log("vulkan: the window's surface was lost; made again (%d)", surface_lost_in_a_row);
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
static void shot_write(const Present& p) { if (!shot_due) return; shot_due = false; vkQueueWaitIdle(vk.queue); char n[80]; snprintf(n, sizeof n, "%06llu_%s%s_%ux%u.raw", (unsigned long long)shot_n - 1, swap_hdr ? "hdr" : "sdr", p.scene ? "_scene" : "", swap_w, swap_h); if (FILE* f = fopen((std::string(screen_shot()) + n).c_str(), "wb")) { fwrite(shot_buffer.mem.map, 1, (size_t)swap_w * swap_h * 4, f); fclose(f); } }
static int lag_how; static u32 lag_us = ~0u; // see KZ_REFLEX. How frames are held: 1 NVIDIA Reflex, 2 AMD Anti-Lag 2, 0 by us; the interval the swapchain was told, ~0: none yet
static void swap_create() {
    std::lock_guard nobody_waits(shown_mutex); { std::lock_guard g(to_wait_mutex); to_wait.clear(); present_id = shown_to = 0; }
    vkDeviceWaitIdle(vk.dev); VkSurfaceCapabilitiesKHR c; VkResult cr = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vk.phys, surface, &c);
    if (cr == VK_ERROR_SURFACE_LOST_KHR) { surface_again(); cr = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vk.phys, surface, &c); }
    if (cr == VK_ERROR_SURFACE_LOST_KHR) { surface_again(); return; } // the next frame tries again (swap is none)
    VKC(cr); swap_w = c.currentExtent.width; swap_h = c.currentExtent.height;
    if (swap_w == ~0u) { const u32 s = win_size; swap_w = std::clamp(s & 0xFFFF, c.minImageExtent.width, c.maxImageExtent.width); swap_h = std::clamp(s >> 16, c.minImageExtent.height, c.maxImageExtent.height); } // Wayland: the window's size is ours to say
    if (!swap_w || !swap_h) return; // minimised
    u32 n = 0; vkGetPhysicalDeviceSurfacePresentModesKHR(vk.phys, surface, &n, nullptr); std::vector<VkPresentModeKHR> pm(n); vkGetPhysicalDeviceSurfacePresentModesKHR(vk.phys, surface, &n, pm.data());
    VkSwapchainCreateInfoKHR ci{ VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR }; ci.surface = surface; swap_spare = spare_wanted(); const u32 most = std::max(limiter_paces ? 4u + swap_spare + (pace_lock > 1 ? pace_lock - 1 : 0) : even_pace ? 4u : 3u, c.minImageCount); ci.minImageCount = c.maxImageCount ? std::min(most, c.maxImageCount) : most; hdr_listed = lists_hdr(); swap_hdr = hdr_asked && hdr_listed; hdr_told = 0; const VkFormat format = swap_hdr ? VK_FORMAT_A2B10G10R10_UNORM_PACK32 : VK_FORMAT_B8G8R8A8_UNORM; ci.imageFormat = format; ci.imageColorSpace = swap_hdr ? VK_COLOR_SPACE_HDR10_ST2084_EXT : VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    { static bool told; if (told != swap_hdr) { told = swap_hdr; kz_log("display: %s", swap_hdr ? "HDR10" : "without HDR"); } }
    ci.imageExtent = { swap_w, swap_h }; ci.imageArrayLayers = 1; ci.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | (screen_shot() ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0); ci.preTransform = c.currentTransform; ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR; ci.clipped = VK_TRUE; ci.oldSwapchain = swap;
    // The engine paces itself on its own vertical blank, so the display must never hold the recorder back: newest image wins, without tearing. UNCAPPED shows each image at once
    // (it may tear): with MAILBOX NVIDIA's driver held a window to the monitor's refresh (144 of some 210 frames a second).
    auto has = [&](VkPresentModeKHR m) { return std::count(pm.begin(), pm.end(), m) != 0; }; present_free = no_beat();
    swap_way = way_wanted(); ci.presentMode = pace_lock || swap_way == 2 ? VK_PRESENT_MODE_FIFO_KHR : swap_way == 1 && has(VK_PRESENT_MODE_MAILBOX_KHR) ? VK_PRESENT_MODE_MAILBOX_KHR : swap_way == 3 && has(VK_PRESENT_MODE_IMMEDIATE_KHR) ? VK_PRESENT_MODE_IMMEDIATE_KHR : present_free && has(VK_PRESENT_MODE_IMMEDIATE_KHR) ? VK_PRESENT_MODE_IMMEDIATE_KHR : has(VK_PRESENT_MODE_MAILBOX_KHR) ? VK_PRESENT_MODE_MAILBOX_KHR : VK_PRESENT_MODE_FIFO_KHR;
    { static int told = -1; const int mode = (int)ci.presentMode; if (told != mode * 4 + swap_way) { told = mode * 4 + swap_way; kz_log("display: %s%s", mode == 0 ? "each frame is shown at once (UNCAPPED)" : mode == 1 ? "the newest frame is shown at each refresh" : "frames wait for the refresh", swap_way ? " (PRESENT MODE)" : ""); } }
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
    VkSwapchainLatencyCreateInfoNV lc{ VK_STRUCTURE_TYPE_SWAPCHAIN_LATENCY_CREATE_INFO_NV }; lc.latencyModeEnable = VK_TRUE; if (lag_how == 1) { lc.pNext = ci.pNext; ci.pNext = &lc; } lag_us = ~0u; // Reflex
    VkSwapchainKHR old = swap; const VkResult sr = vkCreateSwapchainKHR(vk.dev, &ci, nullptr, &swap);
    if (sr == VK_ERROR_SURFACE_LOST_KHR) { swap = old; surface_again(); return; } VKC(sr); if (old) vkDestroySwapchainKHR(vk.dev, old, nullptr);
    vkGetSwapchainImagesKHR(vk.dev, swap, &n, nullptr); swap_images.resize(n); vkGetSwapchainImagesKHR(vk.dev, swap, &n, swap_images.data());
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
}

// ---- what became of each frame (KZ_PACE_LOG=file, a measurement): when the queue thread got to it, when the card was done, when it was handed over, and every refresh of the monitor, which with a variable
// refresh rate comes with the frame. Kept in memory, written when the program ends (fflush).
struct PaceRow { u32 kind, frame; u64 a, b, c, d, e; }; // 1: a frame: flip, done, due, call, return. 2: a refresh: a. 3: a step of the game: a: the clock, b: the game's time in us
static FILE* pace_file; static std::mutex pace_file_mutex;
static void pace_row(const PaceRow& r) { std::lock_guard g(pace_file_mutex); fwrite(&r, sizeof r, 1, pace_file); }
// When a frame was really shown: a thread of its own waits for each (VK_KHR_present_wait) and looks at the clock. (VK_GOOGLE_display_timing says it more exactly, but with it the game crashed in the Deck's driver.)
static PFN_vkWaitForPresentKHR wait_shown; struct Timed { VkPresentIdKHR info; u64 id; };
static const bool pace_shown = [] { const char* e = getenv("KZ_PACE_SHOWN"); return e && *e != '0'; }(); // KZ_PACE_SHOWN=1: also when each frame was on the screen (rows 4). Waiting for that disturbs the handover itself
// KZ_LEAVE_OUT=n (Linux), with a fixed FRAME RATE: a frame for which n others still wait in front of the screen is drawn, but not handed over. Where every frame is shown in turn (gamescope, while the Deck's limit is on) each refresh that the
// compositor misses makes the queue one longer, until it holds the game for a frame: a second hitch some 65 ms after the first. Left out, the next picture is the right one for its time again, and the queue stays short. 0: never
static const u32 leave_at = [] { const char* e = getenv("KZ_LEAVE_OUT"); return e ? (u32)std::clamp(atoi(e), 0, 8) : 0u; }(); static std::atomic<u32> left_out{ 0 };
static bool leave_out() { if (!leave_at || !wait_shown || !kz_beat_blank.load(std::memory_order_relaxed)) return false; const u64 to = shown_to, id = present_id; if (id < to + leave_at) return false; left_out++; if (pace_file) pace_row({ 8, 0, gcm_time_ns(), id - to, 0, 0, 0 }); return true; }
static const void* timed(Timed& t, u32) { if (!wait_shown || !((pace_file && pace_shown) || pace_lock || leave_at)) return nullptr; t.id = ++present_id; t.info = { VK_STRUCTURE_TYPE_PRESENT_ID_KHR, nullptr, 1, &t.id }; return &t.info; } // for the call's pNext
static void shown_rows(u32 frame) { if (!wait_shown || !((pace_file && pace_shown) || leave_at)) return; { std::lock_guard g(to_wait_mutex); to_wait.push_back({ present_id, frame }); } to_wait_cv.notify_one(); }
static void shown_main() { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); for (;;) { std::pair<u64, u32> w; { std::unique_lock g(to_wait_mutex); to_wait_cv.wait(g, [] { return !to_wait.empty(); }); w = to_wait.front(); to_wait.pop_front(); }
    std::lock_guard g(shown_mutex); const bool seen = swap && wait_shown(vk.dev, swap, w.first, 100000000) == VK_SUCCESS; if (w.first <= present_id) shown_to = w.first; /* also if nothing came in a tenth of a second: a menu may lie over the game */ if (seen && pace_file && pace_shown) pace_row({ 4, w.second, gcm_time_ns(), 0, 0, 0, 0 }); } }
static void pace_log_start() {
    const char* e = getenv("KZ_PACE_LOG"); if (!e || !(pace_file = fopen(e, "wb"))) return; static std::vector<char> room(256u << 20); setvbuf(pace_file, room.data(), _IOFBF, room.size());
    kz_step_note = [](u64 us) { pace_row({ 3, 0, gcm_time_ns(), us, 0, 0, 0 }); }; kz_hand_note = [](u64 now, u64 cut, double x, u64 newest) { pace_row({ 10, 0, now, cut, (u64)(s64)std::llround(x * 1000), newest, 0 }); }; // 10: a: the hand is asked for, b: up to when it counts, c: how far to the right it had got by then, thousandths of a count, d: the newest report
#ifndef _WIN32
    // 6: five times a second the graphics chip: a: the clock, b: its MHz, c: how busy, %, d: the power of the chip, mW, e: the processor's MHz (of its first core). 5: a setting has changed: b: which, c: to what
    std::thread([] {
        std::string card, watts; for (int i = 0; i < 4; i++) { const std::string d = "/sys/class/drm/card" + std::to_string(i) + "/device/"; if (FILE* f = fopen((d + "gpu_busy_percent").c_str(), "r")) { fclose(f); card = d; } }
        for (int i = 0; i < 16; i++) { const std::string d = "/sys/class/hwmon/hwmon" + std::to_string(i) + "/"; char n[32] = ""; if (FILE* f = fopen((d + "name").c_str(), "r")) { if (fscanf(f, "%31s", n) != 1) n[0] = 0; fclose(f); } if (!strcmp(n, "amdgpu")) watts = d; }
        const auto number = [](const std::string& f) { long long v = 0; if (FILE* q = fopen(f.c_str(), "r")) { if (fscanf(q, "%lld", &v) != 1) v = 0; fclose(q); } return (u64)std::max(v, 0ll); };
        int was[6]; bool first = true; for (;; sleep_us(200000)) {
            const PortSettings s = port_settings(); const int now[6] = { s.fps, s.msaa, s.height, s.shadows, s.lod, s.post_height }; for (u32 i = 0; i < 6; i++) if (first || now[i] != was[i]) pace_row({ 5, 0, gcm_time_ns(), i, (u64)(s64)now[i], 0, 0 }); memcpy(was, now, sizeof was); first = false;
            if (!card.empty()) { u64 w = number(watts + "power1_average"); if (!w) w = number(watts + "power1_input"); pace_row({ 6, 0, gcm_time_ns(), number(watts + "freq1_input") / 1000000, number(card + "gpu_busy_percent"), w / 1000, number("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq") / 1000 }); }
        }
    }).detach();
#endif
#ifdef _WIN32
    std::thread([] {
        struct Open { HDC dc; UINT adapter; LUID luid; UINT source; }; struct Wait { UINT adapter, device, source; }; HMODULE m = GetModuleHandleW(L"gdi32.dll"); auto open = (LONG(__stdcall*)(Open*))GetProcAddress(m, "D3DKMTOpenAdapterFromHdc"); auto wait = (LONG(__stdcall*)(const Wait*))GetProcAddress(m, "D3DKMTWaitForVerticalBlankEvent");
        MONITORINFOEXW mi; mi.cbSize = sizeof mi; if (!open || !wait || !GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &mi)) return; Open o{}; o.dc = CreateDCW(nullptr, mi.szDevice, nullptr, nullptr); if (open(&o)) return;
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); const Wait w{ o.adapter, 0, o.source }; for (;;) { if (wait(&w)) sleep_us(1000); else pace_row({ 2, 0, gcm_time_ns(), 0, 0, 0, 0 }); }
    }).detach();
#endif
}

// ---- an even pace (KZ_EVEN_PACE=1)
// A frame used to be handed over as soon as the recorder had sent it, so every unevenness in making frames was on the screen. Now a thread of its own hands them over, and all that concerns the swapchain is
// done there. A frame that is done early waits until as much time has passed since the one before as the last ten took to make. That time also changes a little to keep some 3 ms in hand, and by a tenth of a
// millisecond a frame at most (two upwards), so it follows a view that gets heavier or lighter without a jump. A frame that is late is shown at once. The recorder goes on meanwhile: it draws to an image that the
// thread has got from the swapchain before. It gets the next one when no frame waits any more; so nothing piles up where the cap or a limiter sets the pace, and in the end the game waits.
// Three things are needed for the picture to be as even as the calls, each measured at the monitor's refreshes (NVIDIA, Windows, variable refresh rate). The driver shows a Vulkan picture through a copy on a queue of
// its own: our work runs at low priority, or the copy waits for the next frame's draws. And it hands the picture on in threads of its own: those are raised, or they wait for a processor behind the game's workers. And
// the game's clocks go by the same pace (kz_pace_us, tick.cpp), or what moves does so unevenly on even pictures.
// It costs time: a frame is seen some 3.5 ms later, 6 at the cap.
// KZ_PRESENT_THREAD=1: only the thread, without a pace of its own: for a limiter (RTSS, the driver's, KZ_CAP here). A limiter holds a frame inside the call, or lets the next one wait there, some 2 of 4.2 ms. That was the recorder's time: what
// it had to send lay there meanwhile, the card began late, and what a frame took more than the one before was on the screen, as RTSS hands a frame over first and sleeps then. Now this thread sleeps, the recorder goes on, and one done
// frame may wait behind the one in the call (FRAME RESERVE, 100 %; less: the recorder gets its image so much later, and the frame waits so much shorter): the next call comes as evenly as the limiter lets go. Costs that frame of delay. The game's clocks go by the limiter's pace while it holds.
static double pace_set(const char* name, double usual) { const char* e = getenv(name); return e ? atof(e) : usual; }
static const double pace_cap = [] { const double fps = pace_set("KZ_CAP", 0); return fps > 0 ? 1e9 / fps : 0; }(); // KZ_CAP=fps, with FRAME RATE at UNCAPPED: no more frames than that. Below the monitor's rate, and not the rate of another limiter
// ---- KZ_REFLEX=1: the driver holds the frames (NVIDIA Reflex, VK_NV_low_latency2; AMD Anti-Lag 2, VK_AMD_anti_lag), at UNCAPPED. It sleeps right before the call that presents, in the thread that presents: that is where RTSS's own Reflex limiter does it, and
// where the calls came most evenly. The limit: KZ_CAP, or as Reflex has it for a variable refresh rate: a little below the monitor's (r - r * r / 3600: 224 at 240). Without either extension our own wait (KZ_CAP) does it. At a fixed FRAME RATE the engine's
// blanks are the clock (KZ_BEAT): a second one, in whole microseconds, would drift against them.
static PFN_vkSetLatencySleepModeNV lag_mode; static PFN_vkLatencySleepNV lag_sleep; static PFN_vkSetLatencyMarkerNV lag_mark; static PFN_vkWaitSemaphoresKHR lag_wait; static PFN_vkAntiLagUpdateAMD lag_amd;
static VkSemaphore lag_sem; static u64 lag_value, lag_id;
static double lag_cap() { static const bool on = [] { const char* e = getenv("KZ_REFLEX"); return e && *e == '1'; }(); if (pace_cap > 0 || !on) return pace_cap; const double r = display_hz(); return r > 30 ? 1e9 / (r - r * r / 3600) : 0; } // ns a frame; 0: none
static bool lag_hold(double cap) { // before the call: true if the driver has held the frame
    if (!lag_how || cap <= 0) return false; const u32 us = (u32)std::lround(cap / 1000);
    if (lag_how == 2) { VkAntiLagPresentationInfoAMD at{ VK_STRUCTURE_TYPE_ANTI_LAG_PRESENTATION_INFO_AMD }; at.stage = VK_ANTI_LAG_STAGE_INPUT_AMD; at.frameIndex = ++lag_id; VkAntiLagDataAMD d{ VK_STRUCTURE_TYPE_ANTI_LAG_DATA_AMD }; d.mode = VK_ANTI_LAG_MODE_ON_AMD; d.maxFPS = (u32)std::lround(1e9 / cap); d.pPresentationInfo = &at;
        lag_amd(vk.dev, &d); at.stage = VK_ANTI_LAG_STAGE_PRESENT_AMD; lag_amd(vk.dev, &d); return true; }
    if (us != lag_us) { VkLatencySleepModeInfoNV m{ VK_STRUCTURE_TYPE_LATENCY_SLEEP_MODE_INFO_NV }; m.lowLatencyMode = VK_TRUE; m.minimumIntervalUs = us; const VkResult r = lag_mode(vk.dev, swap, &m); kz_log("gpu: NVIDIA Reflex holds the frames, %u us each%s", us, r == VK_SUCCESS ? "" : ": refused"); lag_us = us; if (r != VK_SUCCESS) { lag_how = 0; return false; } }
    VkLatencySleepInfoNV s{ VK_STRUCTURE_TYPE_LATENCY_SLEEP_INFO_NV }; s.signalSemaphore = lag_sem; s.value = ++lag_value; if (lag_sleep(vk.dev, swap, &s) != VK_SUCCESS) return false;
    VkSemaphoreWaitInfo w{ VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO }; w.semaphoreCount = 1; w.pSemaphores = &lag_sem; w.pValues = &s.value; lag_wait(vk.dev, &w, 100000000); return true;
}
static void lag_marker(u64 id, VkLatencyMarkerNV what) { VkSetLatencyMarkerInfoNV m{ VK_STRUCTURE_TYPE_SET_LATENCY_MARKER_INFO_NV }; m.presentID = id; m.marker = what; lag_mark(vk.dev, swap, &m); }
struct ToShow { u32 image, frame; u64 flip, held; }; // held: how long the recorder had to wait for its image
static std::mutex swap_mutex, queue_mutex; static std::condition_variable swap_cv; static std::deque<ToShow> to_show; static std::deque<std::pair<u32, VkSemaphore>> images_free; // under swap_mutex
static u64 gate_back; static double gate_frame; /* when the last call returned and how long a frame is, for pace_take; 0: not known */ static bool pace_stop, pace_parked = true, swap_stale, surface_gone; static VkQueue present_queue; static bool present_alone; static VkFence image_done[16]; static u32 images_held, pace_acquire_at; // images_held: those we have, free or not
// KZ_PACE_LOG, rows 7: when an image was asked for (a), and when the compositor had really let go of it (b): the card waits for that before it draws the picture into it. Looked at every few tenths of a millisecond. c: which image, d: how many we had then
static VkFence given[16]; static u64 given_asked[16]; static bool given_open[16];
static void pace_given() { if (!pace_file) return; for (u32 i = 0; i < 16; i++) if (given_open[i] && vkGetFenceStatus(vk.dev, given[i]) == VK_SUCCESS) { given_open[i] = false; pace_row({ 7, 0, given_asked[i], gcm_time_ns(), i, images_held, 0 }); } }
static void pace_images() { // the presenter: takes what the swapchain gives back
    pace_given();
    while (images_held + 1 < swap_images.size() && !swap_stale) { u32 i = 0; VkSemaphore s = sem_acquire[pace_acquire_at % (BATCHES + 1)]; u32 slot = 16; if (pace_file) for (slot = 0; slot < 16 && given_open[slot]; slot++) {} if (slot < 16) { if (!given[slot]) { VkFenceCreateInfo fi{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO }; VKC(vkCreateFence(vk.dev, &fi, nullptr, &given[slot])); } else VKC(vkResetFences(vk.dev, 1, &given[slot])); }
        const VkResult r = vkAcquireNextImageKHR(vk.dev, swap, 0, s, slot < 16 ? given[slot] : VK_NULL_HANDLE, &i); if (slot < 16 && (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR)) { given_open[slot] = true; given_asked[slot] = gcm_time_ns(); }
        if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) { pace_acquire_at++; { std::lock_guard g(swap_mutex); images_held++; images_free.push_back({ i, s }); } swap_cv.notify_all(); continue; }
        if (r == VK_NOT_READY || r == VK_TIMEOUT) return; std::lock_guard g(swap_mutex); if (r == VK_ERROR_SURFACE_LOST_KHR) surface_gone = true; else if (r != VK_ERROR_OUT_OF_DATE_KHR && r != VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT) VKC(r); swap_stale = true; }
    if (swap_stale) swap_cv.notify_all();
}
static void raise_driver() { // the threads that start in the graphics driver or in Direct3D
#ifdef _WIN32
    auto query = (LONG(__stdcall*)(HANDLE, int, void*, ULONG, ULONG*))GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread"); HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); if (all == INVALID_HANDLE_VALUE || !query) return; THREADENTRY32 t{ sizeof t };
    for (BOOL ok = Thread32First(all, &t); ok; ok = Thread32Next(all, &t)) if (t.th32OwnerProcessID == GetCurrentProcessId()) if (HANDLE h = OpenThread(THREAD_QUERY_INFORMATION | THREAD_SET_INFORMATION, FALSE, t.th32ThreadID)) {
        void* at = nullptr; HMODULE m = nullptr; char n[MAX_PATH] = ""; if (!query(h, 9 /* ThreadQuerySetWin32StartAddress */, &at, sizeof at, nullptr) && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)at, &m)) GetModuleFileNameA(m, n, sizeof n);
        const char* b = strrchr(n, '\\'); b = b ? b + 1 : n; for (const char* k : { "nv", "dxgi", "d3d", "ati", "amd" }) if (!_strnicmp(b, k, strlen(k))) { SetThreadPriority(h, THREAD_PRIORITY_HIGHEST); break; } CloseHandle(h); }
    CloseHandle(all);
#endif
}
// KZ_BEAT=1, with a fixed FRAME RATE: a frame is handed over at the engine's blank and KZ_BEAT_AT ms (2), not when the card happens to be done with it. So what one frame takes more than another does not show in the calls, and the screen
// (a variable one goes by the calls) or the compositor gets them evenly. A frame that is late goes at once, and the next one keeps to the grid. One done frame may wait (FRAME RESERVE): it is there when the next one takes long.
// KZ_BEAT=2: the beat has the blanks' rate, but not a fixed place after them: it settles KZ_BEAT_MARGIN ms (1) behind the moment at which 24 frames of 25 are done, and moves there by a few hundredths of a millisecond a frame. With
// KZ_PRESENT_RESERVE=0 that margin is all the delay it costs; FRAME RESERVE makes it longer.
static const int beat_kind = [] { const char* e = getenv("KZ_BEAT"); return e ? atoi(e) : 0; }(); static const bool by_beat = beat_kind >= 1 && beat_kind <= 3; // KZ_BEAT=3 (Linux): the call has a fixed place in front of the screen's own refresh, KZ_LEAD ms (9): neither the screen's clock nor the system's can carry it away, and what one frame takes
// more than another does not move it. The engine's blanks are laid so that the frames are done some milliseconds before (KZ_ARRIVE). Where the refreshes are not known: as 2
#ifdef _WIN32
static const double beat_margin = pace_set("KZ_BEAT_MARGIN", 1) * 1e6;
#else
static const double beat_margin = pace_set("KZ_BEAT_MARGIN", 5) * 1e6; // as where the frames follow the screen (display_sync.cpp): the Steam Deck's differ more in length
#endif
static double beat_steer(double due, double done, double every) { // how much later (or earlier, below 0) the next frame is due than one frame on: from how long before their moment the last 125 were done
    static double early[125]; static u32 n; early[n++ % 125] = due - done; if (n < 25) return done > due ? done - due : 0; double v[125]; const u32 k = std::min(n, 125u), at = k / 25; std::copy(early, early + k, v); std::nth_element(v, v + at, v + k);
    const double off = reserve_ns(every, reserve_auto(every, beat_margin)) - v[at]; return std::clamp(off * .02, -3e4, 6e4); }
static const double beat_after = pace_set("KZ_BEAT_AT", 2) * 1e6;
// KZ_BEAT=3: every frame has a refresh of its own, and how long before it the frame is done comes from where the blanks lie (display_sync.cpp), which knows no whole refreshes. So a frame could belong to a refresh it is always a little too late for: after a stutter with much
// FRAME RESERVE, and at 90 Hz with 9 + 5 ms, longer than a refresh. It then goes at once, at any place. Or it stands one refresh too long in front of the screen. So once in 30 frames: all too late though the game holds its rate: one refresh later for good (a picture stays for two);
// else, if they are in time, a whole refresh is put right, by one more or by one frame left out. With AUTO the second only for 15 s after a change. Tried in a simulation: 45 to 120 Hz, every reserve, leads of 4 to 14 ms, stutters.
static std::atomic<bool> drop_one{ false };
static double line_right(double due, double done) {
    static int was = frame_reserve(); static double sum, first; static u32 n, late, look; const int p = frame_reserve(); if (p != was) { was = p; look = 900; sum = 0; n = late = 0; } if (!n) first = done; sum += due - done; late += due < done; if (look) look--; if (++n < 30) return 0;
    const double T = kz_refresh_ns.load(std::memory_order_relaxed), every = (double)kz_beat_blank.load(std::memory_order_relaxed) * kz_beat_count.load(std::memory_order_relaxed), off = sum / n - reserve_ns(every, 5e6);
    const bool in_time = late < 3, never = late >= 27 && std::fabs((done - first) / (29 * every) - 1) < .03; sum = 0; n = late = 0; if (never) { look = 900; return T; }
    if ((p < 0 && !look) || !in_time || std::fabs(off) < .55 * T) return 0; if (off < 0) return T; drop_one = true; return 0; }
static double beat_for(double last) { // when the frame after the one of `last` is due; 0: no grid
    const u32 blank = kz_beat_blank.load(std::memory_order_relaxed); if (!by_beat || !blank) return 0; const double base = (double)kz_beat_at.load(std::memory_order_acquire) + beat_after, every = (double)blank * kz_beat_count.load(std::memory_order_relaxed), now = (double)gcm_time_ns();
    if (const u32 ns = kz_refresh_ns.load(std::memory_order_relaxed); beat_kind == 3 && ns) { const double T = ns, at = (double)kz_refresh_at.load(std::memory_order_acquire) - refresh_lead(); double want = last > 0 ? last + every : now; if (now - want > T * .6) want += std::ceil((now - want) / T - .6) * T;
        double t = at + std::round((want - at) / T) * T; if (last > 0 && t - last < every - T * .5) t += T; return t; } // never two for one refresh
    double due = last > 0 ? last + every : now; if (kz_beat_moves.load(std::memory_order_relaxed)) return now - due > every ? now : due; /* CUSTOM: late: at once (the caller keeps the next one off it); more than a step: a new beat */ if (beat_kind >= 2 && now - due > every * .6 && now - due < every * 3.6) due += std::ceil((now - due) / every - .06) * every; /* a frame was left out, or took two: the beat goes on */ if (now - due > every * .6) due = now; if (beat_kind >= 2) return due; const double k = std::round((due - base) / blank); double t = base + k * blank; if (last > 0 && t - last < every - blank * .5) t += blank; return t; }
#ifndef _WIN32
static int rt_thread; // the thread below, while it runs in real time
static void first_in_line() { // Linux raises no thread for a player by itself. This one sleeps until just before each call (doze), and with every core busy a thread that wakes waits for its turn: 4 in 100 calls came more than 0.1 ms late.
    // One in real time is let in at once. rtkit gives that to the person at the screen, if the process says that no such thread works longer than 0.2 s without a break (the system ends it otherwise: at half of that it gives its place back);
    // else a better place among the others. KZ_PRESENT_RT=0: only that one.
    const sched_param one{ 1 }; if (!sched_setscheduler(0, SCHED_RR | SCHED_RESET_ON_FORK, &one)) { kz_log("gpu: the thread that presents runs in real time"); return; } const int tid = (int)syscall(SYS_gettid); static const bool rt = [] { const char* e = getenv("KZ_PRESENT_RT"); return !e || *e != '0'; }();
    const auto ask = [&](const char* what, const char* place) { char c[360]; snprintf(c, sizeof c, "env -u LD_LIBRARY_PATH -u LD_PRELOAD busctl --system call org.freedesktop.RealtimeKit1 /org/freedesktop/RealtimeKit1 org.freedesktop.RealtimeKit1 %s %d %d %s > /dev/null 2>&1", what, (int)getpid(), tid, place); return system(c); };
    if (rt) { rlimit most{}; getrlimit(RLIMIT_RTTIME, &most); most.rlim_max = std::min<rlim_t>(most.rlim_max, 200000); most.rlim_cur = most.rlim_max / 2; // microseconds
        rt_thread = tid; signal(SIGXCPU, [](int) { const sched_param none{ 0 }; sched_setscheduler(rt_thread, SCHED_OTHER, &none); }); if (!setrlimit(RLIMIT_RTTIME, &most)) ask("MakeThreadRealtimeWithPID ttu", "5");
        if (const int how = sched_getscheduler(0) & ~SCHED_RESET_ON_FORK; how == SCHED_RR || how == SCHED_FIFO) { kz_log("gpu: the thread that presents runs in real time (rtkit)"); return; } }
    if (!setpriority(PRIO_PROCESS, tid, -10)) { kz_log("gpu: the thread that presents has a better place (nice -10)"); return; }
    const int r = ask("MakeThreadHighPriorityWithPID -- tti", "-10"); errno = 0; const int nice = getpriority(PRIO_PROCESS, tid); kz_log("gpu: the thread that presents: rtkit %s, nice %d", r ? "refused" : "asked", nice); }
#endif
#ifndef _WIN32
}
void nap(uint64_t us); // runtime.cpp
namespace rsx {
#endif
// One step of a wait for a moment `left` ns away: asleep at first, awake for the rest. Windows ends a sleep up to half a millisecond late. Linux is right to some 20 us (nap), and as no sleep here is longer than 500 us the
// processor does not take the state it needs 350 us to come back from (the Steam Deck's C3, which is for 700 us and more). Looking at the clock for the last 1.2 ms of each frame was nearly all that this thread did there:
// 1.7 ms a frame, out of 15 watts for everything. KZ_AWAKE_US: how long before the moment it stays awake.
static void doze(double left) {
#ifdef _WIN32
    constexpr double AWAKE = 1e6, LEAST = 2e5; const auto sleep = [](u64 us) { sleep_us(us); };
#else
    static const double AWAKE = [] { const char* e = getenv("KZ_AWAKE_US"); return 1e3 * std::clamp(e ? atof(e) : 120., 0., 2000.); }(); constexpr double LEAST = 3e4; const auto sleep = [](u64 us) { nap(us); };
#endif
    if (left > AWAKE + LEAST) sleep((u64)std::min((left - AWAKE) / 1000, 500.)); else _mm_pause();
}
static void presenter_for_limiter() {
#ifndef _WIN32
    first_in_line();
#endif
    double last_beat = 0; u64 handed = 0; u32 beats = 0, beats_late = 0, late_awake = 0; // handed: when the last picture was handed over, on a beat
    SetThreadDescription(GetCurrentThread(), L"gpu presenter"); thread_critical(); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); double passes = 0, next = 0; u64 last_back = 0; int held_by = 0; double rough = 1; bool regular = false; /* do the pictures come at a pace even though nothing holds them? With a limiter the game cannot quite reach, it holds some and lets others pass: a pace that went and came with it was worse than none (the user's session of 29 December 2026: the mouse's cut on in 13 % of the pictures, 35 % of them off, 13 without, 7 with it always on) */ u32 shown = 0, empty = 0;
    for (;;) {
        ToShow f; bool waited = false; { std::unique_lock g(swap_mutex);
            if (pace_stop || swap_stale) { to_show.clear(); pace_parked = true; swap_cv.notify_all(); swap_cv.wait(g, [] { return !pace_stop && !swap_stale; }); passes = next = last_beat = gate_frame = 0; last_back = 0; kz_pace_us.store(0, std::memory_order_relaxed); }
            g.unlock(); pace_images(); g.lock(); if (to_show.empty()) { waited = true; swap_cv.wait_for(g, std::chrono::microseconds(500)); if (to_show.empty()) continue; } f = to_show.front(); }
        while (vkWaitForFences(vk.dev, 1, &image_done[f.image], VK_TRUE, 300000) == VK_TIMEOUT) pace_images(); const double was_done = (double)gcm_time_ns(); // done, before the call: an overlay (RTSS) draws into the image inside of it, on this queue, and does not wait for the other one. With a reserve it is done long since
        if (pace_lock && wait_shown && present_id >= (u64)pace_lock) for (int n = 0; n < 8 && wait_shown(vk.dev, swap, present_id + 1 - pace_lock, 8000000) == VK_TIMEOUT; n++) pace_images();
        if (double due = beat_for(last_beat); due > 0) { const double every = (double)kz_beat_blank.load(std::memory_order_relaxed) * kz_beat_count.load(std::memory_order_relaxed); if (beat_kind == 3 && kz_refresh_ns.load(std::memory_order_relaxed)) due += line_right(due, was_done); u64 now = gcm_time_ns(); beats++; beats_late += (double)now > due + 3e5; const double from = kz_beat_moves.load(std::memory_order_relaxed) && handed ? std::max(due, (double)handed + CATCH_UP * every) : due; const bool early = (double)now < from; while ((double)(now = gcm_time_ns()) < from) { pace_images(); doze(from - (double)now); } late_awake += early && (double)now > from + 1e5; handed = now; last_beat = beat_kind == 2 || (beat_kind == 3 && !kz_refresh_ns.load(std::memory_order_relaxed)) ? due + beat_steer(due, was_done, every) : due; } else last_beat = 0;
        const u32 vrr = kz_vrr_ns.load(std::memory_order_relaxed); const double cap = vrr ? vrr : port_settings().fps == -1 ? lag_cap() : 0; const bool held = lag_hold(cap); /* only UNCAPPED: at a rate of its own the engine has a clock already, and two of them drift against each other */ if (!cap) next = 0;
        if (cap > 0 && !held) { u64 now = gcm_time_ns(); if (next == 0 || (double)now - next > cap) next = (double)now; while ((double)(now = gcm_time_ns()) < next) { pace_images(); doze(next - (double)now); } next = std::max(next + cap, (double)now + cap * .99); } // after one that came late the next is a whole step later: two pictures closer together than its shortest refresh a screen with a variable one cannot show
        VkPresentInfoKHR p{ VK_STRUCTURE_TYPE_PRESENT_INFO_KHR }; p.waitSemaphoreCount = 1; p.pWaitSemaphores = &sem_render[f.image]; p.swapchainCount = 1; p.pSwapchains = &swap; p.pImageIndices = &f.image; Timed times; p.pNext = timed(times, f.frame); VkPresentIdKHR named{ VK_STRUCTURE_TYPE_PRESENT_ID_KHR }; const u64 id = ++lag_id; const bool marks = held && lag_how == 1 && !p.pNext; if (marks) { named.swapchainCount = 1; named.pPresentIds = &id; p.pNext = &named; lag_marker(id, VK_LATENCY_MARKER_PRESENT_START_NV); } const u64 call = gcm_time_ns(); VkResult r;
        { audit::Span s(audit::PRESENT, f.frame); if (present_alone) r = vkQueuePresentKHR(present_queue, &p); else { std::lock_guard g(queue_mutex); r = vkQueuePresentKHR(vk.queue, &p); } }
        const u64 back = gcm_time_ns(); empty += waited; if (marks) lag_marker(id, VK_LATENCY_MARKER_PRESENT_END_NV);
        if (last_back) { const double x = (double)(back - last_back); held_by = back - call > 500000 || cap > 0 || last_beat > 0 || pace_lock ? std::min(held_by + 1, 8) : std::max(held_by - 1, 0); passes = passes < 1e6 ? x : passes + (std::clamp(x, .5 * passes, 2 * passes) - passes) / 6; rough += (std::min(std::fabs(x - passes) / passes, 1.) - rough) / 16; regular = rough < (regular ? .25 : .15); kz_pace_us.store((held_by >= 4 || regular) && x < 60e6 ? (u32)(passes / 1000) : 0, std::memory_order_relaxed); }
        last_back = back; if (pace_file) pace_row({ 1, f.frame, f.flip, 0, 0, call, back }); shown_rows(f.frame);
        { std::lock_guard g(swap_mutex); gate_back = back; gate_frame = passes >= 1e6 && passes < 60e6 ? passes : 0; to_show.pop_front(); images_held--; if (r == VK_ERROR_SURFACE_LOST_KHR) surface_gone = swap_stale = true; else if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT) swap_stale = true; else if (r < 0) VKC(r); else surface_lost_in_a_row = 0; } swap_cv.notify_all();
        if (++shown == 200) std::thread([] { for (int n = 0; n < 6; n++) { raise_driver(); sleep_us(5000000); } }).detach();
        if (shown % 6000 == 0) { kz_log("gpu: a thread presents: %.2f ms a frame, none in reserve %u times in the last 6000", passes / 1e6, empty); empty = 0; if (beats) { kz_log("KZ_BEAT: %u frames on the grid, %u of them done too late for it, %u handed over more than 0.1 ms after their time", beats, beats_late, late_awake); beats = beats_late = late_awake = 0; } if (leave_at) kz_log("KZ_LEAVE_OUT: %u frames left out so far", left_out.load()); }
    }
}
static void presenter_main() {
    SetThreadDescription(GetCurrentThread(), L"gpu presenter"); thread_critical(); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); constexpr double HAND = 3e6, CHANGE = 1e5; constexpr u64 AWAKE = 1000000; constexpr size_t FRAMES = 10; // AWAKE: a sleep ends up to half a millisecond late
    std::vector<double> took; size_t at = 0; double T = 0, passes = 0; u64 last_done = 0, last_call = 0, last_back = 0; int held_by = 0; u32 late = 0, shown = 0;
    for (;;) {
        ToShow f; { std::unique_lock g(swap_mutex);
            if (pace_stop || swap_stale) { to_show.clear(); pace_parked = true; swap_cv.notify_all(); swap_cv.wait(g, [] { return !pace_stop && !swap_stale; }); took.clear(); T = 0; last_done = last_call = last_back = 0; }
            g.unlock(); pace_images(); g.lock(); if (to_show.empty()) { swap_cv.wait_for(g, std::chrono::microseconds(500)); if (to_show.empty()) continue; } f = to_show.front(); }
        while (vkWaitForFences(vk.dev, 1, &image_done[f.image], VK_TRUE, 300000) == VK_TIMEOUT) pace_images();
        const u64 done = gcm_time_ns(); u64 due = done;
        if (present_free && last_done && done - last_done < 60000000) { // only UNCAPPED: else the engine's own blank sets the pace
            const double x = std::max(1e6, (double)(done - last_done) - (double)f.held); if (took.size() < FRAMES) took.push_back(x); else took[at++ % FRAMES] = x; double mean = 0; for (double v : took) mean += v; mean /= (double)took.size(); if (T == 0) T = mean;
            const double hand = (double)last_call + T - (double)done; T += std::clamp(mean + .1 * (HAND - hand) - T, -CHANGE, 2 * CHANGE); T = std::clamp(T, std::max(1e6, pace_cap), 40e6); due = std::max(done, last_call + (u64)T); if (due == done) late++;
        } else took.clear(), T = 0, kz_pace_us.store(0, std::memory_order_relaxed); // a loading screen, a film, a hitch
        last_done = done;
        for (u64 now; (now = gcm_time_ns()) < due;) { pace_images(); if (due - now > AWAKE + 200000) sleep_us(std::min<u64>((due - now - AWAKE) / 1000, 500)); else _mm_pause(); }
        VkPresentInfoKHR p{ VK_STRUCTURE_TYPE_PRESENT_INFO_KHR }; p.waitSemaphoreCount = 1; p.pWaitSemaphores = &sem_render[f.image]; p.swapchainCount = 1; p.pSwapchains = &swap; p.pImageIndices = &f.image; Timed times; p.pNext = timed(times, f.frame); const u64 call = gcm_time_ns(); VkResult r;
        if (present_alone) r = vkQueuePresentKHR(present_queue, &p); else { std::lock_guard g(queue_mutex); r = vkQueuePresentKHR(vk.queue, &p); }
        const u64 back = gcm_time_ns(); if (T != 0 && last_back) { // for the game's clocks: our pace, or, where a limiter holds the frames within the call, the time that really passes
            held_by = back - call > 500000 ? std::min(held_by + 1, 8) : std::max(held_by - 1, 0); passes += (std::clamp((double)(back - last_back), .5 * passes, 2 * passes) - passes) / 6; if (passes < 1e6 || held_by < 4) passes = T; kz_pace_us.store((u32)(passes / 1000), std::memory_order_relaxed); }
        last_back = back; last_call = call; if (pace_file) pace_row({ 1, f.frame, f.flip, done, due, call, back }); shown_rows(f.frame);
        { std::lock_guard g(swap_mutex); to_show.pop_front(); images_held--; if (r == VK_ERROR_SURFACE_LOST_KHR) surface_gone = swap_stale = true; else if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT) swap_stale = true; else if (r < 0) VKC(r); else surface_lost_in_a_row = 0; } swap_cv.notify_all();
        if (++shown == 200) std::thread([] { for (int n = 0; n < 6; n++) { raise_driver(); sleep_us(5000000); } }).detach(); // some of them start later
        if (shown % 6000 == 0) { kz_log("gpu: an even pace: %.2f ms a frame now, %.1f %% of the last 6000 came too late to wait", T / 1e6, late / 60.); late = 0; }
    }
}
static void pace_pause() { // the recorder, before it touches the swapchain
    { std::unique_lock g(swap_mutex); pace_stop = true; swap_cv.notify_all(); swap_cv.wait(g, [] { return pace_parked; }); to_show.clear(); /* the presenter may have parked by itself, before the recorder handed over the image that it still had: that is one of the old swapchain */ } vkDeviceWaitIdle(vk.dev); images_free.clear(); images_held = pace_acquire_at = 0;
    VkSemaphoreCreateInfo si{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO }; auto anew = [&](VkSemaphore& s) { vkDestroySemaphore(vk.dev, s, nullptr); VKC(vkCreateSemaphore(vk.dev, &si, nullptr, &s)); }; for (VkSemaphore& s : sem_acquire) anew(s); for (VkSemaphore& s : sem_render) anew(s); // some were signalled for images that nobody will show
}
static void pace_go() {
    static bool begun; if (!begun) { begun = true; VkFenceCreateInfo fi{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO }; for (VkFence& f : image_done) VKC(vkCreateFence(vk.dev, &fi, nullptr, &f)); std::thread(limiter_paces ? presenter_for_limiter : presenter_main).detach(); kz_log(limiter_paces ? "gpu: a thread of its own presents, frame reserve %d %% (-1 auto, -2 a frame)" : "gpu: frames are shown at an even pace", frame_reserve()); }
    { std::lock_guard g(swap_mutex); pace_stop = swap_stale = surface_gone = pace_parked = false; } swap_cv.notify_all();
}
// With a reserve a done frame may stand behind the one in the call, and the recorder goes on that much sooner: at 100 % as soon as the call before has returned, at 25 % a quarter of a frame before the one in the call will (a limiter holds each call for a frame's time). What a frame
// is done sooner, it waits longer. At a rate of the game's own (KZ_BEAT) the wait is the beat's, and here only the place is needed.
static bool place_free(u64& from) { // under swap_mutex. from: not yet, but then
    from = 0; if (images_free.empty()) return false; const size_t n = to_show.size(); if (!n) return true; if (n > 1 || !limiter_paces || !swap_spare) return false;
    const int p = frame_reserve(); if (p < 0 || p >= 100 || (by_beat && kz_beat_blank.load(std::memory_order_relaxed)) || gate_frame <= 0) return true;
    from = gate_back + (u64)(gate_frame * (100 - p) / 100); if (gcm_time_ns() < from) return false; from = 0; return true; }
static u32 pace_take(VkSemaphore& acquire, u64& held) { // the recorder: an image to draw to; ~0: none, the swapchain has to be made again
    if (drop_one.exchange(false) || leave_out()) return ~0u; const u64 t0 = gcm_time_ns(); std::unique_lock g(swap_mutex);
    for (u64 from; !swap_stale && !place_free(from);) if (!from) swap_cv.wait(g); else { g.unlock(); const u64 now = gcm_time_ns(); if (from > now + 200000) sleep_us(std::min<u64>((from - now - 100000) / 1000, 300)); else _mm_pause(); g.lock(); }
    held = gcm_time_ns() - t0; if (swap_stale) return ~0u;
    auto [i, s] = images_free.front(); images_free.pop_front(); acquire = s; return i;
}

// ---- recorder
static struct { u64 draws = 0, calls = 0, say = 100000; } merged; // (the recorder's alone)
static struct { bool on = false; u64 at = 0, t[8]{}, n[8]{}; void lap(int k) { if (on) { const u64 x = __rdtsc(); t[k] += x - at; n[k]++; at = x; } } } rec_part; // KZ_RECORD_CLOCK=2: by kind of command. 0 a pass begins, 1 ends, 2 other work, 3 pixel counts, 4 a draw's pipeline, 5 its sets, 6 its state, 7 the draw itself
static size_t sort_draws(Batch& b, size_t at) { // of the draws from here on that may change places: those of one pipeline together, and of one set of textures within. Returns where they end
    const auto draw = [&](size_t i) -> const DrawCmd& { return b.draws[b.cmds[i].index]; }; const DrawState& s = draw(at).s; size_t end = at + 1; while (end < b.cmds.size() && b.cmds[end].type == Cmd::DRAW && draw(end).any_order && !memcmp(&draw(end).s, &s, sizeof s)) end++;
    if (end - at < 3) return end; static std::vector<std::pair<u64, u32>> keys; keys.clear(); bool sorted = true;
    for (size_t i = at; i < end; i++) { const DrawCmd& d = draw(i); const u64 k = (u64)((uintptr_t)d.pipe >> 4) << 32 | (u32)((((u64)(uintptr_t)d.tex >> 4) * 0x9E3779B97F4A7C15ull ^ d.fs_off * 0xC2B2AE3D27D4EB4Full ^ (d.index | d.kept << 4)) >> 20); sorted &= keys.empty() || keys.back().first <= k; keys.push_back({ k, b.cmds[i].index }); }
    if (!sorted) { std::sort(keys.begin(), keys.end()); for (size_t i = at; i < end; i++) b.cmds[i].index = keys[i - at].second; } return end; // (the index rises with the place: equal ones stay in their order)
}
static void record_draws(VkCommandBuffer cb, Batch& b) {
    u32 pass_index = 0, draws_seen = 0, pass_draws = 0; auto mark = [&](u64 what) { if (b.marks.size() < MARKS - 2) { vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, b.times, 2 + (u32)b.marks.size()); b.marks.push_back(what); } }; if (marks_on) mark(0); // uploads and vertices
    VkPipeline pipe = VK_NULL_HANDLE; VkDescriptorSet tex = VK_NULL_HANDLE; u32 vs = ~0u, fs = ~0u; DrawState s; bool fresh = true; u32 ix_kind = 0, pass_w = 0, pass_h = 0; float vz0 = -1, vz1 = -1; bool in_pass = false;
    size_t sorted_to = 0;
    for (size_t at = 0; at < b.cmds.size(); at++) { if (vk.sorts && at >= sorted_to && b.cmds[at].type == Cmd::DRAW && b.draws[b.cmds[at].index].any_order) sorted_to = sort_draws(b, at); const Cmd& c = b.cmds[at]; switch (c.type) {
    case Cmd::PASS: {
        const PassBegin& p = b.passes[c.index]; VkRenderPassBeginInfo bi{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO }; bi.renderPass = p.rp; bi.framebuffer = p.fb; bi.renderArea = { { 0, 0 }, { p.w, p.h } };
        vkCmdBeginRenderPass(cb, &bi, VK_SUBPASS_CONTENTS_INLINE); rec_part.lap(0); in_pass = true; pass_index = c.index; pass_draws = draws_seen; pass_w = p.w; pass_h = p.h; vz0 = -1; break; }
    case Cmd::END: vkCmdEndRenderPass(cb); rec_part.lap(1); in_pass = false; if (marks_on) mark(1ull << 63 | (u64)(draws_seen - pass_draws) << 16 | pass_index); break;
    case Cmd::FN: b.fns[c.index](cb); rec_part.lap(2); if (marks_on && !in_pass) mark(1ull << 62 | c.index); pipe = VK_NULL_HANDLE; tex = VK_NULL_HANDLE; vs = fs = ~0u; fresh = true; vz0 = -1; break; // may have bound its own state
    case Cmd::QUERY: vkCmdBeginQuery(cb, b.queries, c.index, vk.feat.occlusionQueryPrecise ? VK_QUERY_CONTROL_PRECISE_BIT : 0); rec_part.lap(3); break;
    case Cmd::QUERY_END: vkCmdEndQuery(cb, b.queries, c.index); rec_part.lap(3); break;
    case Cmd::DRAW: {
        const DrawCmd& d = b.draws[c.index]; const DrawState& n = d.s; draws_seen++;
        VkPipeline p = d.pipe->ready.load(std::memory_order_acquire) ? d.pipe->p.load() : pipeline_wait(d.pipe);
        if (p != pipe) { vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p); pipe = p; rec_part.lap(4); }
        if ((!vk.records && d.vs_off != vs) || d.fs_off != fs) { u32 dyn[2] = { vk.records ? 0 : vs = d.vs_off, fs = d.fs_off }; vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_layout, SET_STATE, 1, &state_set, 2, dyn); }
        if (d.tex && d.tex != tex) vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_layout, SET_TEX, 1, &(tex = d.tex), 0, nullptr);
        rec_part.lap(5); auto differs = [&](auto& x, auto& y) { return fresh || memcmp(&x, &y, sizeof x); };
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
        s = n; if (fresh) ix_kind = 0; fresh = false; rec_part.lap(6);
        const u32 record = vk.records ? d.vs_off / 16 : 0; if (vk.records && d.vs_off & 15) kz_fatal(nullptr, "gpu: the constants of a draw at %08X", d.vs_off);
        if (!d.index) { if (vk.records) vkCmdDraw(cb, d.count, 1, record, d.first); else vkCmdDraw(cb, d.count, 1, d.first, 0); }
        else { if (const u32 kind = d.index | d.kept << 4; ix_kind != kind) { vkCmdBindIndexBuffer(cb, d.kept ? kept_indices.b : ring.b, 0, d.index == 2 ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32); ix_kind = kind; }
            u32 more = 0; if (vk.multi_most) { // those after it that differ only in where their vertices, constants and indices lie
                const Cmd *const next = &c + 1, *const end = b.cmds.data() + b.cmds.size();
                for (; next + more < end && more + 1 < vk.multi_most && next[more].type == Cmd::DRAW; more++) { const DrawCmd& e = b.draws[next[more].index]; if (e.pipe != d.pipe || (e.tex && e.tex != tex) || e.fs_off != fs || e.index != d.index || e.kept != d.kept || memcmp(&e.s, &n, sizeof n)) break; }
                if (more) { static std::vector<VkMultiDrawIndexedInfoEXT> all; all.clear(); for (u32 i = 0; i <= more; i++) { const DrawCmd& e = b.draws[i ? next[i - 1].index : c.index]; all.push_back({ e.index_off / e.index, e.count, (s32)(e.vs_off / 16) }); }
                    vk.DrawMultiIndexed(cb, more + 1, all.data(), 1, 0, sizeof all[0], nullptr); draws_seen += more; at += more; } }
            if (!more) vkCmdDrawIndexed(cb, d.count, 1, d.index_off / d.index, (s32)record, 0);
            merged.draws += more + 1; merged.calls++; }
        rec_part.lap(7);
        break; }
    } }
    if (const u64 n = merged.draws; vk.multi_most && n >= merged.say) { merged.say = n * 4; kz_log("KZ_DRAW_RECORDS: %llu draws with indices in %llu calls", (unsigned long long)n, (unsigned long long)merged.calls); }
    if (in_pass) kz_fatal(nullptr, "gpu: batch ends inside a render pass");
}
static void record(Batch& b) {
    chores_run(b); chores_wait(b);
    VKC(vkResetCommandPool(vk.dev, b.pool, 0)); VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO }; bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VkCommandBuffer cb = b.pre_cb; VKC(vkBeginCommandBuffer(cb, &bi)); if (b.query_count) vkCmdResetQueryPool(cb, b.queries, 0, b.query_count); vkCmdResetQueryPool(cb, b.times, 0, marks_on ? MARKS : 3); b.marks.clear(); vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, b.times, 0);
    // Uploads run beside the pixels of earlier batches. Waiting for those at the start of every batch, 18 times a frame, left the GPU without work for a fifth of its time; what is
    // written here is not in use any more, except where marked.
    if (!b.uploads.empty() || !b.pieces.empty()) {
        static std::vector<VkImageMemoryBarrier> in, out; in.clear(); out.clear(); bool waits = false;
        for (auto& u : b.uploads) {
            VkImageMemoryBarrier m{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER }; m.srcQueueFamilyIndex = m.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; m.image = u.i; m.subresourceRange = { u.aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS };
            m.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; m.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; m.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; in.push_back(m); waits |= u.waits; // all of it is written
            m.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; m.dstAccessMask = VK_ACCESS_SHADER_READ_BIT; m.oldLayout = m.newLayout; m.newLayout = u.to; out.push_back(m);
        }
        for (VkImage i : b.pieces_new) { VkImageMemoryBarrier m{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER }; m.srcQueueFamilyIndex = m.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; m.image = i; m.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS };
            m.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; m.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; m.newLayout = VK_IMAGE_LAYOUT_GENERAL; in.push_back(m); }
        if (!in.empty()) vkCmdPipelineBarrier(cb, waits ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, (u32)in.size(), in.data());
        for (auto& u : b.uploads) vkCmdCopyBufferToImage(cb, ring.b, u.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, u.regions.empty() ? 1 : (u32)u.regions.size(), u.regions.empty() ? &u.one : u.regions.data());
        // The small ones lie one behind the other, in the ring as in the layers: some hundred of them are a few copies.
        static std::vector<VkBufferImageCopy> rg; for (size_t k = 0; k < b.pieces.size();) { const VkImage to = b.pieces[k].i; u32 end = 0, layer = 0; rg.clear();
            for (; k < b.pieces.size() && b.pieces[k].i == to; k++) { const SmallUpload& u = b.pieces[k]; if (!rg.empty() && u.off == end && u.layer == layer) rg.back().imageSubresource.layerCount++; else { VkBufferImageCopy c{}; c.bufferOffset = u.off; c.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, u.layer, 1 }; c.imageExtent = { u.w, u.h, 1 }; rg.push_back(c); } end = u.off + u.bytes; layer = u.layer + 1; }
            vkCmdCopyBufferToImage(cb, ring.b, to, VK_IMAGE_LAYOUT_GENERAL, (u32)rg.size(), rg.data()); }
        VkMemoryBarrier sm{ VK_STRUCTURE_TYPE_MEMORY_BARRIER }; sm.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; sm.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, 0, b.pieces.empty() ? 0 : 1, &sm, 0, nullptr, (u32)out.size(), out.data());
    }
    // KZ_VERTEX_VRAM: the vertex ring is written in place, in video memory, so it needs no copy here and no barrier; the mirror's pages still come by copy.
    if (!b.pre.empty() || (!vertex_direct && b.vring_end != b.vring_begin)) {
        VkMemoryBarrier m{ VK_STRUCTURE_TYPE_MEMORY_BARRIER }; m.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; m.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        if (b.pre_waits) vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &m, 0, nullptr, 0, nullptr);
        for (auto& f : b.pre) f(cb);
        if (!vertex_direct) { size_t k = 0; for (u64 at = b.vring_begin; at < b.vring_end;) { // not the places where the card puts its own (KZ_SKIN_CARD), which lie in the order they were asked for
            const u64 o = at % VRING_SIZE, n = std::min(b.vring_end - at, VRING_SIZE - o); u64 from = o; auto copy = [&](u64 to) { if (to > from) { VkBufferCopy c{ from, vmem_ring_base + from, to - from }; vkCmdCopyBuffer(cb, vstage.b, vmem.b, 1, &c); } };
            for (; k < b.skins.size(); k++) { const u64 a = b.skins[k].dst - vmem_ring_base; if (a < from || a >= o + n) break; copy(a); from = a + b.skins[k].count * 32ull; } copy(o + n); at += n; } }
        m.dstAccessMask = VK_ACCESS_SHADER_READ_BIT; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, 0, 1, &m, 0, nullptr, 0, nullptr);
    }
    skin_record(cb, b);
    if (calibrated && !marks_on) vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, b.times, 2); if (b.pre_waits) audit::count(audit::PRE_WAITS); if (audit::on) for (auto& u : b.uploads) if (u.waits) audit::count(audit::UPLOAD_WAITS);
    VKC(vkEndCommandBuffer(cb)); cb = b.cb; VKC(vkBeginCommandBuffer(cb, &bi));
    if (static const bool timed = getenv("KZ_RECORD_CLOCK") != nullptr; timed) { // what the draws cost the recorder, with what the driver does in its calls
        static u64 ns = 0, draws = 0, say = 50000; static const bool parts = *getenv("KZ_RECORD_CLOCK") == '2'; const u64 t = gcm_time_ns(); rec_part.on = parts; rec_part.at = __rdtsc(); const u64 c0 = rec_part.at; static u64 cycles = 0; record_draws(cb, b); cycles += __rdtsc() - c0; ns += gcm_time_ns() - t; draws += b.draws.size();
        if (draws >= say) { kz_log("KZ_RECORD_CLOCK: %llu draws, %.3f us each", (unsigned long long)draws, ns / 1e3 / draws); if (parts) { static const char* const name[8] = { "begin pass", "end pass", "other work", "counts", "pipelines", "sets", "state", "draws" }; std::string s; char q[80]; for (int k = 0; k < 8; k++) { snprintf(q, sizeof q, "%s%s %.0f x %.2f us = %.0f %%", k ? ", " : "", name[k], (double)rec_part.n[k], rec_part.n[k] ? rec_part.t[k] * (ns / 1e3 / cycles) / rec_part.n[k] : 0., 100. * rec_part.t[k] / cycles); s += q; } kz_log("KZ_RECORD_CLOCK: %s", s.c_str()); memset(rec_part.t, 0, sizeof rec_part.t); memset(rec_part.n, 0, sizeof rec_part.n); cycles = 0; }
            ns = draws = 0; say = std::min<u64>(say * 2, 400000); }
    } else record_draws(cb, b);
    VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO }; VkCommandBuffer cbs[2] = { b.pre_cb, b.cb }; si.commandBufferCount = 2; si.pCommandBuffers = cbs; u32 image = ~0u; VkSemaphore acquire = VK_NULL_HANDLE; static u32 acquire_at, frame; u64 held = 0;
    if (b.present.src && surface) {
        static u32 shown; u32 want = win_size; if (even_pace) { bool stale, gone; { std::lock_guard g(swap_mutex); stale = swap_stale; gone = surface_gone; }
            if (!swap || want != shown || swap_again.exchange(false) || b.present.hdr != hdr_asked || present_free != no_beat() || swap_way != way_wanted() || swap_spare != spare_wanted() || stale) { hdr_asked = b.present.hdr; pace_pause(); if (gone) surface_again(); swap_create(); shown = want; if (swap && swap_w && swap_h) pace_go(); }
            if (swap_w && swap_h) image = pace_take(acquire, held); }
        else if (!swap || want != shown || swap_again.exchange(false) || b.present.hdr != hdr_asked || present_free != no_beat() || swap_way != way_wanted()) { hdr_asked = b.present.hdr; swap_create(); shown = want; }
        if (!even_pace && swap_w && swap_h) {
            acquire = sem_acquire[acquire_at++ % (BATCHES + 1)]; VkResult r; { audit::Span s(audit::ACQUIRE, (u32)b.id); r = vkAcquireNextImageKHR(vk.dev, swap, 1000000000, acquire, VK_NULL_HANDLE, &image); }
            if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT) { shown = ~0u; image = ~0u; } else if (r == VK_ERROR_SURFACE_LOST_KHR) { surface_again(); image = ~0u; } else if (r == VK_TIMEOUT || r == VK_NOT_READY) image = ~0u; else if (r < 0) VKC(r);
        }
    }
    if (image != ~0u) {
        VkImage t = swap_images[image]; VkImageMemoryBarrier m{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER }; m.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; m.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; m.srcQueueFamilyIndex = m.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; m.image = t; m.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &m);
        VkClearColorValue black{}; vkCmdClearColorImage(cb, t, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &m.subresourceRange); m.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; m.oldLayout = m.newLayout; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &m);
        auto& r = b.present.rect; float k = std::min((float)swap_w / r.extent.width, (float)swap_h / r.extent.height); s32 w = (s32)(r.extent.width * k + .5f), h = (s32)(r.extent.height * k + .5f); if (r.extent.width * 9 != r.extent.height * 16 && w * 50 >= (s32)swap_w * 49 && h * 50 >= (s32)swap_h * 49) w = (s32)swap_w, h = (s32)swap_h; /* 21:9 is 2.37, 2.39 or 2.4: a bar of a few pixels helps nobody */ const s32 x = ((s32)swap_w - w) / 2, y = ((s32)swap_h - h) / 2; // keep the picture's shape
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
    if (image != ~0u) { si.waitSemaphoreCount = si.signalSemaphoreCount = 1; si.pWaitSemaphores = &acquire; si.pWaitDstStageMask = &at; si.pSignalSemaphores = &sem_render[image]; }
    VKC(vkResetFences(vk.dev, 1, &b.fence)); { std::unique_lock g(queue_mutex, std::defer_lock); if (even_pace && !present_alone) g.lock(); { audit::Span s(audit::SUBMIT, (u32)b.id); VKC(vkQueueSubmit(vk.queue, 1, &si, b.fence)); }
        if (even_pace && image != ~0u) { VKC(vkResetFences(vk.dev, 1, &image_done[image])); VKC(vkQueueSubmit(vk.queue, 0, nullptr, image_done[image])); } }
    if (audit::on) b.sent_ns = audit::now(); if (screen_shot()) shot_write(b.present);
    if (even_pace) { if (image != ~0u) { { std::lock_guard g(swap_mutex); to_show.push_back({ image, frame++, b.present.flip, held }); } swap_cv.notify_all(); } return; }
    if (static const bool log = getenv("KZ_PRESENT_LOG") != nullptr; log && image != ~0u) { LARGE_INTEGER q; QueryPerformanceCounter(&q); kz_log("present %lld", q.QuadPart); } // pacing measurements
    if (image != ~0u) { VkPresentInfoKHR p{ VK_STRUCTURE_TYPE_PRESENT_INFO_KHR }; p.waitSemaphoreCount = 1; p.pWaitSemaphores = &sem_render[image]; p.swapchainCount = 1; p.pSwapchains = &swap; p.pImageIndices = &image; Timed times; p.pNext = timed(times, frame); const u64 call = pace_file ? gcm_time_ns() : 0; VkResult r; { audit::Span s(audit::PRESENT, (u32)b.id); r = vkQueuePresentKHR(vk.queue, &p); } if (pace_file) pace_row({ 1, frame++, b.present.flip, 0, 0, call, gcm_time_ns() }); shown_rows(frame - 1); if (static const bool lat = getenv("KZ_LATENCY") != nullptr; lat) { LARGE_INTEGER q; QueryPerformanceCounter(&q); kz_log("lat present %lld", q.QuadPart); } /* KZ_LATENCY: when each frame went to the screen */ if (r == VK_ERROR_SURFACE_LOST_KHR) surface_again(); else if (r == VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT) swap_again = true; else if (r < 0 && r != VK_ERROR_OUT_OF_DATE_KHR) VKC(r); else if (r >= 0) surface_lost_in_a_row = 0; }
}
static void recorder_main() {
    SetThreadDescription(GetCurrentThread(), L"gpu recorder"); thread_critical();
    for (;;) {
        Batch* b; { std::unique_lock g(work_mutex); work_cv.wait(g, [] { return quit || !work.empty(); }); if (work.empty()) return; b = work.front(); work.pop_front(); }
        timeline("record", (u32)b->draws.size(), (u32)b->id); { audit::Span s(audit::RECORD, (u32)b->id, (u32)b->draws.size()); record(*b); } timeline("submitted", (u32)b->passes.size(), (u32)b->id); { std::lock_guard g(work_mutex); b->submitted = true; } sent_cv.notify_all(); card_sent(b->id);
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
    VkPhysicalDevicePresentIdFeaturesKHR ids{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR }; VkPhysicalDevicePresentWaitFeaturesKHR waits_{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR }; ids.presentId = waits_.presentWait = VK_TRUE; ids.pNext = &waits_;
    const char* pace_to = getenv("KZ_PACE_LOG"); const bool tells = (pace_lock || leave_at || (pace_to && *pace_to)) && has(VK_KHR_PRESENT_ID_EXTENSION_NAME) && has(VK_KHR_PRESENT_WAIT_EXTENSION_NAME); if (tells) { ext.push_back(VK_KHR_PRESENT_ID_EXTENSION_NAME); ext.push_back(VK_KHR_PRESENT_WAIT_EXTENSION_NAME); }
    const bool clocks = has(VK_EXT_CALIBRATED_TIMESTAMPS_EXTENSION_NAME); if (clocks) ext.push_back(VK_EXT_CALIBRATED_TIMESTAMPS_EXTENSION_NAME);
#endif
    VkPhysicalDeviceTimelineSemaphoreFeatures tl{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES }; VkPhysicalDevicePresentIdFeaturesKHR named{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR }; VkPhysicalDeviceAntiLagFeaturesAMD al{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ANTI_LAG_FEATURES_AMD }; bool ids_there = false;
#ifndef _WIN32
    ids_there = tells;
#endif
    if (const char* e = getenv("KZ_REFLEX"); o.window && e && *e == '1') { // see lag_hold
        if (has(VK_NV_LOW_LATENCY_2_EXTENSION_NAME) && has(VK_KHR_PRESENT_ID_EXTENSION_NAME) && has(VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME) && !ids_there) { lag_how = 1; tl.timelineSemaphore = named.presentId = VK_TRUE; ext.push_back(VK_NV_LOW_LATENCY_2_EXTENSION_NAME); ext.push_back(VK_KHR_PRESENT_ID_EXTENSION_NAME); ext.push_back(VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME); }
        else if (has(VK_AMD_ANTI_LAG_EXTENSION_NAME)) { f2.pNext = &al; vkGetPhysicalDeviceFeatures2(vk.phys, &f2); al.pNext = nullptr; if (al.antiLag) { lag_how = 2; ext.push_back(VK_AMD_ANTI_LAG_EXTENSION_NAME); } }
        kz_log("gpu: frames held by %s", lag_how == 1 ? "NVIDIA Reflex" : lag_how == 2 ? "AMD Anti-Lag 2" : "our own wait: this driver has neither Reflex nor Anti-Lag 2"); }
    if (has(VK_EXT_EXTENDED_DYNAMIC_STATE_EXTENSION_NAME) && !(no && *no == '1')) { f2.pNext = &ed; vkGetPhysicalDeviceFeatures2(vk.phys, &f2); vk.eds = ed.extendedDynamicState; } if (vk.eds) ext.push_back(VK_EXT_EXTENDED_DYNAMIC_STATE_EXTENSION_NAME);
    VkPhysicalDeviceConditionalRenderingFeaturesEXT cr{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CONDITIONAL_RENDERING_FEATURES_EXT }; const char* nc = getenv("KZ_NO_CONDITIONAL");
    if (has(VK_EXT_CONDITIONAL_RENDERING_EXTENSION_NAME) && !(nc && *nc == '1')) { f2.pNext = &cr; vkGetPhysicalDeviceFeatures2(vk.phys, &f2); vk.conditional = cr.conditionalRendering; cr.inheritedConditionalRendering = VK_FALSE; cr.pNext = nullptr; } if (vk.conditional) ext.push_back(VK_EXT_CONDITIONAL_RENDERING_EXTENSION_NAME);
#ifdef _WIN32
    if (audit::on && has(VK_EXT_CALIBRATED_TIMESTAMPS_EXTENSION_NAME)) ext.push_back(VK_EXT_CALIBRATED_TIMESTAMPS_EXTENSION_NAME); // KZ_WAITS
#endif
    const char* vl = getenv("KZ_VIEW_LISTS"); if ((vl ? *vl == '1' : vk.props.vendorID == 0x1002) && has(VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME)) { vk.view_lists = true; ext.push_back(VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME); } // AMD: see image_create
    const char* dg = getenv("KZ_DEPTH_GENERAL"); vk.depth_general = dg ? *dg == '1' : vk.props.vendorID == 0x1002; // AMD: see image_layout in vk.h
    VkFormatProperties fp; vkGetPhysicalDeviceFormatProperties(vk.phys, VK_FORMAT_D24_UNORM_S8_UINT, &fp); const char* d32 = getenv("KZ_D32"); bool d24 = fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT && fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT && !(d32 && *d32 == '1'); vk.depth24 = d24 ? VK_FORMAT_D24_UNORM_S8_UINT : VK_FORMAT_D32_SFLOAT_S8_UINT;

    // KZ_DRAW_RECORDS=1: a draw's vertex constants are found by a number that comes with the draw, in the ring as one buffer, and no longer by binding the set again at another place. 2: and draws in a row that differ in nothing
    // else go to the driver as one (VK_EXT_multi_draw): those into the shadow maps, 1,400 of 3,500 at the bridge. 3: and those of a row that only write depth, whose order does not matter, are sorted by pipeline first. To change the
    // pipeline is what costs Mesa's driver most: 0.7 us on the Steam Deck, and more in the draw after it, for 44 of 100 draws.
    VkPhysicalDeviceShaderDrawParametersFeatures sd{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_DRAW_PARAMETERS_FEATURES }; VkPhysicalDeviceMultiDrawFeaturesEXT md{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTI_DRAW_FEATURES_EXT }; const int draw_records = [] { const char* e = getenv("KZ_DRAW_RECORDS"); return e ? atoi(e) : 0; }();
    if (draw_records && vk.props.limits.maxStorageBufferRange >= RING_SIZE + UBO_SLACK) { f2.pNext = &sd; vkGetPhysicalDeviceFeatures2(vk.phys, &f2); vk.records = sd.shaderDrawParameters; sd.pNext = nullptr; }
    if (vk.records && draw_records > 1 && has(VK_EXT_MULTI_DRAW_EXTENSION_NAME)) { f2.pNext = &md; vkGetPhysicalDeviceFeatures2(vk.phys, &f2); md.pNext = nullptr;
        if (md.multiDraw) { ext.push_back(VK_EXT_MULTI_DRAW_EXTENSION_NAME); VkPhysicalDeviceMultiDrawPropertiesEXT mp{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTI_DRAW_PROPERTIES_EXT }; VkPhysicalDeviceProperties2 q{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 }; q.pNext = &mp; vkGetPhysicalDeviceProperties2(vk.phys, &q); vk.multi_most = mp.maxMultiDrawCount; vk.sorts = draw_records > 2; } }
    if (draw_records) kz_log("KZ_DRAW_RECORDS=%d: %s%s", draw_records, vk.records ? "the draws' vertex constants in one buffer" : "not with this driver", vk.multi_most ? vk.sorts ? ", equal draws in a row as one, those of shadow maps sorted" : ", equal draws in a row as one" : "");

    float prio = 1; VkDeviceQueueCreateInfo qi{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO }; qi.queueFamilyIndex = vk.family; qi.queueCount = 1; qi.pQueuePriorities = &prio;
    const float both[2] = { 1, 1 }; VkDeviceQueueGlobalPriorityCreateInfoEXT below{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_GLOBAL_PRIORITY_CREATE_INFO_EXT }; below.globalPriority = VK_QUEUE_GLOBAL_PRIORITY_LOW_EXT;
    if (even_pace) { u32 m = 0; vkGetPhysicalDeviceQueueFamilyProperties(vk.phys, &m, nullptr); std::vector<VkQueueFamilyProperties> q(m); vkGetPhysicalDeviceQueueFamilyProperties(vk.phys, &m, q.data()); if (q[vk.family].queueCount > 1) { present_alone = true; qi.queueCount = 2; qi.pQueuePriorities = both; }
        const char* e = getenv("KZ_QUEUE_LOW"); if ((e ? *e == '1' : vk.props.vendorID == 0x10DE) && has(VK_EXT_GLOBAL_PRIORITY_EXTENSION_NAME)) { ext.push_back(VK_EXT_GLOBAL_PRIORITY_EXTENSION_NAME); qi.pNext = &below; } } // KZ_QUEUE_LOW: our work at low priority, 1 or 0 instead of by the maker
    // Mesa on AMD cuts packHalf2x16 off where the RSX rounds to the nearest (every step a little too dark); its conversion to a real 16-bit number rounds as it should, so its shaders use that
    VkPhysicalDeviceShaderFloat16Int8Features f16{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES }; if (vk.props.apiVersion >= VK_API_VERSION_1_2) {
        VkPhysicalDeviceDriverProperties by{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES }; VkPhysicalDeviceProperties2 q{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 }; q.pNext = &by; vkGetPhysicalDeviceProperties2(vk.phys, &q);
        if (by.driverID == VK_DRIVER_ID_MESA_RADV) { f2.pNext = &f16; vkGetPhysicalDeviceFeatures2(vk.phys, &f2); vk.real_half = f16.shaderFloat16; f16.shaderInt8 = VK_FALSE; f16.pNext = nullptr; vk.depth_direct = true; } }
    // D32S8 as well with Mesa's driver (on a Steam Deck the copies took 2.2 of 20 ms). AMD's own driver keeps the copy: it has read this depth wrongly on several cards (depth_test.cpp).
    vk.depth_direct |= d24; if (const char* e = getenv("KZ_MS_DEPTH")) vk.depth_direct = *e != '0';
    VkDeviceCreateInfo di{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO }; di.queueCreateInfoCount = 1; di.pQueueCreateInfos = &qi; di.enabledExtensionCount = (u32)ext.size(); di.ppEnabledExtensionNames = ext.data(); di.pEnabledFeatures = &f; void* chain = nullptr; if (vk.real_half) chain = &f16; if (vk.records) { sd.pNext = chain; chain = &sd; } if (vk.multi_most) { md.pNext = chain; chain = &md; } if (vk.eds) { ed.pNext = chain; chain = &ed; } if (vk.conditional) { cr.pNext = chain; chain = &cr; } if (lag_how == 1) { tl.pNext = chain; named.pNext = &tl; chain = &named; } if (lag_how == 2) { al.pNext = chain; chain = &al; } di.pNext = chain;
#ifndef _WIN32
    if (tells) { waits_.pNext = chain; di.pNext = &ids; }
#endif
    VKC(vkCreateDevice(vk.phys, &di, nullptr, &vk.dev)); if (vk.multi_most && !(vk.DrawMultiIndexed = (PFN_vkCmdDrawMultiIndexedEXT)vkGetDeviceProcAddr(vk.dev, "vkCmdDrawMultiIndexedEXT"))) vk.multi_most = 0;
    if (lag_how == 1) { lag_mode = (PFN_vkSetLatencySleepModeNV)vkGetDeviceProcAddr(vk.dev, "vkSetLatencySleepModeNV"); lag_sleep = (PFN_vkLatencySleepNV)vkGetDeviceProcAddr(vk.dev, "vkLatencySleepNV"); lag_mark = (PFN_vkSetLatencyMarkerNV)vkGetDeviceProcAddr(vk.dev, "vkSetLatencyMarkerNV"); lag_wait = (PFN_vkWaitSemaphoresKHR)vkGetDeviceProcAddr(vk.dev, "vkWaitSemaphoresKHR");
        VkSemaphoreTypeCreateInfo ty{ VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO }; ty.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE; VkSemaphoreCreateInfo sc{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO }; sc.pNext = &ty; if (!lag_mode || !lag_sleep || !lag_mark || !lag_wait || vkCreateSemaphore(vk.dev, &sc, nullptr, &lag_sem) != VK_SUCCESS) { kz_log("gpu: Reflex cannot be used"); lag_how = 0; } }
    if (lag_how == 2 && !(lag_amd = (PFN_vkAntiLagUpdateAMD)vkGetDeviceProcAddr(vk.dev, "vkAntiLagUpdateAMD"))) lag_how = 0;
#ifndef _WIN32
    if (clocks) calibrate = (PFN_vkGetCalibratedTimestampsEXT)vkGetDeviceProcAddr(vk.dev, "vkGetCalibratedTimestampsEXT");
#endif
    vkGetDeviceQueue(vk.dev, vk.family, 0, &vk.queue); if (metadata) hdr_metadata = (PFN_vkSetHdrMetadataEXT)vkGetDeviceProcAddr(vk.dev, "vkSetHdrMetadataEXT");
    if (present_alone) vkGetDeviceQueue(vk.dev, vk.family, 1, &present_queue); pace_log_start();
#ifndef _WIN32
    if (tells && (wait_shown = (PFN_vkWaitForPresentKHR)vkGetDeviceProcAddr(vk.dev, "vkWaitForPresentKHR")) && ((pace_file && pace_shown) || leave_at)) std::thread(shown_main).detach(); if (leave_at) kz_log("KZ_LEAVE_OUT=%u: %s", leave_at, wait_shown ? "frames with so many waiting before them are left out" : "this driver does not tell when a frame was shown"); if (pace_lock) kz_log("KZ_LOCK=%d: %s", pace_lock, wait_shown ? "frames go by the screen's refresh" : "this driver does not tell when a frame was shown"); if (pace_file) kz_log("KZ_PACE_LOG: this driver %s when a frame was shown", wait_shown ? "tells" : "does not tell");
#endif
    if (audit::on && has(VK_EXT_CALIBRATED_TIMESTAMPS_EXTENSION_NAME)) calibrated = (PFN_vkGetCalibratedTimestampsEXT)vkGetDeviceProcAddr(vk.dev, "vkGetCalibratedTimestampsEXT"); if (audit::on && !calibrated) kz_log("waits: this driver has no calibrated clock, so when the card worked is not known");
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
        VkFenceCreateInfo fi{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO }; VKC(vkCreateFence(vk.dev, &fi, nullptr, &b.fence)); VkQueryPoolCreateInfo qp{ VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO }; qp.queryType = VK_QUERY_TYPE_OCCLUSION; qp.queryCount = QUERIES_PER_BATCH; VKC(vkCreateQueryPool(vk.dev, &qp, nullptr, &b.queries)); { VkQueryPoolCreateInfo tq{ VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO }; tq.queryType = VK_QUERY_TYPE_TIMESTAMP; tq.queryCount = marks_on ? MARKS : 3; VKC(vkCreateQueryPool(vk.dev, &tq, nullptr, &b.times)); }
    }
    VkSemaphoreCreateInfo si{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO }; for (auto& s : sem_acquire) VKC(vkCreateSemaphore(vk.dev, &si, nullptr, &s));
    // KZ_RING_VRAM=1: the ring (indices and constants the draws read, staging for textures, surfaces and mirror pages) in video memory through the BAR, not in system
    // memory, which the GPU reads over PCIe while it draws. KZ_VERTEX_VRAM=1: all of vertex memory the same way, and the vertex ring written there in place (no copy per batch).
    auto env_on = [](const char* n) { const char* e = getenv(n); return e && *e == '1'; };
    vmem_ring_base = MIRROR_SIZE; constexpr VkBufferUsageFlags ring_use = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    if (!env_on("KZ_RING_VRAM") || !buffer_create_bar(ring, RING_SIZE + UBO_SLACK, ring_use, "the index and constant ring (KZ_RING_VRAM)")) ring = buffer_create(RING_SIZE + UBO_SLACK, ring_use, true);
    constexpr VkBufferUsageFlags vmem_use = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VkDeviceSize vmem_size = MIRROR_SIZE + VRING_SIZE; if (vertex_keep) {
        if (vk.props.limits.maxStorageBufferRange >= vmem_size + VMEM_MAIN_SIZE) vmem_main_base = vmem_size, vmem_size += VMEM_MAIN_SIZE, kz_log("KZ_VERTEX_KEEP=%d: vertices in shared memory stay in video memory until they change%s", vertex_keep, vertex_keep > 1 ? ", and what a batch draws twice is sent once" : "");
        else kz_log("KZ_VERTEX_KEEP: storage buffers of this card are too small for it (%u bytes)", vk.props.limits.maxStorageBufferRange); }
    if (env_on("KZ_VERTEX_VRAM") && buffer_create_bar(vmem, vmem_size, vmem_use, "vertex memory, its ring written in place (KZ_VERTEX_VRAM)")) {
        vertex_direct = true; vstage = vmem; vstage.mem.map = vmem.mem.map + vmem_ring_base; vstage.size = VRING_SIZE; } // take() writes at map + offset: the ring part of vmem
    else { vstage = buffer_create(VRING_SIZE, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true); vmem = buffer_create(vmem_size, vmem_use, false); }
    indices_init(); skin_start(vmem.b, vmem_size);

    auto layout = [](std::vector<VkDescriptorSetLayoutBinding> b) { VkDescriptorSetLayoutCreateInfo ci{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO }; ci.bindingCount = (u32)b.size(); ci.pBindings = b.data(); VkDescriptorSetLayout l; VKC(vkCreateDescriptorSetLayout(vk.dev, &ci, nullptr, &l)); return l; };
    set_state = layout({ { B_VERTEX, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT }, { B_VS, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT }, { B_FS, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_FRAGMENT_BIT }, { B_RECORDS, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT } });
    std::vector<VkDescriptorSetLayoutBinding> t; for (u32 i = 0; i < 16; i++) t.push_back({ i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT }); set_tex = layout(t);
    set_capture = layout({ { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT } });
    VkDescriptorSetLayout sl[] = { set_state, set_tex, set_capture }; VkPushConstantRange pc{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, 64 }; VkPipelineLayoutCreateInfo pl{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO }; pl.setLayoutCount = 3; pl.pSetLayouts = sl; pl.pushConstantRangeCount = 1; pl.pPushConstantRanges = &pc; VKC(vkCreatePipelineLayout(vk.dev, &pl, nullptr, &pipe_layout));
    VkDescriptorPoolSize ps[] = { { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2 }, { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 2 } }; VkDescriptorPoolCreateInfo dp{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO }; dp.maxSets = 1; dp.poolSizeCount = 2; dp.pPoolSizes = ps; VkDescriptorPool pool; VKC(vkCreateDescriptorPool(vk.dev, &dp, nullptr, &pool));
    VkDescriptorSetAllocateInfo da{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO }; da.descriptorPool = pool; da.descriptorSetCount = 1; da.pSetLayouts = &set_state; VKC(vkAllocateDescriptorSets(vk.dev, &da, &state_set));
    const u32 places = vk.records ? 4 : 3; VkDescriptorBufferInfo bi[4] = { { vmem.b, 0, vmem_size }, { ring.b, 0, 16384 }, { ring.b, 0, 16384 }, { ring.b, 0, RING_SIZE + UBO_SLACK } }; VkWriteDescriptorSet w[4]; for (u32 i = 0; i < places; i++) { w[i] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }; w[i].dstSet = state_set; w[i].dstBinding = i; w[i].descriptorCount = 1; w[i].descriptorType = i == B_VS || i == B_FS ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w[i].pBufferInfo = &bi[i]; } vkUpdateDescriptorSets(vk.dev, places, w, 0, nullptr);
    quit = false; recorder = std::thread(recorder_main); batch_open();
}
void vk_shutdown() {
    batch_wait(cur->id); { std::lock_guard g(work_mutex); quit = true; } work_cv.notify_all(); recorder.join(); vkDeviceWaitIdle(vk.dev);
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
