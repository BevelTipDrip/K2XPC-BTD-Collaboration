// Part of the game module, built with the generated code (by the launcher on the player's PC, or by CMake here): the module's
// side of game_link.h. No C library: nothing here may need one.
#include "kz/ppu_context.h"
#include "kz/spu_context.h"
#include "kz/reservation.h"
#include "kz/game_link.h"

PPUFunc** kz_game_table;
static KzGameInfo info;

extern "C" const KzGameInfo* kz_game_link(const KzRuntimeLink* rt) {
    if (!rt || rt->version != kGameLinkVersion) return nullptr;
    kz::res_table = static_cast<kz::ResWord*>(rt->res_table);
    kz::res_wake = reinterpret_cast<void (*)(kz::ResWord&)>(rt->res_wake);
    kz::res_yield = rt->res_yield;
    info.version = kGameLinkVersion;
    info.func_entries = kz_func_entries; info.func_count = kz_func_count;
    info.imports = kz_imports; info.import_count = kz_import_count;
    info.text_begin = kz_text_begin; info.text_end = kz_text_end;
    info.func_table = reinterpret_cast<PPUFuncLinked***>(&kz_game_table);
    info.spu_programs = kz::kSpuPrograms; info.spu_program_count = kz::kSpuProgramCount;
    return &info;
}
