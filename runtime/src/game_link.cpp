// The runtime's side of game_link.h: loads the game module the launcher built from the player's EBOOT, links it and builds
// kz_func_table. The test programs have the game code linked in and call this without a module.
#include "replace.h"
#include "runtime.h"
#include "kz/reservation.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

KzGameInfo kz_game;
#ifndef _WIN32
#include <dlfcn.h>
#include <link.h>
#include <sys/mman.h>
extern "C" void* kz_export_slots[] __attribute__((weak)); extern "C" const unsigned kz_export_slots_count __attribute__((weak)); // trampolines.S; the test programs have none
extern "C" __attribute__((weak)) const KzGameInfo* kz_game_link(const KzRuntimeLink* rt); static const KzGameInfo* (*link_from_module)(const KzRuntimeLink*);
#endif

#ifndef _WIN32
// The game's code is 60 MB, and whoever runs it jumps about in it: at the second level 90 % of the main thread's time in there is in 650 pages of 4 KB, 99 % in 1,700, and a Steam Deck's processor remembers where 512 are.
// So the code goes onto pages of 2 MB: a copy that takes the place of the file's pages. After the last function has been replaced (that writes into it), and before anybody runs it. KZ_LARGE_PAGES=0: as the file has it.
static void code_on_large_pages(const void* in) {
    if (const char* e = getenv("KZ_LARGE_PAGES"); e && *e == '0') return; struct Part { u64 in, from, to; } s{ (u64)in, 0, 0 };
    dl_iterate_phdr([](dl_phdr_info* i, size_t, void* p) { Part& s = *(Part*)p; for (int k = 0; k < i->dlpi_phnum; k++) { const auto& h = i->dlpi_phdr[k]; const u64 a = i->dlpi_addr + h.p_vaddr;
        if (h.p_type == PT_LOAD && (h.p_flags & PF_X) && s.in >= a && s.in < a + h.p_memsz) { s.from = a; s.to = a + h.p_memsz; return 1; } } return 0; }, &s);
    constexpr u64 L = 2u << 20; const u64 from = (s.from + L - 1) & ~(L - 1), to = s.to & ~(L - 1); if (!s.from || to <= from) return; const u64 n = to - from;
    u8* const room = (u8*)mmap(nullptr, n + L, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if (room == MAP_FAILED) return; u8* const at = (u8*)(((u64)room + L - 1) & ~(L - 1));
    madvise(at, n, MADV_HUGEPAGE); memcpy(at, (const void*)from, n);
    if (mprotect(at, n, PROT_READ | PROT_EXEC)) { munmap(room, n + L); kz_log("game code: the system allows no copy of it"); return; }
    if (mremap(at, n, n, MREMAP_MAYMOVE | MREMAP_FIXED, (void*)from) == MAP_FAILED) kz_fatal(nullptr, "the game's code cannot be moved to large pages (%s): KZ_LARGE_PAGES=0 does without", strerror(errno));
    if (at > room) munmap(room, at - room); if (at + n < room + n + L) munmap(at + n, room + n + L - (at + n)); kz_log("game code: %llu MB on large pages", (unsigned long long)(n >> 20));
}
#endif

const char* kz_game_attach(const wchar_t* module) {
#ifdef _WIN32
    if (module && !LoadLibraryExW(module, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH)) return "the game module cannot be loaded";
#else
    if (module) { // the functions of the module that the runtime calls go through trampolines (linux/game/exports.py)
        void* const so = dlopen(narrow(module).c_str(), RTLD_NOW | RTLD_LOCAL); if (!so) { kz_log("%s", dlerror()); return "the game module cannot be loaded"; }
        const auto count = (const unsigned*)dlsym(so, "kz_exports_count"); void* const* const fn = (void* const*)dlsym(so, "kz_exports"); link_from_module = (decltype(link_from_module))dlsym(so, "kz_game_link");
        if (!count || !fn || !link_from_module || !&kz_export_slots_count || *count != kz_export_slots_count) return "the game module was built for another version of K2XPC"; memcpy(kz_export_slots, fn, *count * sizeof(void*));
    }
#endif
    // kz_game_link comes from that module (delay-loaded by name: Windows takes the module already loaded)
    const KzRuntimeLink rt{ kGameLinkVersion, kz::res_table, reinterpret_cast<void (*)(void*)>(kz::res_wake), kz::res_yield };
#ifdef _WIN32
    const KzGameInfo* g = kz_game_link(&rt);
#else
    const KzGameInfo* g = link_from_module ? link_from_module(&rt) : kz_game_link ? kz_game_link(&rt) : nullptr;
#endif
    if (!g || g->version != kGameLinkVersion) return "the game module was built for another version of K2XPC";
    kz_game = *g;
    kz_func_table = (PPUFunc**)VirtualAlloc(nullptr, (kz_text_end - kz_text_begin) / 4 * sizeof(void*), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!kz_func_table) return "out of memory";
    for (u32 i = 0; i < kz_func_count; i++) kz_func_table[(kz_func_entries[i].addr - kz_text_begin) / 4] = kz_func_entries[i].fn;
    *kz_game.func_table = reinterpret_cast<PPUFuncLinked**>(kz_func_table); // the module's copy: the same table
    kz::native_code_start();
#ifndef _WIN32
    if (module) code_on_large_pages((const void*)kz_func_entries[0].fn);
#endif
    return nullptr;
}
