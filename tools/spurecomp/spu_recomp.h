// The SPU recompiler as K2XPC.exe has it (K2XPC.exe --recompile-spu, called by game_build.cpp): the SPU programs inside the game's executable -> C++ (docs/SPU.md).
// Written after the Python scripts beside it, which stay as the reference: tests/spurecomp/same.sh compares every file both write, byte for byte. A change goes into both.
#pragma once
#include <algorithm>
#include <array>
#include <climits>
#include <cstdint>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace spurecomp {
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using s32 = int32_t; using u64 = uint64_t; using s64 = int64_t;
[[noreturn]] inline void die(const std::string& s) { throw std::runtime_error(s); }

// ---- text
struct Hex { u32 v; int pad = 0; };                                    // {:x}
inline Hex x5(s64 v) { return { (u32)v, 5 }; }
inline void add(std::string& s, const std::string& x) { s += x; }
inline void add(std::string& s, const char* x) { s += x; }
inline void add(std::string& s, char x) { s += x; }
inline void add(std::string& s, Hex x) { char b[12]; int n = 12; do b[--n] = "0123456789abcdef"[x.v & 15]; while (x.v >>= 4); while (12 - n < x.pad) b[--n] = '0'; s.append(b + n, 12 - n); }
inline void add(std::string& s, s64 v) { s += std::to_string(v); }
inline void add(std::string& s, int v) { add(s, (s64)v); }
inline void add(std::string& s, u32 v) { add(s, (s64)v); }
inline void add(std::string& s, size_t v) { add(s, (s64)v); }
template <class... A> std::string S(const A&... a) { std::string s; (add(s, a), ...); return s; }
inline std::string h(s64 v) { return S("0x", Hex{ (u32)v }); }
inline std::string join(const std::vector<std::string>& l, const char* by) { std::string s; for (size_t k = 0; k < l.size(); k++) { if (k) s += by; s += l[k]; } return s; }

// ---- registers as a mask of 128 bits
struct M {                                                             // (not __int128: Microsoft's containers put one where 8 divides the address, and the compiler reads it as if 16 did)
    u64 a = 0, b = 0; constexpr M() = default; constexpr M(u64 low) : a(low) {} constexpr M(u64 low, u64 high) : a(low), b(high) {} constexpr explicit operator bool() const { return a || b; } constexpr bool operator==(const M&) const = default;
    friend constexpr M operator&(M x, M y) { return { x.a & y.a, x.b & y.b }; } friend constexpr M operator|(M x, M y) { return { x.a | y.a, x.b | y.b }; } friend constexpr M operator~(M x) { return { ~x.a, ~x.b }; }
    constexpr M& operator&=(M y) { return *this = *this & y; } constexpr M& operator|=(M y) { return *this = *this | y; }
};
constexpr M bit(int r) { return r < 64 ? M(1ull << r) : M(0, 1ull << (r - 64)); }
constexpr bool has(M m, int r) { return (r < 64 ? m.a >> r : m.b >> (r - 64)) & 1; }
constexpr M below(int r) { return r < 64 ? M((1ull << r) - 1) : M(~0ull, (1ull << (r - 64)) - 1); }      // $0 to the one before r
constexpr M ALL = ~M(), SAVED = ~below(80) | 2;                        // $1, $80..$127
constexpr M ARGS = below(32);                                          // what an unknown callee may read
constexpr M RESULT = (ARGS & ~M(4)) | SAVED;                           // what an unknown caller may read
constexpr M CLOBBERED = ~SAVED;
constexpr M OUT = below(13) & ~below(2);                               // what code outside of the program may read as arguments: $2..$12
template <class Fn> void each_bit(M m, Fn fn) { for (int w = 0; w < 2; w++) for (u64 x = w ? m.b : m.a; x; x &= x - 1) fn(w * 64 + __builtin_ctzll(x)); }

// ---- instructions (spu_program.cpp)
enum Form : u8 { RR, RI7, RI8, RI10, RI16, RI18, RRR };
enum Op : u8 {
#define X(n, f, c) I_##n,
#include "spu_ops.inc"
#undef X
    OPS
};
inline constexpr const char* NAME[OPS] = {
#define X(n, f, c) #n,
#include "spu_ops.inc"
#undef X
};
struct OpSet {                                                         // made by the compiler from the names: a name that does not exist does not compile
    u64 b[4] = {}; constexpr OpSet() = default; constexpr bool operator[](Op o) const { return b[o >> 6] >> (o & 63) & 1; } friend constexpr OpSet operator|(OpSet a, const OpSet& c) { for (int k = 0; k < 4; k++) a.b[k] |= c.b[k]; return a; }
    consteval OpSet(const char* s) {
        while (*s) { while (*s == ' ') s++; int k = 0, n = 0; for (; k < OPS; k++) { for (n = 0; NAME[k][n] && NAME[k][n] == s[n]; n++) {} if (!NAME[k][n] && (!s[n] || s[n] == ' ')) break; } if (k == OPS) throw "no such instruction"; b[k >> 6] |= 1ull << (k & 63); s += n; }
    }
};
inline constexpr OpSet COND_BR("brz brnz brhz brhnz"), IND_COND("biz binz bihz bihnz"), STORES("stqd stqx stqa stqr"), LOADS("lqd lqx lqa lqr"), PAD("nop lnop hbr hbra hbrr"), END("br bra bi iret"), HALTS("heq heqi hgt hgti hlgt hlgti"), CALLS("brsl brasl bisl bisled"),
    FAST("fa fs fm fma fms fnms"), COMPARE("fcgt fcmgt fceq fcmeq"), KIND("cbd chd cwd cdd cbx chx cwx cdx");
struct Insn { u32 pc, word; Op n; Form f; u8 rt, ra, rb, rc; s32 imm; };
bool decode(u32 word, u32 pc, Insn& i);                                // false: not an instruction. Branch, lqr/stqr and hint immediates stay raw
inline int sx(u32 v, int bits) { return (int)(v << (32 - bits)) >> (32 - bits); }
inline int pcrel(const Insn& i) { return (i.pc + (sx(i.imm, 16) << 2)) & 0x3ffff; }
inline int absaddr(const Insn& i) { return (i.imm << 2) & 0x3ffff; }
int target(const Insn& i);                                             // -1: none known
struct Regs { int n = 0; u8 r[4]; const u8* begin() const { return r; } const u8* end() const { return r + n; } M mask() const { M m = 0; for (u8 x : *this) m |= bit(x); return m; } };
Regs uses(const Insn& i);                                              // in ascending order
int def(const Insn& i);                                                // the register it writes, or -1
inline M defs(const Insn& i) { const int d = def(i); return d < 0 ? 0 : bit(d); }
std::string text(const Insn& i);
inline int imm16(const Insn& i) { return i.imm & 0x8000 ? i.imm - 65536 : i.imm; }

// ---- programs (spu_program.cpp)
enum Kind { ELF, WWS, SPURSJOB, POLICY };
struct Program {
    std::string name, label, hash /* SHA-1 of the image */; Kind kind = ELF; u32 file_off = 0, file_end = 0, base = 0, entry = 0, mem_size = 0, img_off = 0; bool pic = false;
    std::vector<u8> image, guid; std::vector<std::pair<s64, s64>> text, ro; std::vector<s64> roots;
    s64 word(s64 a) const { const s64 o = a - base; return o >= 0 && o <= (s64)image.size() - 4 ? (s64)((u32)image[o] << 24 | image[o + 1] << 16 | image[o + 2] << 8 | image[o + 3]) : -1; } // -1: outside
    bool in_text(s64 a) const { for (auto& t : text) if (t.first <= a && a < t.second) return true; return false; }
};
std::vector<Program> scan(const std::vector<u8>& d);

// ---- code, control flow and function boundaries of one program (spu_analyze.cpp)
struct Analysis {
    const Program& p; std::deque<Insn> insn; std::vector<int> at;      // insn: in the order they were reached; at: word -> number in it + 1
    std::set<s64> leaders, call_targets, roots, taken, seen_const; std::map<int, int> const_br; std::map<int, std::vector<int>> jumps; std::vector<char> table; std::vector<int> unresolved;
    struct Ea { u8 kind = 0; int ea = 0; }; std::vector<Ea> facts_;    // constant address of a load or store. 1: absolute, 2: plus the load bias
    explicit Analysis(const Program& p);
    const Insn* get(s64 a) const { return a >= 0 && !(a & 3) && (size_t)(a >> 2) < at.size() && at[a >> 2] ? &insn[at[a >> 2] - 1] : nullptr; }
    const Ea* fact(s64 a) const { return a >= 0 && (size_t)(a >> 2) < facts_.size() && facts_[a >> 2].kind ? &facts_[a >> 2] : nullptr; }
private:
    bool in_table(s64 a) const { return a >= 0 && !(a & 3) && (size_t)(a >> 2) < table.size() && table[a >> 2]; }
    bool code_at(s64 a, Insn& i) const { const s64 w = p.word(a); if (w < 0) die(p.name + ": text outside of the image"); return decode((u32)w, (u32)a, i); }
    const Insn* fetch(s64 a); bool plausible(s64 a) const; std::vector<int> find_table(int pc); void trace(std::vector<s64> work); void run();
    bool starts_function(s64 a) const; s64 sweep() const; bool looks_like_entry(s64 a) const; int run_len(s64 a) const;
};

// ---- what is known about numbers (spu_floatrun.cpp)
struct Fact { char k = 0; int e = 0; std::array<u32, 4> w{}; bool operator==(const Fact& o) const { return k == o.k && (k == 'b' ? e == o.e : k != 'c' || w == o.w); } }; // 'c': these words; 'b': finite and below 2^e; 'm': every word 0 or all ones; 0: nothing
using Facts = std::array<Fact, 128>;
using Const = std::function<const std::array<u32, 4>*(int pc)>;        // the 16 bytes a load gives, when they are constant
constexpr int NONE = INT_MIN;
int bound(const Fact& f);                                              // magnitude below 2^this, or NONE
bool is_mask(const Fact& f);
struct Selected { char how = 0; std::array<u32, 4> w{}; int n = 0; int src[2]; }; // 'c': the words; 'm': every word is a whole word of these sources, or zero; 0: bytes are mixed
void advance(Facts& f, const Insn& i, const Const& c);
struct Limits {                                                        // which values of a run of float instructions have to be looked at
    enum How : u8 { MUL, ADD, MAD, CMP, MAX, ANY }; struct Step { How how; int v; std::vector<int> x; int pos = 0, cost = 0; };
    std::vector<int> base; std::vector<Step> ops; int K = 0; std::vector<char> checks; std::vector<int> last; void solve(); private: int eval(const std::vector<char>& c, int K);
};
struct Run { int K = 0, checks = 0; M regs = 0; std::vector<char> at, fast; Run(const std::vector<Insn>& run, const Facts& facts, const Const& c); }; // looks at registers that come in, at results; comparisons that can be the host's

// ---- numbers of one word in host integer registers (spu_scalar.cpp)
struct Gen;
bool scalar_wanted(const std::string& program);
std::string scalarize(Gen& g, int f, const std::string& function);     // a translated function, rewritten

// ---- one program, translated (spu_emit.cpp)
enum End : u8 { BAD, CALL, HALT, STOP, BR, CBI, TABLE, ICOND, BI, COND, FALL };
struct Block { int a = 0; std::vector<Insn> ins; End kind = BAD; std::vector<int> s; int cont = -1; std::vector<int> sx; int cx = -1; }; // s, cont: addresses; sx, cx: the blocks there, or -1
struct RegFlow;
struct Gen {
    const Program& p; Analysis an; std::vector<Block> B; std::vector<int> block_at; std::vector<std::pair<std::string, int>> unhandled; int unhandled_sum = 0, const_loads = 0;
    std::set<int> extra; std::map<int, int> special;                   // special: calls to code that is written when the program runs
    std::map<int, std::vector<int>> funcs; std::vector<int> owner; std::vector<char> enterable; std::map<int, int> fn_ids; std::vector<std::vector<Insn>> with_generated;
    std::set<int> stored; std::vector<std::pair<s64, s64>> ro; RegFlow* flow = nullptr; const Const constant; std::vector<M> dirty, lv, pre, reload;
    explicit Gen(const Program& p); ~Gen(); Gen(const Gen&) = delete;
    int block(s64 a) const { return a >= 0 && !(a & 3) && (size_t)(a >> 2) < block_at.size() ? block_at[a >> 2] : -1; }
    const std::vector<Insn>& insns(int b) const { return with_generated.empty() || with_generated[b].empty() ? B[b].ins : with_generated[b]; }
    std::vector<std::string> write(const std::function<void(const std::string&, const std::string&)>& file); // the files' names
    std::map<int, Facts> constants(int f);
private:
    std::array<u32, 4> held{}; const std::array<u32, 4>* constant_(int a);
    struct { char k = 0; u8 ra = 0; } est[128]; Facts facts{}; M opaque = 0; using Lines = std::vector<std::string>;
    void build_blocks(); Block succ(int a, const std::vector<char>& leader); void partition(); void find_ro(); void plan();
    std::string addr(s64 a) const { return p.pic ? S("(B + ", h(a), ")") : h(a); }
    std::string expr(const Insn& i, M plain); std::string expr1(const Insn& i, M plain); std::string unsupported(const Insn& i); M denormal_consts(const std::vector<int>& blocks);
    void begin_function(int f, M regs, Lines& out); void natives(int f, Lines& out, size_t at); void emit_plain(int f, Lines& out); void emit_flow(int f, Lines& out);
    void emit_body(const std::vector<Insn>& ins, size_t count, M& plain, Lines& w); void emit_run(const std::vector<Insn>& run, M& plain, Lines& w); void emit_insn(const Insn& i, M& plain, Lines& w);
    std::vector<std::pair<int, std::string>> table_switch(const Insn& i, const std::vector<int>& targets); bool polls(const Block& b); bool normal_return(int b) const;
};

// ---- registers around calls (spu_flow.cpp)
struct Val { char k = 0; s32 a = 0; bool operator==(const Val& o) const { return k == o.k && a == o.a; } };
struct State { std::array<Val, 128> r{}; std::vector<std::pair<s32, Val>> m; const Val* mem(s32 s) const; void put(s32 s, const Val& v); void pop(s32 s); }; // m: what lies in the stack frame, by its distance from the stack pointer at entry
struct RegFlow {
    Gen& g; bool compiled; std::vector<M> use, df, saved, keeps, MOD, USE, KILL, live, at_return, after; std::vector<int> callee, link; // callee: -2 no call, -1 not known
    std::vector<char> outside, noreturn, normal; bool started = false; std::vector<int> procs; std::vector<std::vector<int>> body, inside; std::map<std::pair<int, int>, M> restored; std::unordered_map<int, bool> saves;
    std::vector<int> sp_at_exit;                                       // INT_MIN: not known
    bool closed = false, odd = false; M out = ARGS, pointed = ARGS;    // closed: calls through pointers go to procedures that the program knows; out: arguments of code outside of the program; pointed: what a call through a pointer may read; odd: a jump that nothing is known about, so nothing here can be relied on
    std::vector<std::pair<int, bool>> exits;                           // of the last walk: blocks where it ends; is the frame gone, with the return address in $0?
    explicit RegFlow(Gen& g); using Note = std::function<void(const Insn&, const State&)>;
    int known(int b) const { const int t = callee[b]; return t >= 0 && normal[t] ? t : -1; } bool returns(int b) const { const Block& x = g.B[b]; return x.kind == BI || (x.kind == ICOND && x.s.size() < 2); }
    M returned(int b) const;
private:
    std::pair<bool, M> walk(int p, const Note& note = {}); std::vector<int> reach(int p) const; void prove(); void summaries(); void liveness();
    std::vector<M> backwards(const std::vector<int>& blocks, const std::function<M(int)>& at_return, const std::vector<M>* passed);
};

bool handed_wanted(const std::string& program);                        // spu_flow.cpp
int run(const std::vector<u8>& eboot, const std::function<void(const std::string&, const std::string&)>& file, unsigned jobs); // spu_emit.cpp
}
