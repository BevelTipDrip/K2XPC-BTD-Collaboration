// The particles' manager: wws03 (Gfx.Particles.ManagerJob, once an update, or twice at once: KZ_PARTICLE_FEEDERS) as a whole, natively. KZ_FEEDER_NATIVE=1 (native.h; kb, feeder-native).
//
// It goes through the list of particle systems, some 350, and decides for each whether this update moves it on. For the 150 that it does it lays out where the update is to leave them, and puts a job for each of their parts (wws02) and one
// for the light on it (wws05) on the lists of the job manager. The program fetches 4 MB for that, of which it looks at a few words here and there; every frame waits for it.
//   parameters 288 bytes: +0 the engine's manager, +4 the place record, +C the count of what still runs, +10 what all updates share, +14 the vertices' memory, +20 the eye, +30 the systems, +34 how many, +38 the time since the last update,
//              +3C the frame, +40 the random numbers, +50 a light job without what is the system's own (+B0 its list, +B4 which one that is, +C8 how many are under way), +100 the rays' program (wws04) and its size, +110 the updates' and its size,
//              +118 their list, +11C which one
//   record     32 bytes: +0 where the update before begins, +8 this one, +C the next free place in it
//   system     560 bytes: +50 where it is, +60 its object in the scene (+74 marks, +78 the frame it was last moved on in), +7C the frame it was last drawn in, +C0 it is to be left out once, +C4 the frame, +C8 how many emitters were at work,
//              +D0 and +E0 the time before and now, +F0 the first of its parts, +F4 how many particles, +F8 and +104 two lists of places for new ones (how many, where), +110 the one that is filled now, +120 it is on, +121 it ends,
//              +122 tell the engine, +124 it is drawn, +128 the emitters at work, +130 its effect, +134 and +138 what each part is drawn with (8 bytes), +200 1: nobody works out its light just now, +204 and +210 its box, +220 vertices' jobs under way,
//              +224 and +228 its children
//   effect     3408 bytes, only read: +7C, +88, +9F8, +A40 what its particles are, +9E0 and +CD0 it is drawn, +A38 its random number, +C9C and +CA0 the effects of the other parts, +CA8 new ones come at given places, +CAC and +CB0 its emitters,
//              +D38, +D3C, +D40 from how far on it rests
//   part       384 bytes, the state of one effect of a system: see particle_update.cpp. +1C the next one, +158 1: it is done. After it come its emitters' states, its particles, its rays and their answers
// What the update leaves goes one after the other into this update's half of a buffer of 4 MB. The engine is told what to do afterwards by requests of 96 bytes (+160 of its manager, +30160 how many): +0 which, +10 of whom.
//
// With KZ_PARTICLE_GROUPS up to sixteen parts go into one job, and the light on their systems with them: no jobs for wws05 (particle_groups.h).
//
// The order in which others see it all is the program's; so are the numbers. Not done here: the numbers for transfers that it takes from the job manager and gives back, some 1,200 a run, as nothing is transferred; and
// stores that change nothing. Every kind of run is done here, none is left to the program.
#include "particle_groups.h"
#include "kz/spu_ops.h"
#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstring>
using namespace kz;

namespace {
using F = __m128; using I = __m128i;
u32 word(const u8* p) { return ld32((u8*)p); }
float num(const u8* p) { return std::bit_cast<float>(word(p)); }
const u8* in(u32 ea) { return g_mem + ea; }
const I SWAP = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
F quad(const u8* p) { return _mm_castsi128_ps(_mm_shuffle_epi8(_mm_loadu_si128((const I*)p), SWAP)); }
void put(u8* p, F v) { _mm_storeu_si128((I*)p, _mm_shuffle_epi8(spu::pz(_mm_castps_si128(v)), SWAP)); }
void put(u8* p, float v) { st32(p, std::bit_cast<u32>(v)); }
float fma(float a, float b, float c) { return __builtin_fmaf(a, b, c); }
constexpr float TINY = 0x1p-126f;
float length(F v) { // as the program does it: an estimate and one step
    const F s = _mm_mul_ps(v, v); const float d = _mm_cvtss_f32(s) + _mm_cvtss_f32(_mm_permute_ps(s, 0x55)) + _mm_cvtss_f32(_mm_permute_ps(s, 0xAA)); if (!(d > TINY)) return 0; const float r = 1.f / std::sqrt(d); return fma(__builtin_fmaf(-d, r * r, 1.f), r * .5f, r) * d;
}
I next(I s) { return _mm_add_epi32(_mm_mullo_epi32(s, _mm_set1_epi32(0x19660D)), _mm_set1_epi32(0x3C6EF35F)); } // four random numbers at a time
float both_ways(I s) { return (std::bit_cast<float>((u32)_mm_cvtsi128_si32(s) >> 9 | 0x3F800000) - 1.f) * 2.f - 1.f; } // the first of them, -1 to 1
void soon(const u8* p, std::initializer_list<u32> at) { for (const u32 a : at) _mm_prefetch((const char*)p + a, _MM_HINT_T0); }

void fetch_to(u32 ea, u32 size) { for (u32 i = 0; i < size; i += 64) __asm__ volatile("prefetchw %0" : : "m"(g_mem[ea + i])); } // to be written soon: the line comes for this processor alone
constexpr std::initializer_list<u32> ASKED = { 0x40, 0x80, 0x9C0, 0xA00, 0xA40, 0xC80, 0xCC0, 0xD00, 0xD40 }; // of an effect
constexpr u32 PART = 384, SMALL = 128, BIG = 352, HALF = 0x200000, LAST = 0xFFFFF00, PARTS = 64; // PARTS: the program has room for so many of a system
struct Feeder {
    native::Job& j; SpuThread& t; const bool keeps; alignas(16) u8 par[288]; u32 manager, base, place, frame, jobs = 0; I seed; F eye;
    struct List { u32 ea, which, free; bool alone; } updates, lights; // free: all places before it are taken, and stay so. alone: only managers put jobs there; else the list's own number is nearer
    struct { u32 kind, of, child; } asked[128]; u32 asks = 0;
    alignas(32) u8 system[560], part[3][PART]; const u8* effect; const u8* spots; u32 spot_count = 0, was[PARTS], is[PARTS];
    Feeder(native::Job& j) : j(j), t(j.t), keeps(j.t.before == before::WRITES) {}

    // ---- memory that others change as well. Each is looked at as often as the program does (job tapes: what the others wrote comes with the look)
    static void see(u32 ea, u32 size) { if (line_others) [[unlikely]] line_others(ea, size); }
    static u32 now(u32 ea) { return _byteswap_ulong(std::atomic_ref<u32>(*(u32*)(g_mem + ea)).load(std::memory_order_acquire)); }
    static u32 look(u32 ea) { see(ea & ~127u, 128); return now(ea); }
    void look_again(u32 ea) { j.c.mfc = { 0x80, 0, ea & ~127u, 128, 0 }; spu_mfc_command(j.c, 0xD0); } // as the program looks at a line: who does it often is put to sleep until it changes
    void wait(u32 ea, bool set) { for (u32 v = look(ea); (v != 0) != set; v = now(ea)) look_again(ea); }
    template <class Fn> static bool locked(u32 ea, Fn f) { auto& w = res_word(ea); const u32 v = res_lock(w); const bool changed = f(g_mem + ea); res_unlock(w, v, changed); return changed; } // no conditional store to its line meanwhile
    void keep(u32 ea, u32 size) { if (keeps) before::keep(ea, size); }
    void set(u32 ea, u32 to) { if (look(ea) != to) locked(ea, [&](u8* p) { keep(ea, 4); st32(p, to); return true; }); }
    u32 count(u32 ea, u32 by) { see(ea & ~127u, 128); u32 old; locked(ea, [&](u8* p) { keep(ea, 4); old = word(p); std::atomic_ref<u32>(*(u32*)p).store(_byteswap_ulong(old + by)); return true; }); return old; }
    void enter(u32 ea) { see(ea & ~127u, 128); while (!locked(ea, [&](u8* p) { const u32 n = word(p); if (!n) return false; keep(ea, 4); st32(p, n - 1); return true; })) look_again(ea); }

    // ---- the vertices' memory, as in particle_update.cpp: the jobs' lists of commands go there
    u32 free_block(u32 heap) {
        const u8* h = in(heap); const u32 sem = word(h + 0x24); see(sem & ~127u, 128); locked(sem, [&](u8* p) { if (!word(p)) return false; keep(sem, 4); st32(p, word(p) - 1); return true; });
        const u32 n = word(h), marks = word(h + 8), label = word(h + 0x18), mine = (word(h + 0x1C) & 0xF0000000) | LAST;
        for (u32 looks = 0;; looks++) {
            if (t.guard) t.guard(label, 4); if (looks) _mm_pause(); if (looks > 200) res_yield(); see(label, 4); const u32 reached = now(label);
            for (u32 i = 0; i < n; i++) {
                const u32 ea = marks + i * 4; if (i % 32 == 0) see(ea, 128); const u32 v = now(ea), a = v >> 28, b = reached >> 28, c = (a > b ? 16 : 0) + b; if (a == c ? v > reached : (int)(c - 10) > (int)a) continue;
                see(ea & ~127u, 128); if (locked(ea, [&](u8* p) { if (word(p) != v) return false; keep(ea, 4); st32(p, mine); return true; })) return word(h + 12) + i * word(h + 4);
            }
        }
    }
    void mark(const u8* h, const u8* w) { if (const u32 at = word(w)) set(word(h + 8) + (at - word(h + 12)) / word(h + 4) * 4, (word(h + 0x1C) & 0xF0000000) | word(w + 8)); } // a block in work is in use
    u32 take(u32 heap, u32 size, u8* blocks) { // blocks: the head as it is then
        enter(heap + 0x50); see(heap, 0x50); u8* const h = j.out(heap, 0x50); const u32 block = word(h + 4), a = word(h + 0x48), until = a > LAST ? a : std::min(word(h + 0x4C), LAST); u32 at = 0;
        for (u32 k = 0; k < 2 && !at; k++) { u8* w = h + 0x30 + k * 12; const u32 from = word(w), to = word(w + 4) + 127 & ~127u; if (to + size > (from ? from + block : 0)) continue; st32(w + 8, std::max(word(w + 8), until)); st32(w + 4, to + size); at = to; }
        if (!at) {
            auto used = [&](const u8* w) { return word(w) ? word(w + 4) - word(w) : 0xFFFFFF00u; }; u8* w = h + (used(h + 0x3C) > used(h + 0x30) ? 0x3C : 0x30); mark(h, w);
            const u32 from = free_block(heap); at = from + 127 & ~127u; st32(w, from); st32(w + 4, at + size); st32(w + 8, until);
        }
        memcpy(blocks, h, 0x50); j.wrote(heap, 0x50); count(heap + 0x50, 1); return at;
    }

    // ---- jobs
    void add(List& l, u32 job, u32 size) { // into the first free place of a list of the job manager; every 16 places it is told how far the list goes
        see(l.ea, 128); u8* const h = g_mem + l.ea; const u32 from = l.alone ? l.free : ld16(h + 0x70), list = word(h + 0x3C); u32 i = from; const u64 entry = _byteswap_uint64((u64)((size & 0xFFF) << 16 | 1) << 32 | job);
        for (bool done = false; !done;) { const u32 ea = list + i * 8; if (t.guard) t.guard(ea, 8); see(ea & ~127u, 128); locked(ea, [&](u8* p) { for (u32 k = 16 - (i & 15); k; k--, p += 8, i++) if (!word(p) && !word(p + 4)) { std::atomic_ref<u64>(*(u64*)p).store(entry); return done = true; } return false; }); }
        l.free = ++i; if ((i ^ from) & ~15u) { see(l.ea, 128); locked(l.ea + 0x70, [&](u8* p) { if (i <= ld16(p)) return false; st16(p, (u16)i); return true; }); } ready(l.which, 8);
    }
    void ready(u32 which, u8 n) { // SPURS wakes a worker for that list when its number goes up. Who sets it back to 0 looks at the list once more afterwards: if it stands at n after the job was put there, the job is seen
        const u32 ea = j.ls32(0x1C4) & ~127u; which &= 15; see(ea, 128); if (std::atomic_ref<u8>(g_mem[ea + which]).load() == n) return; alignas(32) u8 line[128];
        if (locked(ea, [&](u8* l) { memcpy(t.res_data, l, 128); std::atomic_ref<u8>(l[which]).store(n); memcpy(line, l, 128); return true; }) && ea == t.watch_line && t.line_stored) { t.res_ea = 0; t.wrote = line; t.line_stored(t, ea); t.wrote = nullptr; }
    }
    void light(u32 sys, u32 job) { // the light at the system
        enter(sys + 0x200); u8* w = j.out(job, 176); memcpy(w, par + 0x50, 0x7C); st32(w + 0x7C, 0); memcpy(w + 0x80, system + 0x50, 16); memset(w + 0x90, 0, 32); st32(w + 0x90, sys + 0x170 | 1); st32(w + 0xA0, word(par + 0xF0)); st32(w + 0xA4, sys + 0x200);
        j.unread(job + 0x7C, 4); j.unread(job + 0x94, 12); j.unread(job + 0xA8, 8); count(word(par + 0xC8), 1); add(lights, job, 176);
    }
    void update(u32 before, u32 after, u32 job) {
        wait(before + 0x158, true); words(j.out(job, 48), before, after, 0); j.unread(job + 0x2C, 4); add(updates, job, 48);
    }
    void words(u8* w, u32 before, u32 after, u32 more) const { // the commands for the job manager and the four arguments. more: 0, or where the rest of a group is
        const u32 size = word(par + 0x114), q[12] = { 0x200, 0x10000100 | (u32)((int)(size + 0x3FF) / 1024 & 0xFF) << 16, (size >> 4 & 0x3FFF) << 18 | 0xA400, word(par + 0x110) & ~15u, 0x600, 1, 0xA00, 0, before, after, word(par + 0x10), more }; for (u32 k = 0; k < 12; k++) st32(w + k * 4, q[k]);
    }

    // ---- several systems in one job: particle_groups.h
    struct { u32 ea = 0, n = 0, particles = 0; alignas(16) u8 blocks[0x50]; } group;
    void collect(u32 sys, u32 n) {
        for (u32 k = 0; k < n; k++) {
            if (!look(was[k] + 0x158)) { close(); wait(was[k] + 0x158, true); } // the answers to its rays of the last update are still to come: nobody else waits for that
            if (!group.ea) { group.ea = take(word(par + 0x14), particle_groups::SIZE, group.blocks); fetch_to(group.ea, particle_groups::SIZE); group.n = group.particles = 0; count(word(par + 0xC8), 1); } // (counted as one that needs the points for the light)
            if (!k) enter(sys + 0x200); u8* e = j.out(group.ea + particle_groups::ENTRIES + group.n * particle_groups::ENTRY, particle_groups::ENTRY); st32(e, was[k]); st32(e + 4, is[k]); st32(e + 8, k ? 0 : sys); st32(e + 12, 0); memcpy(e + 16, system + 0x50, 16);
            group.particles += word(in(is[k]) + 0x98); if (++group.n == particle_groups::MOST || group.particles >= particle_groups::PARTICLES) close();
        }
    }
    void close() { // it goes on the list
        if (!group.ea) return; const u32 job = group.ea; group.ea = 0; u8* w = j.out(job, particle_groups::ENTRIES); const u8* first = w + particle_groups::ENTRIES; words(w, word(first), word(first + 4), job);
        st32(w + 0x30, particle_groups::MAGIC); st32(w + 0x34, group.n); st32(w + 0x38, updates.ea); st32(w + 0x3C, updates.which); u8* l = w + particle_groups::LIGHT; memset(l, 0, particle_groups::LIGHT_JOB); memcpy(l, par + 0x50, 0x7C); st32(l + 0xA0, word(par + 0xF0)); st32(w + 0xF0, lights.ea); st32(w + 0xF4, lights.which); memset(w + 0xF8, 0, 8);
        add(updates, job, 48); mark(group.blocks, group.blocks + 0x30); mark(group.blocks, group.blocks + 0x3C);
    }

    // ---- requests
    static u8* request(native::Job& j, u32 ea, u32 kind, u32 of, u32 child) { u8* w = j.out(ea, 96); memset(w, 0, 96); st32(w, kind); st32(w + 16, of); st32(w + 20, child); j.unread(ea + 4, 12); j.unread(ea + (kind == 7 ? 24 : 20), kind == 7 ? 72 : 76); return w; }
    void ask(u32 kind, u32 of, u32 child = 0) { asked[asks++] = { kind, of, child }; if (asks == 128) ask_all(); }
    void ask_all() { if (!asks) return; u32 ea = manager + 0x160 + count(manager + 0x30160, asks) * 96; for (u32 i = 0; i < asks; i++, ea += 96) request(j, ea, asked[i].kind, asked[i].of, asked[i].child); asks = 0; }
    void give_back(u32 first) { // a system that is left out from now on: what belongs to its particles in the scene
        for (u32 ea = first; ea; ea = word(in(ea) + 0x1C)) {
            wait(ea + 0x158, true); const u8* s = in(ea), *p = in(word(s + 0xA4)); const int n = (int)(word(s + 0x98) - word(s + 0x9C)); if (word(s + 0x90) != 1) continue;
            for (int i = 0; i < n; i++, p += BIG) for (const auto [kind, at] : { std::pair{ 2u, 0xC4u }, { 3u, 0xC8u }, { 6u, 0xD0u } }) if (const u32 what = word(p + at)) request(j, manager + 0x160 + count(manager + 0x30160, 1) * 96, kind, what, 0);
        }
    }

    // ---- a system
    u32 moves() const { // 0 no, 1 it only stays, 2 yes
        const u8 *s = system, *e = effect; if (!s[0x120]) return 0; const bool given = (int)word(s + (word(s + 0x110) ? 0xF8 : 0x104)) > 0; if (e[0xCA8] && !given && !word(s + 0xF4)) return 0;
        if (given || !(num(s + 0x210) > num(s + 0x204) && num(s + 0x214) > num(s + 0x208) && num(s + 0x218) > num(s + 0x20C))) return 2; // (its box is not known yet)
        const float away = length(_mm_sub_ps(eye, quad(s + 0x50))); const bool unseen = frame - 1 > word(s + 0x7C); if ((unseen && away > num(e + 0xD40)) || away > num(e + 0xD3C)) return 0; return unseen && word(e + 0xD38) ? 1 : 2;
    }
    u32 born(const u8* e) const { // at the given places
        u32 n = 0; const u8* list = in(word(e + 0xCB0)); if (spot_count) for (u32 i = 0, m = word(e + 0xCAC); i < m; i++) { const u8* r = in(word(list + i * 4)); const float some = (float)(int)word(r + 0xFD8), by = (float)(int)word(r + 0xFDC); for (u32 k = 0; k < spot_count; k++) n += (u32)std::max((int)fma(by, num(spots + k * 48 + 0x20), some), 0); } return n;
    }
    void leftovers(u32 emitter) { j.unread(emitter + 0x14, 12); j.unread(emitter + 0x41, 3); j.unread(emitter + 0x4C, 4); }
    void emitters(const u8* e, u32 ea, u32 n) { // the first state of each
        const u8* list = in(word(e + 0xCB0));
        for (u32 i = 0; i < n; i++, ea += 80) {
            const u8* r = in(word(list + i * 4)); u8* w = j.out(ea, 80); memset(w, 0, 80); seed = next(next(seed)); const float from = fma(both_ways(seed), num(r + 0x4C), num(r + 0x48)), by = num(r + 0x7C); float until = 0; bool none = false;
            if (num(r + 0x78) + std::fabs(by) != 0) { seed = next(next(seed)); until = fma(both_ways(seed), by, num(r + 0x78)); none = !(until > 0); }
            st32(w, none ? 3 : 2); put(w + 4, none ? 0.f : from); put(w + 8, none ? 0.f : until); put(w + 0x3C, 1.f); st32(w + 0x44, ~0u); st32(w + 0x48, 0xEE985707); leftovers(ea);
        }
    }
    void done(u32 k, u32 ea, u32 next) { u8* s = part[k % 3]; st32(s + 0x1C, next); memcpy(g_mem + ea, s, PART); for (const auto [at, n] : { std::pair{ 0x24u, 12u }, { 0x75u, 3u }, { 0x88u, 8u }, { 0xA8u, 8u }, { 0xE0u, 0x70u }, { 0x168u, 8u }, { 0x174u, 12u } }) j.unread(ea + at, n); if (!word(s + 0x150)) j.unread(ea + 0xB0, 0x30); }
    void stay(u32 before, u32 after) { // its emitters and its particles as they are
        wait(before + 0x158, true); const u8 *b = in(before), *a = in(after); const auto copy = [&](u32 from, u32 to, u32 size) { if ((int)size > 0) memcpy(j.out(to, size), in(from), size); }; copy(word(b + 0x84), word(a + 0x84), word(b + 0x80) * 80); if (const u32 n = word(b + 0x98) - word(b + 0x9C)) copy(word(b + 0xA4), word(a + 0xA4), n * word(a + 0x94)); for (u32 k = 0; native::Job::leftovers && k < word(b + 0x80); k++) leftovers(word(a + 0x84) + k * 80);
    }
    void work(u32 sys, u32 n) { // the jobs that move it on
        jobs += n; if (particle_groups::how & 1) return collect(sys, n); alignas(16) u8 blocks[0x50]; const u32 job = take(word(par + 0x14), n * 128 + 256, blocks); fetch_to(job, 176); for (u32 k = 0; k < n; k++) fetch_to(job + 256 + k * 128, 48); light(sys, job); for (u32 k = 0; k < n; k++) update(was[k], is[k], job + 256 + k * 128); mark(blocks, blocks + 0x30); mark(blocks, blocks + 0x3C);
    }
    u32 parts(u32 sys, u32 first, u32 mode, u32& alive) { // where its parts will be after this update. Returns the first, 0: no room. first: where they are now, 0: it begins
        u32 ea = word(system + 0x130), old = first, i = 0; const u8* const list = in(word(effect + 0xCA0)); const int more = (int)word(effect + 0xC9C); const u8* drawn = in(word(system + 0x138)); u32 pairs = word(system + 0x134);
        for (; ea; i++) {
            if (i == PARTS) spu_die(t, "wws03: system %08X has more than %u parts", sys, PARTS);
            const u8 *e = in(ea), *b = first ? in(old) : nullptr; const u32 following = (int)i < more ? word(list + i * 4) : 0; if (following) soon(in(following), ASKED); if (b) soon(in(word(b + 0x1C)), { 0, 0x40, 0x80 });
            const u8* pair = nullptr; if (e[0x9E0] && word(e + 0xCD0)) { static const u8 none[8] = {}; pair = pairs ? drawn : none; if (pairs) { pairs--; drawn += 8; } }
            u32 fresh = 0, left = 0; if (b) { left = word(b + 0x98) - word(b + 0x9C); if (mode == 2) { fresh = e[0xCA8] ? born(e) : word(b + 0x70); left += fresh; } } alive += left;
            const bool big = word(e + 0x9F8) || (int)word(e + 0x88) > 0 || (int)word(e + 0x7C) > 0 || word(e + 0xA40) & 0x40; const u32 n = word(e + 0xCAC), one = big ? BIG : SMALL, rays = word(e + 0xA40) & 0x40 ? left : 0;
            const u32 size = (one * left + 15 & ~15u) + n * 80 + (rays ? rays * 144 + 16 : 0) + PART, at = place, end = at + (size + 15 & ~15u); if ((int)end > (int)(base + HALF)) return 0; place = end; if (!at) return 0; fetch_to(end, PART);
            u8* s = part[i % 3]; const u32 states = at + PART, particles = states + n * 80, told = particles + one * left, answers = told + 16 + rays * 64;
            const auto w = [&](u32 o, u32 v) { st32(s + o, v); }; w(0, b ? word(b) : ~0u); w(4, pair ? word(pair + 4) : 0); w(8, pair ? word(pair) : 0); w(0xC, b ? word(b + 0xC) : 0); w(0x10, ea); w(0x14, sys);
            if ((int)word(e + 0xA38) > -1) w(0x18, word(e + 0xA38)); else { w(0x18, (u32)_mm_cvtsi128_si32(seed) ^ 0x80000000); seed = next(seed); }
            if (b) memcpy(s + 0x30, b + 0x30, 64); else for (u32 o = 0; o < 64; o += 16) for (u32 c = 0; c < 16; c += 4) w(0x30 + o + c, o & 16 ? 0xFF7FFFFE : 0x7F7FFFFE);
            w(0x70, b && mode == 1 ? word(b + 0x70) : 0); w(0x80, n); w(0x84, states); w(0x90, big); w(0x94, one); w(0x98, left); w(0x9C, 0); w(0xA0, fresh); w(0xA4, left ? particles : 0); w(0x150, rays); w(0x154, 0); w(0x158, 1); w(0x170, size);
            w(0x15C, rays ? told : 0); w(0x160, rays ? told + 16 : 0); w(0x164, rays ? answers : 0);
            if (rays) { // its job for the ray casts, for the update to put on their list, and answers that say nothing yet
                const u32 kb = (u32)((int)(word(par + 0x104) + 0x3FF) / 1024) & 0xFF, q[12] = { 0x200, 0x10000100 | kb << 16, 0x220, (kb + 16 & 0xFF) << 24 | 0x980100, ((word(par + 0x104) + 15) >> 4 & 0x3FFF) << 18 | 0xA400, word(par + 0x100) & ~15u, 0x98000420, 0, 0x600, 3, 0xA00, 0 };
                st32(j.out(told, 4), 1); for (u32 c = 0; c < 12; c++) w(0xB0 + c * 4, q[c]); memset(j.out(answers, rays * 80), 0, rays * 80);
            }
            if (!b && (int)n > 0) emitters(e, states, n);
            if (i) done(i - 1, is[i - 1], at); was[i] = old; is[i] = at; if (b) old = word(b + 0x1C); ea = following;
        }
        done(i - 1, is[i - 1], 0); if (first && mode == 1) for (u32 k = 0; k < i; k++) stay(was[k], is[k]); else if (first) work(sys, i); return is[0];
    }
    void one(u32 sys) {
        wait(sys + 0x220, false); see(sys, 560); memcpy(system, in(sys), 560); effect = in(word(system + 0x130)); u8* const s = system;
        memcpy(s + 0xD0, s + 0xE0, 16); put(s + 0xE0, _mm_add_ps(quad(s + 0xE0), _mm_set1_ps(num(par + 0x38)))); memcpy(s + 0xC8, s + 0x128, 4); set(sys + 0x128, 0); const u32 to = word(s + 0x110) ? 0 : 1; st32(s + 0x110, to); st32(s + 0xF8 + to * 12, 0);
        u32 mode = 0; if (s[0xC0]) s[0xC0] = 0; else mode = moves(); if (mode == 2) { st32(s + 0xC4, frame); spot_count = 0; if (effect[0xCA8]) { const u8* l = s + (to ? 0xF8 : 0x104); spot_count = (u32)std::clamp((int)word(l), 0, 32); spots = in(word(l + 4)); } }
        memcpy(j.out(sys + 0xC0, 0x60), s + 0xC0, 0x60); u32 first = word(s + 0xF0), alive = 0; bool begins = false; if (!first && mode) { first = parts(sys, 0, mode, alive); alive = 0; begins = first; }
        if (first && mode) { const u32 now = parts(sys, first, mode, alive); if (!now) give_back(first); first = now; if (now) { if (begins || s[0x122]) ask(0, sys); children(sys); if (mode == 2) { ask(1, sys); if (s[0x124]) seen(sys); } } }
        else if (first) { give_back(first); first = 0; }
        u8* const w = j.out(sys + 0xF0, 8); st32(w, first); st32(w + 4, alive);
    }
    void children(u32 sys) { const u8* list = in(word(system + 0x228)); for (int i = 0, n = (int)word(system + 0x224); i < n; i++) { const u32 child = word(list + i * 4); const u8* c = in(child); see(child, 560); if (c[0x121] && (int)word(c + 0xF4) <= 0) ask(7, sys, child); } } // which have come to their end
    void seen(u32 sys) { // its object in the scene is of this frame: the draw lists leave out what is not (before.h, stamp)
        const u32 ea = sys + 0x74, marks = (look(ea) & 0xFF9FFFFF) | 0x400000; store(ea, marks); store(ea + 4, frame);
    }
    void store(u32 ea, u32 to) { // where the draw lists look: of what they see, only the bytes that change are kept, and it is noted that this is a frame's number. One word after the other, as the program does
        if (look(ea) == to) return; const u32 l = ea & ~127u; locked(ea, [&](u8* p) { if (keeps) { alignas(32) u8 old[128], now[128]; memcpy(old, in(l), 128); memcpy(now, old, 128); st32(now + (ea - l), to); before::keep(l, 128, old, now); } st32(p, to); return true; });
    }
    void run() {
        const u32 ea = j.ls32(j.ls32(j.context + 0x20)); j.manager(0x44, { j.context + 0x44, 0x44 }); u32 tag[7]; for (u32& k : tag) k = j.manager(0x3C, {}); memcpy(par, in(ea), 288); u8* const record = j.out(word(par + 4), 32); manager = word(par); base = word(record + 8); place = word(record + 12); frame = word(par + 0x3C); eye = quad(par + 0x20);
        updates = { word(par + 0x118), word(par + 0x11C), ld16(g_mem + word(par + 0x118) + 0x70), true }; lights = { word(par + 0xB0), word(par + 0xB4), 0, false }; seed = next(_mm_add_epi32(_mm_set1_epi32((int)word(par + 0x40)), _mm_setr_epi32(0, 1, 2, 3))); memset(part, 0, sizeof part); for (u8* p : part) st32(p + 0x7C, 1);
        const u32 running = word(par + 0xC), n = word(par + 0x34); const u8* const list = in(word(par + 0x30)); count(running, 0x4000);
        for (u32 i = 0; i < n; i++) { // what the next ones need is on its way before their turn comes: it lies all over the memory, and waiting for one line after the other took most of the time
            if (i + 6 < n) { const u8* s = in(word(list + i * 4 + 24)); for (u32 k = 0; k < 560; k += 64) _mm_prefetch((const char*)s + k, _MM_HINT_T0); } if (i + 3 < n) { const u8* s = in(word(list + i * 4 + 12)); soon(in(word(s + 0x130)), ASKED); soon(in(word(s + 0xF0)), { 0, 0x40, 0x80, 0x140 }); soon(in(word(s + 0x138)), { 0 }); }
            one(word(list + i * 4));
        }
        close(); st32(record + 12, place); ask_all(); for (const u32 k : { 2, 3, 4, 5, 0, 1, 6 }) j.manager(0x40, { tag[k] }); count(running, jobs - 0x4001); // from here on the engine may take it for finished
    }
};
bool feed(native::Job& j) {
    const u32 mode = _mm_getcsr(); _mm_setcsr(kSpuMxcsr); struct Back { u32 m; ~Back() { _mm_setcsr(m); } } b{ mode }; Feeder f(j); f.run(); return true;
}
const native::AddJob mine({ "wws03", 0x30, "KZ_FEEDER_NATIVE", "particle manager", feed });
}
