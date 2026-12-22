// Helpers for native library functions. HLE(name) defines one and registers it under its real name.
#pragma once
#include <filesystem>
#include "runtime.h"

#define A(n) (ctx.r[3 + (n)])
#define A32(n) ((u32)ctx.r[3 + (n)])
#define P(a) (g_mem + (u32)(a))
#define RET(v) do { ctx.r[3] = (u64)(s64)(s32)(v); return; } while (0)

void import_register(const char* name, ImportFn fn);
struct ImportReg { ImportReg(const char* n, ImportFn f) { import_register(n, f); } };
#define HLE(name) static void name(PPUContext& ctx, u8* base); static ImportReg reg_##name(#name, name); \
    static void name(PPUContext& ctx, [[maybe_unused]] u8* base)

void fs_set_dlc(int n, const std::filesystem::path& file);             // before fs_init: map pack n (1 to 9), decrypted
void fs_init(const char* eboot, const char* user_dir);
std::string fs_packs();                                               // the map packs the game gets (packs_id, game_build.h)
void fs_rename(PPUContext& ctx);
bool fs_cache_dir(const char* name);          // creates /dev_hdd1/<name>; true when it did not exist
