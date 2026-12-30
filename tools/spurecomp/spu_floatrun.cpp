// Where a run of SPU float instructions has to look at its numbers: floatrun.py (docs/SPU.md, "Float runs")
#include "spu_recomp.h"

namespace spurecomp {
constexpr u32 M32 = 0xffffffff; constexpr int ZERO = -200, LIMIT = 128;
static constexpr OpSet MASKS("ceq cgt clgt ceqi cgti clgti fsm fcgt fcmgt fceq fcmeq");

// ---- float runs. The host computes a run exactly as the SPU does as long as every number is finite and below 2^128. That does not need a look at every result: when the numbers that go in are known to be
// below 2^K, the size of what comes out can be worked out here, and only where it could grow beyond the host's range another look is needed.
int bound(const Fact& f) {
    if (f.k == 'b') return f.e; if (f.k != 'c') return NONE;
    int e = INT_MIN + 1; for (u32 w : f.w) { const int x = w >> 23 & 255; if (x == 255) return NONE; e = std::max(e, x ? x - 126 : ZERO); } return e;
}
bool is_mask(const Fact& f) { return f.k == 'm' || (f.k == 'c' && std::all_of(f.w.begin(), f.w.end(), [](u32 w) { return !w || w == M32; })); }

static Selected selected(const Fact& a, const Fact& b, const std::array<u32, 4>& mask) {
    Selected r; bool known = true, from[2] = {};
    for (int k = 0; k < 4; k++) {
        u8 s[4]; for (int n = 0; n < 4; n++) s[n] = mask[k] >> (24 - 8 * n) & 255;
        if (std::all_of(s, s + 4, [](u8 x) { return (x & 0xc0) == 0x80; })) { r.w[k] = 0; continue; } if (std::any_of(s, s + 4, [](u8 x) { return x & 0x80; })) return {};
        const int q = s[0] & 0x1f; if (q & 3) return {}; for (int n = 0; n < 4; n++) if ((s[n] & 0x1f) != q + n) return {};
        from[q >> 4] = true; const Fact& c = q >> 4 ? b : a; if (c.k != 'c') known = false; else r.w[k] = c.w[(q & 15) >> 2];
    }
    r.how = known ? 'c' : 'm'; for (int k = 0; k < 2; k++) if (from[k]) r.src[r.n++] = k; return r;
}

// What an instruction gives. MAX: as large as the largest of these registers; ANY: not larger than any one; COPY: the same
struct Gives { enum { FACT, MAX, ANY, COPY } how = FACT; Fact f; int n = 0; int r[2]; };
template <class Get> static Gives gives(const Insn& i, Get get, const Const& constant) {
    const int a = i.ra, b = i.rb; const Gives UNKNOWN{}; auto fact = [](Fact f) { Gives g; g.f = f; return g; }; auto word = [&](u32 w) { return fact({ 'c', 0, { w, w, w, w } }); }; const Gives MASK = fact({ 'm' });
    auto regs = [](decltype(Gives::how) how, std::initializer_list<int> l) { Gives g; g.how = how; for (int x : l) g.r[g.n++] = x; return g; };
    switch (i.n) {
    case I_il: return word((u32)imm16(i)); case I_ilh: return word((u32)i.imm << 16 | (u32)i.imm); case I_ilhu: return word((u32)i.imm << 16); case I_ila: return word((u32)i.imm);
    case I_fsmbi: { Fact f{ 'c' }; for (int k = 0; k < 16; k++) if (i.imm >> (15 - k) & 1) f.w[k >> 2] |= 255u << (24 - 8 * (k & 3)); return fact(f); }
    case I_iohl: { Fact f = get(i.rt); if (f.k != 'c') return UNKNOWN; for (u32& w : f.w) w |= (u32)i.imm; return fact(f); }
    case I_lqd: case I_lqx: case I_lqa: case I_lqr: if (auto* k = constant((int)i.pc)) return fact({ 'c', 0, *k }); return UNKNOWN;
    case I_ori: if (!i.imm) return regs(Gives::COPY, { a }); return UNKNOWN;
    case I_rotqbyi: case I_shlqbyi: case I_rotqmbyi: {
        int s = (i.n == I_rotqmbyi ? -i.imm : i.imm) & 31; if (i.n == I_rotqbyi) s &= 15; if (!s) return regs(Gives::COPY, { a }); if (s & 3) return UNKNOWN; const Fact f = get(a); const int q = s >> 2;
        if (f.k == 'c') { Fact r{ 'c' }; for (int k = 0; k < 4; k++) { const int x = i.n == I_rotqmbyi ? k - q : k + q; r.w[k] = i.n == I_rotqbyi ? f.w[x & 3] : x >= 0 && x < 4 ? f.w[x] : 0; } return fact(r); }
        return f.k == 'm' ? fact(f) : regs(Gives::MAX, { a }); }
    case I_shufb: {
        const Fact m = get(i.rc); if (m.k != 'c') return UNKNOWN; const Fact fa = get(a), fb = get(b); const Selected s = selected(fa, fb, m.w); if (s.how == 'c') return fact({ 'c', 0, s.w }); if (s.how != 'm') return UNKNOWN;
        Gives g; g.how = Gives::MAX; g.n = s.n; bool all = true; for (int k = 0; k < s.n; k++) g.r[k] = s.src[k] ? b : a; for (int k = 0; k < s.n && all; k++) all = is_mask(get(g.r[k])); return all ? MASK : g; }
    case I_selb: if (!is_mask(get(i.rc))) return UNKNOWN; return is_mask(get(a)) && is_mask(get(b)) ? MASK : regs(Gives::MAX, { a, b });
    case I_and: case I_or: case I_xor: case I_nor: case I_nand: case I_andc: case I_orc: case I_eqv: {
        const Fact fa = get(a), fb = get(b); if (is_mask(fa) && is_mask(fb)) return MASK; if (i.n == I_and) return regs(Gives::ANY, { a, b }); if (i.n == I_andc) return regs(Gives::ANY, { a }); // fewer bits of the magnitude: not larger
        if (i.n == I_or || i.n == I_xor) for (int k = 0; k < 2; k++) if (const Fact& y = k ? fa : fb; y.k == 'c' && std::none_of(y.w.begin(), y.w.end(), [](u32 w) { return w & 0x7fffffff; })) return regs(Gives::MAX, { k ? b : a }); // only the sign
        return UNKNOWN; }
    case I_andi: case I_andhi: case I_andbi: return regs(Gives::ANY, { a });
    case I_csflt: case I_cuflt: return fact({ 'b', 32 - (155 - i.imm) });
    default: return MASKS[i.n] ? MASK : UNKNOWN;
    }
}

void advance(Facts& facts, const Insn& i, const Const& constant) {
    const int d = def(i); if (d < 0) return; Fact f;
    if (!FAST[i.n]) {
        const Gives g = gives(i, [&](int r) { return facts[r]; }, constant);
        if (g.how == Gives::FACT) f = g.f; else if (g.how == Gives::COPY) f = facts[g.r[0]];
        else { int e = NONE; bool open = false; for (int k = 0; k < g.n; k++) { const int x = bound(facts[g.r[k]]); if (x == NONE) open = true; else e = e == NONE ? x : g.how == Gives::MAX ? std::max(e, x) : std::min(e, x); } if (e != NONE && !(open && g.how == Gives::MAX)) f = { 'b', e }; }
    }
    facts[d] = f;
}

Run::Run(const std::vector<Insn>& run, const Facts& facts, const Const& constant) {
    Limits p; int reg[128]; std::fill(reg, reg + 128, -1); std::vector<Fact> fact; std::vector<int> name; at.assign(run.size(), 0); fast = at; // name: a register that comes in, or -1 - the position of a result
    auto fresh = [&](int n, const Fact& f) { name.push_back(n); fact.push_back(f); return (int)name.size() - 1; }; auto val = [&](int r) { if (reg[r] < 0) reg[r] = fresh(r, facts[r]); return reg[r]; };
    for (int k = 0; k < (int)run.size(); k++) {
        const Insn& i = run[k]; const int d = def(i);
        if (FAST[i.n]) { std::vector<int> x{ val(i.ra) }; x.push_back(val(i.rb)); if (i.f == RRR) x.push_back(val(i.rc)); const int v = fresh(-1 - k, {}); p.ops.push_back({ i.n == I_fm ? Limits::MUL : i.f == RRR ? Limits::MAD : Limits::ADD, v, x }); reg[d] = v; continue; }
        if (d < 0) continue; if (COMPARE[i.n]) { const int a = val(i.ra), b = val(i.rb); p.ops.push_back({ Limits::CMP, -1, { a, b }, k, i.n == I_fcgt ? 8 : 2 }); } // cost: host instructions saved when both numbers are known to be ordinary
        const Gives g = gives(i, [&](int r) { return fact[val(r)]; }, constant);
        if (g.how == Gives::COPY) { reg[d] = val(g.r[0]); continue; } if (g.how == Gives::FACT) { reg[d] = fresh(-1 - k, g.f); continue; }
        std::vector<int> x; for (int j = 0; j < g.n; j++) x.push_back(val(g.r[j])); const int v = fresh(-1 - k, {}); p.ops.push_back({ g.how == Gives::MAX ? Limits::MAX : Limits::ANY, v, x }); reg[d] = v;
    }
    for (auto& f : fact) p.base.push_back(bound(f)); p.solve(); K = p.K;
    for (size_t v = 0; v < name.size(); v++) if (p.checks[v]) { checks++; if (name[v] >= 0) regs |= bit(name[v]); else at[-1 - name[v]] = 1; }
    for (auto& o : p.ops) if (o.how == Limits::CMP && p.last[o.x[0]] != NONE && p.last[o.x[1]] != NONE) fast[o.pos] = 1;
}

// Cost of checking exactly these values, or -1 if that leaves something that could leave the host's range unseen
int Limits::eval(const std::vector<char>& c, int k) {
    std::vector<int> b = base; int cost = 0; for (size_t v = 0; v < c.size(); v++) if (c[v]) { cost++; if (b[v] == NONE || b[v] > k) b[v] = k; }
    for (auto& o : ops) {
        if (o.how == CMP) { if (b[o.x[0]] == NONE || b[o.x[1]] == NONE) cost += o.cost; continue; } int e = NONE;
        if (o.how == MAX || o.how == ANY) { bool open = false; for (int q : o.x) if (b[q] == NONE) open = true; else e = e == NONE ? b[q] : o.how == MAX ? std::max(e, b[q]) : std::min(e, b[q]); if (open && o.how == MAX) e = NONE; }
        else {
            const int x = b[o.x[0]], y = b[o.x[1]]; if (x != NONE && y != NONE && (o.how != MAD || b[o.x[2]] != NONE)) e = o.how == MUL ? x + y : o.how == ADD ? std::max(x, y) + 1 : std::max(x + y, b[o.x[2]]) + 1;
            if (e != NONE && e > LIMIT) e = NONE; if (e == NONE && !c[o.v]) return -1;
        }
        b[o.v] = c[o.v] && (e == NONE || e > k) ? k : e;
    }
    last = std::move(b); return cost;
}

void Limits::solve() {
    std::vector<int> results, others, order_, used(base.size()); std::vector<char> result(base.size());
    for (auto& o : ops) { if (o.how <= MAD) { results.push_back(o.v); result[o.v] = 1; } for (int q : o.x) if (!used[q]++) order_.push_back(q); } // how often float arithmetic looks at a value, also through moves
    for (int v : order_) if (!result[v] && base[v] == NONE) others.push_back(v);
    auto by_use = [&](int a, int b) { return used[a] < used[b]; }; std::stable_sort(results.begin(), results.end(), by_use); std::stable_sort(others.begin(), others.end(), by_use);
    // Candidates come out one after the other as long as what is left still covers everything. Two orders: results first, which leaves the numbers that come in; and the other way round.
    int best = -1; std::vector<char> chosen;
    for (int k : { 62, 41, 31 }) { // 2, 3 or 4 checked numbers can be multiplied before the next check
        for (int way = 0; way < 2; way++) {
            std::vector<int> order = way ? others : results; const auto& rest = way ? results : others; order.insert(order.end(), rest.begin(), rest.end()); std::vector<char> c(base.size()); for (int v : order) c[v] = 1; int cost = eval(c, k);
            for (int v : order) { c[v] = 0; const int n = eval(c, k); if (n < 0 || n > cost) c[v] = 1; else cost = n; } if (best < 0 || cost < best) { best = cost; K = k; chosen = c; }
        }
        if (best <= 1) break;
    }
    checks = chosen; eval(checks, K);
}
}
