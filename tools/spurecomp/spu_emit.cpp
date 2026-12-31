// One SPU program -> C++: spurecomp.py (docs/SPU.md). Blocks, functions, the code of every instruction, runs of float instructions, and the files of a whole EBOOT.
#include "spu_recomp.h"
#include "../setup/digest.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <thread>

namespace spurecomp {
using Str = std::string; using Lines = std::vector<Str>;
constexpr int INSNS_PER_FILE = 4000;
// Computed jumps into straight-line code (Duff's device) that no pointer or table reveals: program -> addresses. spursjob 0xfc enters its crt bss-clear loop at 0x114 + 4*n.
static std::vector<int> extra_entries(const Str& name) { std::vector<int> l; if (name == "spursjob") for (int a = 0x114; a < 0x134; a += 4) l.push_back(a); return l; }
// policy0 (WWS job manager) writes a block of 76 stqa (then 76 lqa) instructions to 0x3fec0 and calls it to save and restore $0..$75. The generated words are a fixed function of a template quadword, so they
// are translated here: pc of the brasl -> address of the template.
static std::map<int, int> generated_calls(const Str& name) { if (name == "policy0") return { { 0xa80, 0xa40 }, { 0xacc, 0xad0 } }; return {}; }
static std::vector<Insn> generated(const Program& p, int at) { // mirrors the loop at policy0:0xa60: word = template - n * 0x804, stored downwards from 0x3ffe0
    std::map<u32, u32> out; for (int n = 1; n < 20; n++) for (int k = 0; k < 4; k++) out[(u32)(0x3fec0 + 0x130 - 16 * n + 4 * k)] = (u32)(p.word(at + 4 * k) - 0x804 * n);
    std::vector<Insn> l; for (auto& [a, w] : out) { Insn i; if (!decode(w, a, i) || (i.n != I_stqa && i.n != I_lqa)) die("generated code that is not understood: " + h(w)); l.push_back(i); } return l;
}

// Functions written for the PC by hand (runtime/include/kz/spu_native.h): SHA-1 of the program, address, name. The translated one is kept as f_X_steps for what the native one refuses. No register that such a function leaves behind
// may be used by its callers. For another version of the program the hash differs, and the translation is used as ever.
struct Native { const char* hash; int at; const char* name; }; static const Native NATIVE[] = {
    { "6c443a55cf7be935845a6a16e6844fab1f64ea08", 0x54c0, "skin3" }, // wws23 Anim.Skinning
    { "d8bc14f3ab44e49c8694cbd74abbe86f24a5ea34", 0xc9c8, "mopp<kz::native::MoppAddresses{0xc9c8, 0x10ef0, 0x11ad0, 0x11640, 0x76f0, 0x107f8}, &f_076f0, &f_107f8>" }, // wws04 raycasts: the walk through the level's collision tree
    { "8b071a7749a4fc62e6629ce39b5f7de291af86c5", 0x15860, "mopp<kz::native::MoppAddresses{0x15860, 0x19500, 0x19c90, 0x19d00, 0xe070, 0x13a00}, &f_0e070, &f_13a00>" }, // elf04 physics: the same
    { "d8bc14f3ab44e49c8694cbd74abbe86f24a5ea34", 0x6c58, "tree<kz::native::TreeAddresses{0x6c58, 0x10ef0, 0x11a40, 0x11af0, 0x107f8}, &f_107f8>" }, // wws04: a line through the game's own tree of boxes
    { "8b071a7749a4fc62e6629ce39b5f7de291af86c5", 0xd5d8, "tree<kz::native::TreeAddresses{0xd5d8, 0x19500, 0x1a100, 0x1a1a0, 0x13a00}, &f_13a00>" }, // elf04: the same
    { "23721ced42579923d83dcb1c38418fe6d734bb69", 0x3f80, "lights_first<&f_0d098, &f_11c50>" }, // elf08 geometry: starts the lights and shadows first
    { "fbd896b80062a44e6883c140fad79eb1e8d59767", 0x44b0, "light<&f_044b0_steps>" }, // wws05 light probes: what stands still keeps its light
    { "9de83b69cfa0a4d83a54951134760b857b53a097", 0x4800, "resample" }, // elf19 sound mixer: the change of pitch
    { "23721ced42579923d83dcb1c38418fe6d734bb69", 0xabc8, "Halves<&f_0abc8_steps, &f_08f38, &f_05310, &f_06c60>::run" }, // and does its long loop on two threads
    { "dab3419822f11206943622278a355fbe13e2cca3", 0xcda8, "hull_support<&f_10c10>" }, // elf01 physics: the corners of a convex body
    { "dab3419822f11206943622278a355fbe13e2cca3", 0xd120, "hull_corners<&f_10c10>" }, // elf01 physics: the corners of a convex body
    { "f79ed4f610080face9a146a0a8c2bd0a29eddc6b", 0x6fb8, "ParticleHalves<&f_0a838, &f_06fb8_steps>::begin" }, // wws03 particle manager: the same for its loop
    { "f79ed4f610080face9a146a0a8c2bd0a29eddc6b", 0xb768, "ParticleHalves<&f_0a838, &f_06fb8_steps>::hand" },
    { "f79ed4f610080face9a146a0a8c2bd0a29eddc6b", 0x7b88, "ParticleHalves<&f_0a838, &f_06fb8_steps>::end" },
};
// Native code within a function: a macro of spu_native.h at the head of a block, which goes on at another one or falls into the translation (0: at the function's, for what the others share).
constexpr int CALLS_ = -1; // every call out of this function through a macro
struct NativeAt { const char* hash; int at; std::vector<std::pair<int, const char*>> macros; }; static const NativeAt NATIVE_AT[] = {
    { "96e0abc037c9c5b63629bdc6491e2c108ca25026", 0x8fd0, { { 0, "KZ_PORTALS_HEAD" }, { 0x9148, "KZ_PORTALS_ITEMS" }, { 0x9368, "KZ_PORTALS_ZONES" }, { 0x9ae0, "KZ_PORTALS_CLEAR" }, { 0xa238, "KZ_PORTALS_PART" } } }, // elf13 visible surfaces: the loop over the things of the scene
    { "d8bc14f3ab44e49c8694cbd74abbe86f24a5ea34", 0x49a0, { { 0, "KZ_RAYS_HEAD(f_049a0, 0x49a0, 0x4508, 0x11af0, 0x4000)" }, { 0x4d38, "KZ_RAYS_FIRST(L_04de0)" }, { 0x4f30, "KZ_RAYS_SECOND(L_051f0)" }, { 0x520c, "KZ_RAYS_END" } } }, // wws04 raycasts: both lists, one item after the other
    { "8b071a7749a4fc62e6629ce39b5f7de291af86c5", 0x4a58, { { 0, "KZ_RAYS_HEAD(f_04a58, 0x4a58, 0x3470, 0x1a1a0, 0x3000)" }, { 0x4df0, "KZ_RAYS_FIRST(L_04e98)" }, { 0x4fe8, "KZ_RAYS_SECOND(L_052a8)" }, { 0x52c4, "KZ_RAYS_END" } } }, // elf04, the same function in a physics step
    { "dab3419822f11206943622278a355fbe13e2cca3", 0x15688, { { 0, "KZ_TRIANGLES_HEAD" }, { 0x16448, "KZ_TRIANGLES_NEW" }, { 0x159f0, "KZ_TRIANGLES_NEXT" }, { 0x15ab0, "KZ_TRIANGLES_DONE" }, { 0x16a80, "KZ_TRIANGLES_END" }, { CALLS_, "KZ_TRIANGLES_CALL" } } }, // elf01 collisions: a body against a piece of a level
    { "dab3419822f11206943622278a355fbe13e2cca3", 0x1af38, { { 0, "KZ_KNOWN_CALL" } } }, // and how far two bodies are apart
};
static const Native* native_of(const Program& p, int a) { for (auto& n : NATIVE) if (n.at == a && p.hash == n.hash) return &n; return nullptr; }

static constexpr OpSet TWO("a ah sf sfh cg bg mpy mpyu mpyh mpys mpyhh mpyhhu avgb absdb sumb andc orc nand nor eqv shl rotm rotma rot shlh rothm rotmah roth rotqby rotqbybi rotqmby rotqmbybi shlqby shlqbybi rotqbi rotqmbi shlqbi "
    "cbx chx cwx cdx ceq ceqh ceqb cgt cgth cgtb clgt clgth clgtb fa fs fm fcgt fcmgt fceq fcmeq fi dfcgt dfceq dfcmgt dfcmeq and or xor"), TWO_T("addx sfx cgx bgx mpyhha mpyhhau"),
    ONE("clz cntb xsbh xshw xswd orx gb gbh gbb fsm fsmh fsmb frest frsqest"), IMM("ai ahi sfi sfhi mpyi mpyui andi andhi andbi ori orhi orbi xori xorhi xorbi shli rotmi rotmai roti shlhi rothmi rotmahi rothi rotqbyi rotqmbyi "
    "shlqbyi rotqbii rotqmbii shlqbii cbd chd cwd cdd ceqi ceqhi ceqbi cgti cgthi cgtbi clgti clgthi clgtbi"), THREE("mpya fma fms fnms selb"), FLOAT("fa fs fm fma fms fnms fceq fcmeq cflts cfltu fesd"),
    BARRIER("rdch rchcnt wrch sync dsync dfa dfs dfm dfma dfms dfnms dfnma fesd frds fscrrd fscrwr"), ANY_ZERO = FAST | COMPARE | OpSet("cflts cfltu"), WAITS("wrch rdch rchcnt"); // ANY_ZERO: -0 and +0 are the same to these
constexpr int LONGEST = 40;                                            // float instructions in a run: their inputs stay live until the check
static Str words(const std::array<u32, 4>& w) { return S("K(", h(w[0]), ", ", h(w[1]), ", ", h(w[2]), ", ", h(w[3]), ")"); }
static Str reg_list(M m, const std::function<Str(int)>& f, const char* by = " ") { Str s; each_bit(m, [&](int r) { if (!s.empty()) s += by; s += f(r); }); return s; } // (no item is empty)
static u32 inten(const Block& b) { return b.ins.empty() ? 0 : b.ins.back().word & 0xc0000; } // interrupts switched off (0x80000) or on (0x40000)
static bool half_zero(Op n) { return n == I_brz || n == I_brhz || n == I_biz || n == I_bihz; } // branches when zero
static bool whole_word(Op n) { return n == I_brz || n == I_brnz || n == I_biz || n == I_binz; }

Gen::Gen(const Program& prog) : p(prog), an(prog), constant([this](int a) { return constant_(a); }) {
    for (int a : extra_entries(p.name)) if (an.get(a)) extra.insert(a);
    build_blocks(); special = generated_calls(p.name);
    if (!special.empty()) { // block instructions plus the effects of runtime-generated code it calls
        with_generated.resize(B.size());
        for (size_t b = 0; b < B.size(); b++) { std::vector<Insn> l; bool any = false; for (const Insn& i : B[b].ins) { l.push_back(i); if (auto s = special.find((int)i.pc); s != special.end()) { any = true; const auto x = generated(p, s->second); l.insert(l.end(), x.begin(), x.end()); } } if (any) with_generated[b] = l; }
    }
    partition(); find_ro(); int k = 0; for (auto& [f, l] : funcs) fn_ids[f] = k++;
    // Registers that stay in host variables across calls. Not for programs with computed jumps to unknown places (the job manager).
    if ((p.kind == ELF || p.kind == WWS) && (an.unresolved.empty() || handed_wanted(p.name))) { flow = new RegFlow(*this); if (flow->odd) { delete flow; flow = nullptr; } else plan(); }
}
Gen::~Gen() { delete flow; }

// ---- control flow
Block Gen::succ(int a, const std::vector<char>& leader) { // the block that starts at a
    Block b; b.a = a; auto end = [&](End k, std::vector<int> s, int cont = -1) { b.kind = k; b.s = std::move(s); b.cont = cont; return b; };
    for (;;) {
        const Insn* at = an.get(a); if (!at) return end(BAD, {}); const Insn& i = *at; b.ins.push_back(i); const Op n = i.n;
        if (p.pic && (n == I_bra || n == I_brasl)) die(S(p.name, ":", Hex{ (u32)a }, ": absolute branch in relocatable code")); // would leave the module; none of the programs has one
        if ((n == I_brsl || n == I_brasl) && target(i) == a + 4) {} else if (CALLS[n]) return end(CALL, {}, a + 4); else if (HALTS[n]) return end(HALT, { a + 4 }, a + 4); else if (n == I_stop || n == I_stopd) return end(STOP, {}, a + 4);
        else if (n == I_br || n == I_bra) return end(BR, { target(i) });
        else if (n == I_bi) {
            if (auto c = an.const_br.find(a); c != an.const_br.end()) return end(CBI, { c->second }); if (auto j = an.jumps.find(a); j != an.jumps.end()) { std::vector<int> l = j->second; std::sort(l.begin(), l.end()); l.erase(std::unique(l.begin(), l.end()), l.end()); return end(TABLE, l); }
            return end(BI, {});
        } else if (n == I_iret) return end(BI, {}); else if (COND_BR[n]) return end(COND, { target(i), a + 4 });
        else if (IND_COND[n]) { std::vector<int> l{ a + 4 }; if (auto c = an.const_br.find(a); c != an.const_br.end()) l.push_back(c->second); return end(ICOND, l); }
        a += 4; if ((size_t)(a >> 2) < leader.size() && leader[a >> 2]) return end(FALL, { a });
    }
}

void Gen::build_blocks() {
    std::vector<char> leader(an.at.size() + 1); auto mark = [&](s64 a) { if (an.get(a)) leader[a >> 2] = 1; }; for (s64 a : an.leaders) mark(a); for (s64 a : an.taken) mark(a); for (int a : extra) mark(a); for (const Insn& i : an.insn) if (HALTS[i.n]) mark(i.pc + 4);
    block_at.assign(leader.size(), -1); for (size_t k = 0; k < leader.size(); k++) if (leader[k]) { block_at[k] = (int)B.size(); B.push_back(succ((int)k * 4, leader)); } for (auto& b : B) { for (int x : b.s) b.sx.push_back(block(x)); b.cx = block(b.cont); }
}

// Assigns every block to exactly one function; blocks shared by functions become functions.
void Gen::partition() {
    const int n = (int)B.size(); std::vector<char> is(n); auto head = [&](s64 a) { if (!an.get(a)) return; const int b = block(a); if (b < 0) die(p.name + ": a function that is not the start of a block"); is[b] = 1; }; for (s64 a : an.roots) head(a); for (s64 a : an.call_targets) head(a);
    std::vector<std::vector<int>> owners, pred(n); for (int b = 0; b < n; b++) { for (int x : B[b].sx) if (x >= 0) pred[x].push_back(b); if (B[b].cx >= 0) pred[B[b].cx].push_back(b); }
    for (;;) {
        owners.assign(n, {}); for (int f = 0; f < n; f++) if (is[f]) { std::vector<int> work{ f }; while (!work.empty()) { const int b = work.back(); work.pop_back(); if (b < 0 || (is[b] && b != f) || (!owners[b].empty() && owners[b].back() == f)) continue; owners[b].push_back(f); work.insert(work.end(), B[b].sx.begin(), B[b].sx.end()); work.push_back(B[b].cx); } }
        std::vector<int> fresh; for (int b = 0; b < n; b++) if (owners[b].size() > 1 && !is[b]) for (int q : pred[b]) if (!owners[q].empty() && owners[q] != owners[b]) { fresh.push_back(b); break; } // a head if it is entered from a block that not all owners share
        if (fresh.empty()) for (int b = 0; b < n && fresh.empty(); b++) if (owners[b].size() > 1) fresh.push_back(b); if (fresh.empty()) for (int b = 0; b < n && fresh.empty(); b++) if (owners[b].empty()) fresh.push_back(b); if (fresh.empty()) break; for (int b : fresh) is[b] = 1;
    }
    owner.assign(n, -1); enterable.assign(n, 0); for (int b = 0; b < n; b++) { if (is[b]) { funcs[b]; enterable[b] = 1; } owner[b] = owners[b][0]; } for (int b = 0; b < n; b++) funcs[owner[b]].push_back(b); auto enter = [&](int b) { if (b >= 0) enterable[b] = 1; };
    for (s64 a : an.taken) enter(block(a)); for (int a : extra) enter(block(a)); for (auto& b : B) { enter(b.cx); if ((b.kind == CBI || b.kind == ICOND) && inten(b)) for (int x : b.sx) enter(x); }
}

// Local store ranges whose contents are compile-time constants
void Gen::find_ro() {
    for (const Insn& i : an.insn) if (auto* x = an.fact(i.pc); x && STORES[i.n]) stored.insert(x->ea);
    if (p.kind == ELF) ro = p.ro; else if (p.kind == WWS) for (u32 a = p.entry; a < p.entry + 0x80; a += 4) if (auto* i = an.get(a); i && i->n == I_ila && i->rt == 80) { // .rodata ends where .data starts: ctors - sizeof(.data). crt0 loads the ctors address into $80.
        const s64 data = (s64)((u32)p.image[0x1c] << 24 | p.image[0x1d] << 16 | p.image[0x1e] << 8 | p.image[0x1f]); ro = { { (s64)p.base + 0x30, (i->imm - data) & ~15ll } }; break; }
}
const std::array<u32, 4>* Gen::constant_(int a) {
    auto* f = an.fact(a); if (!f || f->kind != (p.pic ? 2 : 1) || stored.count(f->ea)) return nullptr; const int ea = f->ea; if (std::none_of(ro.begin(), ro.end(), [&](auto& r) { return r.first <= ea && ea + 16 <= r.second; })) return nullptr;
    for (int k = 0; k < 4; k++) if (an.get(ea + 4 * k)) return nullptr; for (int k = 0; k < 4; k++) { const s64 w = p.word(ea + 4 * k); if (w < 0) return nullptr; held[k] = (u32)w; } return &held;
}

// ---- emission
Str Gen::unsupported(const Insn& i) { unhandled_sum++; for (auto& [n, c] : unhandled) if (n == NAME[i.n]) { c++; return ""; } unhandled.push_back({ NAME[i.n], 1 }); return ""; }
Str Gen::expr(const Insn& i, M plain) { // C++ statement for a straight-line instruction. Estimate and interpolation of the same value become one step.
    const auto e = est[i.rb]; const Str x = i.n == I_fi && e.k && e.ra == i.ra ? S("r", i.rt, e.k == 'r' ? " = recip(r" : " = rsqrt(r", i.ra, ");") : expr1(i, plain);
    if (const int d = def(i); d >= 0) { est[d].k = 0; for (auto& y : est) if (y.k && y.ra == d) y.k = 0; } if ((i.n == I_frest || i.n == I_frsqest) && i.rt != i.ra) { est[i.rt].k = i.n == I_frest ? 'r' : 's'; est[i.rt].ra = i.ra; } return x;
}
Str Gen::expr1(const Insn& i, M plain) {
    const Op n = i.n; const char* nm = NAME[n]; const Str t = S("r", i.rt), a = S("r", i.ra), b = S("r", i.rb); const char* fn = n == I_and ? "and_" : n == I_or ? "or_" : n == I_xor ? "xor_" : nm;
    // A control word known to be constant, usually loaded into a register before a loop: written out, so that the compiler can pick the one host instruction that does it. The general form takes a dozen.
    if ((n == I_shufb || n == I_selb) && facts[i.rc].k == 'c') return S(t, " = ", nm, "(", a, ", ", b, ", ", words(facts[i.rc].w), ");"); if ((n == I_rotqby || n == I_shlqby || n == I_rotqmby) && facts[i.rb].k == 'c') return S(t, " = ", nm, "i(", a, ", ", facts[i.rb].w[0] & 31, ");");
    if (PAD[n]) return ""; if (TWO[n]) return S(t, " = ", fn, "(", a, ", ", b, ");"); if (TWO_T[n]) return S(t, " = ", fn, "(", a, ", ", b, ", ", t, ");"); if (ONE[n]) return S(t, " = ", fn, "(", a, ");");
    if (IMM[n]) return S(t, " = ", fn, "(", a, ", ", i.imm, ");"); if (THREE[n]) return S(t, " = ", fn, "(", a, ", ", b, ", r", i.rc, ");"); if (n == I_shufb) return S(t, has(plain, i.rc) ? " = shufb_plain(" : " = shufb(", a, ", ", b, ", r", i.rc, ");");
    if (LOADS[n] || STORES[n]) {
        const Str e = n == I_lqd || n == I_stqd ? (i.imm ? S("w0(", a, ") + ", i.imm * 16) : S("w0(", a, ")")) : n == I_lqx || n == I_stqx ? S("w0(", a, ") + w0(", b, ")") : n == I_lqa || n == I_stqa ? h(absaddr(i)) : addr(pcrel(i)); if (STORES[n]) return S("st(ls, ", e, ", ", t, ");"); if (auto* k = constant_((int)i.pc)) { const_loads++; return S(t, " = ", words(*k), ";"); } return S(t, " = ld(ls, ", e, ");"); }
    switch (n) {
    case I_il: case I_ilh: return S(t, " = ", nm, "(", imm16(i), ");"); case I_ilhu: case I_fsmbi: case I_ila: return S(t, " = ", nm, "(", h(i.imm), ");"); case I_iohl: return S(t, " = iohl(", t, ", ", h(i.imm), ");");
    case I_cflts: case I_cfltu: case I_csflt: case I_cuflt: { const int s = (n == I_cflts || n == I_cfltu ? 173 : 155) - i.imm; return s < 0 || s > 127 ? unsupported(i) : S(t, " = ", nm, "<", s, ">(", a, ");"); }
    case I_brsl: case I_brasl: return S(t, " = pref(", addr(i.pc + 4), ");"); case I_dfa: case I_dfs: case I_dfm: return S(t, " = ", nm, "(c, ", a, ", ", b, ");"); case I_dfma: case I_dfms: case I_dfnms: case I_dfnma: return S(t, " = ", nm, "(c, ", a, ", ", b, ", ", t, ");");
    case I_fesd: case I_frds: return S(t, " = ", nm, "(c, ", a, ");"); case I_fscrrd: return S(t, " = fscrrd(c);"); case I_fscrwr: return S("fscrwr(c, ", a, ");"); case I_rdch: case I_rchcnt: return S(t, " = ", nm, "(c, ", i.ra, ");"); case I_wrch: return S("wrch(c, ", i.ra, ", ", t, ");");
    case I_sync: return "fence();"; case I_dsync: return "order();"; // local store and channels of one SPU are one host thread here
    default: return unsupported(i);
    }
}

// Registers that some instruction of the function sets to a constant with a denormal word. The compiler folds float operations on constants without flushing denormals, so those operands are made opaque.
M Gen::denormal_consts(const std::vector<int>& blocks) {
    M out = 0; auto den = [](u32 w) { return w & 0x7fffffff && !(w & 0x7f800000); };
    for (int b : blocks) for (const Insn& i : B[b].ins) {
        if (i.n == I_iohl || ((i.n == I_il || i.n == I_ila) && den((u32)i.imm)) || (i.n == I_ilhu && den((u32)i.imm << 16)) || (i.n == I_ilh && den((u32)i.imm << 16 | (u32)i.imm)) || (i.n == I_fsmbi && i.imm)) out |= bit(i.rt); else if (LOADS[i.n]) if (auto* k = constant_((int)i.pc); k && std::any_of(k->begin(), k->end(), den)) out |= bit(i.rt);
    }
    return out;
}

// ---- registers around calls, with what RegFlow knows
// For every block: dirty (registers newer in host variables than in the context), lv (registers its code needs in host variables), and what its end does: pre (stored before leaving) and reload (read back
// after a call). Registers that the callee leaves alone stay in host variables over the call although the context has an old value.
void Gen::plan() {
    const RegFlow& F = *flow; const size_t n = B.size(); for (auto* v : { &dirty, &lv, &pre, &reload }) v->assign(n, 0); auto live = [&](int x) { return x < 0 ? ALL : F.live[x]; };
    struct Out { M pre, mod; std::vector<int> follow; M there; }; std::vector<Out> ends(n); // follow: blocks of this function that follow; there: dirty registers there
    for (auto& [f, blocks] : funcs) {
        auto own = [&, f = f](int x) { return x >= 0 && owner[x] == f; };
        auto end = [&](int b, M m) -> Out {
            const Block& x = B[b];
            if (x.kind == CALL || x.kind == STOP) {
                const Insn& i = x.ins.back(); const M after = F.noreturn[b] ? M() : live(x.cx); const int t = F.callee[b]; M pr, mo;
                if (x.kind == STOP || special.count((int)i.pc) || i.n == I_bisled || (i.word & 0xc0000 && target(i) < 0) || (t < 0 && !F.compiled)) { pr = m; mo = ALL; }
                else if (t < 0) { pr = m & (F.pointed | 2 | (after & CLOBBERED)); mo = CLOBBERED; } else if (F.known(b) < 0) { pr = m; mo = ALL; } else { mo = F.MOD[t]; pr = m & (F.USE[t] | 2 | (after & mo & ~F.KILL[t])); }
                if (!own(x.cx) || F.noreturn[b]) return { x.kind == STOP || pr == m ? m : m & (pr | after), {}, {}, {} }; return { pr, mo, { x.cx }, m & ~pr & ~mo & after };
            }
            M pr; if (x.kind == BAD || ((x.kind == BI || x.kind == ICOND) && ((F.returns(b) && !normal_return(b)) || x.ins.back().n == I_iret))) pr = m; else if (F.returns(b)) pr = m & (F.at_return[b] | 2);
            if ((x.kind == CBI || x.kind == BI || x.kind == ICOND) && inten(x)) pr = m; // interrupts are enabled: the handler may run, and the function go on from the context
            Out o; for (int y : x.sx) if (own(y)) o.follow.push_back(y); else pr |= m & (live(y) | 2); o.pre = pr; o.there = m; return o;
        };
        std::vector<int> work = blocks; while (!work.empty()) { const int b = work.back(); work.pop_back(); const Out& e = ends[b] = end(b, dirty[b] | F.df[b]); for (int x : e.follow) if (e.there & ~dirty[x]) { dirty[x] |= e.there; work.push_back(x); } }
        std::unordered_map<int, M> use; std::unordered_map<int, std::vector<int>> pred; for (int b : blocks) { M u, d; for (const Insn& i : insns(b)) { u |= uses(i).mask() & ~d; d |= defs(i); } use[b] = u; for (int x : ends[b].follow) pred[x].push_back(b); }
        work.assign(blocks.rbegin(), blocks.rend()); while (!work.empty()) { const int b = work.back(); work.pop_back(); const Out& e = ends[b]; M o = e.pre; for (int x : e.follow) o |= lv[x] & ~e.mod; const M v = use[b] | (o & ~F.df[b]); if (!(v == lv[b])) { lv[b] = v; auto& l = pred[b]; work.insert(work.end(), l.begin(), l.end()); } }
        for (int b : blocks) { const Out& e = ends[b]; pre[b] = e.pre; reload[b] = e.mod && !e.follow.empty() ? lv[e.follow[0]] & e.mod : M(); }
    }
    // At a return, a register that came back from the frame needs no store if nothing in the procedure stored another value of it.
    std::vector<M> flushed(n), left(n); for (int q : F.procs) for (int b : F.body[q]) if (!F.returns(b)) flushed[q] |= pre[b]; else for (int x : B[b].sx) if (x < 0 || owner[x] != owner[b]) flushed[q] |= (dirty[b] | F.df[b]) & (live(x) | 2);
    // ... and nothing in what it calls: a callee stores it at its return only if one of its own callers may read it.
    for (bool again = true; again;) { // left: registers whose place in the context may hold something else after the procedure
        again = false; for (int q : F.procs) { M o = flushed[q], always = ALL; for (int b : F.body[q]) { if (const int t = F.known(b); t >= 0) o |= left[t]; if (F.returns(b)) always &= pre[b]; } flushed[q] = o; o &= ~always; if (!(o == left[q])) { left[q] = o; again = true; } } }
    for (int b = 0; b < (int)n; b++) if (F.returns(b) && normal_return(b) && !inten(B[b])) { M o; for (int q : F.inside[b]) o |= flushed[q]; pre[b] &= ~(pre[b] & F.returned(b) & ~o & ~M(2)); }
}
bool Gen::normal_return(int b) const { const auto& l = flow->inside[b]; return !l.empty() && std::all_of(l.begin(), l.end(), [&](int q) { return flow->normal[q]; }); }

static Str flush(M m) { return reg_list(m, [](int r) { return S("c.r[", r, "] = r", r, ";"); }); }
static Str load(M m) { return reg_list(m, [](int r) { return S("r", r, " = c.r[", r, "];"); }); }
static Str branch_test(const Insn& i) { return S(whole_word(i.n) ? "w0(r" : "h1(r", i.rt, half_zero(i.n) ? ") == 0) " : ") != 0) "); }

// The head of a function, up to the jumps to its entries
void Gen::begin_function(int f, M regs, Lines& out) {
    auto w = [&](Str s) { out.push_back(std::move(s)); }; const Str key = p.pic ? "(pc - B)" : "pc"; w(S("uint32_t f_", x5(B[f].a), "(SpuContext& c, uint8_t* ls, uint32_t pc) {")); if (regs) w("  V " + reg_list(regs, [](int r) { return S("r", r); }, ", ") + ";"); if (p.pic) w("  const uint32_t B = c.bias;");
    Lines others; for (int e : funcs[f]) if (enterable[e] && e != f) others.push_back(S("    case ", h(B[e].a), ": goto E_", x5(B[e].a), ";"));
    if (!others.empty()) { w(S("  if (", key, " != ", h(B[f].a), ") [[unlikely]] switch (", key, ") {")); out.insert(out.end(), others.begin(), others.end()); w("  }"); } else w("  (void)pc;"); w(S("  goto E_", x5(B[f].a), ";"));
}

// A function on its own: every register goes through the context at every call.
void Gen::emit_plain(int f, Lines& out) {
    const auto& blocks = funcs[f]; auto own = [&](int x) { return x >= 0 && owner[x] == f; }; auto w = [&](Str s) { out.push_back(std::move(s)); }; opaque = denormal_consts(blocks); auto known = constants(f); std::unordered_map<int, M> use, df, dirty, live; std::unordered_map<int, std::vector<int>> edges, pred;
    for (int b : blocks) { M u = 0, d = 0; for (const Insn& i : insns(b)) { u |= uses(i).mask() & ~d; d |= defs(i); } use[b] = u; df[b] = d; dirty[b] = live[b] = 0; for (int x : B[b].sx) if (own(x)) { edges[b].push_back(x); pred[x].push_back(b); } } // dirty: registers possibly newer in locals than in the context, at block entry
    std::vector<int> work = blocks; while (!work.empty()) { const int b = work.back(); work.pop_back(); const M o = dirty[b] | df[b]; for (int x : edges[b]) if (o & ~dirty[x]) { dirty[x] |= o; work.push_back(x); } }
    auto leaves = [&](int b) { const Block& x = B[b]; return x.kind == CALL || x.kind == STOP || x.kind == BI || x.kind == ICOND || x.kind == TABLE || x.kind == HALT || x.kind == BAD || std::any_of(x.sx.begin(), x.sx.end(), [&](int y) { return !own(y); }) || (x.kind == CBI && inten(x)); };
    work.assign(blocks.rbegin(), blocks.rend()); while (!work.empty()) { const int b = work.back(); work.pop_back(); M o = leaves(b) ? dirty[b] | df[b] : 0; for (int x : edges[b]) o |= live[x]; const M v = use[b] | (o & ~df[b]); if (v != live[b]) { live[b] = v; auto& l = pred[b]; work.insert(work.end(), l.begin(), l.end()); } }
    M regs = 0; for (int b : blocks) regs |= use[b] | df[b] | live[b]; begin_function(f, regs, out);
    auto jump = [&](int t, M m) { const int x = block(t); if (own(x)) return S("goto L_", x5(t), ";"); const Str fl = flush(m); return x >= 0 ? S("{ ", fl, " [[clang::musttail]] return f_", x5(B[owner[x]].a), "(c, ls, ", addr(t), "); }") : S("{ ", fl, " return ", addr(t), "; }"); }; // to address t with dirty registers m
    auto resume = [&](int cont) { w(own(block(cont)) ? S("  goto E_", x5(cont), ";") : S("  return ", addr(cont), ";")); };
    for (int e : blocks) if (enterable[e]) w(S("E_", x5(B[e].a), ": ", load(live[e]), " goto L_", x5(B[e].a), ";"));
    for (int b : blocks) {
        const Block& x = B[b]; const auto& s = x.s; const int cont = x.cont; w(S("L_", x5(x.a), ":;")); const M m = dirty[b] | df[b]; M plain = 0; for (auto& e : est) e.k = 0; facts = known[b]; emit_body(x.ins, x.ins.size() - (x.kind != FALL && x.kind != BAD), plain, out);
        if (x.kind == BAD) { w(S("  ", flush(m), " spu_fatal(c, ", addr(x.ins.empty() ? x.a : x.ins.back().pc + 4), ", \"undecodable instruction\");")); continue; } if (x.kind == FALL) { w("  " + jump(s[0], m)); continue; }
        const Insn& i = x.ins.back(); const int pc = (int)i.pc; const u32 in = i.word & 0xc0000; w(S("  // ", x5(pc), " ", text(i))); if (polls(x)) w("  poll();"); auto off = [&](const char* ind) { if (in == 0x80000) w(S(ind, "c.int_enabled = 0;")); };
        auto on = [&] { if (in == 0x40000) w("    c.int_enabled = 1; if (c.int_pending) [[unlikely]] return spu_interrupts_enabled(c, t);"); }; auto on_at = [&](const char* ind, int t) { if (in == 0x40000) w(S(ind, "c.int_enabled = 1; if (c.int_pending) [[unlikely]] { ", flush(m), " return spu_interrupts_enabled(c, ", addr(t), "); }")); };
        const Str test = branch_test(i);
        switch (x.kind) {
        case BR: w("  " + jump(s[0], m)); break;
        case COND: w(S("  if (", test, jump(s[0], m))); w("  " + jump(s[1], m)); break;
        case HALT: w(S("  if (", NAME[i.n], "(r", i.ra, ", ", i.f == RI10 ? S(i.imm) : S("r", i.rb), ")) [[unlikely]] { ", flush(m), " return spu_halt(c, ", addr(pc), "); }")); w("  " + jump(s[0], m)); break;
        case CBI: off("  "); on_at("  ", s[0]); w("  " + jump(s[0], m)); break;
        case TABLE: w(S("  { uint32_t t = w0(r", i.ra, ") & 0x3fffc; switch (t", p.pic ? " - B" : "", ") {")); for (int t : s) w(S("    case ", h(t), ": ", jump(t, m))); w(S("  } ", flush(m), " return t; }")); break;
        case BI: if (i.n == I_iret) w(S("  { ", flush(m), " uint32_t t = c.srr0 & 0x3fffc;")); else w(S("  { uint32_t t = w0(r", i.ra, ") & 0x3fffc; ", flush(m))); off("    "); on(); w("    return t; }"); break;
        case ICOND:
            w(S("  if (", test, "{")); off("    ");
            if (s.size() > 1) { on_at("    ", s[1]); w("    " + jump(s[1], m)); } else { w(S("    uint32_t t = w0(r", i.ra, ") & 0x3fffc; ", flush(m))); on(); w("    return t;"); } w("  }"); w("  " + jump(s[0], m)); break;
        case STOP: w(S("  ", flush(m), " { uint32_t n = spu_stop(c, ", h(i.n == I_stop ? i.imm : 0x3fff), ", ", addr(pc), ", ", addr(cont), "); if (n != ", addr(cont), ") return n; }")); resume(cont); break;
        case CALL: {
            if (auto g = special.find(pc); g != special.end()) { w(S("  r", i.rt, " = pref(", addr(pc + 4), ");")); for (const Insn& j : generated(p, g->second)) { M none = 0; emit_insn(j, none, out); } w("  " + flush(m)); resume(cont); break; }
            if (i.n == I_bisled) { unsupported(i); w(S("  ", flush(m), " spu_fatal(c, ", addr(pc), ", \"unhandled bisled\");")); break; } Str call;
            if (i.n == I_bisl) { w(S("  { uint32_t t = w0(r", i.ra, ") & 0x3fffc; r", i.rt, " = pref(", addr(cont), "); ", flush(m))); off("    "); on(); call = S("spu_call_indirect(c, ls, t, ", addr(cont), ")"); }
            else { const int t = target(i), y = block(t); w(S("  { r", i.rt, " = pref(", addr(cont), "); ", flush(m))); call = y >= 0 ? S("spu_call(c, ls, &f_", x5(B[owner[y]].a), ", ", addr(t), ", ", addr(cont), ")") : S("spu_call_indirect(c, ls, ", addr(t), ", ", addr(cont), ")"); }
            w(S("    uint32_t n = ", call, "; if (n != ", addr(cont), ") [[unlikely]] return n; }")); resume(cont); break; }
        default: break;
        }
    }
    w("}\n");
}

// A function whose callers and callees are known (RegFlow): what both keep in host variables does not go through the context.
void Gen::emit_flow(int f, Lines& out) {
    const RegFlow& F = *flow; const auto& blocks = funcs[f]; auto own = [&](int x) { return x >= 0 && owner[x] == f; }; auto live = [&](int x) { return x < 0 ? ALL : F.live[x]; }; auto w = [&](Str s) { out.push_back(std::move(s)); };
    opaque = denormal_consts(blocks); auto known = constants(f); M regs; for (int b : blocks) { regs |= F.df[b] | lv[b]; for (const Insn& i : insns(b)) regs |= uses(i).mask(); }
    begin_function(f, regs, out); for (int e : blocks) if (enterable[e]) w(S("E_", x5(B[e].a), ": ", load(lv[e]), " goto L_", x5(B[e].a), ";"));
    for (int b : blocks) {
        const Block& x = B[b]; const auto& s = x.s; const int cont = x.cont; const M m = dirty[b] | F.df[b]; M plain = 0; for (auto& e : est) e.k = 0; facts = known[b];
        w(S("L_", x5(x.a), ":;")); emit_body(x.ins, x.ins.size() - (x.kind != FALL && x.kind != BAD), plain, out);
        auto jump = [&](int t) { const int y = block(t); if (own(y)) return S("goto L_", x5(t), ";"); if (y < 0) return S("{ ", flush(m), " return ", addr(t), "; }"); return S("{ ", flush(m & (live(y) | 2)), " [[clang::musttail]] return f_", x5(B[owner[y]].a), "(c, ls, ", addr(t), "); }"); };
        if (x.kind == BAD) { w(S("  ", flush(m), " spu_fatal(c, ", addr(x.ins.empty() ? x.a : x.ins.back().pc + 4), ", \"undecodable instruction\");")); continue; } if (x.kind == FALL) { w("  " + jump(s[0])); continue; }
        const Insn& i = x.ins.back(); const int pc = (int)i.pc; const u32 in = i.word & 0xc0000; w(S("  // ", x5(pc), " ", text(i))); if (polls(x)) w("  poll();"); const Str ret = flush(pre[b]), back = S(load(reload[b]), " goto L_", x5(cont), ";");
        auto leave = [&](const Str& t) { if (in == 0x80000) w("    c.int_enabled = 0;"); if (in == 0x40000) w(S("    c.int_enabled = 1; if (c.int_pending) [[unlikely]] return spu_interrupts_enabled(c, ", t, ");")); }; // bi, iret
        switch (x.kind) {
        case BR: w("  " + jump(s[0])); break;
        case COND: w(S("  if (", branch_test(i), jump(s[0]))); w("  " + jump(s[1])); break;
        case HALT: w(S("  if (", NAME[i.n], "(r", i.ra, ", ", i.f == RI10 ? S(i.imm) : S("r", i.rb), ")) [[unlikely]] return spu_halt(c, ", addr(pc), ");")); w("  " + jump(s[0])); break;
        case CBI: if (in) { w("  { " + flush(m)); leave(addr(s[0])); w("  }"); } w("  " + jump(s[0])); break;
        case TABLE: for (auto& [t, l] : table_switch(i, s)) w(t < 0 ? l : S("    case ", l, ": ", jump(t))); break;
        case BI: w(S("  { uint32_t t = ", i.n == I_iret ? Str("c.srr0") : S("w0(r", i.ra, ")"), " & 0x3fffc; ", ret)); leave("t"); w("    return t; }"); break;
        case ICOND:
            w(S("  if (", branch_test(i), "{")); if (s.size() > 1) { if (in) w("    " + flush(m)); leave(addr(s[1])); w("    " + jump(s[1])); } else { w(S("    uint32_t t = w0(r", i.ra, ") & 0x3fffc; ", ret)); leave("t"); w("    return t;"); } w("  }"); w("  " + jump(s[0])); break;
        case STOP: w(S("  ", ret, " { uint32_t n = spu_stop(c, ", h(i.n == I_stop ? i.imm : 0x3fff), ", ", addr(pc), ", ", addr(cont), "); if (n != ", addr(cont), ") return n; }")); w(own(x.cx) && !F.noreturn[b] ? "  " + back : S("  return ", addr(cont), ";")); break;
        case CALL: {
            if (special.count(pc)) die("generated code in a program whose registers are followed"); if (i.n == I_bisled) { unsupported(i); w(S("  ", flush(m), " spu_fatal(c, ", addr(pc), ", \"unhandled bisled\");")); break; } Str call;
            if (i.n == I_bisl) { w(S("  { uint32_t t = w0(r", i.ra, ") & 0x3fffc; r", i.rt, " = pref(", addr(cont), "); ", ret)); leave("t"); call = S("spu_call_indirect(c, ls, t, ", addr(cont), ")"); }
            else { const int t = target(i), y = block(t); w(S("  { r", i.rt, " = pref(", addr(cont), "); ", ret)); call = y < 0 ? S("spu_call_indirect(c, ls, ", addr(t), ", ", addr(cont), ")") : S("spu_call", F.known(b) >= 0 ? "_flow" : "", "(c, ls, &f_", x5(B[owner[y]].a), ", ", addr(t), ", ", addr(cont), ")"); }
            w(S("    uint32_t n = ", call, "; if (n != ", addr(cont), ") [[unlikely]] return n;")); w(F.noreturn[b] || !own(x.cx) ? S("  } return ", addr(cont), ";") : "  } " + back); break; }
        default: break;
        }
    }
    w("}\n");
}

// ---- float runs
// An exact float instruction checks its result for the SPU's extended range and turns -0 into +0. Both can wait: in a run of instructions without side effects the plain host operations are done first, and the
// numbers Run has picked are looked at once, at the end. If one is out of range, everything that depends on the run's float results is computed again with the exact forms. -0 only has to go where something
// looks at the bits.
void Gen::emit_body(const std::vector<Insn>& ins, size_t count, M& plain, Lines& w) {
    std::vector<Insn> run; M tainted = 0; int floats = 0, length = 0; auto one = [&](const Insn& i) { emit_insn(i, plain, w); advance(facts, i, constant); }; auto close = [&] { if (floats < 2) for (auto& i : run) one(i); else if (!run.empty()) emit_run(run, plain, w); run.clear(); tainted = 0; floats = length = 0; };
    for (size_t k = 0; k < count; k++) {
        const Insn& i = ins[k]; const M u = uses(i).mask(); if (BARRIER[i.n] || ((STORES[i.n] || LOADS[i.n]) && u & tainted) || (FAST[i.n] && length >= LONGEST)) close(); if (BARRIER[i.n]) { one(i); continue; }
        run.push_back(i); if (FAST[i.n] || COMPARE[i.n]) { floats++; length += FAST[i.n]; tainted |= defs(i); } else if (u & tainted) tainted |= defs(i); else tainted &= ~defs(i);
    }
    close();
}

// What is known about the registers at the start of every block of function f, whatever way leads there: constants, masks, sizes of numbers.
std::map<int, Facts> Gen::constants(int f) {
    if (!special.empty()) return {}; auto own = [&](int x) { return x >= 0 && owner[x] == f; }; std::set<int> open{ f }; auto opened = [&](int x) { if (own(x)) open.insert(x); }; for (s64 a : an.taken) opened(block(a)); for (int a : extra) opened(block(a));
    for (auto& b : B) { if ((b.kind == CBI || b.kind == ICOND) && inten(b)) for (int x : b.sx) opened(x); if (!flow && b.cont >= 0 && b.kind != HALT) opened(b.cx); } std::map<int, Facts> into; for (int b : open) into[b].fill({}); std::vector<int> work(open.begin(), open.end());
    while (!work.empty()) {
        const int b = work.back(); work.pop_back(); Facts st = into[b]; const Block& x = B[b]; for (const Insn& i : x.ins) advance(st, i, constant); std::vector<int> next; for (int y : x.sx) if (own(y)) next.push_back(y);
        if (x.kind == CALL && own(x.cx) && flow) { const int t = flow->known(b); if (t < 0) st.fill({}); else each_bit(flow->MOD[t], [&](int r) { st[r] = {}; }); next = { x.cx }; } else if (x.kind == STOP) { st.fill({}); next.clear(); if (own(x.cx)) next.push_back(x.cx); }
        for (int y : next) {
            if (open.count(y)) continue; auto [at, added] = into.insert({ y, st }); if (added) { work.push_back(y); continue; } Facts fresh{};
            for (int r = 0; r < 128; r++) { const Fact &v = at->second[r], &q = st[r]; if (!v.k || !q.k) continue; if (q == v) fresh[r] = v; else if (is_mask(q) && is_mask(v)) fresh[r] = { 'm' }; else if (bound(q) != NONE && bound(v) != NONE) fresh[r] = { 'b', std::max(bound(q), bound(v)) }; } if (fresh != at->second) { at->second = fresh; work.push_back(y); }
        }
    }
    return into;
}

void Gen::emit_run(const std::vector<Insn>& run, M& plain, Lines& out) {
    const Run plan(run, facts, constant); const int bars = std::min(3, std::max(1, (plan.checks + 3) / 5)); int looks = 0; auto w = [&](Str s) { out.push_back(std::move(s)); }; auto look = [&](const Str& v) { const int k = looks++ % bars; return S("over", k, " = look(over", k, ", ", v, ");"); };
    if (plan.checks) { Str s = "  {"; for (int k = 0; k < bars; k++) s += S(" __m128 over", k, " = none();"); w(s); } else w("  {"); each_bit(plan.regs, [&](int r) { const Str v = S("r", r); if (has(opaque, r)) w(S("  hide(", v, "); ", look(v))); else w("  " + look(v)); });
    int cur[128]; std::fill(cur, cur + 128, -1); std::vector<char> raw, hits; Lines redo; // cur: register -> its newest value; raw: values that may be -0; hits, redo: values to compute again
    auto name = [&](int r, bool any_zero, const char* zero) { if (cur[r] < 0) return S("r", r); return any_zero || !raw[cur[r]] ? S("t", cur[r]) : S(zero, "(t", cur[r], ")"); };
    auto word = [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
    auto put = [&](const Str& s, bool any_zero, const char* zero = "nz") { // every r<n> of the statement by its newest value
        Str o; for (size_t i = 0; i < s.size();) { size_t e = i + 1; int r = 0; if (s[i] == 'r' && !(i && word(s[i - 1]))) while (e < s.size() && s[e] >= '0' && s[e] <= '9') r = r * 10 + (s[e++] - '0'); if (e > i + 1 && !(e < s.size() && word(s[e]))) o += name(r, any_zero, zero), i = e; else o += s[i++]; } return o; };
    for (int k = 0; k < (int)run.size(); k++) {
        const Insn& i = run[k]; const int d = def(i), was = unhandled_sum; const Str e = expr(i, plain); if (unhandled_sum != was) die(S(p.name, ": ", NAME[i.n], " in a run of float instructions")); const bool host = FAST[i.n] || plan.fast[k], az = ANY_ZERO[i.n]; const M u = uses(i).mask();
        if (FLOAT[i.n]) each_bit(u & opaque, [&](int r) { w(cur[r] < 0 ? S("  hide(r", r, ");") : S("  hide(t", cur[r], ");")); }); const Str tail = S("  // ", x5(i.pc), " ", text(i));
        if (e.empty()) w("  " + tail); else if (d < 0) w(S("  ", put(e, az), tail));
        else {
            const Str rhs = e.substr(e.find(" = ") + 3); const int id = (int)raw.size(); const Str t = S("t", id); bool hit = host; each_bit(u, [&](int r) { hit |= cur[r] >= 0 && hits[cur[r]]; }); const Str see = plan.at[k] ? " " + look(t) : "", r = put(rhs, az);
            if (host) { const size_t l = strlen(NAME[i.n]); w(S("  V ", t, " = ", NAME[i.n], "_x", r.substr(l, r.size() - l - 1), ";", see, tail)); } else w(S("  V ", t, " = ", r, see, tail));
            raw.push_back(FAST[i.n]); hits.push_back(hit); if (hit) redo.push_back(S(t, " = ", put(rhs, false, "pz"))); cur[d] = id;
        }
        advance(facts, i, constant); if (d >= 0) { plain &= ~bit(d); if (KIND[i.n]) plain |= bit(d); }
    }
    std::vector<std::pair<int, int>> last; for (int r = 0; r < 128; r++) if (cur[r] >= 0 && raw[cur[r]]) last.push_back({ r, cur[r] }); auto of = [&](auto f, const char* by = " ") { Lines x; for (auto& y : last) x.push_back(f(y)); return join(x, by); }; // last: the registers leave the run without -0
    if (!last.empty()) w("  V " + of([](auto& x) { return S("q", x.first, " = nz(t", x.second, ")"); }, ", ") + ";");
    if (plan.checks) { Str o; for (int k = 1; k < bars; k++) o += "both("; o += "over0"; for (int k = 1; k < bars; k++) o += S(", over", k, ")"); w(S("  if (beyond<", plan.K, ">(", o, ")) [[unlikely]] { ", join(redo, " "), " ", of([](auto& x) { return S("q", x.first, " = t", x.second, ";"); }), " }")); }
    Lines l; for (int r = 0; r < 128; r++) if (cur[r] >= 0) l.push_back(S("r", r, " = ", raw[cur[r]] ? S("q", r) : S("t", cur[r]), ";")); w(S("  ", join(l, " "), " }"));
}

void Gen::emit_insn(const Insn& i, M& plain, Lines& w) {
    const int was = unhandled_sum, d = def(i); if (FLOAT[i.n]) each_bit(uses(i).mask() & opaque, [&](int r) { w.push_back(S("  hide(r", r, ");")); }); Str e = expr(i, plain); if (unhandled_sum != was) e = S("spu_fatal(c, ", addr(i.pc), ", \"unhandled instruction ", NAME[i.n], "\");");
    w.push_back(S("  ", e, "  // ", x5(i.pc), " ", text(i))); if (d >= 0) { plain &= ~bit(d); if (KIND[i.n]) plain |= bit(d); }
}

// A jump through a table: the targets are addresses, too far apart for the compiler to make a table of its own (it would search, up to seven compares for the interpreter of Havok's bounding volume code). So the
// address is turned into a number first. Lines (-1), and (target, case) for the cases.
std::vector<std::pair<int, Str>> Gen::table_switch(const Insn& i, const std::vector<int>& targets) {
    const Str t = S("w0(r", i.ra, ") & 0x3fffc"), bias = p.pic ? " - B" : ""; std::vector<std::pair<int, Str>> l; const int lo = *std::min_element(targets.begin(), targets.end()), hi = *std::max_element(targets.begin(), targets.end()), n = ((hi - lo) >> 2) + 1;
    if (targets.size() < 5 || n > 16384 || targets.size() > 254) { l.push_back({ -1, S("  { uint32_t t = ", t, "; switch (t", bias, ") {") }); for (int x : targets) l.push_back({ x, h(x) }); }
    else { std::vector<Str> at(n, "0"); for (size_t k = 0; k < targets.size(); k++) at[(targets[k] - lo) >> 2] = S(k + 1); l.push_back({ -1, S("  { static const uint8_t at[", n, "] = {", join(at, ","), "}; uint32_t t = ", t, ", k = (t", bias, " - ", h(lo), ") >> 2; switch (k < ", n, " ? at[k] : 0) {") }); for (size_t k = 0; k < targets.size(); k++) l.push_back({ targets[k], h((s64)k + 1) }); }
    l.push_back({ -1, "  } spu_fatal(c, t, \"jump to an address that is not in its table\"); }" }); return l;
}
bool Gen::polls(const Block& b) { // a short backward loop that only loads may be waiting for another agent to write local store
    const int pc = (int)b.ins.back().pc; for (int t : b.s) if (t <= pc && pc - t < 24 * 4) { bool good = true, loads = false; for (int a = t; a <= pc && good; a += 4) { const Insn* i = an.get(a); good = i && !STORES[i->n] && !WAITS[i->n] && !CALLS[i->n]; if (good) loads |= LOADS[i->n]; } if (good && loads) return true; } return false;
}

// ---- files
static Str json(const Str& s) { Str o = "\""; for (unsigned char c : s) if (c == '"' || c == '\\') { o += '\\'; o += (char)c; } else if (c < 32 || c > 126) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; } else o += (char)c; return o + "\""; }
static const Str HEAD = "// Generated by port/tools/spurecomp. Do not edit.\n"; using File = std::function<void(const Str&, const Str&)>;
// What is written by hand takes its place in a translated function, out[at..]
void Gen::natives(int f, Lines& out, size_t at) {
    const int a = B[f].a; const Str name = S("f_", x5(a)), head = S("uint32_t ", name, "(SpuContext& c, uint8_t* ls, uint32_t pc) {");
    if (scalar_wanted(p.name)) { Str all; for (size_t k = at; k < out.size(); k++) { if (k > at) all += '\n'; all += out[k]; } out.resize(at); out.push_back(scalarize(*this, f, all)); }
    for (auto& n : NATIVE_AT) if (n.at == a && p.hash == n.hash) for (auto& [b, macro] : n.macros) {
        if (b == CALLS_) { // uint32_t n = spu_call..(.., 0xBACK); if
            for (size_t k = at; k < out.size(); k++) { Str& s = out[k]; const Str from = "uint32_t n = spu_call"; for (size_t i = 0; (i = s.find(from, i)) != Str::npos;) {
                const size_t call = i + from.size() - 8, end = s.find(';', call); if (end == Str::npos) break; const size_t hex = s.rfind(", 0x", end); if (s.compare(end, 4, "; if") || s[end - 1] != ')' || hex == Str::npos || hex < call) { i = end; continue; }
                const Str with = S(macro, "(", s.substr(hex + 2, end - 1 - hex - 2), ", ", s.substr(call, end - call), ") if"); s.replace(call, end + 4 - call, with); i = call + with.size(); } }
            continue; }
        const Str mark = b ? S("L_", x5(b), ":;") : head; size_t k = at, i = 0; for (; k < out.size(); k++) { for (i = 0; (i = out[k].find(mark, i)) != Str::npos; i++) if (i + mark.size() == out[k].size() || out[k][i + mark.size()] == '\n') break; if (i != Str::npos) break; }
        if (k == out.size()) die(S(p.name, ": no place for ", macro)); out[k].insert(i + mark.size(), S(" ", macro));
    }
    if (const Native* n = native_of(p, a)) {
        size_t k = at; while (k < out.size() && out[k].compare(0, 9 + name.size() + 1, S("uint32_t ", name, "("))) k++; if (k == out.size()) die(S(p.name, ": no function for ", n->name)); out[k].insert(9 + name.size(), "_steps");
        out.push_back(S("uint32_t ", name, "(SpuContext& c, uint8_t* ls, uint32_t pc) { if (pc == ", h(a), " && kz::native::", n->name, "(c, ls)) return spu_word0(c.r[0]) & 0x3fffc; return ", name, "_steps(c, ls, pc); }\n"));
    }
}
std::vector<Str> Gen::write(const File& file) {
    std::vector<Str> files; std::vector<Lines> chunks(1); int count = 0; for (auto& [f, blocks] : funcs) { if (count > INSNS_PER_FILE) { chunks.emplace_back(); count = 0; } const size_t at = chunks.back().size(); if (flow) emit_flow(f, chunks.back()); else emit_plain(f, chunks.back()); natives(f, chunks.back(), at); for (int b : blocks) count += (int)B[b].ins.size(); }
    bool own = false; for (auto& n : NATIVE) own |= p.hash == n.hash; for (auto& n : NATIVE_AT) own |= p.hash == n.hash;
    Str s = S(HEAD, "#pragma once\n#include \"kz/spu_ops.h\"\n", own ? "#include \"kz/spu_native.h\"\n" : "", "namespace kz::gen_", p.name, " {\n");
    for (auto& [f, l] : funcs) { add(s, S("uint32_t f_", x5(B[f].a), "(SpuContext& c, uint8_t* ls, uint32_t pc);\n")); if (native_of(p, B[f].a)) add(s, S("uint32_t f_", x5(B[f].a), "_steps(SpuContext& c, uint8_t* ls, uint32_t pc);\n")); } file(p.name + ".h", s + "}\n");
    for (size_t k = 0; k < chunks.size(); k++) { files.push_back(S(p.name, k < 10 ? "_0" : "_", k, ".cpp")); file(files.back(), S(HEAD, "#include \"", p.name, ".h\"\nnamespace kz::gen_", p.name, " {\nusing namespace kz::spu;\n\n", join(chunks[k], "\n"), "}\n")); }
    int lo = -1, hi = 0; for (size_t b = 0; b < B.size(); b++) if (enterable[b]) { if (lo < 0) lo = B[b].a; hi = B[b].a + 4; } const int n = (hi - lo) >> 2; s = S(HEAD, "#include \"", p.name, ".h\"\nnamespace kz {\nusing namespace gen_", p.name, ";\nstatic const uint16_t kIndex[", n, "] = {\n");
    for (int k = 0; k < n; k++) { const int b = block(lo + 4 * k); add(s, b >= 0 && enterable[b] ? 1 + fn_ids[owner[b]] : 0); s += k % 32 == 31 || k == n - 1 ? ",\n" : ","; } s += "};\nstatic const SpuFn kFns[] = {\n"; size_t k = 0; for (auto& [f, l] : funcs) { add(s, S("f_", x5(B[f].a))); k++; s += k % 8 == 0 || k == funcs.size() ? ",\n" : ", "; }
    Str guid; for (int q = 0; q < 16; q++) add(guid, S(q ? ", " : "", "0x", Hex{ p.guid.empty() ? 0u : p.guid[q], 2 })); s += S("};\nextern const SpuProgram kSpuProgram_", p.name, " = {\n    \"", p.name, "\", ", json(p.label), ", ", h((s64)p.img_off + 0x10000), ", ", h(p.base), ", ", h((s64)p.image.size()), ", ", h(p.mem_size), ", ", h(p.entry), ", ", (int)p.pic, ",\n    {", guid, "},\n    ", h(lo), ", ", n, ", kIndex, kFns};\n}  // namespace kz\n");
    files.push_back(p.name + "_table.cpp"); file(files.back(), s); return files;
}

static void write_registry(const std::vector<Str>& names, const std::vector<Str>& files, const File& file) {
    Str s = HEAD + "#include \"kz/spu_context.h\"\nnamespace kz {\n"; for (auto& n : names) add(s, S("extern const SpuProgram kSpuProgram_", n, ";\n")); s += "extern const SpuProgram* const kSpuPrograms[] = {\n"; for (auto& n : names) add(s, S("    &kSpuProgram_", n, ",\n")); file("registry.cpp", s + S("};\nextern const uint32_t kSpuProgramCount = ", names.size(), ";\n}\n"));
    s = "# Generated by port/tools/spurecomp. Static library kz_spu; the runtime supplies the functions\n# marked RUNTIME in kz/spu_context.h.\ncmake_minimum_required(VERSION 3.20)\nproject(kz_spu CXX)\nset(CMAKE_CXX_STANDARD 20)\nadd_library(kz_spu STATIC\n  registry.cpp\n"; for (auto& f : files) add(s, S("  ", f, "\n"));
    file("CMakeLists.txt", s + ")\ntarget_include_directories(kz_spu PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../../runtime/include)\n# -frounding-math: the code runs with MXCSR set to truncate, FTZ and DAZ, so constants must not be\n# folded with the default rounding mode.\n"
        "target_compile_options(kz_spu PRIVATE /O2 /arch:AVX2 /EHs-c- /GR- /GS- -Wno-unused-label\n  /clang:-frounding-math /clang:-fdenormal-fp-math=preserve-sign /clang:-ffp-contract=off)\n");
}

struct Result { std::vector<Str> files; Str line; int instructions = 0; };
static Result translate(const Program& p, const File& file) {
    Gen g(p); Result r; r.files = g.write(file); r.instructions = (int)g.an.insn.size(); Lines un; for (auto& [n, c] : g.unhandled) un.push_back(S("'", n, "': ", c));
    char b[96]; snprintf(b, sizeof b, "%-9s insns %6zu functions %5zu unhandled {", p.name.c_str(), g.an.insn.size(), g.funcs.size()); r.line = S(b, join(un, ", "), "}"); return r;
}

// Every SPU program of an EBOOT, by up to `jobs` threads. The files go to `file`, which several threads call at once
int run(const std::vector<u8>& eboot, const File& file, unsigned jobs) {
    const auto start = std::chrono::steady_clock::now(); std::vector<Program> progs = scan(eboot); for (auto& p : progs) for (u8 x : digest::sha1(p.image.data(), p.image.size())) add(p.hash, Hex{ x, 2 }); if (progs.empty()) die("no SPU programs in this EBOOT");
    // The programs do not depend on each other. The largest first, so that no thread is left with one at the end; the results are kept in the order of the programs, so the output is the same with any number of threads.
    std::vector<int> order(progs.size()); for (size_t k = 0; k < order.size(); k++) order[k] = (int)k; std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return progs[a].image.size() > progs[b].image.size(); });
    std::vector<Result> done(progs.size()); std::atomic<size_t> next{ 0 }; std::mutex m; Str error; jobs = std::max(1u, std::min(jobs, (unsigned)progs.size()));
    const auto work = [&] { for (size_t k; (k = next++) < order.size();) try { done[order[k]] = translate(progs[order[k]], file); } catch (const std::exception& e) { std::lock_guard g(m); if (error.empty()) error = progs[order[k]].name + ": " + e.what(); next = order.size(); } };
    std::vector<std::thread> pool; for (unsigned k = 1; k < jobs; k++) pool.emplace_back(work); work(); for (auto& t : pool) t.join(); if (!error.empty()) die(error);
    std::vector<Str> names, files; int total = 0; for (size_t k = 0; k < progs.size(); k++) { const Result& r = done[k]; names.push_back(progs[k].name); files.insert(files.end(), r.files.begin(), r.files.end()); total += r.instructions; puts(r.line.c_str()); }
    write_registry(names, files, file); printf("%zu programs, %d instructions, %u at once, %.1fs\n", progs.size(), total, jobs, std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count()); return 0;
}
}
