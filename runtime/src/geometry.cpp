// The geometry pass's list of commands (1.29): elf08, "GeometryRenderingSPU", natively. KZ_GEOMETRY_NATIVE=1 (off unless set).
// The program goes through what is to be seen, sorts it, and writes the card's commands for each object: 1,100 draws, 2 MB, 10 million instructions a run. It brought 4.3 MB into its local store for that and sent everything out
// again from there. Here the programs are read where they lie, and the commands are written where the card reads them. How they
// are written, and the formats of objects, programs and blocks: lists.h, which the forward pass and the shadow maps share.
//
// All numbers are big-endian, offsets hexadecimal.
// The task's arguments: {list, how many, parameters | flags, description of where the commands go}. The list: addresses of records. Flags not 0: nothing is drawn, the rest is done.
// The parameters (B00): matrices at +0, +40, +80, +140, +180, +1C0, +200, +240; +290 the job for the light probes (B0); +308, +AD8 counters to be taken down at the end; +340 light and fog; +4A0 how the card is set for each kind, 54
//   each; +A90 the program for depth alone; +AB0 the eye, +AC0 where it looks; +ADC, +AE0 to +AF4 the task that is started at the end (the lights).
#include "lists.h"
using namespace lists;

namespace {
constexpr u32 MOST = 0x1400; constexpr Tables TABLES = { 0x12240, 0x124D0, 0x12510, 0x12520, 0x12530, 0x12540, 0x12560 };
struct Entry { u32 key, what; }; // what: the record's address, and in the low four bits the kind of drawing - 2

struct Geometry : List {
    u32 kind = NONE, targets = 1; alignas(16) u8 after[0x30]; // for the task that comes after
    void of_kind(u32 n), as_alone(), depth_only(const u8* r), object(u32 what), finish(u32 sp), run(u32 list, u32 n, bool none); u32 sort(u32 list, u32 n);
    Geometry(Job& j, u32 params, u32 desc) : List(j, work(), TABLES) { u8 d[0x90]; where(see(desc, sizeof d, d)); see(params, PARAMS, P); }
};

void Geometry::of_kind(u32 n) { // from one kind of drawing to the next: where the card draws to, and how many of the pictures take colour
    surfaces(P + 0x4A0 + n * 0x54);
    if (const u32 m = (1u << _mm_popcnt_u32((n - 2) & 255)) - 1; m != targets) { targets = m; target(m); } blended(blend); kind = n;
}
void Geometry::as_alone() { // for depth alone
    if (stencil) { stencil = 0; set8(0x328, 0); set8(0x348, 0); } if (colours) { colours = 0; coloured(0); } if (cull != 1) { cull = 1; culled(1); } if (blend) { blend = 0; blended(0); } if (!depth_write) { depth_write = 1; fits(8); put(0x40A70, 1); }
    if (depth != 3) { depth = 3; tested(3); } if (reference || alpha != 7) { alpha = 7; reference = 0; alphas(7, 0); } if (dither) { dither = 0; set8(0xA68, 0); } if (blend_all) { blend_all = 0; coverage(1, 0); }
}

void Geometry::depth_only(const u8* r) { // one program for all
    const u8* e = P + 0xA90; const u32 sizes = w(e + 12); Program v, f; v.is(see_large(w(e), (sizes >> 22) * 16, k.parts[0])); f.is(see_large(w(e + 4), (sizes >> 11 & 0x7FF) * 16, k.parts[1])); as_alone();
    constant_matrix(v, w(e + 0x14), times(matrix(P + (r[0xB7] & 2 ? 0x1C0 : 0x140)), matrix(r))); vertex_program(v); if (f.name() != fragment_now) { fragment_now = f.name(); fragment_used(f, f.name()); } figure(v, r + 0xC4);
}
void Geometry::object(u32 what) {
    alignas(32) u8 b[RECORD]; const u8* r = see(what & ~15u, RECORD, b); const u32 n = (what & 15) + 2; if (!(w(r + 0xC0) >> n & 1)) return; memcpy(P + 0x430, P + 0x450, 4); if (r[0xB4] & 1) probes(r, P + 0x430); if (n != kind) of_kind(n);
    if (const u32 fade = r[0xB4] >> 3; fade != 15) {
        const bool part = (fade & 15) < 15; if (part) stippled(fade);
        if (kind == 2) depth_only(r); else if (Choice c; choose(r, n, c)) draw(r, c, P + LIGHT); if (part) set8(0x147C, 0);
    }
    drawn();
}

u32 Geometry::sort(u32 list, u32 n) { // from the front to the back within each kind, the camera's own things first. The key is a float: kind * 8192 + 4096 + how far, those behind the eye after all others
    const __m128 eye = vec(P + 0xAB0), looks = vec(P + 0xAC0), one = _mm_set1_ps(1), half = _mm_set1_ps(0.5f), far_ = _mm_set1_ps(4096), none = _mm_setzero_ps(), least = _mm_castsi128_ps(_mm_set1_epi32(0x00800000)); u32 m = 0; u32 count_[4][256] = {}; Entry *const queue = (Entry*)k.lists, *const other = queue + MOST;
    for (u32 i = 0; i < n; i++) {
        const u32 a = w(g_mem + list + i * 4); if (!a) break; if (i + 8 < n) { const u32 p = w(g_mem + list + (i + 8) * 4); _mm_prefetch((const char*)(g_mem + p), _MM_HINT_T0); _mm_prefetch((const char*)(g_mem + p + 0xA0), _MM_HINT_T0); _mm_prefetch((const char*)(g_mem + p + 0xC0), _MM_HINT_T0); }
        alignas(32) u8 r[RECORD]; see(a, 0x40, r); see(a + 0xA0, 0x30, r + 0xA0); const u32 kinds = w(r + 0xC0) & 0x3FFFC; if (!kinds) continue; __m128 d = none;
        if (!(r[0xB7] & 2)) {
            const __m128 p = vec(r + 0xA0), v = _mm_sub_ps(_mm_add_ps(_mm_fmadd_ps(vec(r + 0x20), _mm_permute_ps(p, 0xAA), _mm_fmadd_ps(vec(r + 0x10), _mm_permute_ps(p, 0x55), _mm_mul_ps(vec(r), _mm_permute_ps(p, 0)))), vec(r + 0x30)), eye);
            auto sum = [](__m128 q) { return _mm_add_ss(_mm_add_ss(q, _mm_movehdup_ps(q)), _mm_movehl_ps(q, q)); }; const __m128 ahead = sum(_mm_mul_ps(v, looks)), q = sum(_mm_mul_ps(v, v)), some = _mm_cmp_ss(q, least, _CMP_GT_OQ);
            const __m128 s = _mm_div_ss(one, _mm_sqrt_ss(_mm_blendv_ps(one, q, some))); d = _mm_and_ps(some, _mm_mul_ss(_mm_fmadd_ss(_mm_fnmadd_ss(q, _mm_mul_ss(s, s), one), _mm_mul_ss(s, half), s), q)); // the root, with the program's one step
            d = _mm_max_ss(_mm_min_ss(d, far_), none); if (_mm_comigt_ss(none, ahead)) d = _mm_sub_ss(far_, d); d = _mm_add_ss(d, far_);
        }
        for (u32 q = kinds; q; q &= q - 1) { const u32 c = _tzcnt_u32(q) - 2; if (m == MOST) break; const u32 key = (u32)_mm_cvtsi128_si32(_mm_castps_si128(_mm_fmadd_ss(_mm_cvtsi32_ss(none, c ? (int)(16 - c) : 0), _mm_set_ss(8192), d))) ^ 0x80000000; queue[m++] = { key, a | c }; for (u32 x = 0; x < 4; x++) count_[x][key >> x * 8 & 255]++; }
    }
    Entry *a = queue, *b = other; for (u32 x = 0; x < 4; x++) { u32 at_ = 0; for (u32& c : count_[x]) { const u32 v = c; c = at_; at_ += v; } for (u32 i = 0; i < m; i++) b[count_[x][a[i].key >> x * 8 & 255]++] = a[i]; std::swap(a, b); } return m;
}

// The task that it starts at the end (the lights) is made with the program's own function, which is in the local store.
void Geometry::finish(u32 sp) {
    const u8* a = P + 0xAD0; if (w(a + 0xC)) {
        const u8* s = after; const u32 to = w(a + 0x10); auto store = [&](u32 ea, u32 v) { st32(g_mem + ea, v); wrote(ea, 4); }; const u32 one = w(s + 0x10), two = w(s + 0xC); store(to + 0xA0C, one); store(to + 0xA10, two);
        static const kz::SpuProgram* const p = [] { using namespace kz; for (u32 i = 0; i < kSpuProgramCount; i++) if (!strcmp(kSpuPrograms[i]->name, "elf08")) return kSpuPrograms[i]; return (const kz::SpuProgram*)nullptr; }();
        auto& c = t.c; const u32 place = sp - 0x100, frame_ = sp - 0x200; u32 r; do { // AGAIN: 128 tasks
            for (auto& v : c.r) v = _mm_setzero_si128(); c.r[0] = kz::spu_pref(Job::HERE); c.r[1] = kz::spu_pref(frame_); c.r[3] = _mm_set_epi32(0, (int)w(a + 0x18), 0, 0); c.r[4] = kz::spu_pref(place); c.r[5] = _mm_set_epi32(0, (int)w(a + 0x20), 0, 0); c.r[9] = _mm_set_epi32((int)to, (int)w(a + 0x14), (int)w(a + 0x24), (int)w(a + 0x1C));
            kz::spu_run(c, *p, p->link_base, 0x11C50, Job::HERE); r = kz::spu_word0(c.r[3]); } while (r == 0x80410901);
    }
    count(w(P + 0xAD8), -1); count(w(P + 0x308), -1);
}
void Geometry::run(u32 list, u32 n, bool none) {
    begin(); if (const u32 a = w(P + 0xADC)) { see(a, sizeof after, after); } if (!none) {
        n = sort(list, n); const Entry* const queue = (const Entry*)k.lists; auto soon = [&](u32 x, u32 how) { ahead(queue[x].what & ~15u, (queue[x].what & 15) + 2, how); }; u32 i = 0, stop = n; if (t.half && t.half != SHADOW_LATER) { const u32 part = (u32)t.half >> 8, parts = (u32)t.half & 255; i = n * (part - 1) / parts; stop = n * part / parts; } // halves.h: as spu_entered cuts it
        for (; i < stop; i++) { if (i + 9 < stop) soon(i + 9, 0); if (i + 6 < stop) soon(i + 6, 1); if (i + 3 < stop) soon(i + 3, 2); object(queue[i].what); }
    }
    close();
}

bool geometry(Job& j) {
    SpuThread& t = j.t; if (recorded(t)) return false; alignas(16) u32 a[4]; _mm_store_si128((__m128i*)a, _mm_shuffle_epi32(t.c.r[3], 0x1B)); const u32 sp = j.word(1) & kz::kSpuLsMask;
    Rounding toward_zero; Geometry g(j, a[2] & ~15u, a[3]); g.run(a[0], a[1], a[2] & 15); g.finish(sp); st32(t.ls + 0x2FD0, 0); return true; // 2FD0: how it ended
}
const native::AddJob mine({ "elf08", 0xA8, "KZ_GEOMETRY_NATIVE", "the geometry pass's list", geometry, TABLES.blend, TABLES.figure + 0x40 }); // (11C50 reads nothing of the image)
}
