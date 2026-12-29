// Havok's program for the movement of bodies (elf00, hkpIntegrate), natively in part: KZ_INTEGRATE_NATIVE=1. The solver, a quarter of its time: what keeps bodies from going into each other and joints together is a list of rows, and
// each row changes the speeds of two bodies a little, over and over. Two bodies have several rows one after the other, and here their speeds stay in registers between them.
#include "havok.h"
using namespace havok;

namespace integrate {
constexpr u32 SIZES = 0x18800, HALF = 0x3F000000, ONE = 0x3F800000; // SIZES: how many words of results a row of each kind has
// As the SPU counts; or as the host does, for numbers far enough from the end of its range (tame() below): the same results, but -0 where the SPU has 0, which clean() makes 0
struct Exact { static V add(V a, V b) { return fa(a, b); } static V sub(V a, V b) { return fs(a, b); } static V mul(V a, V b) { return fm(a, b); } static V madd(V a, V b, V c) { return fma(a, b, c); } static V nmadd(V a, V b, V c) { return fnms(a, b, c); } static V clean(V a) { return a; } };
struct Host { static V add(V a, V b) { return fa_x(a, b); } static V sub(V a, V b) { return fs_x(a, b); } static V mul(V a, V b) { return fm_x(a, b); } static V madd(V a, V b, V c) { return fma_x(a, b, c); } static V nmadd(V a, V b, V c) { return fnms_x(a, b, c); } static V clean(V a) { return pz(a); } };
template <class O> V sum(V p) { return O::add(O::add(p, turn(p, 8)), turn(p, 4)); }
V largest(V a, V b) { return _mm_max_epi32(a, b); }
bool tame(V largest) { return !_mm_movemask_ps(f(_mm_cmpgt_epi32(largest, num(0x49800000 - 1)))); } // all below 2^20: a row multiplies at most six such numbers with each other
struct Body { V v, w, mass; }; // how fast it moves and turns; one over its moments of inertia, one over its mass
struct Pair { Body a, b; bool one; }; // one: a body with itself (its first speed changes before its second is read)
struct Row { V n, a, b; }; // along what; how it turns the two. In the last places what else the row needs
template <class O> V speed(const Pair& p, const Row& r) { return sum<O>(O::madd(O::sub(p.a.v, p.b.v), r.n, O::madd(p.a.w, r.a, O::mul(p.b.w, r.b)))); } // towards each other, along the row
template <class O> V turning(const Pair& p, V a, V b) { return sum<O>(O::madd(p.a.w, a, O::mul(p.b.w, b))); }
template <class O> void push(Pair& p, const Row& r, V by) {
    by = x(by); const V a = O::mul(p.a.mass, by), b = O::mul(p.b.mass, by); p.a.v = O::clean(O::madd(u(a), r.n, p.a.v)); if (p.one) p.b.v = p.a.v; p.b.v = O::clean(O::nmadd(u(b), r.n, p.b.v)); p.a.w = O::clean(O::madd(a, r.a, p.a.w)); if (p.one) p.b.w = p.a.w; p.b.w = O::clean(O::madd(b, r.b, p.b.w)); if (p.one) p.a = p.b;
}
template <class O> void twist(Pair& p, V a, V b, V by) { by = x(by); p.a.w = O::clean(O::madd(O::mul(p.a.mass, by), a, p.a.w)); if (p.one) p.b.w = p.a.w; p.b.w = O::clean(O::madd(O::mul(p.b.mass, by), b, p.b.w)); if (p.one) p.a = p.b; }
V over(V a, V b) { const V g = recip(b), t = fm(a, g); return fma(fnms(t, b, a), g, t); } // a / b

bool solve(native::Call& call) {
    if (call.word(9) || call.word(10)) return false; // (the list comes in pieces)
    Run r(call); const u32 info = call.word(3), all = call.word(4), bodies = call.word(6); u32 p = call.word(5), out = call.word(7), ea = 0, eb = 0; Pair s; bool wild = false; const V NO = _mm_setzero_si128();
    const auto put = [&] { if (!ea) return; r.q(ea + 16, s.a.v); r.q(ea + 32, s.a.w); r.q(eb + 16, s.b.v); r.q(eb + 32, s.b.w); };
        const auto add = [&](u32 k, V l) { r.w(out + k * 4, w0(fa(pref(w0(l)), r.one(out + k * 4)))); };
    const auto header = [&] { put(); ea = bodies + (r.h(p + 4) << 7); eb = bodies + (r.h(p + 6) << 7); s = { { r.q(ea + 16), r.q(ea + 32), r.q(ea + 48) }, { r.q(eb + 16), r.q(eb + 32), r.q(eb + 48) }, ea == eb }; wild = !tame(largest(mag(s.a.mass), mag(s.b.mass))); p += 16; };
    const auto row = [&](u32 at) { return Row{ r.q(at), r.q(at + 16), r.q(at + 32) }; };
    header();
    for (;;) {
        const u32 kind = r.b(p + 3); V most = largest(largest(mag(s.a.v), mag(s.a.w)), largest(mag(s.b.v), mag(s.b.w))); const auto also = [&](const Row& q) { most = largest(most, largest(mag(q.n), largest(mag(q.a), mag(q.b)))); };
        const auto one_row = [&](auto o, const Row& q, bool only_apart) { using O = decltype(o); const V d = O::sub(u(q.n), speed<O>(s, q)); if (only_apart && more(NO, d)) return; const V l = O::clean(O::mul(d, u(q.a))); push<O>(s, q, l); add(0, l); };
        switch (kind) {
        case 0: put(); return true;
        case 1: header(); continue;
        case 2: p += r.w(p + 4); continue;
        case 3: p += 16; continue;
        case 5: case 15: case 16: { const Row q = row(p); also(q); if (!wild && tame(most)) one_row(Host(), q, kind != 5); else one_row(Exact(), q, kind != 5); p += 48; break; } // 15, 16: a contact, it only pushes
        case 7: { // two limits
            const Row q = row(p); const V at = fs(u(q.n), speed<Exact>(s, q)), above = fs(at, r.one(p + 48)), below = fs(at, r.one(p + 52)); if (more(above, NO)) { const V l = fm(above, u(q.a)); push<Exact>(s, q, l); add(0, l); } if (more(NO, below)) { const V l = fm(below, u(q.a)); push<Exact>(s, q, l); add(0, l); } p += 64; break; }
        case 8: { // no more than so much
            const Row q = row(p); const V l = fm(fs(u(q.n), speed<Exact>(s, q)), u(q.a)), size = andc(l, num(0x80000000)), limit = r.one(p + 48); V by = pref(w0(l)); if (more(size, limit)) { const V k = over(limit, pref(w0(size))); r.w(out + 4, w0(k)); by = fm(by, k); } else r.w(out + 4, ONE); push<Exact>(s, q, by); add(0, by); p += 64; break; }
        case 11: { // turning only
            const V a = r.q(p), b = r.q(p + 16); most = largest(most, largest(mag(a), mag(b))); const auto f = [&](auto o) { using O = decltype(o); const V l = O::clean(O::mul(O::sub(u(b), turning<O>(s, a, b)), u(a))); twist<O>(s, a, b, l); add(0, l); }; if (!wild && tame(most)) f(Host()); else f(Exact()); p += 32; break; }
        case 12: { // it turns towards a place, softly, and stops at two limits
            const V a = r.q(p), b = r.q(p + 16), q = r.q(p + 32), a2 = r.q(ea + 80), b2 = r.q(eb + 80), stiff = pref(w0(turn(q, 8))), was = fma(a2, a, fm(b2, b)), now = fma(fs(s.a.w, a2), a, fm(fs(s.b.w, b2), b)); const V at = fms(stiff, u(b), sum842(fma(was, x(fm(stiff, r.q(info + 64))), fm(now, z(r.q(info)))))), above = fs(at, q), below = fs(at, turn(q, 4));
            if (const bool up = more(above, NO); up || more(NO, below)) { const V l = fm(up ? above : below, u(a)); twist<Exact>(s, a, b, l); add(0, l); } p += 48; break; }
        case 13: { // friction where it turns
            const V a = r.q(p), b = r.q(p + 16); const V l = fm(fs(u(b), turning<Exact>(s, a, b)), u(a)), size = andc(l, num(0x80000000)), limit = r.one(p + 32); V by = pref(w0(l)); if (more(size, limit)) { const V k = over(limit, pref(w0(size))); r.w(out + 4, w0(k)); by = fm(by, k); } else r.w(out + 4, ONE); twist<Exact>(s, a, b, by); add(0, by); p += 48; break; }
        case 14: { // a motor with the least and the most it can do
            const V a = r.q(p), b = r.q(p + 16), q = r.q(p + 32), a2 = r.q(ea + 80), b2 = r.q(eb + 80), soft = r.one(p + 44), place = fma(r.one(p + 40), r.q(all + 16), r.one(out + 8)); r.w(out + 8, w0(place));
            const V was = fma(a2, a, fm(b2, b)), now = fma(fs(s.a.w, a2), a, fm(fs(s.b.w, b2), b)); V l = pref(w0(fm(fms(fa(place, u(b)), soft, sum842(fma(was, x(fm(soft, r.q(info + 64))), fm(now, x(r.q(p + 48)))))), u(a)))); const V high = pref(w0(q)), low = r.one(p + 36);
            if (more(l, high)) { r.w(out + 4, w0(over(high, l))); l = high; } else if (more(low, l)) { r.w(out + 4, w0(over(low, l))); l = low; } else r.w(out + 4, ONE); twist<Exact>(s, a, b, l); add(0, l); p += 64; break; }
        case 19: case 20: { // two contacts at once
            const Row q = row(p), t = row(p + 48); const V both_ = r.one(p + 96); also(q); also(t); most = largest(most, mag(both_)); const auto f = [&](auto o) { using O = decltype(o);
                const V d = O::sub(u(q.n), speed<O>(s, q)), e = O::sub(u(t.n), speed<O>(s, t)), l = O::clean(O::madd(d, u(q.b), O::mul(e, both_))); V m; if (more(l, NO)) { m = O::clean(O::madd(e, u(t.b), O::mul(d, both_))); if (more(m, NO)) { push<O>(s, q, l); add(0, l); push<O>(s, t, m); add(1, m); return; } }
                else { m = O::clean(O::mul(e, u(t.a))); if (more(m, NO)) { push<O>(s, t, m); add(1, m); return; } }
                m = O::clean(O::mul(d, u(q.a))); if (more(m, NO)) { push<O>(s, q, m); add(0, m); } }; if (!wild && tame(most)) f(Host()); else f(Exact()); p += 112; break; }
        case 21: case 22: { // friction in a plane, 22: and turning in it. All together no more than so much
            const Row q = row(p), t = row(p + 48); const bool third = kind == 22; const V k = r.q(p + (third ? 128 : 96)), a = third ? r.q(p + 96) : NO, b = third ? r.q(p + 112) : NO; also(q); also(t); most = largest(most, largest(mag(k), largest(mag(a), mag(b)))); const auto f = [&](auto o) { using O = decltype(o);
                const V d = pref(w0(O::sub(u(q.n), speed<O>(s, q)))), e_ = O::sub(u(t.n), speed<O>(s, t)), e = third ? pref(w0(e_)) : e_; V l = O::clean(O::madd(d, turn(q.b, 12), O::mul(e, k))), m = O::clean(O::madd(e, turn(t.b, 12), O::mul(d, k))), h = NO; // (what stands in the places beside a number counts: a square root of four takes another way if one of them is out of range)
                const V limit = turn(k, 4), limit2 = fm(limit, limit);
                V size = fma(l, l, fm(m, m)); if (third) { h = O::clean(O::mul(O::sub(u(b), turning<O>(s, a, b)), turn(a, 12))); size = fma(h, h, size); }
                if (more(size, limit2)) { V g; if (third) { const V i = rsqrt(size), len = fm(i, size); g = fm(limit, over(num(ONE), fma(fnms(i, len, num(ONE | 1)), fm(len, num(HALF)), len))); } else { const V part = over(limit2, size), i = rsqrt(part), root = fm(i, part); g = fma(fnms(i, root, num(ONE | 1)), fm(root, num(HALF)), root); }
                    r.w(out + (third ? 12 : 8), w0(g)); l = fm(l, g); m = fm(m, g); h = fm(h, g); } else r.w(out + (third ? 12 : 8), ONE);
                push<O>(s, q, l); add(0, l); push<O>(s, t, m); add(1, m); if (third) { h = fm(h, turn(k, 8)); twist<O>(s, a, b, h); add(2, h); } }; if (!wild && tame(most)) f(Host()); else f(Exact()); p += third ? 144 : 112; break; }
        default: { // kinds that no recorded run has: the program goes on from here, with a header in the place of what comes before
            put(); const V kept = r.q(p - 16); r.h(p - 12, (ea - bodies) >> 7); r.h(p - 10, (eb - bodies) >> 7); struct Theirs { Theirs() { native::aside = 1; } ~Theirs() { native::aside = 0; } }; { Theirs theirs; r.call(0xF0B0, info, all, p - 16, bodies, out, 0u, 0u, 0u); } r.q(p - 16, kept); return true; }
        }
        out += r.b(SIZES + kind) * 4;
    }
}

// What came out of it, for the game: of each row how hard it pushed and how fast the two still move along it, 8 bytes each. The program sends each of them by itself (program: 126A0)
constexpr u32 LENGTHS = 0x187E0; // how many bytes a row of each kind has
bool results(native::Call& call) {
    if (call.word(8) || call.word(9)) return false; Run r(call); const u32 info = call.word(3), bodies = call.word(7); u32 out = call.word(4), p = call.word(5);
    for (u32 q = p + 16;;) { const u32 kind = r.b(q + 3); if (!kind) break; if (kind > 23 || 1u << kind & (1u << 4 | 1u << 6 | 1u << 9 | 1u << 10 | 1u << 17 | 1u << 18)) return false; q += kind == 2 ? r.w(q + 4) : r.b(LENGTHS + kind); } // kinds that no recorded run has: the program does it
    const V per = r.one(info + 268), first = fm(per, r.one(info + 80)), third = fm(per, r.one(info + 88)), scale = fm(per, csflt<0>(r.one(info + 276))); Body a{}, b{}; V still{}; bool wild = false; u32 to = 0, step = 0, from = 0;
    const auto word = [&](u32 ea, V v) { st32(g_mem + ea, w0(v)); }; const auto sent = [&] { if (from && to > from) spu_lines_written(from, to - from + 8); }; const auto put = [&](V push, V speed) { word(to, push); word(to + 4, speed); to += step; }; const auto at = [&](u32 k) { return r.one(out + k * 4); };
    const auto along = [&](u32 k) { const V n = r.q(k), x_ = r.q(k + 16), y_ = r.q(k + 32); const auto f = [&](auto o) { using O = decltype(o); return O::clean(sum<O>(O::madd(still, n, O::madd(a.w, x_, O::mul(b.w, y_))))); }; return fm(scale, !wild && tame(largest(mag(n), largest(mag(x_), mag(y_)))) ? f(Host()) : f(Exact())); };
    const auto turned = [&](u32 k) { return fm(scale, sum842(fma(a.w, r.q(k), fm(b.w, r.q(k + 16))))); };
    const auto header = [&] { sent(); from = to = r.w(p + 8); step = r.b(p + 1); const u32 ea = bodies + (r.h(p + 4) << 7), eb = bodies + (r.h(p + 6) << 7); p += 16;
        if (!to) for (u32 kind; (kind = r.b(p + 3)) > 4; p += r.b(LENGTHS + kind)) out += r.b(SIZES + kind) * 4; // nobody wants them
        a.v = r.q(ea + 64); a.w = r.q(ea + 80); b.v = r.q(eb + 64); b.w = r.q(eb + 80); still = fs(a.v, b.v); wild = !tame(largest(mag(still), largest(mag(a.w), mag(b.w)))); };
    for (header();;) {
        const u32 kind = r.b(p + 3);
        switch (kind) {
        case 0: sent(); r.all(call.word(10), 0); return true;
        case 1: header(); continue;
        case 2: p += r.w(p + 4); continue;
        case 3: to += step * r.b(p + 4); p += 16; continue;
        case 5: case 7: case 15: case 16: put(at(0), fms(first, r.one(p + 12), along(p))); break;
        case 8: put(at(0), fm(at(1), fms(first, r.one(p + 12), along(p)))); break;
        case 11: case 12: put(at(0), fms(per, r.one(p + 28), turned(p))); break;
        case 14: r.w(p + 28, w0(fa(at(2), r.one(p + 28)))); [[fallthrough]];
        case 13: put(at(0), fm(at(1), fms(per, r.one(p + 28), turned(p)))); break;
        case 19: case 20: { const V one = fms(first, r.one(p + 12), along(p)), two = fms(first, r.one(p + 60), along(p + 48)); put(at(0), one); put(at(1), two); break; }
        case 21: case 22: { // friction has a place of its own
            const u32 ea = r.w(p + (kind == 21 ? 104 : 140)); const V k = at(kind == 21 ? 2 : 3); word(ea, at(0)); word(ea + 4, fm(k, fms(third, r.one(p + 12), along(p)))); word(ea + 8, at(1)); word(ea + 12, fm(k, fms(third, r.one(p + 60), along(p + 48))));
            if (kind == 22) { word(ea + 16, at(2)); word(ea + 20, fm(k, fm(k, fms(third, r.one(p + 124), turned(p + 96))))); } spu_lines_written(ea, kind == 21 ? 16 : 24); break; }
        case 23: break;
        }
        out += kind == 23 ? 0 : r.b(SIZES + kind) * 4; p += r.b(LENGTHS + kind);
    }
}
bool f0f0b0(native::Call& a) { if (!solve(a)) return false; a.c.r[3] = _mm_setzero_si128(); return true; }
const native::Add add[] = { native::Function{ "elf00", 0xF0B0, "KZ_INTEGRATE_NATIVE", "bodies, the solver", f0f0b0 }, native::Function{ "elf00", 0x126A0, "KZ_INTEGRATE_NATIVE", "bodies, what the solver found", results } };
}
