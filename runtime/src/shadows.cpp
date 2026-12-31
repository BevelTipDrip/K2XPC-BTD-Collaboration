// The shadow maps' lists of commands (1.29): elf06, "Gfx.PB.ShadowMap", natively. KZ_SHADOWS_NATIVE=1 (off unless set).
// Goes through what may cast a shadow, leaves out what is small, far or beside the light, and writes the rest: depth alone, one program for all of it. For a lamp one view, for the sun one for each step of distance. The list
// lies where the commands go, so all of it is read before the first is written. The rest of the writer: lists.h.
//
// All numbers are big-endian, offsets hexadecimal.
// The task's arguments: {description of where the commands go, a lamp's parameters (200) or 0, the sun's (5A0), counter to be taken down at the end}.
// Parameters, both: +0 which of the next go before what the description says: bit 0 +4, +8 the gate and where the card goes after the last command; bit 2 +14 the block's mark; bit 3 +18, +1C the lowest and highest. Always: +7C the first
//   command's place, +80 how many words fit there. +20 four numbers for the vertex program, the second is an object's own: +24, more or less depth; +30 the camera's place, +40 where it looks, +50 how small a thing looks from
//   afar; +78 how many, +7C the list; +90 the program: vertex, fragment, -, sizes; +A0, +A4 the parameters that take the four numbers and the matrix.
// A lamp's: +B0 planes, +170 how many; +180 matrix; +1C0 more depth; +1D0 to +1F0 its place, direction, size; +1F4 the least size on the screen for each step of a thing's own measure, +1F8 the least as the lamp sees it; +1FC how large the map is.
// The sun's: +B0 matrices, 40 each; +1B0, +1C0, +1D0, +1E0 for each step: more depth, the least size on the screen, the least size and by what it is divided; +1F0 planes, D0 each, +C0 how many; +530 the step's place in the map, +550 what
//   of it is drawn to (8 each: edges); +590 how many steps, +594 for each whether anything is drawn; +570 + 4k: where the card is told to go to what is written here for step k, +580 + 4k: where it goes on.
// A record: +0 matrix, +80, +90 box; of the word at +B4 bits 13 to 6 (decimal) how large it has to look, 5, 4 which side is left out, 3, 2 which depth is added, 0 casts shadows; of the byte at +B6 bit 6 not this one; +BC more depth of its
//   own; from +C4 as in lists.h. Attributes that only an earlier thing had are never turned off (the program's table for that is empty), so the card still has them set.
#include "lists.h"
#include <atomic>
#include <kz/spu_ops.h>
using namespace lists;
namespace spu = kz::spu;

namespace {
constexpr Tables TABLES = { 0, 0, 0xC750, 0xC760, 0xC720, 0xC730, 0xC770 }; constexpr u32 SUN = 0x5A0, LAMP = 0x200, STEPS = 4, MOST = 0x1C00, PLANES = 12, READ = 0x4000; static_assert(STEPS * MOST <= LISTS);

struct Box { __m128 least, most; };
struct Planes { // a box is beside the light if all of it lies behind one of them
    alignas(32) float x[2][8], y[2][8], z[2][8], d[2][8]; u32 n;
    void are(const u8* p, u32 count) { *this = {}; n = (count + 7) / 8; for (u32 i = 0; i < count; i++, p += 16) { x[i / 8][i & 7] = f32(p); y[i / 8][i & 7] = f32(p + 4); z[i / 8][i & 7] = f32(p + 8); d[i / 8][i & 7] = f32(p + 12); } }
    bool see(const Box& b) const { // of each plane the corner that lies farthest to its front
        const __m256 lx = _mm256_broadcastss_ps(b.least), ly = _mm256_broadcastss_ps(_mm_movehdup_ps(b.least)), lz = _mm256_broadcastss_ps(_mm_movehl_ps(b.least, b.least)), mx = _mm256_broadcastss_ps(b.most), my = _mm256_broadcastss_ps(_mm_movehdup_ps(b.most)), mz = _mm256_broadcastss_ps(_mm_movehl_ps(b.most, b.most));
        for (u32 i = 0; i < n; i++) {
            auto part = [](const float* p, __m256 l, __m256 m) { const __m256 v = _mm256_load_ps(p); return _mm256_mul_ps(v, _mm256_blendv_ps(m, l, v)); };
            const __m256 v = _mm256_add_ps(_mm256_add_ps(_mm256_add_ps(part(x[i], lx, mx), part(y[i], ly, my)), part(z[i], lz, mz)), _mm256_load_ps(d[i])); if (_mm256_movemask_ps(_mm256_cmp_ps(v, _mm256_setzero_ps(), _CMP_LT_OQ))) return false;
        }
        return true;
    }
};
float dot(__m128 a, __m128 b) { const __m128 p = _mm_mul_ps(a, b); return _mm_cvtss_f32(_mm_add_ss(_mm_add_ss(p, _mm_movehdup_ps(p)), _mm_movehl_ps(p, p))); }
float root(float v) { // with the program's one step
    const __m128 q = _mm_set_ss(v), one = _mm_set_ss(1); if (!(v > 1.17549435e-38f)) return 0; const __m128 s = _mm_div_ss(one, _mm_sqrt_ss(q)); return _mm_cvtss_f32(_mm_mul_ss(_mm_fmadd_ss(_mm_fnmadd_ss(q, _mm_mul_ss(s, s), one), _mm_mul_ss(s, _mm_set_ss(0.5f)), s), q));
}
using Number = __m128i; // with the SPU's arithmetic: 1 / 0 is a very large number there, and that times 0 is 0
Number num(float v) { return _mm_castps_si128(_mm_set1_ps(v)); }
Number inverse(Number q) { const Number r = spu::recip(q); return spu::fma(spu::fnms(r, q, spu::fone()), r, r); }
bool above(Number a, Number b) { return _mm_cvtsi128_si32(spu::fcgt(a, b)) != 0; }
Number large(__m128 middle, float size, __m128 place, __m128 looks, float by) { // how large it looks from there, 1 at most. (All that is not in front, or reaches there: 1)
    const __m128 v = _mm_sub_ps(middle, place); if (dot(v, looks) < 0) return spu::fone(); const float away = root(dot(v, v)); return size > away ? spu::fone() : spu::fm(inverse(num(away * by)), num(size));
}
Box around(const u8* r) { // its box, turned
    const __m128 a = vec(r + 0x80), b = vec(r + 0x90); if (_mm_movemask_ps(_mm_cmpgt_ps(a, b)) & 7) return { a, b };
    Box o{ vec(r + 0x30), vec(r + 0x30) }; auto side = [&](u32 row, __m128 p, __m128 q) { const __m128 m = vec(r + row), x = _mm_mul_ps(m, p), y = _mm_mul_ps(m, q); o.least = _mm_add_ps(o.least, _mm_min_ps(y, x)); o.most = _mm_add_ps(o.most, _mm_max_ps(x, y)); };
    side(0, _mm_permute_ps(a, 0), _mm_permute_ps(b, 0)); side(0x10, _mm_permute_ps(a, 0x55), _mm_permute_ps(b, 0x55)); side(0x20, _mm_permute_ps(a, 0xAA), _mm_permute_ps(b, 0xAA)); return o;
}

struct Shadows : List {
    const u32 params; const bool lamp; const u32 steps; u32 count_[STEPS] = {}; const bool clears = t.half != SHADOW_LATER; // halves.h: only the first part of a list clears the map
    u32* list(u32 k_) { return k.lists + k_ * MOST; }
    Shadows(Job& j, u32 params, bool lamp, const u8* p) : List(j, work(), TABLES), params(params), lamp(lamp), steps(lamp ? 1 : w(p + 0x590)) { memcpy(P, p, lamp ? LAMP : SUN); }
    void begins(u32 desc) {
        u8 d[0x90]; see(desc, sizeof d, d); const u32 which = w(P); auto from_ = [&](u32 bit, u32 to, u32 o, u32 n) { if (which & bit) memcpy(d + to, P + o, n); };
        from_(1, 0x30, 4, 8); st32(d + 0x44, w(P + 0x7C)); st32(d + 0x48, w(P + 0x7C) + w(P + 0x80) * 4); from_(4, 0x4C, 0x14, 4); from_(8, 0x50, 0x18, 8); where(d); handed_on = w(d + 0x58); begin();
    }
    u32 handed_on; // from the description to the card (1EA8), what for is not known
    void choose_all(), step(u32 i), view(const Matrix& m, float more, const u32* list, u32 n), frame(u32 x, u32 y, u32 x2, u32 y2, u32 sx, u32 sy, u32 sx2, u32 sy2);
    u32 told(u32 ea) { alignas(64) u8 l[128]; for (u32 round = 0;; round++) { Job::look(ea, l); if (const u32 v = ld32(l + (ea & 127))) return v; for (int i = 0; i < 64; i++) _mm_pause(); if (round > 100) std::this_thread::yield(); } } // the engine writes these places while this runs
};

// KZ_SHADOW_SMALL=percent: how small a thing may look, from the camera and from the light, and still throw a shadow, in per cent of what the level says (100: as on the console; 25: four times smaller things; 0: everything). Below that limit
// the console leaves a shadow out altogether, from one frame to the next: that is the shadows' popping in and out while one walks, made for a picture of 1280 x 720.
static const bool small_set = getenv("KZ_SHADOW_SMALL") != nullptr; static const float small_things = small_set ? std::clamp((float)atof(getenv("KZ_SHADOW_SMALL")), 0.f, 400.f) / 100 : 1.f; static std::atomic<u64> small_runs, small_all, small_more;
void Shadows::choose_all() {
    const u32 n = std::min(w(P + 0x78), READ), from_ = w(P + 0x7C); const __m128 place = vec(P + 0x30), looks = vec(P + 0x40), half = _mm_set1_ps(0.5f); const float by = f32(P + 0x50); Planes planes[STEPS]; float least[STEPS], smallest[STEPS];
    for (u32 i = 0; i < steps; i++) { if (lamp) planes[i].are(P + 0xB0, w(P + 0x170)); else planes[i].are(P + 0x1F0 + i * 0xD0, w(P + 0x2B0 + i * 0xD0)); if (!lamp) { least[i] = f32(P + 0x1C0 + i * 4) * small_things; smallest[i] = f32(P + 0x1D0 + i * 4) * small_things; } }
    const __m128 lamp_place = vec(P + 0x1D0), lamp_looks = vec(P + 0x1E0); Number over[STEPS]; if (!lamp) for (u32 i = 0; i < steps; i++) over[i] = inverse(num(f32(P + 0x1E0 + i * 4)));
    for (u32 i = 0; i < n; i++) {
        const u32 a = w(g_mem + from_ + i * 4); if (i + 8 < n) { const u32 p = w(g_mem + from_ + (i + 8) * 4); for (u32 l = 0; l < RECORD; l += 64) _mm_prefetch((const char*)(g_mem + p + l), _MM_HINT_T0); }
        alignas(32) u8 b[RECORD]; const u8* r = see(a, RECORD, b); if (r[0xB6] & 0x40 || !w(r + 0xC8) || !(r[0xB7] & 1)) continue; const Box box = around(r); const float measure = (float)(w(r + 0xB4) >> 6 & 255);
        const __m128 one = _mm_set1_ps(1); const __m128 middle = _mm_mul_ps(_mm_add_ps(_mm_blend_ps(box.least, one, 8), _mm_blend_ps(box.most, one, 8)), half), across = _mm_mul_ps(_mm_sub_ps(box.most, box.least), half); const float size = root(dot(across, across)); const Number looks_ = large(middle, size, place, looks, by);
        if (lamp) { if (above(num(f32(P + 0x1F4) * small_things * measure), looks_) || !planes[0].see(box) || above(num(f32(P + 0x1F8) * small_things), large(middle, size, lamp_place, lamp_looks, f32(P + 0x1F0)))) continue; if (count_[0] < MOST) list(0)[count_[0]++] = a; continue; }
        for (u32 s = 0; s < steps; s++) if (P[0x594 + s] && !above(num(least[s] * measure), looks_) && !above(num(smallest[s]), spu::fm(over[s], num(size))) && count_[s] < MOST && planes[s].see(box)) list(s)[count_[s]++] = a;
    }
    if (small_set) { u64 c = 0; for (u32 k = 0; k < steps; k++) c += count_[k]; small_all += c; small_more += n; if (const u64 q = ++small_runs; q % 8192 == 0) kz_log("KZ_SHADOW_SMALL=%.0f: %.0f things a list, %.0f of them in a map", small_things * 100, (double)small_more.exchange(0) / 8192, (double)small_all.exchange(0) / 8192); }
}

void Shadows::frame(u32 x, u32 y, u32 x2, u32 y2, u32 sx, u32 sy, u32 sx2, u32 sy2) { // where in the map, and that nothing but depth is drawn
    viewport(x, y, x2 - x, y2 - y, 0, 1); scissor(sx, sy, sx2 - sx, sy2 - sy); fits(12); put(0x80384, 0, 0x3F800000); set8(0x380, 0); colours = 0; coloured(0); fits(8); put(0x41D8C, NONE); if (clears) { fits(8); put(0x41D94, 1); } fits(8); put(0x41EA8, handed_on);
}
void Shadows::view(const Matrix& m, float more, const u32* list, u32 n) {
    if (!n) return; for (u32 i = 0; i < 16; i++) { fits(8); put((i * 4 + 0x1740) | 0x40000, 2); }
    const u8* e = P + 0x90; const u32 sizes = w(e + 12), takes = w(P + 0xA0); Program v, f; v.is(see_large(w(e), (sizes >> 22) * 16, k.parts[0])); f.is(see_large(w(e + 4), (sizes >> 11 & 0x7FF) * 16, k.parts[1]));
    alignas(32) u8 b[RECORD]; const u8* r = see(list[0], RECORD, b); auto both = [&] { stream(v, w(r + 0xC8)); stream(v, w(r + 0xCC)); }; both(); vertex_program(v);
    if (f.name() != fragment_now) { fragment_now = f.name(); fragment_used(f, f.name()); }
    alignas(16) u8 had[16]; memcpy(had, r + 0xC4, 16); const float depth = f32(P + 0x24); float last = -1e9f;
    for (u32 i = 0; i < n; i++) {
        if (i + 8 < n) ahead(list[i + 8], 0, 0); if (i + 4 < n) ahead(list[i + 4], 0, 1); if (i) r = see(list[i], RECORD, b); constant_matrix(v, w(P + 0xA4), times(m, matrix(r)));
        const u32 how = w(r + 0xB4), side = (how >> 4 & 3) == 1 ? 2 : (how >> 4 & 3) == 2; if (cull != side) { cull = side; culled(side); }
        const float own = (how >> 2 & 3) == 0 ? depth + f32(r + 0xBC) : (how >> 2 & 3) == 1 ? depth + (more + f32(r + 0xBC)) : depth; if (own != last) { last = own; fits(0x18); put(0x141EFC, h(v.parameter(takes) + 8), w(P + 0x20)); number(own); put(w(P + 0x28), w(P + 0x2C)); }
        if (memcmp(had + 4, r + 0xC8, 12)) { memcpy(had, r + 0xC4, 16); both(); } if (w(r + 0xC8)) primitives(r + 0xC4); // (other indices, too: where both streams give the same attribute, the second takes it over once more)
    }
    next(false);
}
void Shadows::step(u32 i) {
    const u32 start = ea + (u32)(at - from); static_cast<Told&>(*this) = Told(); begin(); auto edge = [&](u32 o) { return h(P + o + i * 8); }; const u32 x = edge(0x530), y = edge(0x532);
    frame(x, y, edge(0x534), edge(0x536), edge(0x550) + x, edge(0x552) + y, edge(0x554) + x, edge(0x556) + y); if (P[0x594 + i]) view(matrix(P + 0xB0 + i * 0x40), f32(P + 0x1B0 + i * 4), list(i), count_[i]);
    const u32 on = told(params + 0x580 + i * 4); fits(4); jump(on); next(false); const u32 to = told(params + 0x570 + i * 4), first_ = 0x20000000 | offset(start); change(to, [first_](u32) { return first_; });
}

bool shadows(Job& j) {
    SpuThread& t = j.t; alignas(16) u32 a[4]; _mm_store_si128((__m128i*)a, _mm_shuffle_epi32(t.c.r[3], 0x1B)); if (recorded(t)) return false; const bool lamp = a[1] != 0; const u32 params = lamp ? a[1] : a[2]; alignas(16) u8 p[SUN]; const u32 size = lamp ? LAMP : SUN;
    memcpy(p, g_mem + params, size); if (t.before >= before::READS && before::any(params, size)) before::show_kept(p, params, size); if (lamp ? w(p + 0x170) > PLANES : w(p + 0x590) > STEPS) return false; if (!lamp) for (u32 i = 0; i < w(p + 0x590); i++) if (w(p + 0x2B0 + i * 0xD0) > PLANES) return false;
    Rounding toward_zero; Shadows s(j, params, lamp, p); s.choose_all(); s.begins(a[0]);
    if (!lamp) for (u32 i = s.steps; i--;) s.step(i); else if (s.count_[0]) { const u32 n = w(p + 0x1FC); s.frame(0, 0, n, n, 0, 0, n, n); s.view(matrix(p + 0x180), f32(p + 0x1C0), s.list(0), s.count_[0]); }
    s.close(); if (a[3]) s.count(a[3], -1); st32(t.ls + 0x2FD0, 0); return true;
}
const native::AddJob mine({ "elf06", 0x78, "KZ_SHADOWS_NATIVE", "the shadow maps' lists", shadows, TABLES.on, TABLES.figure + 0x40 });
}
