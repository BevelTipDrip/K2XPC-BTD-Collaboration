// Jobs of the SPUs on tape: see job_tapes.h
#include "job_tapes.h"
#include "native.h"
#include "runtime.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
using namespace kz;
namespace tape_profile { void begin(const SpuProgram* p); void end(); void report(); } // tape_profile.cpp
namespace job_tapes {
static const char* const near_ = getenv("KZ_TAPE_NEAR"); static constexpr u32 PAGE = 4096, PAGES = kSpuLsSize / PAGE; static constexpr char MARK[8] = { 'K', '2', 'X', 'T', 'A', 'P', 'E', '1' };
struct Head { char program[16]; u32 base, target, ret, back; State state; u32 tape, page[PAGES]; }; // on file: this, the context before and after, the tape
struct Kept { Head h{}; SpuContext c, end; std::vector<u8> tape; double key = 0; }; struct Of { u64 seen = 0, lost = 0; std::vector<std::unique_ptr<Kept>> jobs; };
static std::string file; static char one[64]; static u32 every = 97, most = 120; static std::mutex lock; static std::map<std::string, Of> all; static std::vector<std::array<u8, PAGE>> pages; static std::unordered_multimap<u64, u32> by_sum; static bool written;
static void write();
const bool on = [] {
    const char* e = getenv("KZ_JOB_TAPES"); if (!e || !*e) return false; file = e; std::replace(file.begin(), file.end(), ';', ','); if (const size_t k = file.find(','); k != std::string::npos) { sscanf(file.c_str() + k + 1, "%u,%u,%63s", &every, &most, one); file.resize(k); } every = std::max(every, 1u);
    static void (*before)(); before = kz_at_exit; kz_at_exit = [] { write(); if (before) before(); }; return true; }();
static u32 page_of(const u8* p) { // lock held. The local store of most jobs is the same for the most part: each page is kept once
    u64 s = 0; for (u32 i = 0; i < PAGE; i += 8) { u64 v; memcpy(&v, p + i, 8); s = (s ^ v) * 0x9E3779B97F4A7C15ull; s ^= s >> 29; }
    auto [a, b] = by_sum.equal_range(s); for (; a != b; ++a) if (!memcmp(pages[a->second].data(), p, PAGE)) return a->second;
    memcpy(pages.emplace_back().data(), p, PAGE); by_sum.emplace(s, (u32)pages.size() - 1); return (u32)pages.size() - 1;
}
const bool rare = getenv("KZ_TAPE_RARE") != nullptr;
bool named(const SpuProgram& p) { return strstr(one, p.name) != nullptr; }
bool due(const SpuThread& t, const SpuProgram& p) { static thread_local std::unordered_map<const SpuProgram*, u32> n; return !t.tape && t.held.empty() && (!*one || named(p)) && ++n[&p] % every == 0; }
u32 record(SpuThread& t, const SpuProgram& p, u32 base, u32 target, u32 ret, bool waits) {
    spu_settle(t); const int loads = t.loads; u8* const mem = t.c.mem; t.loads = 0; t.c.mem = nullptr; // everything goes to the runtime, at once
    auto k = std::make_unique<Kept>(); snprintf(k->h.program, sizeof k->h.program, "%s", p.name); k->h.base = base; k->h.target = target; k->h.ret = ret; k->h.state = { t.res_ea, t.ev_status, t.ev_mask, t.stalled, t.stall_notify, t.out_mbox, t.out_full };
    k->c = t.c; const std::vector<u8> ls(t.ls, t.ls + kSpuLsSize); Tape tape; tape.waits = waits; t.tape = &tape; const u64 t0 = kz_timebase(); const u32 back = spu_run(t.c, p, base, target, ret); t.tape = nullptr; k->end = t.c;
    if (waits && !tape.lost) { const auto us10 = [](u64 n) { return (u32)std::min(n / 7.98, 4e9); }; const u32 e[5] = { 11, us10(kz_timebase() - t0), us10(tape.slept), 4, tape.looks }; tape.d.insert(tape.d.end(), (const u8*)e, (const u8*)(e + 5)); }
    k->h.back = back; k->tape = std::move(tape.d); k->h.tape = (u32)k->tape.size();
    t.c.mem = mem; t.loads = loads; std::lock_guard g(lock); if (written) return back; Of& o = all[p.name]; const u64 n = o.seen++; size_t at = o.jobs.size(); // each has the same chance to be among those that are kept
    static u64 r = 88172645463325252ull; const auto next = [] { r ^= r << 13; r ^= r >> 7; r ^= r << 17; return r; };
    if (waits) { // each byte has the same chance: most runs of the physics have next to nothing to do, and the time is in the others
        if (tape.lost) { o.lost++; return back; } k->key = -std::log((double)(next() >> 12 | 1) / (double)(1ull << 52)) / (double)(k->tape.size() + 4096);
        if (at >= most) { at = std::max_element(o.jobs.begin(), o.jobs.end(), [](auto& a, auto& b) { return a->key < b->key; }) - o.jobs.begin(); if (o.jobs[at]->key <= k->key) return back; } else o.jobs.emplace_back();
    } else if (at >= most) { at = next() % (n + 1); if (at >= most) return back; } else o.jobs.emplace_back();
    for (u32 i = 0; i < PAGES; i++) k->h.page[i] = page_of(&ls[i * PAGE]); o.jobs[at] = std::move(k); return back;
}
static void write() {
    std::lock_guard g(lock); if (written) return; written = true; FILE* f = fopen(file.c_str(), "wb"); if (!f) { kz_log("job tapes: cannot write %s", file.c_str()); return; }
    std::vector<u32> place(pages.size(), ~0u), used; u32 jobs = 0; for (auto& [name, o] : all) for (auto& k : o.jobs) { jobs++; for (u32& x : k->h.page) { if (place[x] == ~0u) { place[x] = (u32)used.size(); used.push_back(x); } x = place[x]; } }
    const u32 head[4] = { jobs, (u32)used.size(), (u32)sizeof(Head), (u32)sizeof(SpuContext) }; fwrite(MARK, 8, 1, f); fwrite(head, 16, 1, f); for (u32 x : used) fwrite(pages[x].data(), PAGE, 1, f);
    for (auto& [name, o] : all) for (auto& k : o.jobs) { fwrite(&k->h, sizeof(Head), 1, f); fwrite(&k->c, sizeof(SpuContext), 1, f); fwrite(&k->end, sizeof(SpuContext), 1, f); fwrite(k->tape.data(), 1, k->tape.size(), f); }
    fclose(f); std::string s; char b[64]; for (auto& [name, o] : all) { snprintf(b, sizeof b, " %s %zu of %llu", name.c_str(), o.jobs.size(), (unsigned long long)o.seen * every); s += b; if (o.lost) { snprintf(b, sizeof b, " (%llu too long)", (unsigned long long)o.lost); s += b; } } kz_log("job tapes: %u jobs, %zu MB of local stores, to %s:%s", jobs, used.size() * PAGE >> 20, file.c_str(), s.c_str());
}

// ---- without the game
static std::vector<Job> read(const char* path, const char* only) {
    std::vector<Job> r; FILE* f = fopen(path, "rb"); if (!f) { fprintf(stderr, "cannot open %s\n", path); return r; } char m[8]; u32 h[4];
    if (fread(m, 8, 1, f) != 1 || memcmp(m, MARK, 8) || fread(h, 16, 1, f) != 1 || h[2] != sizeof(Head) || h[3] != sizeof(SpuContext)) { fprintf(stderr, "%s: no tapes, or of another version\n", path); fclose(f); return r; }
    std::vector<std::array<u8, PAGE>> pg(h[1]); if (fread(pg.data(), PAGE, h[1], f) != h[1]) { fclose(f); return r; }
    for (u32 i = 0; i < h[0]; i++) {
        Head k; Job j; if (fread(&k, sizeof k, 1, f) != 1 || fread(&j.c, sizeof j.c, 1, f) != 1 || fread(&j.end, sizeof j.end, 1, f) != 1) break; j.tape.resize(k.tape); if (k.tape && fread(j.tape.data(), 1, k.tape, f) != k.tape) break; if (only && strcmp(only, k.program)) continue;
        j.program = nullptr; for (u32 n = 0; n < kSpuProgramCount; n++) if (!strcmp(kSpuPrograms[n]->name, k.program)) j.program = kSpuPrograms[n]; if (!j.program) continue; j.base = k.base; j.target = k.target; j.ret = k.ret; j.back = k.back; j.state = k.state;
        if (const size_t n = j.tape.size(); n >= 20) if (u32 e[5]; memcpy(e, &j.tape[n - 20], 20), e[0] == 11 && e[3] == 4 && strstr("elf00 elf01 elf04", k.program)) { j.took = e[1]; j.slept = e[2]; j.looks = e[4]; j.tape.resize(n - 20); }
        j.ls.resize(kSpuLsSize); for (u32 n = 0; n < PAGES; n++) memcpy(&j.ls[n * PAGE], pg[k.page[n]].data(), PAGE); r.push_back(std::move(j));
    }
    fclose(f); return r;
}
// The game's memory as the job saw it, and as it left it: by lines of 128 bytes, with a bit for each byte that is known
struct Line { u8 d[128]; u64 known[2] = {}, unset[2] = {}; bool has(u32 i) const { return known[i >> 6] >> (i & 63) & 1; } bool loose(u32 i) const { return unset[i >> 6] >> (i & 63) & 1; } /* never set by the program (never_set) */ void set(u32 i, u8 v) { d[i] = v; known[i >> 6] |= 1ull << (i & 63); } };
using Memory = std::unordered_map<u32, Line>;
struct Seen { u32 at, n; const u8* d; bool atomic; };
struct Image { Memory before, after; std::vector<u32> answers, events; std::unordered_set<u32> moved; std::unordered_map<u32, std::vector<Seen>> others; u32 puts = 0, gets = 0, steps = 0; }; // moved: lines that somebody else changed while the job ran (lists of the job manager, buffers that several fill). others: what it found there, one look after another
static Image image_of(const Job& j) {
    Image m; const u8* p = j.tape.data(), * end = p + j.tape.size();
    auto wrote = [&](u32 ea, const u8* d, u32 n) { for (u32 i = 0; i < n; i++) m.after[ea + i & ~127u].set(ea + i & 127, d[i]); m.puts += n; };
    auto saw = [&](u32 ea, const u8* d, u32 n) { m.gets += n; for (u32 i = 0; i < n; i++) { const u32 l = ea + i & ~127u, k = ea + i & 127; if (auto a = m.after.find(l); a != m.after.end() && a->second.has(k)) { if (a->second.d[k] != d[i]) { m.moved.insert(l); a->second.d[k] = d[i]; } continue; } Line& b = m.before[l]; if (b.has(k)) { if (b.d[k] != d[i]) m.moved.insert(l); } else b.set(k, d[i]); } };
    while (p + 16 <= end) {
        u32 h[4]; memcpy(h, p, 16); const u8* d = p + 16; p = d + h[3]; m.steps++;
        if (h[0] == 1 || h[0] == 6) saw(h[2], d, h[3]); else if (h[0] == 4 || h[0] == 5) wrote(h[2], d, h[3]); else if (h[0] == 2) { u32 q[4]; memcpy(q, p, 16); u32 s = 1; if (q[0] == 3) memcpy(&s, p + 16, 4); if (!s) wrote(h[2], d, h[3]); } // done: the line is as it put it
        else if (h[0] == 9 || (h[0] == 7 && !h[1])) { u32 v; memcpy(&v, d, 4); (h[0] == 9 ? m.answers : m.events).push_back(v); }
    }
    // A conditional store that failed is not made again here: it succeeds at once, on what the job found when it looked again. So what it had found before is left out. (The physics' lock does not ask whether its last store, which changes nothing, was done: it goes on, and that look counts.)
    if (!m.moved.empty()) for (p = j.tape.data(); p + 16 <= end;) {
        u32 h[4]; memcpy(h, p, 16); const u8* d = p + 16; p = d + h[3];
        if (h[0] == 1 || h[0] == 6) { for (u32 l = h[2] & ~127u; l < h[2] + h[3]; l += 128) if (m.moved.contains(l)) { const u32 a = std::max(l, h[2]), b = std::min(l + 128, h[2] + h[3]); m.others[l].push_back({ a - l, b - a, d + (a - h[2]), h[0] == 1 }); } }
        else if (h[0] == 2 && m.moved.contains(h[2])) { u32 q[4], s = 1; memcpy(q, p, 16); if (q[0] == 3) memcpy(&s, p + 16, 4); u32 next[4] = {}; if (const u8* n = p + 16 + q[3]; q[0] == 3 && n + 16 <= end) memcpy(next, n, 16); auto& o = m.others[h[2]]; if (s && next[0] == 1 && next[2] == h[2] && !o.empty() && o.back().atomic) o.pop_back(); }
    }
    return m;
}
static std::vector<bool> there(1u << 20); static u32 strange; static const Image* current; // what a job asked for that is not on its tape
static u32 steps; static void guard(u32 ea, u32 size) { if (++steps > 1000 + 4 * current->steps) { strange = 0; throw Left(); } for (u32 l = ea & ~127u; l < ea + size; l += 128) if (!current->before.contains(l) && !current->after.contains(l)) { strange = ea; throw Left(); } }
static u8* page_at(u32 ea) { if (!there[ea >> 12]) { if (!VirtualAlloc(g_mem + (ea & ~4095u), 4096, MEM_COMMIT, PAGE_READWRITE)) { fprintf(stderr, "no memory at %08X\n", ea); exit(1); } there[ea >> 12] = true; } return g_mem + ea; }
static void lay_out(const Image& m) { // Whole lines, so that every run finds the same: what is not known is 0. What it only writes holds something else before, so that nothing passes that was not written.
    for (auto& [ea, l] : m.after) { u8* g = page_at(ea); const auto b = m.before.find(ea); for (u32 i = 0; i < 128; i++) g[i] = b != m.before.end() && b->second.has(i) ? b->second.d[i] : l.has(i) ? (u8)~l.d[i] : 0; }
    for (auto& [ea, l] : m.before) if (!m.after.contains(ea)) { u8* g = page_at(ea); if (l.known[0] == ~0ull && l.known[1] == ~0ull) memcpy(g, l.d, 128); else for (u32 i = 0; i < 128; i++) g[i] = l.has(i) ? l.d[i] : 0; }
}
static void out_of_cache(const Image& m) { for (auto* q : { &m.before, &m.after }) for (auto& [ea, l] : *q) { _mm_clflush(g_mem + ea); _mm_clflush(g_mem + ea + 64); } _mm_mfence(); } // for the first of the timed runs: in the game a job's data comes from memory for the most part, above all with a small cache
struct Looks { u32 line, n; const std::vector<Seen>* at; u32 key() const { return line >> 7 & 0xFFFF; } }; static std::vector<Looks> looks; static u16 first_of[65536]; // by key. The time counts, and most looks are at lines that nobody else changed
// The memory as the others had made it when the job looked there for the n-th time. A native job does not look everywhere where the program did (a line of 256 bytes round the two that it wants), so it goes on to the next look of the program at these very bytes
static void others_did(u32 ea, u32 size) {
    for (u32 l = ea & ~127u; l < ea + size; l += 128) if (u32 k = first_of[l >> 7 & 0xFFFF]) for (Looks* o = &looks[k - 1], * end = looks.data() + looks.size(); o != end && o->key() == (l >> 7 & 0xFFFF); o++) if (o->line == l) {
        const u32 at = std::max(l, ea) - l, n = std::min(l + 128, ea + size) - l - at, end = (u32)o->at->size(); u32 k = o->n; while (k < end && ((*o->at)[k].at != at || (*o->at)[k].n != n)) k++; if (k >= end) k = o->n;
        for (; o->n <= k && o->n < end; o->n++) { const Seen& s = (*o->at)[o->n]; memcpy(g_mem + l + s.at, s.d, s.n); } break; }
}
static void with_others(SpuThread& t, bool on) {
    const bool any = on && !current->others.empty(); looks.clear(); memset(first_of, 0, sizeof first_of); if (any) { for (auto& [l, s] : current->others) looks.push_back({ l, 0, &s }); std::sort(looks.begin(), looks.end(), [](const Looks& a, const Looks& b) { return a.key() < b.key(); }); }
    for (u32 k = (u32)looks.size(); k--;) first_of[looks[k].key()] = (u16)(k + 1); t.others = line_others = any ? others_did : nullptr; if (any) t.c.mem = nullptr;
}
static u32 outside; static bool outside_put; // where a native job read or wrote that it had no business to
#ifdef _WIN32
static int asks(EXCEPTION_POINTERS* e) { const auto& x = *e->ExceptionRecord; if (x.ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH; outside = (u32)(x.ExceptionInformation[1] - (u64)g_mem); outside_put = x.ExceptionInformation[0] != 0; return EXCEPTION_EXECUTE_HANDLER; }
static int native_job(SpuThread& t, const Job& j) { spu_bind(nullptr); int r; __try { r = native::job(t, *j.program, j.base, j.target); } __except (asks(GetExceptionInformation())) { r = -1; } spu_bind(&t); return r; }
#else
static int native_job(SpuThread& t, const Job& j) { return native::job(t, *j.program, j.base, j.target); }
#endif
// A task that says which part of its image it needs (Whole::from) gets rubbish for the rest: the game leaves there what was there before. A run that is given back gets all of it, as in the game (task_image)
static void bare(SpuThread& t, const Job& j, bool back = false) {
    const kz::SpuProgram& p = *j.program; u32 from, to; if (!near_ || !native::image(p, from, to)) return; const u32 begin = p.link_base, end = begin + p.mem_size;
    if (back) memcpy(t.ls + begin, j.ls.data() + begin, p.mem_size); else { memset(t.ls + begin, 0xCD, from - begin); memset(t.ls + to, 0xCD, end - to); }
}
static u32 natively; static u32 run(SpuThread& t, const Job& j) { if (u32 back; near_ && stage_skin(t, j, back)) { natively++; return back; } if (near_) if (const int r = native_job(t, j)) { if (r < 0) throw Left(); natively++; return j.back; } bare(t, j, true); return spu_run(t.c, *j.program, j.base, j.target, j.ret); }
static void lock_pages(const Image& m, bool on) { // what the program did not write, the new one must not write either
    std::unordered_map<u32, bool> p; for (auto& [ea, l] : m.before) p.try_emplace(ea >> 12, false); for (auto& [ea, l] : m.after) p[ea >> 12] = true; DWORD was; for (auto& [k, w] : p) if (!w) VirtualProtect(g_mem + ((u64)k << 12), 4096, on ? PAGE_READONLY : PAGE_READWRITE, &was);
}
// The job's buffers that the job manager puts back into memory after it: what a job leaves there is not on its tape, so it is held against what the translated program leaves. (Its lists: for each of two jobs 16 words from DF0, which buffer
// set, how large, where it starts; at EB0 what is in each buffer: flags, size, address.)
template <class F> static void put_back(const u8* ls, F f) { const auto w = [&](u32 a) { return ld32((u8*)ls + a); }; const u32 set = w(0x12E0); if (set < 3) for (u32 k = 1; k < 16; k++) if (const u32 e = w(0xDF0 + set * 64 + k * 4)) { const u32 d = w(0xEB0 + (e & 0xFF) * 8), at = ls[0x11B0 + (e & 0xFF)] * (e >> 16 & 0xFF) + (e >> 24) << 10, size = (d & 0x3FFF00) >> 4; if (d & 0x20000000 && at + size <= kSpuLsSize) f(at, size); } }
// Bytes that a program puts into memory without ever setting them: a part of a quadword of its own room is changed and the whole goes out. They hold what was there before, on the console as here, so nobody can depend on them, and a
// native job cannot know them. Not taken on trust: the translated program runs once more with that room turned upside down, and what then comes out upside down it has not set. Rooms where nothing lies for a job to read: a buffer that is
// only written (by the listing), the stack below where the job begins.
static const struct Room { const char* program; u32 from, to; } rooms[] = {
    { "wws02", 0x22200, 0x24200 }, // rays that it asks for: 14 of the 64 bytes (+21, +28, +31), and whole records after the last one
    { "wws02", 0x3E010, 0x3F990 }, // its stack, from where a job begins: words of a request to the main thread, of the job for the rays and of what the sound is told
};
// The physics' programs make messages of 32 and 64 bytes on their stack and set a part of each. So these functions get a stack full of rubbish, too (native::aside); in the player only, which always has KZ_ROUNDS
#define PLAIN(program, at) native::Function{ program, at, "KZ_ROUNDS", "", [](native::Call&) { return false; } }
static const native::Add plain[] = { PLAIN("elf01", 0x36A8), PLAIN("elf01", 0x3848), PLAIN("elf01", 0x3BA8), PLAIN("elf01", 0x3208), PLAIN("elf01", 0x11970), PLAIN("elf01", 0x7BF0), PLAIN("elf01", 0x77A8),
    PLAIN("elf09", 0xF898), PLAIN("elf09", 0x11550) }; // the same for the lights' list: these two make what the tasks for the shadow maps are given
template <class F> static u32 never_set(Image& m, const Job& j, F again) { // the job has just been done and its results are in memory. Returns how many: they are not compared
    const bool physics = strstr("elf00 elf01 elf09", j.program->name); bool any = physics; for (auto& r : rooms) any |= !strcmp(r.program, j.program->name); if (!any) return 0; // (the physics' programs: free room of the local store is overwritten again and again (native::aside), and what is other then came from there)
    std::unordered_map<u32, std::array<u8, 128>> was; for (auto& [ea, l] : m.after) memcpy(was[ea].data(), page_at(ea), 128); u32 n = 0;
    for (int kind = 1; kind <= (physics ? 2 : 1); kind++) if (again(kind)) for (auto& [ea, l] : m.after) { const u8* g = page_at(ea), * o = was[ea].data(); for (u32 i = 0; i < 128; i++) if (l.has(i) && !l.loose(i) && (physics ? g[i] != o[i] : g[i] == (u8)~o[i])) { l.unset[i >> 6] |= 1ull << (i & 63); n++; } }
    if (getenv("KZ_TAPE_UNSET")) for (const u8* p = j.tape.data(), * end = p + j.tape.size(); p + 16 <= end;) { u32 h[4]; memcpy(h, p, 16); p += 16 + h[3]; if (h[0] == 5 || h[0] == 2) for (u32 i = 0; i < h[3]; i += 4) if (const auto l = m.after.find(h[2] + i & ~127u); l != m.after.end() && l->second.loose(h[2] + i & 127)) printf("  unset %s %u: size %X +%X from %05X at %08X\n", j.program->name, (u32)h[0], h[3], i, h[1] + i, h[2] + i); }
    return n;
}
// What the draw lists see of these lines while a particle update runs (KZ_PARTICLES_BEFORE, before.h): what a job overwrites there has to be kept first, by a native one as by the program
// (every byte of a line, but not what goes out of these buffers: before.h keeps small pieces only, so whether a list of particles is kept depends on the size of its last piece. The draw lists read none: 843,000 reads of theirs on tape)
static const Room not_drawn[] = { { "wws02", 0x10180, 0x20180 }, { "wws02", 0x22200, 0x24200 }, // particles, rays
    { "wws03", 0x15480, 0x19480 }, { "wws03", 0x19480, 0x1D480 } }; // states and particles that stay, answers set to 0: both go into this update's half, in pieces of 16 KB (of the 843,411 reads none is in either half)
static bool kept_begin(SpuThread& t, const Job& j) { static u32 update; t.before = before::role(j.program->name); if (t.before != before::WRITES) { t.before = before::NONE; return false; } update += 2; before::begin(update, update - 1); return true; }
static std::unordered_map<u32, std::array<u8, 128>> kept_end(SpuThread& t, const Job& j, const Image& m) {
    std::unordered_map<u32, std::array<u8, 128>> r; for (auto& [ea, l] : m.after) { auto& b = r[ea]; memcpy(b.data(), page_at(ea), 128); if (before::any(ea, 128)) before::show_kept(b.data(), ea, 128); } before::end(); t.before = before::NONE;
    for (const u8* p = j.tape.data(), * end = p + j.tape.size(); p + 16 <= end;) { u32 h[4]; memcpy(h, p, 16); p += 16 + h[3]; if (h[0] == 5) for (auto& n : not_drawn) if (!strcmp(n.program, j.program->name) && h[1] >= n.from && h[1] < n.to) for (u32 i = 0; i < h[3]; i++) if (const auto l = r.find(h[2] + i & ~127u); l != r.end()) l->second[h[2] + i & 127] = 0; }
    return r;
}
int play(int argc, char** argv) {
    const char* only = argc > 3 ? argv[3] : nullptr; const std::vector<Job> jobs = read(argv[2], only); if (jobs.empty()) return 1; Stage* const stage = stage_new(); const u32 rounds = [] { const char* e = getenv("KZ_ROUNDS"); return e ? std::max(1, atoi(e)) : 12; }();
    static const bool cold = getenv("KZ_TAPE_COLD") != nullptr, why = getenv("KZ_TAPE_WHY") != nullptr, each = getenv("KZ_TAPE_EACH") != nullptr, differs = getenv("KZ_TAPE_DIFFERS") != nullptr; const double part = near_ ? atof(near_) : 0; struct Sum { double worst = 0; u64 unread = 0, took = 0, slept = 0, looks = 0; u32 ours = 0, unset = 0, jobs = 0, same = 0, moved = 0, right = 0, timed = 0; double us = 0, first = 0; u64 in = 0, out = 0; std::vector<u32> entry; std::string say; }; std::map<std::string, Sum> sums;
    for (const Job& j : jobs) {
        static const u32 csr = _mm_getcsr(); _mm_setcsr(csr); // a job that was stopped (Left) leaves the program's rounding behind
        Sum& s = sums[j.program->name]; s.jobs++; s.took += j.took; s.slept += j.slept; s.looks += j.looks; if (const u32 e = j.target - j.base; std::find(s.entry.begin(), s.entry.end(), e) == s.entry.end()) s.entry.push_back(e);
        if (!near_) { SpuThread& t = stage_set(*stage, j, nullptr); Tape tape; tape.d = j.tape; tape.replay = tape.strict = true; t.tape = &tape; t.c.mem = nullptr; u32 back = ~0u; try { back = spu_run(t.c, *j.program, j.base, j.target, j.ret); } catch (Left&) {} t.tape = nullptr;
          bool regs = true; for (u32 k = 80; k < 128; k++) regs &= !memcmp(&t.c.r[k], &j.end.r[k], 16); const bool same = !tape.lost && tape.at == tape.d.size() && !tape.other && back == j.back && regs; s.same += same; if (!same && s.say.empty()) s.say = " again:" + (tape.say.empty() ? std::string(regs ? " ends early" : " other registers") : tape.say); }
        const std::string said = std::move(s.say); s.say.clear(); Image m = image_of(j); s.in += m.gets; s.out += m.puts; s.moved += !m.moved.empty();
        current = &m; double least = 1e9, first = 0; bool right = true; const u32 ours = natively; std::vector<std::pair<u32, u32>> unread; native::Job::leftovers = &unread; std::vector<u8> end; std::unordered_map<u32, std::array<u8, 128>> seen, seen_now; // the local store after the translated program; what the draw lists would have seen
        if (near_) {
            const auto translated = [&](int upside_down) { struct Aside { ~Aside() { native::aside = 0; } } back; native::aside = 1 + upside_down; lay_out(m); SpuThread& t = stage_set(*stage, j, &m.answers, &m.events); t.c.mem = nullptr; t.guard = guard; steps = strange = 0; if (upside_down) for (auto& r : rooms) if (!strcmp(r.program, j.program->name)) for (u32 i = r.from; i < r.to; i++) t.ls[i] ^= 0xFF;
                if (t.res_ea) { if (m.before.contains(t.res_ea)) t.res_ver = line_read(t.res_ea, t.res_data); else t.res_ea = 0; } bool done = false; const bool keeps = !upside_down && kept_begin(t, j); with_others(t, true); try { spu_run(t.c, *j.program, j.base, j.target, j.ret); if (!upside_down) end.assign(t.ls, t.ls + kSpuLsSize); done = true; } catch (Left&) {} with_others(t, false); t.guard = nullptr; if (keeps) seen = kept_end(t, j, m); return done; };
            if (translated(0)) s.unset += never_set(m, j, translated);
        }
        for (u32 k = 0; k < rounds; k++) {
            lay_out(m); SpuThread& t = stage_set(*stage, j, &m.answers, &m.events); bare(t, j); if (t.res_ea) { if (const auto l = m.before.find(t.res_ea); l != m.before.end() && l->second.known[0] == ~0ull && l->second.known[1] == ~0ull) t.res_ver = line_read(t.res_ea, t.res_data); else t.res_ea = 0; } // a line it was watching
            if (!k) { // once with care: a job that goes another way than on the tape may ask for anything
                t.c.mem = nullptr; t.guard = guard; bool left = false; strange = outside = steps = 0; const bool lock = near_ && m.moved.empty(); if (lock) lock_pages(m, true); const bool keeps = !seen.empty() && kept_begin(t, j); with_others(t, true); try { run(t, j); } catch (Left&) { left = true; } with_others(t, false); if (lock) lock_pages(m, false); t.guard = nullptr; if (keeps) seen_now = kept_end(t, j, m);
                if (left) { right = false; if (s.say.empty()) { char b[96]; if (outside) snprintf(b, sizeof b, " %s %08X, which the program did not", outside_put ? "writes to" : "reads", outside); else if (!strange) snprintf(b, sizeof b, " waits for what somebody else did"); else snprintf(b, sizeof b, " asks for %08X, which is not on the tape", strange); s.say = b; } break; }
                lay_out(m); stage_set(*stage, j, &m.answers, &m.events); bare(t, j); if (t.res_ea) { if (m.before.contains(t.res_ea)) t.res_ver = line_read(t.res_ea, t.res_data); else t.res_ea = 0; }
            }
            if (!k && !cold) out_of_cache(m); if (cold) { for (const Memory* w : { &m.before, &m.after }) for (auto& [ea, l] : *w) for (u32 i = 0; i < 128; i += 64) _mm_clflush(g_mem + ea + i); _mm_mfence(); }
            unread.clear(); with_others(t, true); tape_profile::begin(j.program); const auto t0 = std::chrono::steady_clock::now(); const u32 back = run(t, j); const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count(); tape_profile::end(); with_others(t, false);
            if (!k) first = us; least = std::min(least, us); if (k) continue; right = back == j.back; if (!right && s.say.empty()) s.say = " returns to another place";
            for (auto [a, n] : unread) for (u32 i = 0; i < n; i++) if (const auto l = m.after.find(a + i & ~127u); l != m.after.end() && l->second.has(a + i & 127)) *page_at(a + i) = l->second.d[a + i & 127], s.unread++; // (Job::unread)
            u32 wrong = 0; for (auto& [ea, l] : m.after) { const u8* g = page_at(ea); for (u32 i = 0; i < 128; i++) if (l.has(i) && g[i] != l.d[i] && !l.loose(i)) {
                if (near_) { const u32 w = i & ~3u; bool all4 = true; for (u32 q = 0; q < 4; q++) all4 &= l.has(w + q); u32 a = ld32((u8*)g + w), b = ld32((u8*)l.d + w); float x, y; memcpy(&x, &a, 4); memcpy(&y, &b, 4); const double off = std::fabs((double)x - y), big = std::max(std::fabs((double)x), std::fabs((double)y)); // a number, a little off?
                    if (all4 && std::isfinite(x) && std::isfinite(y) && off <= part * big) { s.worst = std::max(s.worst, big > 0 ? off / big : 0); i = w + 3; continue; } }
                if (differs) { printf("  %s %u: %08X %08X, not %08X\n", j.program->name, s.jobs - 1, ea + (i & ~3u), ld32((u8*)g + (i & ~3u)), ld32((u8*)l.d + (i & ~3u))); i |= 3; }
                if (wrong++ || !s.say.empty()) continue; char b[96]; snprintf(b, sizeof b, " leaves %08X at %08X, not %08X", ld32((u8*)g + (i & ~3u)), ea + (i & ~3u), ld32((u8*)l.d + (i & ~3u))); s.say = b; } }
            for (auto& [ea, l] : m.before) { if (m.moved.contains(ea)) continue; const u8* g = page_at(ea); const auto a = m.after.find(ea); for (u32 i = 0; i < 128; i++) if (l.has(i) && g[i] != l.d[i] && !(a != m.after.end() && a->second.has(i))) { if (!wrong++ && s.say.empty()) { char b[96]; snprintf(b, sizeof b, " writes to %08X, which the program did not", ea + i); s.say = b; } } }
            if (!end.empty()) put_back(j.ls.data(), [&](u32 at, u32 size) { for (u32 i = 0; i < size; i += 4) { const u32 a = ld32(t.ls + at + i), b = ld32(end.data() + at + i); if (a == b) continue; float x, y; memcpy(&x, &a, 4); memcpy(&y, &b, 4); const double off = std::fabs((double)x - y), big = std::max(std::fabs((double)x), std::fabs((double)y));
                if (std::isfinite(x) && std::isfinite(y) && off <= part * big) { s.worst = std::max(s.worst, off / big); continue; } if (!wrong++ && s.say.empty()) { char c[96]; snprintf(c, sizeof c, " leaves %08X at %05X of the local store, not %08X", a, at + i, b); s.say = c; } } });
            if (!seen_now.empty()) for (auto [a, n] : unread) for (u32 i = 0; i < n; i++) if (const auto b = seen_now.find(a + i & ~127u); b != seen_now.end()) b->second[a + i & 127] = seen[a + i & ~127u][a + i & 127];
            for (auto& [ea, b] : seen_now) { const Line& l = m.after.at(ea); const auto& a = seen[ea]; for (u32 i = 0; i < 128; i++) if (l.has(i) && !l.loose(i) && b[i] != a[i] && !wrong++ && s.say.empty()) { char c[120]; snprintf(c, sizeof c, " shows the draw lists %02X at %08X while it runs, not %02X", b[i], ea + i, a[i]); s.say = c; } }
            right &= !wrong; }
        if (least < 1e9) { s.us += least; s.first += first; s.timed++; } s.right += right; s.ours += natively != ours; if (each) printf("%s %u: %s,%s\n", j.program->name, s.jobs - 1, right ? "right" : "wrong", s.say.c_str()); if (why && (!right || (near_ && natively == ours))) printf("%s, job %u, %s:%s\n", j.program->name, s.jobs - 1, natively != ours ? "natively" : "as translated", right ? " right" : s.say.c_str()); if (!said.empty()) s.say = said;
    }
    printf("%-9s %6s %5s  %10s  %12s  %12s  %9s %9s  %8s %8s\n", "program", "entry", "jobs", "same again", "moved", "memory right", "us, least", "us, first", "KB in", "KB out");
    for (auto& [name, s] : sums) { const u32 n = std::max(1u, s.timed); std::string at; for (u32 e : s.entry) { char b[12]; snprintf(b, sizeof b, "%s%X", at.empty() ? "" : ",", e); at += b; } printf("%-9s %6s %5u  %10u  %12u  %5u of %-4u  %9.2f %9.2f  %8.1f %8.1f %s\n", name.c_str(), at.c_str(), s.jobs, s.same, s.moved, s.right, s.jobs, s.us / n, s.first / n, s.in / 1024. / s.jobs, s.out / 1024. / s.jobs, ((s.ours ? " natively " + std::to_string(s.ours) + ";" : std::string()) + (s.took ? [&] { char b[120]; snprintf(b, sizeof b, " in the game %.1f us, %.1f of it waiting, %.0f looks for nothing;", s.took / 10. / s.jobs, s.slept / 10. / s.jobs, (double)s.looks / s.jobs); return std::string(b); }() : std::string()) + (s.unset ? " " + std::to_string(s.unset) + " bytes the program never sets;" : std::string()) + (s.unread ? " " + std::to_string(s.unread / s.jobs) + " bytes a job that nobody reads are not compared;" : "") + (near_ && s.worst > 0 ? " numbers off by at most " + [&] { char b[32]; snprintf(b, sizeof b, "%.1e", s.worst); return std::string(b); }() + ";" : std::string()) + s.say.substr(0, 200)).c_str()); }
    tape_profile::report(); return 0;
}
}
