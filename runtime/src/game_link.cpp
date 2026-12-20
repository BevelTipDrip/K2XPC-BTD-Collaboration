// The runtime's side of game_link.h: loads the game module the launcher built from the player's EBOOT, links it and builds
// kz_func_table. The test programs have the game code linked in and call this without a module.
#include "runtime.h"
#include "kz/reservation.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

KzGameInfo kz_game;

const char* kz_game_attach(const wchar_t* module) {
    if (module && !LoadLibraryExW(module, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH)) return "the game module cannot be loaded";
    // kz_game_link comes from that module (delay-loaded by name: Windows takes the module already loaded)
    const KzRuntimeLink rt{ kGameLinkVersion, kz::res_table, reinterpret_cast<void (*)(void*)>(kz::res_wake), kz::res_yield };
    const KzGameInfo* g = kz_game_link(&rt);
    if (!g || g->version != kGameLinkVersion) return "the game module was built for another version of K2XPC";
    kz_game = *g;
    kz_func_table = (PPUFunc**)VirtualAlloc(nullptr, (kz_text_end - kz_text_begin) / 4 * sizeof(void*), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!kz_func_table) return "out of memory";
    for (u32 i = 0; i < kz_func_count; i++) kz_func_table[(kz_func_entries[i].addr - kz_text_begin) / 4] = kz_func_entries[i].fn;
    *kz_game.func_table = reinterpret_cast<PPUFuncLinked**>(kz_func_table); // the module's copy: the same table
    return nullptr;
}
