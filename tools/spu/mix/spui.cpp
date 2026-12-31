// scratch: plays taped SPU jobs in an interpreter; counts, traces, dumps
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <algorithm>
#include <array>
#include "kz/spu_ops.h"
using namespace kz; using namespace kz::spu; typedef uint32_t u32; typedef uint8_t u8; typedef uint64_t u64;
struct Dec { u32 op, name, form; };
#include "ops.inc"
struct Insn { u8 op, form, rt, ra, rb, rc; bool ok; int imm; u32 tgt; };
struct Head { char program[16]; u32 base, target, ret, back; u32 state[7]; u32 tape, page[64]; };
struct Job { Head h; SpuContext c, end; std::vector<u8> tape, ls; };
static std::vector<u8> tape; static size_t at; static u32 atomic_status, tag_mask; static u64 steps; static bool verbose; static std::vector<std::array<u32, 5>> dmas;
static u32 cur_pc; static u32 ev_status, ev_mask, stalled, stall_notify, srr0; struct Cmd { u32 op, lsa, eal, size, tag; }; static std::vector<Cmd> held;
[[noreturn]] static void die(SpuContext& c, u32 pc, const char* w) { printf("DIE at %05X: %s (step %llu)\n", pc, w, steps); fflush(stdout); throw 1; }
static u8* take(SpuContext& c, u32 kind, u32 n) { u32 h[4]; if (at + 16 > tape.size()) die(c, cur_pc, "tape ends"); memcpy(h, &tape[at], 16); if (h[0] != kind || h[3] != n) { printf("tape has %u %X %X %u, want %u %u\n", h[0], h[1], h[2], h[3], kind, n); die(c, cur_pc, "other than tape"); } u8* p = &tape[at + 16]; at += 16 + n; return p; }
static u32 img = 27; static std::map<std::pair<u32,u32>, std::pair<u64,u32>> bycode;
static void xfer(SpuContext& c, bool put, u32 lsa, u32 ea, u32 n) { if (!n) return; lsa &= 0x3ffff; dmas.push_back({ put, lsa, ea, n, cur_pc }); u8* p = take(c, put ? 5 : 6, n); if (!put && lsa == 0x8400) img = ea == 0xE4BB00 ? 31 : ea == 0xE30F00 ? 26 : ea == 0xE2FF00 ? 25 : 99; if (put) { if (memcmp(p, c.ls + lsa, n)) { u32 i = 0; while (p[i] == c.ls[lsa + i]) i++; printf("  put differs at %X+%X of %X\n", ea, i, n); } } else memcpy(c.ls + lsa, p, n); }
static bool execute(SpuContext& c, Cmd& m) { if (!(m.op & 4)) { xfer(c, !(m.op & 0x40), m.lsa, m.eal, m.size); return true; }
    while (m.size) { u32 a = m.eal & 0x3ffff, w = __builtin_bswap32(*(u32*)(c.ls + a)), ea = __builtin_bswap32(*(u32*)(c.ls + a + 4)), n = w & 0x7fff; u32 l = n < 16 ? (m.lsa & ~15u) | (ea & 15) : m.lsa; xfer(c, !(m.op & 0x40), l, ea, n); m.lsa = (m.lsa + n + 15) & ~15u; m.eal += 8; m.size -= 8;
        if (w >> 31) { if (getenv("DBG")) printf("stall: tag %u w %08X ea %X from %05X\n", m.tag, w, ea, cur_pc); stalled |= 1u << m.tag; stall_notify |= 1u << m.tag; ev_status |= 2; return false; } } return true; }
static bool held_tag(u32 tag) { for (auto& h : held) if (h.tag == tag) return true; return false; }
namespace kz {
u32 spu_rdch(SpuContext& c, u32 ch) { u32 v = 0; if (ch == 0 || ch == 8 || ch == 29) { memcpy(&v, take(c, 7, 4), 4); return v; } if (ch == 24) return tag_mask & ~stalled; if (ch == 25) { u32 v = stall_notify; stall_notify = 0; return v; } if (ch == 27) return atomic_status; if (ch == 13) return c.int_enabled; if (ch == 11) return ev_mask; die(c, cur_pc, "rdch"); }
u32 spu_rchcnt(SpuContext& c, u32 ch) { if (ch == 25) return stall_notify != 0; if (ch == 0) return (ev_status & ev_mask) != 0; return 1; }
void spu_wrch(SpuContext& c, u32 ch, u32 v) { if (ch == 22) tag_mask = v; else if (ch == 1) ev_mask = v; else if (ch == 2) ev_status &= ~v; else if (ch == 26) { stalled &= ~(1u << (v & 31)); for (size_t i = 0; i < held.size();) { if (held[i].tag != (v & 31)) { i++; continue; } Cmd m = held[i]; if (!execute(c, m)) { held[i] = m; return; } held.erase(held.begin() + i); } } }
void spu_lines_written(u32, u32) {}
void spu_mfc_command(SpuContext& c, u32 cmd) { const auto& p = c.mfc; u32 op = cmd & 0xff;
    if (op == 0xD0) { memcpy(c.ls + (p.lsa & 0x3ff80), take(c, 1, 128), 128); atomic_status = 4; return; }
    if (op == 0xB4) { take(c, 2, 128); memcpy(&atomic_status, take(c, 3, 4), 4); return; }
    if (op == 0xB0) { take(c, 4, 128); atomic_status = 2; return; } if (op == 0xC0) return;
    Cmd m{ op, p.lsa, p.eal, p.size, p.tag }; if (held_tag(m.tag) && (op & 7)) { held.push_back(m); return; } if (!execute(c, m)) held.push_back(m); }
void spu_fatal(const SpuContext& c, u32 pc, const char* w) { die(const_cast<SpuContext&>(c), pc, w); }
}
static u32 rdch_(SpuContext& c, u32 ch) { return spu_rdch(c, ch); }
static u32 rchcnt_(SpuContext& c, u32 ch) { return spu_rchcnt(c, ch); }
static const Dec* find(const Dec* t, size_t n, u32 op) { for (size_t i = 0; i < n; i++) if (t[i].op == op) return &t[i]; return nullptr; }
static int sx(u32 v, int b) { return (int)(v << (32 - b)) >> (32 - b); }
static Insn decode(u32 w, u32 pc) { Insn i{}; i.rt = w & 127; i.ra = w >> 7 & 127; i.rb = w >> 14 & 127; const Dec* d = nullptr; struct T { const Dec* t; size_t n; int sh; } ts[] = { { T4, std::size(T4), 28 }, { T7, std::size(T7), 25 }, { T8, std::size(T8), 24 }, { T9, std::size(T9), 23 }, { T10, std::size(T10), 22 }, { T11, std::size(T11), 21 } };
    for (auto& t : ts) if ((d = find(t.t, t.n, w >> t.sh))) break; if (!d) return i; i.ok = true; i.op = (u8)d->name; i.form = (u8)d->form;
    switch (d->form) { case 6: i.rt = w >> 21 & 127; i.rc = w & 127; break; case 5: i.imm = w >> 7 & 0x3ffff; break; case 4: i.imm = w >> 7 & 0xffff; break; case 3: i.imm = sx(w >> 14 & 0x3ff, 10); break; case 2: i.imm = w >> 14 & 0xff; break; case 1: i.imm = w >> 14 & 127; break; }
    const char* n = op_names[i.op]; if (!strcmp(n, "bra") || !strcmp(n, "brasl") || !strcmp(n, "lqa") || !strcmp(n, "stqa")) i.tgt = i.imm << 2 & 0x3ffff; else i.tgt = pc + (sx(i.imm, 16) << 2) & 0x3ffff; return i; }
// options
static std::vector<u32> watch; // break addresses: print regs
struct Reg { u32 r; char f; };
static void show(const SpuContext& c, u32 k, char f) { alignas(16) u32 w[4]; _mm_store_si128((__m128i*)w, c.r[k]); if (f == 'f') { float x[4]; memcpy(x, w, 16); printf(" r%u=(%.7g %.7g %.7g %.7g)", k, x[3], x[2], x[1], x[0]); } else if (f == 'w') printf(" r%u=%X", k, w[3]); else printf(" r%u=%08X %08X %08X %08X", k, w[3], w[2], w[1], w[0]); }
int main(int argc, char** argv) {
    // spui TAPES PROGRAM MODE [args]   modes: count FILE | dma JOB | calls JOB | at JOB PC r3w,r4f.. [MAX] | dump JOB FILE (ls before, ls after, dmas)
    FILE* f = fopen(argv[1], "rb"); char m[8]; u32 h[4]; fread(m, 8, 1, f); fread(h, 16, 1, f); std::vector<std::array<u8, 4096>> pg(h[1]); fread(pg.data(), 4096, h[1], f); std::vector<Job*> jobs; if (h[2] != sizeof(Head) || h[3] != sizeof(SpuContext)) { printf("sizes %u %zu %u %zu\n", h[2], sizeof(Head), h[3], sizeof(SpuContext)); return 1; }
    for (u32 i = 0; i < h[0]; i++) { auto* j = new (std::align_val_t(64)) Job; fread(&j->h, sizeof(Head), 1, f); fread(&j->c, sizeof(SpuContext), 1, f); fread(&j->end, sizeof(SpuContext), 1, f); if (strcmp(j->h.program, argv[2])) { _fseeki64(f, j->h.tape, SEEK_CUR); operator delete(j, std::align_val_t(64)); continue; } j->tape.resize(j->h.tape); fread(j->tape.data(), 1, j->h.tape, f); j->ls.resize(0x40000); for (u32 n = 0; n < 64; n++) memcpy(&j->ls[n * 4096], pg[j->h.page[n]].data(), 4096); jobs.push_back(j); }
    std::string mode = argv[3]; u32 only = ~0u; if (mode != "count" && mode != "multi") only = atoi(argv[4]); u32 bp = ~0u; std::vector<Reg> regs; u32 maxn = 1000000; std::map<u32, std::vector<Reg>> bps;
    if (mode == "at" || mode == "multi") { // PC:r3w,r4f PC:... [max=N]
        for (int k = mode == "at" ? 5 : 4; k < argc; k++) { if (!strncmp(argv[k], "max=", 4)) { maxn = atoi(argv[k] + 4); continue; } char* e; u32 pc = strtoul(argv[k], &e, 16); auto& v = bps[pc]; if (*e == ':') for (char* t = strtok(e + 1, ","); t; t = strtok(nullptr, ",")) { char ty = t[strlen(t) - 1]; v.push_back({ (u32)atoi(t + (t[0] == 'r')), ty }); } } }
    u8* ls = (u8*)_mm_malloc(0x40000 + 64, 64); std::vector<u32> total(0x10000), injobs(0x10000); std::vector<Insn> code(0x10000); FILE* of = mode == "dump" ? fopen(argv[5], "wb") : nullptr; std::map<u32, std::pair<u32,u32>> snaps; FILE* snf = nullptr; if (mode == "snap") { snf = fopen(argv[5], "wb"); for (int k = 6; k < argc; k++) { char* e; u32 pc = strtoul(argv[k], &e, 16); u32 a = 1, b = 1; if (*e == ':') { a = b = strtoul(e + 1, &e, 10); if (*e == '-') b = strtoul(e + 1, &e, 10); } snaps[pc] = { a, b }; } } FILE* cf = mode == "count" ? fopen(argv[4], "w") : nullptr;
    _mm_setcsr(kSpuMxcsr);
    for (u32 n = 0; n < jobs.size(); n++) { if (only != ~0u && n != only) continue; Job& j = *jobs[n]; memcpy(ls, j.ls.data(), 0x40000); static SpuContext c; c = j.c; c.ls = ls; c.mem = nullptr; c.user = nullptr; c.busy = 0; tape = j.tape; at = 0; steps = 0; dmas.clear(); held.clear(); ev_status = j.h.state[1]; ev_mask = j.h.state[2]; stalled = j.h.state[3]; stall_notify = j.h.state[4]; atomic_status = 0; tag_mask = c.tag_mask; std::vector<u32> cnt(0x10000); std::map<std::pair<u32,u32>, u64> one; if (cf && j.h.target - j.h.base != 0x30) continue; img = 27;
        if (FILE* g = fopen("../wws27.img", "rb")) { fread(ls + 0x4000, 1, 0x38d0 - 0x40, g); fclose(g); } for (u32 k = 0; k < 0x10000; k++) code[k] = decode(__builtin_bswap32(*(u32*)(ls + k * 4)), k * 4);
        if (of) fwrite(ls, 1, 0x40000, of);
        SpuVec* r = c.r; u32 pc = j.h.target, shown = 0; const u32 ret = j.h.ret; int depth = 0; bool bad = false;
        try { while (pc != ret) { if (getenv("PCS") && steps >= (u64)atoi(getenv("PCS")) && steps < (u64)atoi(getenv("PCS")) + 40) printf("%05X r0 %X st %X mask %X\n", pc, w0(r[0]), ev_status, ev_mask); if (++steps > 20000000) die(c, pc, "too long"); cur_pc = pc; if (pc == 0x290) { u32 v; memcpy(&v, take(c, 9, 4), 4); r[3] = pref(v); pc = w0(r[0]) & 0x3fffc; continue; } if (pc == 0x808) break; static u32 hist[64]; static u32 hn; hist[hn++ & 63] = pc; if (pc < 0x200) { for (u32 q = 0; q < 64; q++) printf("%05X ", hist[hn + q & 63]); die(c, pc, "astray"); } Insn live; const bool lv = pc >= 0x3fe00 || (pc >= 0x8400 && pc < 0x1BD00); if (lv) live = decode(__builtin_bswap32(*(u32*)(ls + pc)), pc); const Insn& i = lv ? live : code[pc >> 2]; if (!i.ok) die(c, pc, "undecodable"); cnt[pc >> 2]++; if (snf) if (auto q = snaps.find(pc); q != snaps.end() && cnt[pc >> 2] >= q->second.first && cnt[pc >> 2] <= q->second.second) { u32 w[4] = { pc, cnt[pc >> 2], n, 0 }; fwrite(w, 16, 1, snf); for (int q = 0; q < 128; q++) { alignas(16) u32 v[4]; _mm_store_si128((__m128i*)v, r[q]); u32 z[4] = { v[3], v[2], v[1], v[0] }; fwrite(z, 16, 1, snf); } fwrite(ls, 1, 0x40000, snf); } if (cf) { const bool pl = pc >= 0x8400 && pc < 0x1BD00, m = pc >= 0x4000 && pc < 0x8000; one[{ pl ? img : m ? 27 : 0, pl ? pc - 0x8400 : m ? pc - 0x4000 : pc }]++; } u32 next = pc + 4 & 0x3ffff;
            if (!bps.empty()) if (auto b = bps.find(pc); b != bps.end() && shown < maxn) { shown++; printf("[%u] %05X #%u:", n, pc, cnt[pc >> 2]); for (auto& x : b->second) { if (x.f == 'm') { printf(" @%X:", w0(r[x.r])); for (int q = 0; q < 16; q++) printf(" %08X", __builtin_bswap32(*(u32*)(ls + ((w0(r[x.r]) + q * 4) & 0x3fffc)))); } else if (x.f == 'g') { printf(" @%X:", w0(r[x.r])); for (int q = 0; q < 16; q++) { u32 z = __builtin_bswap32(*(u32*)(ls + ((w0(r[x.r]) + q * 4) & 0x3fffc))); float g; memcpy(&g, &z, 4); printf(" %.6g", g); } } else show(c, x.r, x.f); } printf("\n"); }
            const bool call = mode == "calls" && (i.op == O_brsl || i.op == O_bisl || i.op == O_brasl), back = mode == "calls" && i.op == O_bi && i.ra == 0;
            switch (i.op) { EXEC default: die(c, pc, "op"); }
            if (call) { printf("%*s%05X -> %05X (", depth * 2, "", pc, next); for (u32 k = 3; k < 10; k++) printf("%X ", w0(r[k])); printf(")\n"); depth++; } if (back && depth) { depth--; printf("%*s= %X\n", depth * 2, "", w0(r[3])); }
            if (i.op == O_bi || i.op == O_bisl || i.op == O_iret || i.op == O_biz || i.op == O_binz) { const u32 w = __builtin_bswap32(*(u32*)(ls + pc)); if (i.op == O_iret) next = srr0; if (w >> 18 & 1) { c.int_enabled = 1; if (ev_status & ev_mask) { if (getenv("DBG")) printf("interrupt at %05X status %X mask %X\n", pc, ev_status, ev_mask); srr0 = next; c.int_enabled = 0; next = code[0].tgt; } } else if (w >> 19 & 1) c.int_enabled = 0; }
            pc = next; } } catch (int) { bad = true; }
        if (cf) { for (auto& [k, v] : one) { bycode[k].first += v; bycode[k].second++; } for (u32 k = 0; k < 0x10000; k++) if (cnt[k]) { total[k] += cnt[k]; injobs[k]++; } printf("job %u: %llu steps, tape left %zu%s, dmas %zu\n", n, steps, tape.size() - at, bad ? " BAD" : "", dmas.size()); }
        else if (mode == "dma") { for (auto& d : dmas) printf("%s ls %05X ea %08X size %X from %05X\n", d[0] ? "PUT" : "GET", d[1], d[2], d[3], d[4]); printf("steps %llu, tape left %zu\n", steps, tape.size() - at); }
        if (of) { fwrite(ls, 1, 0x40000, of); printf("ret %X base %X target %X r1 %X\n", ret, j.h.base, j.h.target, w0(j.c.r[1])); }
    }
    if (cf) for (auto& [k, v] : bycode) fprintf(cf, "%u %X %llu %u\n", k.first, k.second, v.first, v.second);
    if (snf) fclose(snf); if (cf) fclose(cf); if (of) fclose(of); return 0;
}
