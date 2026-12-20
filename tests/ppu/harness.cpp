// Runs translated instruction snippets on prepared states and compares the complete machine state, guest memory and
// the addresses control reached with what the Python model expects. Prints one line per mismatch.
// usage: harness <cases.bin>      exit status 0 only if every case ran and matched
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <kz/ppu_context.h>
#include <kz/reservation.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <csetjmp>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <vector>

extern const PPUFuncEntry kz_snippets0[], kz_snippets1[], kz_snippets2[], kz_snippets3[];
extern const u32 kz_text_begin = 0x10000, kz_text_end = 0x8000000;
PPUFunc** kz_func_table;

static std::vector<u64> reached; // bit 32: trapped there
static jmp_buf out;
void kz_test_pc(PPUContext&, u32 pc) { reached.push_back(pc); }
void kz_syscall(PPUContext&, u8*) { reached.push_back(0x5C); }
u64 kz_timebase() { return 0x123456789ABCDEF0ull; }
static constexpr u64 TRAP = 1ull << 32, BAD = 1ull << 33;
[[noreturn]] void kz_trap(PPUContext&, u32 a) { reached.push_back(TRAP | a); longjmp(out, 1); }
[[noreturn]] void kz_bad_call(PPUContext&, u32, u32 t) { reached.push_back(BAD | t); longjmp(out, 1); }
[[noreturn]] void kz_bad_jump(PPUContext&, u32, u32 t) { reached.push_back(BAD | t); longjmp(out, 1); }
[[noreturn]] void kz_unimplemented(PPUContext&, u32 a, u32) { reached.push_back(BAD | a); longjmp(out, 1); }
template <u32 N> static void recorder(PPUContext&, u8*) { reached.push_back(0x7F00000 + 4 * N); }
template <u32... N> static void recorders(std::integer_sequence<u32, N...>) {
    ((kz_func_table[(0x7F00000 + 4 * N - kz_text_begin) >> 2] = recorder<N>), ...);
}

enum Kind : u8 { GPR, FPR, VR, CR, XER, LR, CTR, FPSCR, VRSAVE, MEM, LOG, RES, KINDS };
static const char* const names[] = { "r", "f", "v", "cr", "xer", "lr", "ctr", "fpscr", "vrsave", "mem", "log", "res" };
enum Cmp : u8 { EXACT, MASK, NAN_, REL, ABS, BYTES };
#pragma pack(push, 1)
struct Rec { u8 kind, idx; u16 cmp; u32 arg; u64 hi, lo; };
struct Hdr { u32 addr; u16 base, nin, nexp, pad; };
struct Base { u64 r[32], f[32]; u8 v[32][16]; u64 lr, ctr; u32 cr, xer, fpscr, vrsave; };
#pragma pack(pop)

struct Region { u32 at, size; std::vector<u8> shadow; };
static u8* base;
static Region regions[] = { { 0x30000000, 0x2000, {} }, { 0, 0x10000, {} }, { 0xFFFF0000, 0x10000, {} } };
static u8 mem_init(u32 a) { return (u8)(a * 0x9E3779B1u >> 13); }

static Region* region(u32 a) {
    for (auto& r : regions) if (a - r.at < r.size) return &r;
    fprintf(stderr, "case touches unmapped guest address %08X\n", a); exit(2);
}
static void put_shadow(u32 a, u64 v) { for (int i = 0; i < 8; i++) { Region* r = region(a + i); r->shadow[a + i - r->at] = (u8)(v >> (56 - 8 * i)); } }

static void set_reg(PPUContext& c, const Rec& r) {
    switch (r.kind) {
    case GPR: c.r[r.idx] = r.hi; break;
    case FPR: c.f[r.idx].u = r.hi; break;
    case VR: c.v[r.idx].q[1] = r.hi; c.v[r.idx].q[0] = r.lo; break;
    case CR: for (int i = 0; i < 32; i++) c.cr[i] = r.hi >> (31 - i) & 1; break;
    case XER: c.xer_so = r.hi >> 31 & 1; c.xer_ov = r.hi >> 30 & 1; c.xer_ca = r.hi >> 29 & 1; break;
    case LR: c.lr = r.hi; break;
    case CTR: c.ctr = r.hi; break;
    case FPSCR: c.fpscr = (u32)r.hi; break;
    case VRSAVE: c.vrsave = (u32)r.hi; break;
    case RES: c.res_addr = (u32)r.hi; c.res_ver = kz::res_version(kz::res_word((u32)r.hi)); c.res_val = r.idx == 4 ? __builtin_bswap32((u32)r.lo) : __builtin_bswap64(r.lo); break;
    default: fprintf(stderr, "bad record kind %u\n", r.kind); exit(2);
    }
}
static Rec get_reg(const PPUContext& c, u8 kind, u8 idx) {
    Rec r{ kind, idx, 0, 0, 0, 0 };
    switch (kind) {
    case GPR: r.hi = c.r[idx]; break;
    case FPR: r.hi = c.f[idx].u; break;
    case VR: r.hi = c.v[idx].q[1]; r.lo = c.v[idx].q[0]; break;
    case CR: for (int i = 0; i < 32; i++) r.hi = r.hi << 1 | c.cr[i]; break;  // a byte other than 0 or 1 spoils the value
    case XER: r.hi = (u64)c.xer_so << 31 | (u64)c.xer_ov << 30 | (u64)c.xer_ca << 29; break;
    case LR: r.hi = c.lr; break;
    case CTR: r.hi = c.ctr; break;
    case FPSCR: r.hi = c.fpscr; break;
    case VRSAVE: r.hi = c.vrsave; break;
    }
    return r;
}

static bool near_(double g, double e, u32 cmp, u32 bits, double tiny) {
    if (std::isnan(e)) return std::isnan(g);
    if (cmp == NAN_ || std::isinf(e) || e == 0) return g == e && std::signbit(g) == std::signbit(e);
    double d = std::fabs(g - e), lim = std::ldexp(cmp == REL ? std::fabs(e) : 1.0, -(int)bits);
    return d <= std::max(lim, tiny);
}
static bool same(const Rec& g, const Rec& e) {
    if (g.kind == VR) {
        if (e.cmp == BYTES) {
            for (int i = 0; i < 16; i++) {
                u64 x = i < 8 ? g.hi ^ e.hi : g.lo ^ e.lo;
                if (e.arg >> (15 - i) & 1 && (x >> (56 - 8 * (i & 7)) & 255)) return false;
            }
            return true;
        }
        if (e.cmp == EXACT) return g.hi == e.hi && g.lo == e.lo;
        for (int i = 0; i < 4; i++) {
            u32 x = (u32)((i < 2 ? g.hi : g.lo) >> (i & 1 ? 0 : 32)), y = (u32)((i < 2 ? e.hi : e.lo) >> (i & 1 ? 0 : 32));
            if (x != y && !near_(std::bit_cast<float>(x), std::bit_cast<float>(y), e.cmp, e.arg, 1.5e-45)) return false;
        }
        return true;
    }
    if (g.kind == FPR && (e.cmp == NAN_ || e.cmp == REL)) return g.hi == e.hi || near_(std::bit_cast<double>(g.hi), std::bit_cast<double>(e.hi), e.cmp, e.arg, 0);
    return e.cmp == MASK ? !((g.hi ^ e.hi) & e.lo) : g.hi == e.hi;
}

static void call(PPUFunc* f, PPUContext& c) {
    if (!setjmp(out)) f(c, base);
}

int main(int argc, char** argv) {
    if (argc != 2) { fprintf(stderr, "usage: harness <cases.bin>\n"); return 2; }
    FILE* fh = fopen(argv[1], "rb");
    if (!fh) { fprintf(stderr, "cannot open %s\n", argv[1]); return 2; }
    std::vector<u8> d;
    fseek(fh, 0, SEEK_END); d.resize(ftell(fh)); fseek(fh, 0, SEEK_SET);
    if (fread(d.data(), 1, d.size(), fh) != d.size()) { fprintf(stderr, "short read\n"); return 2; }
    fclose(fh);

    static kz::ResWord lines[1u << kz::kResBits]; kz::res_table = lines; // the runtime hands its table to the game code; here there is no runtime
    base = (u8*)VirtualAlloc(nullptr, (1ull << 32) + 0x10000, MEM_RESERVE, PAGE_NOACCESS);
    kz_func_table = (PPUFunc**)VirtualAlloc(nullptr, (kz_text_end - kz_text_begin) / 4 * sizeof(void*), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!base || !kz_func_table) { fprintf(stderr, "out of address space\n"); return 2; }
    for (auto& r : regions) {
        if (!VirtualAlloc(base + r.at, r.size, MEM_COMMIT, PAGE_READWRITE)) { fprintf(stderr, "commit failed\n"); return 2; }
        r.shadow.resize(r.size);
        for (u32 i = 0; i < r.size; i++) base[r.at + i] = r.shadow[i] = mem_init(r.at + i);
    }
    recorders(std::make_integer_sequence<u32, 16>());
    std::unordered_map<u32, PPUFunc*> fn;
    for (auto* t : { kz_snippets0, kz_snippets1, kz_snippets2, kz_snippets3 }) for (auto* e = t; e->fn; e++) fn[e->addr] = e->fn;

    const u8* p = d.data();
    u32 nbase, ncase;
    memcpy(&nbase, p, 4); memcpy(&ncase, p + 4, 4); p += 8;
    const Base* bases = (const Base*)p; p += nbase * sizeof(Base);
    auto ctx = std::make_unique<PPUContext>(), want = std::make_unique<PPUContext>();
    u32 bad = 0;
    for (u32 n = 0; n < ncase; n++) {
        Hdr h; memcpy(&h, p, sizeof h); p += sizeof h;
        const Rec* in = (const Rec*)p; p += h.nin * sizeof(Rec);
        const Rec* ex = (const Rec*)p; p += h.nexp * sizeof(Rec);
        if (p > d.data() + d.size()) { fprintf(stderr, "truncated case file\n"); return 2; }
        const Base& b = bases[h.base];
        PPUContext& c = *ctx; PPUContext& w = *want;
        memset(&c, 0, sizeof c);
        for (u8 i = 0; i < 32; i++) {
            c.r[i] = b.r[i]; c.f[i].u = b.f[i];
            for (int k = 0; k < 16; k++) c.v[i].b[15 - k] = b.v[i][k];
        }
        for (Rec r : { Rec{ CR, 0, 0, 0, b.cr, 0 }, Rec{ XER, 0, 0, 0, b.xer, 0 } }) set_reg(c, r);
        c.lr = b.lr; c.ctr = b.ctr; c.fpscr = b.fpscr; c.vrsave = b.vrsave;
        bool all = n + 1 == ncase;
        std::vector<u32> dirty;
        auto mem = [&](const Rec& r) { put_shadow((u32)r.hi, r.lo); dirty.push_back((u32)r.hi); all |= region((u32)r.hi) != regions; };
        for (u32 i = 0; i < h.nin; i++) {
            if (in[i].kind != MEM) { set_reg(c, in[i]); continue; }
            mem(in[i]);
            u64 v = __builtin_bswap64(in[i].lo); memcpy(base + (u32)in[i].hi, &v, 8);
        }
        w = c;
        Rec tol[KINDS][32] = {};
        std::vector<u64> path;
        for (u32 i = 0; i < h.nexp; i++) {
            if (ex[i].kind == MEM) mem(ex[i]);
            else if (ex[i].kind == LOG) path.push_back(ex[i].cmp ? TRAP | ex[i].hi : ex[i].hi);
            else { set_reg(w, ex[i]); tol[ex[i].kind][ex[i].idx] = ex[i]; }
        }

        reached.clear();
        auto it = fn.find(h.addr);
        if (it == fn.end()) { fprintf(stderr, "no code for %X\n", h.addr); return 2; }
        static const u32 rn[4] = { _MM_ROUND_NEAREST, _MM_ROUND_TOWARD_ZERO, _MM_ROUND_UP, _MM_ROUND_DOWN };
        _MM_SET_ROUNDING_MODE(rn[c.fpscr & 3]);
        call(it->second, c);
        _MM_SET_ROUNDING_MODE(_MM_ROUND_NEAREST);

        bool ok = true;
        auto report = [&](const char* k, u32 idx, const Rec& g, const Rec& e) {
            printf("FAIL %X case %u %s%u got %016llX_%016llX want %016llX_%016llX\n", h.addr, n, k, idx,
                   (unsigned long long)g.hi, (unsigned long long)g.lo, (unsigned long long)e.hi, (unsigned long long)e.lo);
            ok = false;
        };
        for (u8 k = GPR; k <= VRSAVE; k++) for (u8 i = 0; i < (k <= VR ? 32 : 1); i++) {
            Rec g = get_reg(c, k, i), e = get_reg(w, k, i);
            e.cmp = tol[k][i].cmp; e.arg = tol[k][i].arg;
            if (e.cmp == MASK) e.lo = tol[k][i].lo;
            if (!same(g, e)) report(names[k], i, g, e);
        }
        if (reached != path) {
            u64 g = reached.empty() ? 0 : reached[0], e = path.empty() ? 0 : path[0];
            report("log", (u32)reached.size(), Rec{ LOG, 0, 0, 0, g, reached.size() > 1 ? reached[1] : 0 }, Rec{ LOG, 0, 0, 0, e, path.size() > 1 ? path[1] : 0 });
        }
        for (auto& r : regions) {
            if (&r != regions && !all) break;
            if (!memcmp(base + r.at, r.shadow.data(), r.size)) continue;
            for (u32 i = 0; i < r.size; i += 8) {
                u64 g, e; memcpy(&g, base + r.at + i, 8); memcpy(&e, &r.shadow[i], 8);
                if (g != e) report("mem", r.at + i, Rec{ MEM, 0, 0, 0, __builtin_bswap64(g), 0 }, Rec{ MEM, 0, 0, 0, __builtin_bswap64(e), 0 });
            }
            memcpy(base + r.at, r.shadow.data(), r.size);
        }
        for (u32 a : dirty) for (u32 i = 0; i < 8; i++) { Region* r = region(a + i); base[a + i] = r->shadow[a + i - r->at] = mem_init(a + i); }
        bad += !ok;
    }
    printf("ran %u cases, %u failed\n", ncase, bad);
    return bad || !ncase ? 1 : 0;
}
