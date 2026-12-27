// See native.h.
#include "native.h"
#include "hle.h"
#include "gcm.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
using namespace kz;

namespace native {
namespace {
struct Slot { Function f; bool on; std::atomic<const SpuProgram*> program{ nullptr }; std::atomic<u64> calls{ 0 }, compared{ 0 }, near_{ 0 }, wrong{ 0 }, left{ 0 }, mine{ 0 }, theirs{ 0 }; std::atomic<bool> said{ false }, elsewhere{ false }; };
Slot* table[64][4]; // by address; few functions, filled before main
const u32 every = [] { const char* e = getenv("KZ_NATIVE_CHECK"); return e ? (u32)std::max(atoi(e), 0) : 0u; }();
thread_local bool in_original;
const struct { u64 t = __rdtsc(), ns = gcm_time_ns(); double us(double ticks) const { return ticks * (gcm_time_ns() - ns) / 1e3 / (double)(__rdtsc() - t); } } start; // ticks of the processor's counter in microseconds
u32 row(u32 pc) { return pc * 0x9E3779B1u >> 26; }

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
    const char* e = getenv(f.setting); auto* s = new Slot; s->f = f; s->on = e && *e && *e != '0'; for (auto& p : table[row(f.pc)]) if (!p) { p = s; return; } // (four with one hash: make the table larger)
    fprintf(stderr, "native.cpp: no room for %s\n", f.name); abort();
}
bool originals() { return in_original; }
}

bool kz::spu_replaced(SpuContext& c, uint32_t pc) {
    using namespace native; const SpuProgram* const program = c.program;
    for (Slot* s : table[row(pc)]) {
        if (!s) return false; if (s->f.pc != pc) continue; const SpuProgram* p = s->program.load(std::memory_order_relaxed); if (p != program) { if (p || strcmp(s->f.program, program->name)) continue; s->program = program; }
        SpuThread& t = *(SpuThread*)c.user; if (!s->on || in_original || t.touch) return false; // (touch: the recorder of transfers sees the program's own)
        if (!s->said.load(std::memory_order_relaxed) && !s->said.exchange(true)) kz_log("%s=1: %s natively%s", s->f.setting, s->f.name, every && s->f.results ? ", compared" : ""); Call a{ c, t, t.ls };
        return every && s->f.results && !sent && s->calls++ % every == 0 ? compare(*s, a) : s->f.run(a);
    }
    return false;
}
