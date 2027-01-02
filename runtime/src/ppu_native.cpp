// Replacements for functions of the engine's own threads: docs/NATIVE.md, "Waiting".
#include "inflate_fast.h"
#include "replace.h"
#include "runtime.h"
#include "spu.h"
#include <kz/game_link.h>
#include <kz/ppu_context.h>
#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
u64 gcm_time_ns(); void nap(u64 us);
static PPUFunc* function_at(u32 addr) { for (u32 i = 0; i < kz_func_count; i++) if (kz_func_entries[i].addr == addr) return kz_func_entries[i].fn; return nullptr; }

// sub_003CA678(chain, queue): until the SPUs have taken all jobs of a chain, looking without a pause. On the console the processor had nothing better to do; here the jobs waited for need
// the core. As long as there is something to wait for, sleep in short steps; the function itself then finds nothing left to wait for.
static PPUFunc* chain_wait;
static u32 chain_taken(u8* base, u32 at) { u32 n = 0xffff; for (u32 i = 1; i < 8; i++) n = std::min<u32>(n, ld16(base + at + 2 * i)); return n; }
static u32 chain_given(u8* base, u32 chain, u32 queue) { // the last entry that has been put in
    const u32 o = ld32(base + chain); u32 n = ld16(base + (u32)(o + queue * 16 + 64)), at = ld32(base + (u32)(o + queue * 4 + 48)) + n * 8 + 2; while (ld16(base + at)) { n++; at += 8; } return n;
}
static void wait_chain(PPUContext& __restrict ctx, u8* base) {
    const u32 chain = (u32)ctx.r[3], queue = (u32)ctx.r[4], end = chain_given(base, chain, queue);
    for (u32 i = 0; chain_taken(base, ld32(base + chain) + queue * 16 + 64) < end; i++) { std::atomic_thread_fence(std::memory_order_seq_cst); if (i < 64) _mm_pause(); else nap(20); }
    chain_wait(ctx, base);
}

// sub_003C8E40(queue, packed, its size, to, size, counter, flag, bits; kind): one more piece for the task that unpacks (EDGE zlib). Every file of the game comes this way, in pieces of 64 KB, and the one who gives a piece waits
// for it, holding the lock that the next one needs: more SPUs would not help. So the piece is unpacked at once, on the thread that would only wait. It then finds the counter where it should be.
bool event_flag_from_task(u32 flag); void event_flag_set(u32 flag, u16 bits); // spurs_sync.cpp
static PPUFunc* unpack_later; static bool unpack_check;
static void unpack_now(PPUContext& __restrict ctx, u8* base) {
    const u32 from = (u32)ctx.r[4], packed = (u32)ctx.r[5], to = (u32)ctx.r[6], size = (u32)ctx.r[7], counter = (u32)ctx.r[8], flag = (u32)ctx.r[9], kind = ld32(base + (u32)(ctx.r[1] + 116)); static thread_local std::unique_ptr<kz::InflateFast> f;
    if (kind != 1 || !from || !to || !counter || (counter & 3) || !packed || packed > 0x10000 || !size || size > 0x10000 || from > 0xFFFE0000 || to > 0xFFFE0000 || (flag && !event_flag_from_task(flag))) { unpack_later(ctx, base); return; }
    if (!f) f = std::make_unique<kz::InflateFast>();
    if (unpack_check) { // KZ_NATIVE=check: both, and compared; what the console's program makes is what the game gets
        static std::atomic<u64> pieces, bytes, wrong, ns; std::vector<u8> mine(size); const u64 t = gcm_time_ns(); const bool ok = f->run(base + from, packed, mine.data(), size); ns += gcm_time_ns() - t; const u32 before = ld32(base + counter); unpack_later(ctx, base);
        while (ld32(base + counter) >= before) sleep_us(20); if (!ok || memcmp(mine.data(), base + to, size)) { wrong++; kz_log("native unpack: %u bytes to %u: %s", packed, size, ok ? "other bytes" : "given up"); }
        bytes += size; if (const u64 n = ++pieces; !(n & (n - 1)) && n >= 64) kz_log("native unpack: %llu pieces, %.1f MB, %llu wrong, %.0f MB/s", (unsigned long long)n, bytes / 1e6, (unsigned long long)wrong.load(), bytes * 1e3 / ns); return;
    }
    if (!f->run(base + from, packed, base + to, size)) { unpack_later(ctx, base); return; } // the recompiled one says what is wrong with it
    u32 v = *(u32*)(base + counter); while (!guest_cas32(counter, v, __builtin_bswap32(__builtin_bswap32(v) - 1))) {} if (flag && __builtin_bswap32(v) == 1) event_flag_set(flag, (u16)ctx.r[10]); ctx.r[3] = 0; // the last piece tells whoever waits
}

// sub_003F20A8(lua_State, old, new): a game object goes, so every script object (Lua 5.1 userdata: type 7, 8 bytes, a pointer and the word C0FFEE) that names it gets another pointer, mostly 0. The engine
// looks for them through all userdata there are, some 13,000 and 0.6 ms in a level, for each object that goes; a tick in which several go is a long frame. Here the pointers stand side by side in a table of their own, which is
// read in some microseconds. All userdata are made by sub_003FF290(L, size, env), a hundred and more in a tick, and noted there; that has to cost nearly nothing. The collector frees them without a word: a place that
// is used again is noted in the same line of the table, and what is found is looked at before it is changed.
// KZ_SCRIPT_REFS=0: as the engine does it; 2: both, and compared; 3 (for measuring): by turns of two seconds.
namespace refs {
enum : u32 { GLOBAL = 16, MAIN = 100, NEXT = 0, TYPE = 4, SIZE = 16, POINTER = 24, MARK = 28, COFFEE = 0xC0FFEE }; // lua_State: its global_State; that: the first thread, before all userdata
static PPUFunc *walk, *make; static int how; static std::mutex lock;
struct New { u32 at, global; std::thread::id by; }; static std::vector<New> fresh;
static std::vector<u32> pointer, place, global;                       // the table, a line for each place that has been a userdata: what it names, where it is, whose
static std::vector<u32> line(1 << 17); static u32 bits = 17;          // place -> its line + 1, 0: none (open addressing; at most half full)
static struct { u64 calls, found, missed, freed, walked, ns, engine_ns, made, note_ns; } n;

static bool names(u8* base, u32 at) { return ld8(base + at + TYPE) == 7 && ld32(base + at + SIZE) == 8 && ld32(base + at + MARK) == COFFEE; }
static u32& line_of(u32 at) { for (u32 h = at * 0x9E3779B1u >> (32 - bits);; h = (h + 1) & ((1u << bits) - 1)) if (u32& l = line[h]; !l || place[l - 1] == at) return l; }
static void note(u32 at, u32 g, u32 p) {
    u32& l = line_of(at); if (l) { pointer[l - 1] = p; global[l - 1] = g; return; } pointer.push_back(p); place.push_back(at); global.push_back(g); l = (u32)place.size();
    if (place.size() > line.size() / 2) { bits++; line.assign(1ull << bits, 0); for (u32 i = 0; i < place.size(); i++) line_of(place[i]) = i + 1; }
}
static void note_new(u8* base) { // whoever makes one puts the pointer in afterwards, so it is noted when the next is made or one is looked for
    size_t left = 0; const auto me = std::this_thread::get_id();
    for (const New& f : fresh) if (names(base, f.at)) note(f.at, f.global, ld32(base + f.at + POINTER)); else if (f.by != me) fresh[left++] = f; // (another thread is about to; of our own: another kind of userdata)
    fresh.resize(left);
}
static void made(PPUContext& __restrict ctx, u8* base) {
    const u32 g = ld32(base + (u32)(ctx.r[3] + GLOBAL)); const bool ours = (u32)ctx.r[4] == 8; make(ctx, base); if (!ours) return;
    const u64 t0 = how == 2 ? gcm_time_ns() : 0; std::lock_guard k(lock); note_new(base); fresh.push_back({ (u32)ctx.r[3], g, std::this_thread::get_id() }); n.made++; if (how == 2) n.note_ns += gcm_time_ns() - t0;
}
static void gone(PPUContext& __restrict ctx, u8* base) {
    const u64 t0 = gcm_time_ns(); const u32 g = ld32(base + (u32)(ctx.r[3] + GLOBAL)), old = (u32)ctx.r[4], now = (u32)ctx.r[5]; static std::vector<u32> hit;
    std::unique_lock k(lock); note_new(base); hit.clear(); const u32 lines = (u32)pointer.size(); u32* const p = pointer.data();
    for (u32 from = 0; from < lines; from += 64) { // 64 at a time: the compiler compares eight or sixteen at once
        const u32 to = std::min(from + 64, lines); u32 any = 0; for (u32 i = from; i < to; i++) any |= p[i] == old; if (!any) continue;
        for (u32 i = from; i < to; i++) if (p[i] == old && global[i] == g) { if (names(base, place[i]) && ld32(base + place[i] + POINTER) == old) { hit.push_back(place[i]); p[i] = now; } else p[i] = 0; }
    }
    n.calls++; n.found += hit.size();
    if (how == 2) { // what the engine is about to change
        n.ns += gcm_time_ns() - t0; const u64 t1 = gcm_time_ns(); std::vector<u32> all; for (u32 at = ld32(base + g + MAIN); at; at = ld32(base + at + NEXT)) { n.walked++; if (names(base, at) && ld32(base + at + POINTER) == old) all.push_back(at); } n.engine_ns += gcm_time_ns() - t1;
        for (u32 at : all) if (std::find(hit.begin(), hit.end(), at) == hit.end()) { n.missed++; kz_log("script refs: %X names %X and is not in the table", at, old); }
        for (u32 at : hit) if (std::find(all.begin(), all.end(), at) == all.end()) n.freed++;
        if (!(n.calls & (n.calls - 1)) || n.calls % 256 == 0) kz_log("script refs: %llu objects gone, %llu named by scripts, %llu missed, %llu freed ones among them; the engine: %.0f userdata and %.1f us each, the table: %u lines and %.2f us; %llu made, %.3f us each", (unsigned long long)n.calls,
            (unsigned long long)n.found, (unsigned long long)n.missed, (unsigned long long)n.freed, double(n.walked) / n.calls, n.engine_ns / 1e3 / n.calls, lines, n.ns / 1e3 / n.calls, (unsigned long long)n.made, n.note_ns / 1e3 / std::max<u64>(n.made, 1));
    }
    if (how == 3 && t0 / 2000000000 % 2 == 0) { walk(ctx, base); return; } // (finds the same ones)
    for (u32 at : hit) st32(base + at + POINTER, now); ctx.r[3] = hit.size();
}
static void start() {
    const char* e = getenv("KZ_SCRIPT_REFS"); how = e ? atoi(e) : 1; if (!how) return; PPUFunc *a = function_at(0x3FF290), *b = function_at(0x3F20A8); if (!a || !b) return;
    if ((make = (PPUFunc*)kz::replace_function((void*)a, (void*)&made))) walk = (PPUFunc*)kz::replace_function((void*)b, (void*)&gone); kz_log("native code: %s", walk ? "script objects are found by what they name" : "script objects are looked for as before");
}
}

// KZ_LOAD_LOG=1: what sub_256EE0(game) is asked for, once per update: a part of the level, 1: to be loaded while the game goes on, 0: to be switched to. Also every pause of more than 45 ms between two updates.
static PPUFunc* part_due;
static void part_logged(PPUContext& __restrict ctx, u8* base) {
    static u64 last = 0; const u64 now = gcm_time_ns(); if (last && now - last > 45000000) kz_log("update: %.0f ms after the last", (now - last) / 1e6); last = now;
    const u32 game = (u32)ctx.r[3]; if (ld8(base + game + 472)) { const u32 name = ld32(base + game + 476), m = ld32(base + game + 416); kz_log("part: %.40s, mode %u, active %X, coming %X, busy %u", name ? (const char*)base + name + 16 : "?", ld32(base + game + 480), ld32(base + m + 132), ld32(base + m + 136), ld8(base + m + 72)); }
    part_due(ctx, base);
}

// ---- messages that outlive the part of the level they come from (v1.29; docs/STATUS.md 28 December 2026)
// Entities and scripts send each other messages through a queue (sub_0055DA28 and others fill it, sub_00253FB8 hands them out and drops them in a later
// update). A message holds six texts: its name, and the name and the class of sender and receiver. They are counted references, and the ones of an entity
// or a sequence of the level lie in the memory of the level's part. When a part goes, the engine takes the sender out of the messages that still wait, but
// not the texts, and the memory is given back whatever is counted there. Dropping such a message then counts down in memory that is free.
// On the console that memory still lay idle: the loading thread looks for work every 100 ms, and the message is gone after two updates. Here loading
// starts at once. On The Cruiser, the scene on the bridge (sequence "TC_MWTE") sends "TC_MWTE_Done" in every update once it is over; when the player left
// for the lift, the last one was dropped 62 ms after Section_Bridge went, and the memory was in use again after 47: the count of the sequence's name was
// then in a curve pointer of a new ParticleEmitter, 0 became FFFFFFFF, and the game stopped each time (issue 156).
// Here a message gets texts of its own instead of those in the memory of the level. KZ_MESSAGE_TEXTS=0: as the engine has it.
namespace messages {
static PPUFunc *fill, *text_new, *text_set, *text_drop;
static void filled(PPUContext& __restrict ctx, u8* base) { // (message, name, sender, receiver, extra text)
    const u32 message = (u32)ctx.r[3]; fill(ctx, base);
    for (u32 field : { 8u, 16u, 20u, 28u, 32u, 36u }) {
        const u32 text = ld32(base + message + field); if (text < 0x30000000 || text >= 0x40000000) continue; // the image and the main heap stay
        PPUContext c = ctx; const u32 sp = (u32)ctx.r[1] - 144, own = sp + 112; st64(base + sp, ctx.r[1]); c.r[1] = sp;
        c.r[3] = own; c.r[4] = text + 16; text_new(c, base);
        c.r[1] = sp; c.r[3] = message + field; c.r[4] = own; text_set(c, base);
        c.r[1] = sp; c.r[3] = own; text_drop(c, base);
    }
}
static void start() {
    if (const char* e = getenv("KZ_MESSAGE_TEXTS"); e && *e == '0') return;
    PPUFunc* f = function_at(0x55C960); text_new = function_at(0x18708); text_set = function_at(0x15AF8); text_drop = function_at(0x10BC8);
    if (f && text_new && text_set && text_drop) fill = (PPUFunc*)kz::replace_function((void*)f, (void*)&filled);
    kz_log("messages: %s", fill ? "each has texts of its own" : "texts are shared with the level, as the engine has it");
}
}

void entity_links_start(); void sound_turns_start(); void minds_start(); void sound_rays_start(); // entity_links.cpp, sound_turns.cpp, minds.cpp, tick.cpp
void ppu_native_start() {
    entity_links_start(); sound_turns_start(); minds_start(); sound_rays_start();
    messages::start();
    refs::start();
    if (getenv("KZ_LOAD_LOG")) if (PPUFunc* f = function_at(0x256EE0)) part_due = (PPUFunc*)kz::replace_function((void*)f, (void*)&part_logged);
    const char* how = getenv("KZ_NATIVE"); unpack_check = how && strstr(how, "check"); if (!how || unpack_check || strstr(how, "unpack")) if (PPUFunc* f = function_at(0x3C8E40)) unpack_later = (PPUFunc*)kz::replace_function((void*)f, (void*)&unpack_now);
    kz_log("native code: %s", unpack_later ? "files are unpacked where they are read" : "files are unpacked by the SPU task");
#ifndef _WIN32                                          // Windows does not sleep for so short a time
    const char* e = getenv("KZ_NATIVE"); if (e && *e == '0') return;
    if (PPUFunc* f = function_at(0x3CA678)) chain_wait = (PPUFunc*)kz::replace_function((void*)f, (void*)&wait_chain);
    kz_log("native code: %s", chain_wait ? "waits for job chains sleep" : "the wait for job chains is as it was");
#endif
}
