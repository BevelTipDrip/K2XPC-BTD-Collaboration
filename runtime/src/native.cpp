// See native.h.
#include "native.h"
#include "hle.h"
#include "gcm.h"
#include "replace.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
using namespace kz;

namespace native {
namespace {
struct Slot { Function f; bool on; std::atomic<u64> calls{ 0 }, compared{ 0 }, near_{ 0 }, wrong{ 0 }, left{ 0 }, mine{ 0 }, theirs{ 0 }; std::atomic<bool> said{ false }, elsewhere{ false }; };
constexpr u32 ROOM = 64; Slot* slots[ROOM]; u32 slot_count; SpuFn original[ROOM]; // filled before main; the translated functions, once this has taken their place
const u32 every = [] { const char* e = getenv("KZ_NATIVE_CHECK"); return e ? (u32)std::max(atoi(e), 0) : 0u; }();
thread_local bool in_original;
const struct { u64 t = __rdtsc(), ns = gcm_time_ns(); double us(double ticks) const { return ticks * (gcm_time_ns() - ns) / 1e3 / (double)(__rdtsc() - t); } } start; // ticks of the processor's counter in microseconds

struct Sent { u32 ea; std::vector<u8> bytes; }; thread_local std::vector<Sent>* sent;
bool caught(SpuThread& t, bool put, u32 lsa, u32 ea, u32 size) { if (!put) return false; sent->push_back({ ea, std::vector<u8>(t.ls + lsa, t.ls + lsa + size) }); return true; } // what ours would have written

int differs(const Part& p, const u8* a, const u8* b, u32& at) { // 0 the same, 1 near enough, 2 not
    int worst = 0;
    if (p.how == Part::FLOATS) {
        auto f = [](const u8* q) { const u32 w = ld32((u8*)q); float v; memcpy(&v, &w, 4); return v; }; float most = 0; for (u32 i = 0; i + 4 <= p.size; i += 4) most = std::max(most, std::fabs(f(b + p.at + i)));
        for (u32 i = 0; i + 4 <= p.size; i += 4) { const float x = f(a + p.at + i), y = f(b + p.at + i); if (x == y || !memcmp(a + p.at + i, b + p.at + i, 4)) continue; const int d = std::fabs(x - y) <= p.near * most ? 1 : 2; if (d > worst) worst = d, at = p.at + i; }
    } else for (u32 i = 0; i < p.size; i++) if (a[p.at + i] != b[p.at + i]) { const int d = p.how == Part::BYTES && std::abs((int)a[p.at + i] - (int)b[p.at + i]) <= (int)p.near ? 1 : 2; if (d > worst) worst = d, at = p.at + i; }
    return worst;
}
bool compare(Slot& s, Call& a) {
    SpuThread& t = a.t; static thread_local std::vector<u8> before(kSpuLsSize), ours(kSpuLsSize); static thread_local SpuVec regs[128]; memcpy(before.data(), t.ls, kSpuLsSize); memcpy(regs, a.c.r, sizeof regs); const SpuMfcParams mfc = a.c.mfc;
    Parts parts; s.f.results(a, parts); const u32 sp = a.word(1) & kSpuLsMask, ret = a.word(0) & kSpuLsMask & ~3u;
    std::vector<Sent> out; sent = &out; const auto dma = t.dma; t.dma = caught; u64 c0 = __rdtsc(); const bool done = s.f.run(a); const u64 c1 = __rdtsc(); t.dma = dma; sent = nullptr;
    memcpy(ours.data(), t.ls, kSpuLsSize); memcpy(t.ls, before.data(), kSpuLsSize); memcpy(a.c.r, regs, sizeof regs); a.c.mfc = mfc; if (!done) { if (const u64 k = ++s.left; k >= 1000 && !(k & k - 1)) kz_log("KZ_NATIVE_CHECK: %s: %llu calls left to the original, %llu compared", s.f.name, (unsigned long long)k, (unsigned long long)s.compared.load()); return false; }
    const u64 c2 = __rdtsc(); in_original = true; const u32 pc = spu_call_flow(a.c, t.ls, a.c.program->fns[a.c.program->index[(s.f.pc - a.c.program->text_base) / 4] - 1], s.f.pc, ret); in_original = false; const u64 c3 = __rdtsc(); a.c.r[0] = regs[0];
    if (pc != ret) spu_die(t, "KZ_NATIVE_CHECK: %s came back to %X, not %X", s.f.name, pc, ret);
    s.mine += c1 - c0; s.theirs += c3 - c2; int worst = 0; u32 at = 0; for (auto& p : parts) worst = std::max(worst, differs(p, ours.data(), t.ls, at));
    for (auto& o : out) if (memcmp(g_mem + o.ea, o.bytes.data(), o.bytes.size())) { const int d = differs({ Part::BYTES, 0, (u32)o.bytes.size(), 1 }, o.bytes.data(), g_mem + o.ea, at); if (d > worst) worst = d; }
    if (!s.elsewhere.load(std::memory_order_relaxed)) { // once: where else in the local store the two differ
        std::vector<bool> known(kSpuLsSize / 16); for (auto& p : parts) for (u32 i = p.at / 16; i <= (p.at + p.size - 1) / 16; i++) known[i] = true; for (u32 i = (sp - s.f.stack & kSpuLsMask) / 16; i != sp / 16; i = (i + 1) % (kSpuLsSize / 16)) known[i] = true;
        std::string e; char b[32]; u32 n = 0; for (u32 i = 0; i < kSpuLsSize / 16; i++) if (!known[i] && memcmp(ours.data() + i * 16, t.ls + i * 16, 16)) { u32 j = i; while (j + 1 < kSpuLsSize / 16 && !known[j + 1] && memcmp(ours.data() + (j + 1) * 16, t.ls + (j + 1) * 16, 16)) j++; if (n++ < 8) { snprintf(b, sizeof b, " %X-%X", i * 16, j * 16 + 15); e += b; } i = j; }
        if (n && !s.elsewhere.exchange(true)) kz_log("KZ_NATIVE_CHECK: %s: the original also writes%s (%u places)", s.f.name, e.c_str(), n);
    }
    const u64 n = ++s.compared; if (worst == 1) s.near_++; else if (worst == 2) { const u64 w = ++s.wrong; if (w <= 8 || !(w & w - 1)) kz_log("KZ_NATIVE_CHECK: %s: different at %05X: %08X, not %08X (r3 %08X r4 %08X r5 %08X)", s.f.name, at, ld32(ours.data() + (at & ~3u)), ls32(t, at & ~3u), spu_word0(regs[3]), spu_word0(regs[4]), spu_word0(regs[5])); }
    if (n >= 1000 && !(n & n - 1)) kz_log("KZ_NATIVE_CHECK: %s: %llu calls compared, %llu near, %llu wrong, %llu left to the original; %.2f us, the original %.2f", s.f.name, (unsigned long long)n, (unsigned long long)s.near_.load(), (unsigned long long)s.wrong.load(), (unsigned long long)s.left.load(), start.us((double)s.mine / n), start.us((double)s.theirs / n));
    return true;
}
}
Add::Add(const Function& f) {
    const char* e = getenv(f.setting); if (slot_count == ROOM) { fprintf(stderr, "native.cpp: no room for %s\n", f.name); abort(); } auto* s = new Slot; s->f = f; s->on = e && *e && *e != '0'; slots[slot_count++] = s;
}
bool originals() { return in_original; }
thread_local int aside;
}

// ---- how a program comes here: the first bytes of the translated function become a jump (replace.h), so a function that is new here needs no new game code
namespace native {
namespace {
int fill() { return aside == 2 ? 0x5B : 0xD3; } // two kinds: what lies there already may be one of them
void rubbish(SpuThread& t, SpuContext& c) { // free room: from the end of the image to the stack, and what the physics' programs have not given out (where that is: two words, from and to)
    const u32 sp = spu_word0(c.r[1]) & kSpuLsMask, end = c.program->link_base + c.program->mem_size; if (sp > end) memset(t.ls + end, fill(), sp - end);
    if (const u32 room = !strcmp(c.program->name, "elf01") ? 0x27230 : !strcmp(c.program->name, "elf00") ? 0x18FC0 : 0) if (const u32 from = ls32(t, room), to = ls32(t, room + 16); from >= 0x4000 && from < to && to <= kSpuLsSize) memset(t.ls + from, fill(), to - from);
}
bool here(Slot& s, SpuContext& c) {
    SpuThread& t = *(SpuThread*)c.user; if (aside) return false; if (in_original || t.touch || t.tape) return false; // (touch: the recorder of transfers sees the program's own. tape: what it reads where it lies would not be on it)
    if (!s.said.load(std::memory_order_relaxed) && !s.said.exchange(true) && *s.f.name) kz_log("%s=1: %s natively%s", s.f.setting, s.f.name, every && s.f.results ? ", compared" : ""); Call a{ c, t, t.ls };
    return every && s.f.results && !sent && s.calls++ % every == 0 ? compare(s, a) : s.f.run(a);
}
template <u32 N> u32 door(SpuContext& c, u8* ls, u32 pc) {
    Slot& s = *slots[N]; if (pc != s.f.pc) return original[N](c, ls, pc); // (a program may also come back into the middle of it)
    if (aside >= 2) { // free room is overwritten, and what the caller keeps in registers: the function puts them on its stack and brings them back, and may not look at them
        rubbish(*(SpuThread*)c.user, c); alignas(64) SpuVec kept[48]; memcpy(kept, &c.r[80], sizeof kept); memset((void*)&c.r[80], fill(), sizeof kept); pc = original[N](c, ls, pc); memcpy(&c.r[80], kept, sizeof kept); rubbish(*(SpuThread*)c.user, c); memset((void*)&c.r[4], fill(), 76 * sizeof c.r[4]); return pc; } // (after it, too: what it leaves in free room and in the registers of a callee is not a result)
    return here(s, c) ? spu_word0(c.r[0]) & kSpuLsMask & ~3u : original[N](c, ls, pc);
}
template <u32... N> constexpr std::array<SpuFn, sizeof...(N)> all_doors(std::integer_sequence<u32, N...>) { return { &door<N>... }; }
constexpr auto doors = all_doors(std::make_integer_sequence<u32, ROOM>());
}
// ---- whole jobs
static constinit Whole wholes[ROOM]{}; static bool whole_on[ROOM]; static u32 whole_count; // constinit: filled before main, also from files that come before this one; set up at run time it would put from and to back to their defaults there
AddJob::AddJob(const Whole& w) { if (whole_count == ROOM) return; const char* e = getenv(w.setting); whole_on[whole_count] = e && *e >= '1' && *e <= '9'; wholes[whole_count++] = w; }
u32 Job::manager(u32 slot, std::initializer_list<u32> args) {
    u32 k = 3; for (u32 a : args) c.r[k++] = spu_pref(a); c.r[0] = spu_pref(HERE); t.ext(t, ls32(context + slot) & kSpuLsMask & ~3u); return word(3);
}
u32 Job::next(bool (*wanted)(const u8*, u32, void*), void* what) { // docs/SPURS.md, WWS job manager: +3C the entries, {length of the commands, 1} and where they are; +70 how many the main thread has announced, +72 how many are taken
    const u32 list = ls32(0x13F0); if (!list || list & 127 || ::ld32(g_mem + list + 8) != 3) return 0; auto& word = *(u32*)(g_mem + list + 0x70);
    for (;;) { // until one is this worker's: several look at the same time, and who comes second looks at the one behind
        u32 was = std::atomic_ref<u32>(word).load(std::memory_order_acquire); const u32 taken = _byteswap_ulong(was) & 0xFFFF; if (taken >= 0x4000) return 0; const u32 at = ::ld32(g_mem + list + 0x3C) + taken * 8; if (t.guard) t.guard(at, 8);
        const u64 e = _byteswap_uint64(std::atomic_ref<u64>(*(u64*)(g_mem + at)).load(std::memory_order_acquire)); const u32 commands = (u32)e, size = (u32)(e >> 48); if (!commands || (e >> 32 & 0xFFFF) != 1 || size > 0xFFF) return 0;
        if (t.guard) t.guard(commands, size); if (!wanted(g_mem + commands, size, what)) return 0; bool mine = false; // (the main thread announces in the same word, with a reservation of its own)
        line_update(list, [&](u8*) { std::atomic_ref<u32> w(word); was = w.load(); while ((_byteswap_ulong(was) & 0xFFFF) == taken) if (w.compare_exchange_weak(was, _byteswap_ulong(_byteswap_ulong(was) + 1))) return mine = true; return false; }); if (mine) return commands;
    }
}
bool takes(const SpuProgram& p) { for (u32 k = 0; k < whole_count; k++) if (whole_on[k] && !strcmp(p.name, wholes[k].program)) return true; return false; }
bool image(const SpuProgram& p, u32& from, u32& to) { for (u32 k = 0; k < whole_count; k++) if (whole_on[k] && wholes[k].to != ~0u && !strcmp(p.name, wholes[k].program)) { from = wholes[k].from; to = wholes[k].to; return true; } return false; }
bool Reasons::done(const char* why) {
    if (!why) return true; for (auto& o : of) { const char* is = nullptr; if (o.why.compare_exchange_strong(is, why) || is == why) { o.n++; break; } }
    if (const u32 n = ++all; !(n & n - 1)) { std::string t; for (auto& o : of) if (const char* w = o.why.load()) t += std::string(t.empty() ? " " : ", ") + std::to_string(o.n.load()) + " " + w; kz_log("%s: %u left to the program:%s", setting, n, t.c_str()); }
    return false;
}
const Whole* whole(const SpuProgram& p, u32 entry) { for (u32 k = 0; k < whole_count; k++) if (whole_on[k] && entry == wholes[k].entry && !strcmp(p.name, wholes[k].program)) return &wholes[k]; return nullptr; }
bool run(const Whole& w, SpuThread& t, u32 base) {
    static std::atomic<bool> said[ROOM]; if (auto& s = said[&w - wholes]; !s.load(std::memory_order_relaxed) && !s.exchange(true)) kz_log("%s=1: %s, whole jobs", w.setting, w.name);
    alignas(64) SpuVec kept[50]; memcpy(kept, &t.c.r[80], 48 * sizeof(SpuVec)); kept[48] = t.c.r[0]; kept[49] = t.c.r[1]; Job j(t, base); if (!w.run(j)) { if (t.c.r[0][0] != kept[48][0] || memcmp(&t.c.r[80], kept, 48 * sizeof(SpuVec))) spu_die(t, "native: %s was given back, but not as it came", w.name); return false; }
    memcpy(&t.c.r[80], kept, 48 * sizeof(SpuVec)); t.c.r[0] = kept[48]; t.c.r[1] = kept[49]; return true;
}
bool job(SpuThread& t, const SpuProgram& p, u32 base, u32 target) { const Whole* const w = whole(p, target - base); return w && run(*w, t, base); }

void install() {
    for (u32 k = 0; k < slot_count; k++) {
        Slot& s = *slots[k]; if (!s.on) continue; const SpuProgram* p = nullptr; for (u32 i = 0; i < kSpuProgramCount; i++) if (!strcmp(kSpuPrograms[i]->name, s.f.program)) p = kSpuPrograms[i];
        const SpuFn fn = p ? spu_lookup(*p, 0, s.f.pc) : nullptr; if (fn) original[k] = (SpuFn)replace_function((void*)fn, (void*)doors[k]);
        if (!original[k]) { s.on = false; kz_log("%s=1: %s cannot be put in its place; the translated one runs", s.f.setting, s.f.name); }
    }
}
}
