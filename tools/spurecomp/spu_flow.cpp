// Which registers really have to pass through the context (c.r) around calls: regflow.py (docs/SPU.md, "Registers").
//
// A translated function keeps registers in host variables. Without knowledge of the other functions all that have changed are stored before a call and all that are needed are read back after it. RegFlow looks
// at whole programs and finds, for every procedure that is called directly and returns normally:
//   USE   registers it may read before it writes them (its own prologue reads the ones it saves),
//   MOD   registers that may hold something else after it,
//   KILL  registers it writes on every way to its return,
// and for every block the registers whose values may still be read by anything (live). Jumps to computed addresses and functions that do not return normally count as "all registers". Indirect calls, calls
// out of the program and callers outside of it are taken to follow the SPU's calling convention.
//
// A function that stores $80..$127 in its frame only to load them back before it returns does not use them: what it stores may be anything, and the caller keeps them in host variables across the call.
//
// A call through a pointer goes to a procedure whose address the program knows ("outside"), or out of the program (the job manager, the task system call). So it reads what any of the former may read plus the few
// argument registers that calls out of the program have, and what such a procedure leaves behind is read by nobody but the places with such calls. Taking all of $2..$31 for arguments and results kept some 20
// dead registers alive through most functions, stored and loaded at each call.
//
// Normal return: "bi" to the value the link register ($0) had at entry. That, and that $1 and $80..$127 come back unchanged, is proven by following the values through registers and the stack frame. Taken
// from the calling convention: stores through other pointers do not hit the places where a frame keeps saved registers; unknown callees preserve $1 and $80..$127, get their arguments in $2..$31 and return
// values in $3..$31.
#include "spu_recomp.h"

namespace spurecomp {
// The programs that is done for: the ones the frame waits for, where it was measured to help and compared with recordings of the game (tests/tape). For the others all of $2..$31 count.
static bool closed_wanted(const std::string& n) { return n == "elf06" || n == "elf07" || n == "elf08" || n == "elf13" || n == "wws01"; }
// Programs with jumps out of a table of functions (see RegFlow::RegFlow, "handed") for which the analysis is used all the same: they were compared with recordings of the game, also with --poison. elf00, elf02, elf05, elf12,
// elf19 and elf20 have such jumps too and are understood as well, but there is no recording of them yet: every register goes through the context there.
bool handed_wanted(const std::string& n) { return n == "elf01"; }
static auto place(auto& m, s32 s) { return std::lower_bound(m.begin(), m.end(), s, [](auto& x, s32 k) { return x.first < k; }); }
const Val* State::mem(s32 s) const { const auto i = place(m, s); return i != m.end() && i->first == s ? &i->second : nullptr; }
void State::put(s32 s, const Val& v) { const auto i = place(m, s); if (i != m.end() && i->first == s) i->second = v; else m.insert(i, { s, v }); }
void State::pop(s32 s) { const auto i = place(m, s); if (i != m.end() && i->first == s) m.erase(i); }
static Val plus(Val a, Val b) {
    if (!a.k || !b.k || (a.k != 'c' && b.k != 'c')) return {}; const s32 sum = (s32)((u32)a.a + (u32)b.a);
    if (a.k == 'c' && b.k == 'c') return { 'c', sum }; if (a.k == 's' || b.k == 's') return { 's', sum }; return {};
}
// The place in the frame a load or store uses; false: not known
static bool slot_of(const Insn& i, const State& st, s32& s) { const Val a = plus(st.r[i.ra], i.n == I_lqd || i.n == I_stqd ? Val{ 'c', i.imm * 16 } : st.r[i.rb]); s = a.a & ~15; return a.k == 's'; }

// One instruction on abstract values: ('e', r) what r held at entry, ('s', k) stack pointer at entry + k, ('c', v) the constant v in all words.
static void follow(const Insn& i, State& st) {
    auto& R = st.r; const Val a = R[i.ra], b = R[i.rb]; Val v; s32 s;
    switch (i.n) {
    case I_stqd: case I_stqx: if (slot_of(i, st, s)) { if (R[i.rt].k) st.put(s, R[i.rt]); else st.pop(s); } return;
    case I_lqd: case I_lqx: if (slot_of(i, st, s)) if (const Val* m = st.mem(s)) v = *m; break;
    case I_il: v = { 'c', imm16(i) }; break;
    case I_ila: v = { 'c', i.imm }; break;
    case I_ilhu: v = { 'c', (s32)((u32)i.imm << 16) }; break;
    case I_iohl: if (R[i.rt].k == 'c') v = { 'c', R[i.rt].a | i.imm }; break;
    case I_ai: v = plus(a, { 'c', i.imm }); break;
    case I_a: v = plus(a, b); break;
    case I_sf: if (a.k == 'c') v = plus(b, { 'c', (s32)(0u - (u32)a.a) }); break; // rb - ra
    case I_ori: case I_shlqbyi: case I_rotqbyi: if (!i.imm) v = a; break;
    default: break;
    }
    if (const int d = def(i); d >= 0) R[d] = v;
}

RegFlow::RegFlow(Gen& gen) : g(gen), compiled(gen.p.kind == ELF) {
    const auto& B = g.B; const Analysis& an = g.an; const int n = (int)B.size(); for (auto* v : { &use, &df, &saved, &keeps, &MOD, &USE, &KILL, &live, &at_return, &after }) v->assign(n, 0);
    callee.assign(n, -2); link.assign(n, 0); outside.assign(n, 0); noreturn = normal = outside; body.resize(n); inside.resize(n);
    std::vector<char> called(n), entry(n), constant(n); auto each = [&](auto& set, auto fn) { for (s64 a : set) if (const int b = g.block(a); b >= 0) fn(b); }; // entry: roots and extra entries; constant: addresses found as constants
    for (int b = 0; b < n; b++) {
        for (const Insn& i : g.insns(b)) { use[b] |= uses(i).mask() & ~df[b]; df[b] |= defs(i); }
        if (B[b].kind == CALL) { const Insn& i = B[b].ins.back(); callee[b] = (i.n == I_brsl || i.n == I_brasl) && !g.special.count((int)i.pc) ? g.block(target(i)) : -1; }
    }
    each(an.roots, [&](int b) { outside[b] = entry[b] = 1; }); each(g.extra, [&](int b) { outside[b] = entry[b] = 1; }); each(an.taken, [&](int b) { outside[b] = constant[b] = 1; });
    for (auto& b : B) if ((b.kind == CBI || b.kind == ICOND) && b.ins.back().word & 0xc0000) for (int x : b.sx) if (x >= 0) outside[x] = 1; // a call's target that is also reached by a jump stays a procedure; its address may be known elsewhere
    for (int b = 0; b < n; b++) if (const int t = callee[b]; t >= 0) { const int l = B[b].ins.back().rt; link[t] = !called[t] || link[t] == l ? l : -1; called[t] = 1; } // the register with the return address ($0 but for hand-written code); -1: not always the same
    // A call right before the first instruction of another function does not return (exit, assertions): that function is not part of this one.
    for (int b = 0; b < n; b++) noreturn[b] = (B[b].kind == CALL || B[b].kind == STOP) && B[b].cx >= 0 && called[B[b].cx];
    // A jump to an address out of a table of functions (a virtual function called as the last thing) goes to the start of a procedure and not into the middle of one, if the frame is gone and the link register holds the
    // return address again: code in the middle of a function has a frame. Then such a jump does not keep the others from being told apart either. (Entered in the middle of its function, the same code ends with another stack pointer.)
    closed = closed_wanted(g.p.name); out = closed ? OUT : ARGS; pointed = out;
    if (!an.unresolved.empty()) {
        std::set<int> left(an.unresolved.begin(), an.unresolved.end()); for (int p = 0; p < n; p++) if (called[p] || outside[p]) { walk(p); for (auto [b, good] : exits) if (good && !B[b].ins.empty()) left.erase((int)B[b].ins.back().pc); }
        odd = !left.empty();
    }
    // Constants that happen to be addresses of code (register numbers, sizes) were taken for pointers. Where code entered there would return with the stack pointer somewhere else than at its entry, it is the
    // middle of a function. Only for programs in which every computed jump is understood.
    if (!odd) for (int a = 0; a < n; a++) if (constant[a] && outside[a] && !entry[a]) { walk(a); bool any = false, zero = false; for (int sp : sp_at_exit) if (sp != INT_MIN) { any = true; zero |= !sp; } if (any && !zero) outside[a] = 0; }
    for (int p = 0; p < n; p++) if (called[p] || outside[p]) { procs.push_back(p); body[p] = reach(p); for (int b : body[p]) inside[b].push_back(p); }
    prove(); summaries(); liveness();
}

std::vector<int> RegFlow::reach(int p) const { // in ascending order
    std::vector<int> out, work{ p }; std::vector<char> seen(g.B.size()); while (!work.empty()) { const int b = work.back(); work.pop_back(); if (b < 0 || seen[b]) continue; seen[b] = 1; out.push_back(b); const Block& x = g.B[b]; work.insert(work.end(), x.sx.begin(), x.sx.end()); if (x.cont >= 0 && !noreturn[b]) work.push_back(x.cx); }
    std::sort(out.begin(), out.end()); return out;
}

// ---- normal returns and registers that come back
void RegFlow::prove() {
    std::set<int> todo(procs.begin(), procs.end()); std::vector<std::set<int>> callers(g.B.size()); for (int p : procs) { keeps[p] = SAVED; normal[p] = 1; } started = !procs.empty(); restored.clear(); // assumed, then corrected until nothing changes
    for (size_t b = 0; b < g.B.size(); b++) if (callee[b] >= 0) callers[callee[b]].insert(inside[b].begin(), inside[b].end());
    while (!todo.empty()) { const int p = *todo.begin(); todo.erase(todo.begin()); const auto [ok, k] = walk(p); if (ok != (bool)normal[p] || !(k == keeps[p])) { normal[p] = ok; keeps[p] = k; todo.insert(callers[p].begin(), callers[p].end()); } }
    // Stores that only save a register for its caller: in every procedure they are part of, the register still holds its value from the entry, comes back, and is not loaded into another one.
    std::vector<M> leaks(g.B.size()); std::map<std::pair<int, int>, std::pair<int, bool>> last; // a block may be walked several times: the last state is the final one
    for (int p : procs) walk(p, [&](const Insn& i, const State& s) {
        if ((i.n == I_stqd || i.n == I_stqx) && i.rt >= 80) last[{ p, (int)i.pc }] = { i.rt, s.r[i.rt] == Val{ 'e', i.rt } };
        else if (i.n == I_lqd || i.n == I_lqx) { s32 at; if (slot_of(i, s, at)) if (const Val* v = s.mem(at); v && v->k == 'e' && v->a != i.rt) leaks[p] |= bit(v->a); }
    });
    for (auto& [k, v] : last) { const auto [p, pc] = k; const bool good = v.second && normal[p] && has(keeps[p], v.first) && !has(leaks[p], v.first); auto [s, added] = saves.insert({ pc, good }); if (!added) s->second = s->second && good; }
    for (size_t b = 0; b < g.B.size(); b++) { // saved: registers the block only saves
        M u, d, v; for (const Insn& i : g.insns((int)b)) { const auto s = saves.find((int)i.pc); const M only = s != saves.end() && s->second ? bit(i.rt) : M(); u |= uses(i).mask() & ~d & ~only; v |= only & ~d; d |= defs(i); } use[b] = u; saved[b] = v & ~u; }
}

std::pair<bool, M> RegFlow::walk(int p, const Note& note) {
    const auto& B = g.B; std::unordered_map<int, State> IN; State start; for (int r = 0; r < 128; r++) start.r[r] = { 'e', r }; start.r[1] = { 's', 0 }; IN[p] = start; std::vector<int> work{ p }; bool ok = true; std::map<int, std::pair<bool, State>> EXIT;
    while (!work.empty()) {
        const int b = work.back(); work.pop_back(); State s = IN[b]; const Block& x = B[b]; for (const Insn& i : g.insns(b)) { if (note) note(i, s); follow(i, s); } std::vector<int> succ = x.sx;
        if (x.kind == BI || x.kind == ICOND) { const Insn& i = x.ins.back(); if (x.kind == BI || x.s.size() < 2) EXIT[b] = { i.n != I_iret && s.r[i.ra] == Val{ 'e', link[p] }, s }; }
        else if (x.kind == BAD) EXIT[b] = { false, s };
        if ((x.kind == CALL || x.kind == STOP) && !noreturn[b]) {
            succ.push_back(x.cx); const int t = callee[b]; const M keep = t >= 0 && started && normal[t] ? keeps[t] : t < 0 || compiled || !started ? SAVED : M();
            for (int r = 0; r < 128; r++) if (!has(keep, r)) s.r[r] = {}; if (s.r[1].k == 's') s.pop((s32)((u32)(s.r[1].a & ~15) + 16)); else s.m.clear(); // where a callee keeps $0
        }
        for (int y : succ) {
            if (y < 0) { ok = false; continue; } auto [at, added] = IN.insert({ y, s }); if (added) { work.push_back(y); continue; }
            State& o = at->second; bool less = false; for (int r = 0; r < 128; r++) if (o.r[r].k && !(o.r[r] == s.r[r])) { o.r[r] = {}; less = true; } less |= std::erase_if(o.m, [&](auto& e) { const Val* v = s.mem(e.first); return !v || !(*v == e.second); }) > 0; if (less) work.push_back(y);
        }
    }
    M k = SAVED; sp_at_exit.clear(); exits.clear(); for (auto& [b, e] : EXIT) { const auto& R = e.second.r; exits.push_back({ b, R[1] == Val{ 's', 0 } && R[0] == Val{ 'e', 0 } }); sp_at_exit.push_back(R[1].k == 's' ? R[1].a : INT_MIN); M same; for (int r = 0; r < 128; r++) if (R[r] == (r == 1 ? Val{ 's', 0 } : Val{ 'e', r })) same |= bit(r); ok &= e.first; k &= same; restored[{ p, b }] = same; }
    return { ok, ok ? k : M() };
}

// ---- what a call to a procedure reads, changes and certainly overwrites
void RegFlow::summaries() {
    const auto& B = g.B; std::vector<M> own(B.size()); for (int p : procs) { KILL[p] = ALL; if (!normal[p]) { MOD[p] = USE[p] = ALL; KILL[p] = 0; } }
    for (int p : procs) if (normal[p]) for (int b : body[p]) { own[p] |= df[b]; if (B[b].kind == STOP || callee[b] == -1) own[p] |= CLOBBERED; else if (callee[b] >= 0 && known(b) < 0) own[p] = ALL; }
    for (bool again = true; again;) { again = false; for (int p : procs) if (normal[p]) { M m = own[p]; for (int b : body[p]) if (const int t = known(b); t >= 0) m |= MOD[t]; m &= ~keeps[p]; if (m != MOD[p]) { MOD[p] = m; again = true; } } } // (a callee that is not understood keeps what walk assumed)
    for (bool again = true; again;) { // certainly overwritten: forwards, what all ways have in common
        again = false;
        for (int p : procs) if (normal[p]) {
            std::unordered_map<int, M> IN{ { p, 0 } }; std::vector<int> work{ p }; M kill = ALL;
            while (!work.empty()) {
                const int b = work.back(); work.pop_back(); M o = IN[b] | df[b]; if (returns(b)) kill &= o; if (const int t = known(b); t >= 0) o |= KILL[t]; std::vector<int> l = B[b].sx; if (B[b].cont >= 0 && !noreturn[b]) l.push_back(B[b].cx);
                for (int x : l) if (x >= 0) { auto [at, added] = IN.insert({ x, o }); if (added) { work.push_back(x); continue; } const M n = at->second & o; if (n != at->second) { at->second = n; work.push_back(x); } }
            }
            kill &= ~keeps[p]; if (kill != KILL[p]) { KILL[p] = kill; again = true; }
        }
    }
    for (bool again = true; again;) { again = false; for (int p : procs) if (normal[p]) { const M u = backwards(body[p], [](int) { return (M)0; }, nullptr)[p]; if (u != USE[p]) { USE[p] = u; again = true; } }
        if (closed) for (int p : procs) if (outside[p] && normal[p] && USE[p] & ~pointed) { pointed |= USE[p]; again = true; } }
}

std::vector<M> RegFlow::backwards(const std::vector<int>& blocks, const std::function<M(int)>& at_ret, const std::vector<M>* passed) {
    const auto& B = g.B; std::vector<M> l(B.size(), ALL); std::vector<std::vector<int>> pred(B.size()); for (int b : blocks) l[b] = 0; for (int b : blocks) { for (int x : B[b].sx) if (x >= 0) pred[x].push_back(b); if (B[b].cx >= 0) pred[B[b].cx].push_back(b); }
    std::vector<int> work = blocks; auto of = [&](int x) { return x < 0 ? ALL : l[x]; };
    while (!work.empty()) {
        const int b = work.back(); work.pop_back(); const Block& x = B[b]; M o = 0; for (int y : x.sx) o |= of(y); const M behind = noreturn[b] ? 0 : of(x.cx);
        if (x.kind == BAD) o = ALL; else if (returns(b)) o |= at_ret(b); else if (x.kind == STOP) o |= out | behind; else if (x.kind == CALL) { const int t = known(b); o |= t >= 0 ? USE[t] | (behind & ~KILL[t]) : callee[b] == -1 ? pointed | behind : ALL; }
        const M n = use[b] | (passed ? (*passed)[b] : 0) | (o & ~df[b]); if (n != l[b]) { l[b] = n; work.insert(work.end(), pred[b].begin(), pred[b].end()); }
    }
    return l;
}

// ---- registers whose values may still be read, in the whole program
void RegFlow::liveness() {
    const auto& B = g.B; std::vector<int> every(B.size()); for (size_t b = 0; b < B.size(); b++) every[b] = (int)b; for (int p : procs) after[p] = !normal[p] ? ALL : outside[p] ? RESULT & (out | SAVED) : 0;
    for (;;) {
        for (int b : every) if (returns(b)) { M o = inside[b].empty() ? ALL : 0; for (int p : inside[b]) o |= after[p]; at_return[b] = o; }
        // A register that is saved and restored passes through: where its value is read after the return, it has to be right where it is saved. (Callers see to that themselves, but not code that jumps here.)
        std::vector<M> passes(B.size()), through(B.size()); for (int p : procs) for (int b : body[p]) if (returns(b)) passes[p] |= at_return[b]; for (int b : every) if (saved[b]) { M o = 0; for (int p : inside[b]) o |= passes[p]; through[b] = saved[b] & o; }
        live = backwards(every, [&](int b) { return at_return[b]; }, &through); bool again = false;
        const auto read = [&](int t, M m) { const M n = after[t] | m; if (n != after[t]) { after[t] = n; again = true; } };
        for (int b : every) if (!noreturn[b]) { const M behind = B[b].cx < 0 ? ALL : live[B[b].cx]; if (callee[b] >= 0) read(callee[b], behind); else if (callee[b] == -1 && closed) for (int p : procs) if (outside[p]) read(p, behind & RESULT); } if (!again) return;
    }
}

// Registers that hold their values from the entry of the procedure at a returning block, whichever procedure it is
M RegFlow::returned(int b) const { if (inside[b].empty()) return {}; M o = ALL; for (int p : inside[b]) { const auto r = restored.find({ p, b }); o &= normal[p] && r != restored.end() ? r->second : M(); } return o; }
}
