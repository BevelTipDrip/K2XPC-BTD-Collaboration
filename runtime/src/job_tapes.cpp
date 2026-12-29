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
namespace job_tapes {
static const char* const near_ = getenv("KZ_TAPE_NEAR"); static constexpr u32 PAGE = 4096, PAGES = kSpuLsSize / PAGE; static constexpr char MARK[8] = { 'K', '2', 'X', 'T', 'A', 'P', 'E', '1' };
struct Head { char program[16]; u32 base, target, ret, back; State state; u32 tape, page[PAGES]; }; // on file: this, the context before and after, the tape
struct Kept { Head h{}; SpuContext c, end; std::vector<u8> tape; }; struct Of { u64 seen = 0; std::vector<std::unique_ptr<Kept>> jobs; };
static std::string file; static char one[16]; static u32 every = 97, most = 120; static std::mutex lock; static std::map<std::string, Of> all; static std::vector<std::array<u8, PAGE>> pages; static std::unordered_multimap<u64, u32> by_sum; static bool written;
static void write();
const bool on = [] {
    const char* e = getenv("KZ_JOB_TAPES"); if (!e || !*e) return false; file = e; std::replace(file.begin(), file.end(), ';', ','); if (const size_t k = file.find(','); k != std::string::npos) { sscanf(file.c_str() + k + 1, "%u,%u,%15s", &every, &most, one); file.resize(k); } every = std::max(every, 1u);
    static void (*before)(); before = kz_at_exit; kz_at_exit = [] { write(); if (before) before(); }; return true; }();
static u32 page_of(const u8* p) { // lock held. The local store of most jobs is the same for the most part: each page is kept once
    u64 s = 0; for (u32 i = 0; i < PAGE; i += 8) { u64 v; memcpy(&v, p + i, 8); s = (s ^ v) * 0x9E3779B97F4A7C15ull; s ^= s >> 29; }
    auto [a, b] = by_sum.equal_range(s); for (; a != b; ++a) if (!memcmp(pages[a->second].data(), p, PAGE)) return a->second;
    memcpy(pages.emplace_back().data(), p, PAGE); by_sum.emplace(s, (u32)pages.size() - 1); return (u32)pages.size() - 1;
}
bool due(const SpuThread& t, const SpuProgram& p) { static thread_local std::unordered_map<const SpuProgram*, u32> n; return !t.tape && t.held.empty() && (!*one || !strcmp(one, p.name)) && ++n[&p] % every == 0; }
u32 record(SpuThread& t, const SpuProgram& p, u32 base, u32 target, u32 ret) {
    spu_settle(t); const int loads = t.loads; u8* const mem = t.c.mem; t.loads = 0; t.c.mem = nullptr; // everything goes to the runtime, at once
    auto k = std::make_unique<Kept>(); snprintf(k->h.program, sizeof k->h.program, "%s", p.name); k->h.base = base; k->h.target = target; k->h.ret = ret; k->h.state = { t.res_ea, t.ev_status, t.ev_mask, t.stalled, t.stall_notify, t.out_mbox, t.out_full };
    k->c = t.c; const std::vector<u8> ls(t.ls, t.ls + kSpuLsSize); Tape tape; t.tape = &tape; const u32 back = spu_run(t.c, p, base, target, ret); t.tape = nullptr; k->end = t.c; k->h.back = back; k->tape = std::move(tape.d); k->h.tape = (u32)k->tape.size();
    t.c.mem = mem; t.loads = loads; std::lock_guard g(lock); if (written) return back; Of& o = all[p.name]; const u64 n = o.seen++; size_t at = o.jobs.size(); // each has the same chance to be among those that are kept
    if (at >= most) { static u64 r = 88172645463325252ull; r ^= r << 13; r ^= r >> 7; r ^= r << 17; at = r % (n + 1); if (at >= most) return back; } else o.jobs.emplace_back();
    for (u32 i = 0; i < PAGES; i++) k->h.page[i] = page_of(&ls[i * PAGE]); o.jobs[at] = std::move(k); return back;
}
static void write() {
    std::lock_guard g(lock); if (written) return; written = true; FILE* f = fopen(file.c_str(), "wb"); if (!f) { kz_log("job tapes: cannot write %s", file.c_str()); return; }
    std::vector<u32> place(pages.size(), ~0u), used; u32 jobs = 0; for (auto& [name, o] : all) for (auto& k : o.jobs) { jobs++; for (u32& x : k->h.page) { if (place[x] == ~0u) { place[x] = (u32)used.size(); used.push_back(x); } x = place[x]; } }
    const u32 head[4] = { jobs, (u32)used.size(), (u32)sizeof(Head), (u32)sizeof(SpuContext) }; fwrite(MARK, 8, 1, f); fwrite(head, 16, 1, f); for (u32 x : used) fwrite(pages[x].data(), PAGE, 1, f);
    for (auto& [name, o] : all) for (auto& k : o.jobs) { fwrite(&k->h, sizeof(Head), 1, f); fwrite(&k->c, sizeof(SpuContext), 1, f); fwrite(&k->end, sizeof(SpuContext), 1, f); fwrite(k->tape.data(), 1, k->tape.size(), f); }
    fclose(f); std::string s; char b[64]; for (auto& [name, o] : all) { snprintf(b, sizeof b, " %s %zu of %llu", name.c_str(), o.jobs.size(), (unsigned long long)o.seen * every); s += b; } kz_log("job tapes: %u jobs, %zu MB of local stores, to %s:%s", jobs, used.size() * PAGE >> 20, file.c_str(), s.c_str());
}

// ---- without the game
static std::vector<Job> read(const char* path, const char* only) {
    std::vector<Job> r; FILE* f = fopen(path, "rb"); if (!f) { fprintf(stderr, "cannot open %s\n", path); return r; } char m[8]; u32 h[4];
    if (fread(m, 8, 1, f) != 1 || memcmp(m, MARK, 8) || fread(h, 16, 1, f) != 1 || h[2] != sizeof(Head) || h[3] != sizeof(SpuContext)) { fprintf(stderr, "%s: no tapes, or of another version\n", path); fclose(f); return r; }
    std::vector<std::array<u8, PAGE>> pg(h[1]); if (fread(pg.data(), PAGE, h[1], f) != h[1]) { fclose(f); return r; }
    for (u32 i = 0; i < h[0]; i++) {
        Head k; Job j; if (fread(&k, sizeof k, 1, f) != 1 || fread(&j.c, sizeof j.c, 1, f) != 1 || fread(&j.end, sizeof j.end, 1, f) != 1) break; j.tape.resize(k.tape); if (k.tape && fread(j.tape.data(), 1, k.tape, f) != k.tape) break; if (only && strcmp(only, k.program)) continue;
        j.program = nullptr; for (u32 n = 0; n < kSpuProgramCount; n++) if (!strcmp(kSpuPrograms[n]->name, k.program)) j.program = kSpuPrograms[n]; if (!j.program) continue; j.base = k.base; j.target = k.target; j.ret = k.ret; j.back = k.back; j.state = k.state;
        j.ls.resize(kSpuLsSize); for (u32 n = 0; n < PAGES; n++) memcpy(&j.ls[n * PAGE], pg[k.page[n]].data(), PAGE); r.push_back(std::move(j));
    }
    fclose(f); return r;
}
// The game's memory as the job saw it, and as it left it: by lines of 128 bytes, with a bit for each byte that is known
struct Line { u8 d[128]; u64 known[2] = {}; bool has(u32 i) const { return known[i >> 6] >> (i & 63) & 1; } void set(u32 i, u8 v) { d[i] = v; known[i >> 6] |= 1ull << (i & 63); } };
using Memory = std::unordered_map<u32, Line>;
struct Seen { u32 at, n; const u8* d; bool atomic; };
struct Image { Memory before, after; std::vector<u32> answers; std::unordered_set<u32> moved; std::unordered_map<u32, std::vector<Seen>> others; u32 puts = 0, gets = 0, steps = 0; }; // moved: lines that somebody else changed while the job ran (lists of the job manager, buffers that several fill). others: what it found there, one look after another
static Image image_of(const Job& j) {
    Image m; const u8* p = j.tape.data(), * end = p + j.tape.size();
    auto wrote = [&](u32 ea, const u8* d, u32 n) { for (u32 i = 0; i < n; i++) m.after[ea + i & ~127u].set(ea + i & 127, d[i]); m.puts += n; };
    auto saw = [&](u32 ea, const u8* d, u32 n) { m.gets += n; for (u32 i = 0; i < n; i++) { const u32 l = ea + i & ~127u, k = ea + i & 127; if (auto a = m.after.find(l); a != m.after.end() && a->second.has(k)) { if (a->second.d[k] != d[i]) { m.moved.insert(l); a->second.d[k] = d[i]; } continue; } Line& b = m.before[l]; if (b.has(k)) { if (b.d[k] != d[i]) m.moved.insert(l); } else b.set(k, d[i]); } };
    while (p + 16 <= end) {
        u32 h[4]; memcpy(h, p, 16); const u8* d = p + 16; p = d + h[3]; m.steps++;
        if (h[0] == 1 || h[0] == 6) saw(h[2], d, h[3]); else if (h[0] == 4 || h[0] == 5) wrote(h[2], d, h[3]); else if (h[0] == 2) { u32 q[4]; memcpy(q, p, 16); u32 s = 1; if (q[0] == 3) memcpy(&s, p + 16, 4); if (!s) wrote(h[2], d, h[3]); } // done: the line is as it put it
        else if (h[0] == 9) { u32 v; memcpy(&v, d, 4); m.answers.push_back(v); }
    }
    // A conditional store that failed is not made again here: it succeeds at once, on what the job found when it looked again. So what it had found before is left out.
    if (!m.moved.empty()) for (p = j.tape.data(); p + 16 <= end;) {
        u32 h[4]; memcpy(h, p, 16); const u8* d = p + 16; p = d + h[3];
        if (h[0] == 1 || h[0] == 6) { for (u32 l = h[2] & ~127u; l < h[2] + h[3]; l += 128) if (m.moved.contains(l)) { const u32 a = std::max(l, h[2]), b = std::min(l + 128, h[2] + h[3]); m.others[l].push_back({ a - l, b - a, d + (a - h[2]), h[0] == 1 }); } }
        else if (h[0] == 2 && m.moved.contains(h[2])) { u32 q[4], s = 1; memcpy(q, p, 16); if (q[0] == 3) memcpy(&s, p + 16, 4); auto& o = m.others[h[2]]; if (s && !o.empty() && o.back().atomic) o.pop_back(); }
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
struct Looks { u32 line, n; const std::vector<Seen>* at; u32 key() const { return line >> 7 & 0xFFFF; } }; static std::vector<Looks> looks; static u16 first_of[65536]; // by key. The time counts, and most looks are at lines that nobody else changed
static void others_did(u32 ea, u32 size) { // the memory as the others had made it when the job looked there for the n-th time
    for (u32 l = ea & ~127u; l < ea + size; l += 128) if (u32 k = first_of[l >> 7 & 0xFFFF]) for (Looks* o = &looks[k - 1], * end = looks.data() + looks.size(); o != end && o->key() == (l >> 7 & 0xFFFF); o++) if (o->line == l) { if (o->n < o->at->size()) { const Seen& s = (*o->at)[o->n++]; memcpy(g_mem + l + s.at, s.d, s.n); } break; }
}
static void with_others(SpuThread& t, bool on) {
    const bool any = on && !current->others.empty(); looks.clear(); memset(first_of, 0, sizeof first_of); if (any) { for (auto& [l, s] : current->others) looks.push_back({ l, 0, &s }); std::sort(looks.begin(), looks.end(), [](const Looks& a, const Looks& b) { return a.key() < b.key(); }); }
    for (u32 k = (u32)looks.size(); k--;) first_of[looks[k].key()] = (u16)(k + 1); t.others = line_others = any ? others_did : nullptr; if (any) t.c.mem = nullptr;
}
static std::unordered_map<u32, Line> loose; static void never_set(u32 ea, u32 size) { for (u32 i = ea; i < ea + size; i++) loose[i & ~127u].set(i & 127, 0); } // Job::unset
static u32 outside; static bool outside_put; // where a native job read or wrote that it had no business to
#ifdef _WIN32
static int asks(EXCEPTION_POINTERS* e) { const auto& x = *e->ExceptionRecord; if (x.ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH; outside = (u32)(x.ExceptionInformation[1] - (u64)g_mem); outside_put = x.ExceptionInformation[0] != 0; return EXCEPTION_EXECUTE_HANDLER; }
static int native_job(SpuThread& t, const Job& j) { spu_bind(nullptr); int r; __try { r = native::job(t, *j.program, j.base, j.target); } __except (asks(GetExceptionInformation())) { r = -1; } spu_bind(&t); return r; }
#else
static int native_job(SpuThread& t, const Job& j) { return native::job(t, *j.program, j.base, j.target); }
#endif
static u32 natively; static u32 run(SpuThread& t, const Job& j) { if (near_) if (const int r = native_job(t, j)) { if (r < 0) throw Left(); natively++; return j.back; } return spu_run(t.c, *j.program, j.base, j.target, j.ret); }
static void lock_pages(const Image& m, bool on) { // what the program did not write, the new one must not write either
    std::unordered_map<u32, bool> p; for (auto& [ea, l] : m.before) p.try_emplace(ea >> 12, false); for (auto& [ea, l] : m.after) p[ea >> 12] = true; DWORD was; for (auto& [k, w] : p) if (!w) VirtualProtect(g_mem + ((u64)k << 12), 4096, on ? PAGE_READONLY : PAGE_READWRITE, &was);
}
// The job's buffers that the job manager puts back into memory after it: what a job leaves there is not on its tape, so it is held against what the translated program leaves. (Its lists: for each of two jobs 16 words from DF0, which buffer
// set, how large, where it starts; at EB0 what is in each buffer: flags, size, address.)
template <class F> static void put_back(const u8* ls, F f) { const auto w = [&](u32 a) { return ld32((u8*)ls + a); }; const u32 set = w(0x12E0); if (set < 3) for (u32 k = 1; k < 16; k++) if (const u32 e = w(0xDF0 + set * 64 + k * 4)) { const u32 d = w(0xEB0 + (e & 0xFF) * 8), at = ls[0x11B0 + (e & 0xFF)] * (e >> 16 & 0xFF) + (e >> 24) << 10, size = (d & 0x3FFF00) >> 4; if (d & 0x20000000 && at + size <= kSpuLsSize) f(at, size); } }
int play(int argc, char** argv) {
    const char* only = argc > 3 ? argv[3] : nullptr; const std::vector<Job> jobs = read(argv[2], only); if (jobs.empty()) return 1; Stage* const stage = stage_new(); const u32 rounds = [] { const char* e = getenv("KZ_ROUNDS"); return e ? std::max(1, atoi(e)) : 12; }();
    const bool each = getenv("KZ_TAPE_EACH"), cold = getenv("KZ_TAPE_COLD"); const double part = near_ ? atof(near_) : 0; struct Sum { double worst = 0; u32 ours = 0, jobs = 0, same = 0, moved = 0, right = 0, timed = 0, free = 0; double us = 0, first = 0; u64 in = 0, out = 0; std::vector<u32> entry; std::string say; }; std::map<std::string, Sum> sums;
    for (const Job& j : jobs) {
        Sum& s = sums[j.program->name]; s.jobs++; if (const u32 e = j.target - j.base; std::find(s.entry.begin(), s.entry.end(), e) == s.entry.end()) s.entry.push_back(e);
        if (!near_) { SpuThread& t = stage_set(*stage, j, nullptr); Tape tape; tape.d = j.tape; tape.replay = tape.strict = true; t.tape = &tape; t.c.mem = nullptr; u32 back = ~0u; try { back = spu_run(t.c, *j.program, j.base, j.target, j.ret); } catch (Left&) {} t.tape = nullptr;
          bool regs = true; for (u32 k = 80; k < 128; k++) regs &= !memcmp(&t.c.r[k], &j.end.r[k], 16); const bool same = !tape.lost && tape.at == tape.d.size() && !tape.other && back == j.back && regs; s.same += same; if (!same && s.say.empty()) s.say = " again:" + (tape.say.empty() ? std::string(regs ? " ends early" : " other registers") : tape.say); }
        const Image m = image_of(j); s.in += m.gets; s.out += m.puts; s.moved += !m.moved.empty();
        current = &m; double least = 1e9, first = 0; bool right = true; const u32 ours = natively; std::vector<u8> end; // the local store after the translated program
        if (near_) { lay_out(m); SpuThread& t = stage_set(*stage, j, &m.answers); t.c.mem = nullptr; t.guard = guard; steps = strange = 0; if (t.res_ea) { if (m.before.contains(t.res_ea)) t.res_ver = line_read(t.res_ea, t.res_data); else t.res_ea = 0; } with_others(t, true); try { spu_run(t.c, *j.program, j.base, j.target, j.ret); end.assign(t.ls, t.ls + kSpuLsSize); } catch (Left&) {} with_others(t, false); t.guard = nullptr; }
        for (u32 k = 0; k < rounds; k++) {
            lay_out(m); SpuThread& t = stage_set(*stage, j, &m.answers); if (t.res_ea) { if (const auto l = m.before.find(t.res_ea); l != m.before.end() && l->second.known[0] == ~0ull && l->second.known[1] == ~0ull) t.res_ver = line_read(t.res_ea, t.res_data); else t.res_ea = 0; } // a line it was watching
            if (!k) { // once with care: a job that goes another way than on the tape may ask for anything
                t.c.mem = nullptr; t.guard = guard; bool left = false; strange = outside = steps = 0; const bool lock = near_ && m.moved.empty(); if (lock) lock_pages(m, true); with_others(t, true); loose.clear(); native::job_unset = never_set; try { run(t, j); } catch (Left&) { left = true; } native::job_unset = nullptr; with_others(t, false); if (lock) lock_pages(m, false); t.guard = nullptr;
                if (left) { right = false; if (s.say.empty()) { char b[96]; if (outside) snprintf(b, sizeof b, " %s %08X, which the program did not", outside_put ? "writes to" : "reads", outside); else if (!strange) snprintf(b, sizeof b, " waits for what somebody else did"); else snprintf(b, sizeof b, " asks for %08X, which is not on the tape", strange); s.say = b; } break; }
                lay_out(m); stage_set(*stage, j, &m.answers); if (t.res_ea) { if (m.before.contains(t.res_ea)) t.res_ver = line_read(t.res_ea, t.res_data); else t.res_ea = 0; }
            }
            if (cold && !k) { for (const Memory* w : { &m.before, &m.after }) for (auto& [ea, l] : *w) { _mm_clflush(g_mem + ea); _mm_clflush(g_mem + ea + 64); } _mm_mfence(); }
            with_others(t, true); const auto t0 = std::chrono::steady_clock::now(); const u32 back = run(t, j); const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count(); with_others(t, false);
            if (!k) first = us; least = std::min(least, us); if (k) continue; right = back == j.back; if (!right && s.say.empty()) s.say = " returns to another place";
            u32 wrong = 0; for (auto& [ea, l] : m.after) { const u8* g = page_at(ea); const auto free = loose.find(ea); for (u32 i = 0; i < 128; i++) if (l.has(i) && free != loose.end() && free->second.has(i)) s.free++; else if (l.has(i) && g[i] != l.d[i]) {
                if (near_) { const u32 w = i & ~3u; bool all4 = true; for (u32 q = 0; q < 4; q++) all4 &= l.has(w + q); u32 a = ld32((u8*)g + w), b = ld32((u8*)l.d + w); float x, y; memcpy(&x, &a, 4); memcpy(&y, &b, 4); const double off = std::fabs((double)x - y), big = std::max(std::fabs((double)x), std::fabs((double)y)); // a number, a little off?
                    if (all4 && std::isfinite(x) && std::isfinite(y) && off <= part * big) { s.worst = std::max(s.worst, big > 0 ? off / big : 0); i = w + 3; continue; } }
                if (wrong++ || !s.say.empty()) continue; char b[96]; snprintf(b, sizeof b, " leaves %08X at %08X, not %08X", ld32((u8*)g + (i & ~3u)), ea + (i & ~3u), ld32((u8*)l.d + (i & ~3u))); s.say = b; } }
            for (auto& [ea, l] : m.before) { if (m.moved.contains(ea)) continue; const u8* g = page_at(ea); const auto a = m.after.find(ea); for (u32 i = 0; i < 128; i++) if (l.has(i) && g[i] != l.d[i] && !(a != m.after.end() && a->second.has(i))) { if (!wrong++ && s.say.empty()) { char b[96]; snprintf(b, sizeof b, " writes to %08X, which the program did not", ea + i); s.say = b; } } }
            if (!end.empty()) put_back(j.ls.data(), [&](u32 at, u32 size) { for (u32 i = 0; i < size; i += 4) { const u32 a = ld32(t.ls + at + i), b = ld32(end.data() + at + i); if (a == b) continue; float x, y; memcpy(&x, &a, 4); memcpy(&y, &b, 4); const double off = std::fabs((double)x - y), big = std::max(std::fabs((double)x), std::fabs((double)y));
                if (std::isfinite(x) && std::isfinite(y) && off <= part * big) { s.worst = std::max(s.worst, off / big); continue; } if (!wrong++ && s.say.empty()) { char c[96]; snprintf(c, sizeof c, " leaves %08X at %05X of the local store, not %08X", a, at + i, b); s.say = c; } } });
            right &= !wrong; }
        if (least < 1e9) { s.us += least; s.first += first; s.timed++; } s.right += right; s.ours += natively != ours; if (each) printf("%s %u: %s,%s\n", j.program->name, s.jobs - 1, right ? "right" : "wrong", s.say.c_str()), s.say.clear();
    }
    printf("%-9s %6s %5s  %10s  %12s  %12s  %9s %9s  %8s %8s\n", "program", "entry", "jobs", "same again", "moved", "memory right", "us, least", "us, first", "KB in", "KB out");
    for (auto& [name, s] : sums) { const u32 n = std::max(1u, s.timed); std::string at; for (u32 e : s.entry) { char b[12]; snprintf(b, sizeof b, "%s%X", at.empty() ? "" : ",", e); at += b; } printf("%-9s %6s %5u  %10u  %12u  %5u of %-4u  %9.2f %9.2f  %8.1f %8.1f %s\n", name.c_str(), at.c_str(), s.jobs, s.same, s.moved, s.right, s.jobs, s.us / n, s.first / n, s.in / 1024. / s.jobs, s.out / 1024. / s.jobs, ((s.ours ? " natively " + std::to_string(s.ours) + ";" : std::string()) + (near_ && s.worst > 0 ? " numbers off by at most " + [&] { char b[32]; snprintf(b, sizeof b, "%.1e", s.worst); return std::string(b); }() + ";" : std::string()) + (s.free ? " " + std::to_string(s.free / s.jobs) + " bytes a job left out, which the program never sets;" : std::string()) + s.say.substr(0, 200)).c_str()); }
    return 0;
}
}
