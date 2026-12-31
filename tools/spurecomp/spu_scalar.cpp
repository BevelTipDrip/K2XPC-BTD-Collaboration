// Numbers of one word in host integer registers: scalar.py (docs/SPU.md).
//
// An SPU has nothing but 128-bit registers, so pointers, counters, flags and table indexes live in word 0 of one. Translated as vectors, each address means taking a word out of a vector register (3 to 4 cycles)
// and each load of a number a shuffle by a mask that comes from a table. Here every register r5 gets a companion s5 that always holds its word 0, computed from the companions of the operands wherever the
// instruction allows it, and whatever only looks at word 0 (addresses, branches, shift counts, channels) reads the companion. Both are written out for every instruction; the compiler drops the ones nobody reads.
// Nothing is approximated: tests/tape compares runs of the game byte for byte.
//
// This works on the text of a translated function, after everything else. Only for the programs in scalar_wanted, where it was measured to help.
#include "spu_recomp.h"

namespace spurecomp {
using Str = std::string;
bool scalar_wanted(const Str& p) { static const std::set<Str> s = { "elf04", "elf06", "elf07", "elf08", "elf09", "elf11", "elf13", "elf16", "elf19", "elf20", "elf21", "elf22", "wws00", "wws01", "wws04", "wws05", "wws23" }; return s.count(p) != 0; }
static Str u(s64 v) { return h(v) + "u"; }
static u32 rep8(s64 v) { return ((u32)v & 0xff) * 0x01010101; }
static u32 rep16(s64 v) { return ((u32)v & 0xffff) * 0x10001; }

// C++ for word 0 of the result, from the companions of the operands; empty: it takes the vector
template <class Sc> static Str word0(const Insn& i, Sc&& s) {
    const Str a = s(i.ra), b = s(i.rb), c = s(i.rc), t = s(i.rt); const int k = i.imm; const auto I = [](const Str& x) { return "(int32_t)" + x; }; const auto H = [](const Str& x) { return "(int32_t)(int16_t)" + x; }; const auto W = [](const Str& x) { return "(uint32_t)(uint16_t)" + x; };
    const int m = k & 63, back = -k & 63;
    switch (i.n) {
    case I_il: return u(imm16(i)); case I_ilh: return u(rep16(k)); case I_ila: return u(k); case I_ilhu: return u((s64)k << 16); case I_iohl: return S(t, " | ", u(k));
    case I_fsmbi: { u32 v = 0; for (int j = 0; j < 4; j++) if (k >> (12 + j) & 1) v |= 0xffu << 8 * j; return u(v); }
    case I_a: return S(a, " + ", b); case I_ai: return S(a, " + ", u(k)); case I_sf: return S(b, " - ", a); case I_sfi: return S(u(k), " - ", a); case I_and: return S(a, " & ", b); case I_andc: return S(a, " & ~", b); case I_or: return S(a, " | ", b); case I_orc: return S(a, " | ~", b);
    case I_xor: return S(a, " ^ ", b); case I_nand: return S("~(", a, " & ", b, ")"); case I_nor: return S("~(", a, " | ", b, ")"); case I_eqv: return S("~(", a, " ^ ", b, ")"); case I_andi: return S(a, " & ", u(k)); case I_ori: return S(a, " | ", u(k)); case I_xori: return S(a, " ^ ", u(k));
    case I_andhi: return S(a, " & ", u(rep16(k))); case I_orhi: return S(a, " | ", u(rep16(k))); case I_xorhi: return S(a, " ^ ", u(rep16(k))); case I_andbi: return S(a, " & ", u(rep8(k))); case I_orbi: return S(a, " | ", u(rep8(k))); case I_xorbi: return S(a, " ^ ", u(rep8(k)));
    case I_ceq: return S("0u - (", a, " == ", b, ")"); case I_ceqi: return S("0u - (", a, " == ", u(k), ")"); case I_cgt: return S("0u - (", I(a), " > ", I(b), ")"); case I_cgti: return S("0u - (", I(a), " > ", k, ")"); case I_clgt: return S("0u - (", a, " > ", b, ")"); case I_clgti: return S("0u - (", a, " > ", u(k), ")");
    case I_ceqh: return S("eq16(", a, ", ", b, ")"); case I_ceqhi: return S("eq16(", a, ", ", u(rep16(k)), ")"); case I_ceqb: return S("eq8(", a, ", ", b, ")"); case I_ceqbi: return S("eq8(", a, ", ", u(rep8(k)), ")");
    case I_mpy: return S("(uint32_t)(", H(a), " * ", H(b), ")"); case I_mpyi: return S("(uint32_t)(", H(a), " * ", k, ")"); case I_mpyu: return S(W(a), " * ", W(b)); case I_mpyui: return S(W(a), " * ", u(k & 0xffff)); case I_mpyh: return S("(", a, " >> 16) * ", b, " << 16");
    case I_mpys: return S("(uint32_t)(", H(a), " * ", H(b), " >> 16)"); case I_mpya: return S("(uint32_t)(", H(a), " * ", H(b), ") + ", c); case I_xshw: return S("(uint32_t)", H(a)); case I_xsbh: return S("sx8(", a, ")"); case I_selb: return S("(", a, " & ~", c, ") | (", b, " & ", c, ")");
    case I_fsm: return S("0u - (", a, " >> 3 & 1)"); case I_shl: return S("shl32(", a, ", ", b, ")"); case I_rotm: return S("shr32(", a, ", 0u - ", b, ")"); case I_rotma: return S("sar32(", a, ", 0u - ", b, ")"); case I_rot: return S("rol32(", a, ", ", b, ")"); case I_roti: return S("rol32(", a, ", ", k & 31, ")");
    case I_shli: return m < 32 ? S(a, " << ", m) : Str("0u"); case I_rotmi: return back < 32 ? S(a, " >> ", back) : Str("0u"); case I_rotmai: return S("(uint32_t)(", I(a), " >> ", std::min(back, 31), ")");
    case I_shlqbyi: return k & 31 ? Str() : a; case I_rotqbyi: return k & 15 ? Str() : a; case I_rotqmbyi: { const int q = -k & 31; return q < 4 ? S(a, " >> ", q * 8) : Str("0u"); }
    default: return {};
    }
}
// Operands of which only word 0 counts
static constexpr OpSet B_ONLY("rotqby rotqbybi rotqmby rotqmbybi shlqby shlqbybi rotqbi rotqmbi shlqbi cbx chx cwx cdx"), A_ONLY("cbd chd cwd cdd cbx chx cwx cdx fsm fsmh fsmb"), CHANNEL("wrch rdch rchcnt sync dsync");

// Addresses within a block as a sum of register values and a constant, and the quadwords that registers were loaded from
struct Sum { std::vector<int> of; s64 plus = 0; bool operator==(const Sum&) const = default; };
struct Where {
    int n = 0; std::map<int, Sum> v, quad;
    const Sum& value(int r) { auto [at, added] = v.try_emplace(r); if (added) at->second.of = { ++n }; return at->second; }
    static Sum add(const Sum& x, const Sum& y) { Sum s = x; s.of.insert(s.of.end(), y.of.begin(), y.of.end()); std::sort(s.of.begin(), s.of.end()); s.plus += y.plus; return s; }
    void fresh(int r) { v.erase(r); quad.erase(r); }
    Sum ea(const Insn& i) {
        switch (i.n) { case I_lqd: case I_stqd: return add(value(i.ra), { {}, i.imm * 16 }); case I_lqx: case I_stqx: { const Sum a = value(i.ra); return add(a, value(i.rb)); } case I_lqa: case I_stqa: return { {}, absaddr(i) }; default: return { {}, pcrel(i) }; }
    }
    void step(const Insn& i) {
        if (STORES[i.n]) { const Sum at = ea(i); std::erase_if(quad, [&](auto& q) { const s64 far = q.second.plus - at.plus; return !(q.second.of == at.of && (far < 0 ? -far : far) >= 31); }); return; } // what may have been overwritten is not looked at again
        if (CHANNEL[i.n]) quad.clear(); if (LOADS[i.n]) { const Sum at = ea(i); fresh(i.rt); quad[i.rt] = at; return; } Sum r; bool known = true;
        if (i.n == I_ai) r = add(value(i.ra), { {}, i.imm }); else if (i.n == I_a) { const Sum a = value(i.ra); r = add(a, value(i.rb)); } else if (i.n == I_il) r = { {}, imm16(i) }; else if (i.n == I_ila) r = { {}, i.imm };
        else if (copies(i)) { r = value(i.ra); const auto at = quad.find(i.ra); const bool q = at != quad.end(); const Sum was = q ? at->second : Sum(); fresh(i.rt); v[i.rt] = r; if (q) quad[i.rt] = was; return; } else known = false;
        if (const int d = def(i); d >= 0) fresh(d); if (known && r.of.size() < 5) v[i.rt] = r;
    }
    static bool copies(const Insn& i) { return (i.n == I_ori || i.n == I_shlqbyi || i.n == I_rotqbyi) && !i.imm; }
};
// Word 0 of a register that a loaded quadword is turned into: read from local store as what it is, a number of 4, 2 or 1 bytes
template <class Sc> static Str from_memory(Where& w, const Insn& i, Sc&& s) {
    const auto at = w.quad.find(i.ra); if (at == w.quad.end()) return {}; const Sum q = at->second;
    if (i.n == I_rotqbyi) { const int k = i.imm & 15; return k <= 12 ? S("word(ls, p", (int)i.ra, " + ", k, ")") : Str(); } if (i.n != I_rotqby) return {};
    const Sum by = w.value(i.rb); if (!(by.of == q.of)) return {}; const s64 far = by.plus - q.plus; return S(far == -2 || far == -3 ? "part_at" : "word_at", "(ls, p", (int)i.ra, ", ", s(i.rb), ")"); // -2, -3: rotated so that its last byte becomes the last of the word
}

// ---- text
static bool wordy(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static bool starts(const Str& s, const char* with, size_t at = 0) { return !s.compare(at, strlen(with), with); }
static int number(const Str& s, size_t& i) { if (i >= s.size() || s[i] < '0' || s[i] > '9') return -1; int v = 0; while (i < s.size() && s[i] >= '0' && s[i] <= '9') v = v * 10 + s[i++] - '0'; return v; }
static int pc_at(const Str& s, size_t i) { if (s.size() < i + 6 || s[i + 5] != ' ') return -1; int v = 0; for (size_t k = i; k < i + 5; k++) { const char c = s[k]; const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; if (d < 0) return -1; v = v * 16 + d; } return v; } // "0abcd "
static int register_of(const Str& s) { if (s.size() < 2 || s[0] != 'r') return -1; size_t i = 1; const int r = number(s, i); return i == s.size() ? r : -1; } // all of it: r12
template <class Fn> static Str calls_of(const Str& x, const char* name, const char* kinds, Fn&& fn) { // name(r12), with anything but a word before it: fn('r', 12) in its place, unless that is empty
    const size_t n = strlen(name); if (x.find(name) == Str::npos) return x; Str o; size_t from = 0;
    for (size_t i = 0; (i = x.find(name, i)) != Str::npos;) { size_t k = i + n; if ((i && wordy(x[i - 1])) || x.size() < k + 3 || x[k] != '(' || !strchr(kinds, x[k + 1])) { i++; continue; } const char kind = x[k + 1]; k += 2; const int r = number(x, k); if (r < 0 || k >= x.size() || x[k] != ')') { i++; continue; } const Str y = fn(kind, r); o.append(x, from, i - from); if (y.empty()) o.append(x, i, k + 1 - i); else o += y; from = i = k + 1; }
    return o.append(x, from);
}
template <class Fn> static Str sets_of(const Str& x, Fn&& fn) { // "r12 = value;", not c.r[12]: fn(12, value) behind it
    Str o; size_t from = 0; for (size_t i = 0; (i = x.find('r', i)) != Str::npos;) { if (i && (wordy(x[i - 1]) || x[i - 1] == '.')) { i++; continue; } size_t k = i + 1; const int r = number(x, k); size_t end; if (r < 0 || x.compare(k, 3, " = ") || (end = x.find(';', k + 3)) == Str::npos) { i++; continue; } o.append(x, from, end + 1 - from); o += fn(r, x.substr(k + 3, end - k - 3)); from = i = end + 1; }
    return o.append(x, from);
}
static std::vector<Str> split(const Str& s, const Str& by) { std::vector<Str> l; for (size_t from = 0;;) { const size_t at = s.find(by, from); l.push_back(s.substr(from, at == Str::npos ? at : at - from)); if (at == Str::npos) return l; from = at + by.size(); } }
static Str strip(const Str& s) { const size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t"); return a == Str::npos ? Str() : s.substr(a, b + 1 - a); }
static Str first_word(const Str& k) { return k.substr(2, k.find(',', 2) - 2) + "u"; } // of K(0x.., ..)

Str scalarize(Gen& g, int f, const Str& function) {
    std::vector<Str> lines; Where w; std::set<int> regs; const auto know = g.constants(f); Facts facts{};
    struct Run { std::map<int, int> cur; std::set<int> soft, done; bool on = false; } run; // inside a float run: register -> its newest value t.., values that hang on float results, registers whose companions are up to date
    const auto sc = [&](int r) { return r < 128 && facts[r].k == 'c' ? u(facts[r].w[0]) : S("s", r); }; // constants that a register keeps over blocks and calls are written out
    const auto plain = [](const Str& x) { return calls_of(calls_of(x, "w0", "r", [](char, int r) { return S("s", r); }), "h1", "r", [](char, int r) { return S("(s", r, " & 0xffff)"); }); };
    const auto words = [&](const Str& x) { return calls_of(calls_of(x, "w0", "r", [&](char, int r) { return sc(r); }), "h1", "r", [&](char, int r) { return S("(", sc(r), " & 0xffff)"); }); };
    const auto copy_of = [&](const Insn& i) { return Where::copies(i) && w.quad.count(i.ra) ? S(" p", (int)i.rt, " = p", (int)i.ra, ";") : Str(); };
    for (const Str& text : split(function, "\n")) {
        if (starts(text, "  V r")) { regs.clear(); for (size_t i = 0; (i = text.find('r', i)) != Str::npos;) { const bool in = i && wordy(text[i - 1]); size_t k = ++i; if (const int r = number(text, k); !in && r >= 0) regs.insert(r); } Str s; for (int r : regs) add(s, S(s.empty() ? "" : ", ", "s", r, ", p", r)); lines.push_back(text); lines.push_back(S("  uint32_t ", s, ";")); continue; }
        if (starts(text, "L_")) { size_t k = 2; int a = 0; for (; k < text.size() && strchr("0123456789abcdef", text[k]); k++) a = a * 16 + (text[k] <= '9' ? text[k] - '0' : text[k] - 'a' + 10); if (k > 2 && starts(text, ":;", k)) { w = {}; const auto at = know.find(g.block(a)); facts = at != know.end() ? at->second : Facts{}; lines.push_back(text); continue; } }
        if (text == "  {" || starts(text, "  { __m128 over")) { run = {}; run.on = true; lines.push_back(text); continue; }
        if (run.on) { //   [hide(x); ]V t3 = value;[ over0 = ..;]  // 01234 text
            size_t i = 2; Str hidden; if (starts(text, "  hide(")) { const size_t e = text.find("); ", 7); if (e != Str::npos) { hidden = text.substr(7, e - 7); i = e + 3; } }
            size_t k = i + 3; int t = -1; if (starts(text, "  ") && starts(text, "V t", i)) t = number(text, k);
            if (t >= 0 && starts(text, " = ", k)) {
                const size_t rest = text.find("  // ", k); const int pc = rest == Str::npos ? -1 : pc_at(text, rest + 5); const size_t semi = text.find(';', k + 3);
                if (pc >= 0 && semi != Str::npos && semi < rest) {
                    // The registers change at the end of the run, the companions at once. What hangs on float results may be computed a second time at the end, so those have none before that.
                    const Insn& in = *g.an.get(pc); Str rhs = text.substr(k + 3, semi - k - 3); const Str behind = text.substr(semi + 1, rest - semi - 1); // " over0 = ..;"
                    const auto val = [&](char kind, int x) -> Str { if (kind == 'r') return sc(x); if (run.soft.count(x)) return {}; for (auto& [q, v] : run.cur) if (v == x) return sc(q); return {}; };
                    bool taint = FAST[in.n] || COMPARE[in.n]; for (int q : uses(in)) if (const auto c = run.cur.find(q); c != run.cur.end() && run.soft.count(c->second)) taint = true;
                    const size_t open = rhs.find('(') + 1; std::vector<Str> args = split(rhs.substr(open, rhs.size() - 1 - open), ", ");
                    const auto only = [&](size_t n) { if (args.size() <= n) return; const Str& x = args[n]; if (x.size() < 2 || (x[0] != 'r' && x[0] != 't')) return; size_t e = 1; const int v = number(x, e); if (v < 0 || e != x.size()) return; if (const Str y = val(x[0], v); !y.empty()) args[n] = S("pref(", y, ")"); };
                    if (B_ONLY[in.n]) only(1); if (A_ONLY[in.n]) only(0); rhs = S(rhs.substr(0, open), join(args, ", "), ")"); rhs = calls_of(rhs, "w0", "rt", val); const bool load = starts(rhs, "ld(ls, "); const int rt = in.rt;
                    Str x; if (!taint) { if (starts(rhs, "K(")) x = first_word(rhs); else if (load) x = S("word(ls, p", rt, ")"); else { x = word0(in, sc); if (x.empty()) x = from_memory(w, in, sc); if (x.empty()) x = S("w0(t", t, ")"); } }
                    const Str head = load ? S("  p", rt, " = (", rhs.substr(7, rhs.size() - 8), ") & 0x3fff0; ") : Str(); if (load) rhs = S("ld(ls, p", rt, ")"); const Str copy = copy_of(in);
                    lines.push_back(S(hidden.empty() ? Str() : S("  hide(", hidden, ");"), head, "  V t", t, " = ", rhs, ";", behind, x.empty() ? Str() : S(" s", rt, " = ", x, ";"), copy, "  // ", text.substr(rest + 5)));
                    run.done.erase(rt); if (const auto c = run.cur.find(rt); c != run.cur.end()) run.soft.erase(c->second); run.cur[rt] = t; if (taint) run.soft.insert(t); else run.done.insert(rt); w.step(in); advance(facts, in, g.constant); continue;
                }
            }
            if (starts(text, "  if (beyond<") || starts(text, "  else {")) { lines.push_back(text); continue; } // reads the registers as they were
            if (starts(text, "  r") && text.size() > 2 && !text.compare(text.size() - 2, 2, " }")) { lines.push_back(sets_of(text, [&](int r, const Str&) { return run.done.count(r) ? Str() : S(" s", r, " = w0(r", r, ");"); })); run.on = false; continue; }
        }
        if (starts(text, "  r")) { size_t k = 3; if (const int r = number(text, k); r >= 0 && starts(text, " = ", k)) { size_t end = Str::npos; for (size_t i = k; (i = text.find(";  // ", i)) != Str::npos; i++) if (pc_at(text, i + 6) >= 0) end = i; // the last one that an address follows
            if (end != Str::npos) if (const Insn& i = *g.an.get(pc_at(text, end + 6)); !CALLS[i.n]) {
                const size_t cut = text.find(";  // "); const Str body = text.substr(0, cut), note = text.substr(cut + 6), lhs = text.substr(0, k); Str rhs = body.substr(k + 3), s = word0(i, sc), pre; if (s.empty()) s = from_memory(w, i, sc); const int rt = i.rt;
                if (B_ONLY[i.n] || A_ONLY[i.n]) {
                    const size_t open = rhs.find('(') + 1; std::vector<Str> args = split(rhs.substr(open, rhs.size() - 1 - open), ", "); if (A_ONLY[i.n]) if (const int q = register_of(args[0]); q >= 0) args[0] = S("pref(", sc(q), ")"); if (B_ONLY[i.n] && args.size() > 1) if (const int q = register_of(args[1]); q >= 0) args[1] = S("pref(", sc(q), ")");
                    rhs = S(rhs.substr(0, open), join(args, ", "), ")");
                }
                if (starts(rhs, "K(")) s = first_word(rhs); else if (starts(rhs, "ld(ls, ")) { pre = S("  p", rt, " = (", rhs.substr(7, rhs.size() - 8), ") & 0x3fff0; "); rhs = S("ld(ls, p", rt, ")"); s = S("word(ls, p", rt, ")"); }
                pre = words(pre); rhs = words(rhs); const Str copy = copy_of(i);
                // The companion first: it may read the old value of the register it replaces.
                lines.push_back(s.empty() ? S(pre, lhs, " = ", rhs, "; s", rt, " = w0(r", rt, ");  // ", note) : S(pre, "  { const uint32_t n = ", s, "; ", strip(lhs), " = ", rhs, "; s", rt, " = n; }", copy, "  // ", note)); w.step(i); advance(facts, i, g.constant); continue;
            } } }
        const size_t cut = text.find("  // "); Str code = text.substr(0, cut); const Str note = cut == Str::npos ? Str() : text.substr(cut + 5), mark = cut == Str::npos ? "" : "  // "; const int pc = pc_at(note, 0); const Insn* j = pc >= 0 ? g.an.get(pc) : nullptr; const bool any = !strip(code).empty();
        if (j && any && (STORES[j->n] || CHANNEL[j->n])) w.step(*j);
        if (!j) code = plain(code); // (without an address: the second look at a float run, which goes back to registers as they were before it)
        else { code = words(code); Str o; size_t from = 0; for (size_t i = 0; (i = code.find("wrch(c, ", i)) != Str::npos;) { size_t k = i + 8; const int c = number(code, k); int r = -1; if (c >= 0 && starts(code, ", r", k)) { k += 3; r = number(code, k); } if (r < 0 || k >= code.size() || code[k] != ')') { i++; continue; } o.append(code, from, i - from); o += S("wrch(c, ", c, ", pref(", sc(r), "))"); from = i = k + 1; } o.append(code, from); code = o; }
        sets_of(code, [&](int r, const Str&) { w.fresh(r); return Str(); }); // float runs, calls: known again from here on
        if (j && starts(code, "  V t")) { size_t k = 5; if (number(code, k) >= 0 && starts(code, " = ", k)) if (const int d = def(*j); d >= 0) w.fresh(d); } // inside a float run the registers change at its end, but later instructions of the run are not looked at either
        if (code.find("spu_call") != Str::npos || code.find("spu_stop") != Str::npos) w = {};
        if (j && !CALLS[j->n] && (any || COND_BR[j->n])) advance(facts, *j, g.constant);
        code = sets_of(code, [&](int r, const Str& v) { return !regs.count(r) ? Str() : starts(v, "pref(0x") ? S(" s", r, " = ", v.substr(5, v.size() - 6), ";") : S(" s", r, " = w0(r", r, ");"); });
        lines.push_back(S(code, mark, note));
    }
    return join(lines, "\n");
}
}
