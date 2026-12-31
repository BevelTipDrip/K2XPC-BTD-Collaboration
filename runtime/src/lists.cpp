// See lists.h.
#include "lists.h"
#include <memory>

namespace lists {
Work& work() { static thread_local std::unique_ptr<Work> own; if (!own) own = std::make_unique<Work>(); return *own; }
bool recorded(const SpuThread& t) { if (!t.touch && !t.dma) return false; static std::atomic<bool> said; if (!said.exchange(true)) kz_log("lists of commands: left to the programs where their transfers are recorded"); return true; }

void List::start_task(const char* program, u32 function, u32 sp, u32 taskset, u32 elf, u32 a, u32 b, u32 x, u32 d) const {
    using namespace kz; const SpuProgram* p = nullptr; for (u32 i = 0; i < kSpuProgramCount && !p; i++) if (!strcmp(kSpuPrograms[i]->name, program)) p = kSpuPrograms[i]; auto& c = t.c; u32 r; do { // AGAIN: 128 tasks
        for (auto& v : c.r) v = _mm_setzero_si128(); c.r[0] = kz::spu_pref(Job::HERE); c.r[1] = kz::spu_pref(sp - 0x200); c.r[3] = _mm_set_epi32(0, (int)taskset, 0, 0); c.r[4] = kz::spu_pref(sp - 0x100); c.r[5] = _mm_set_epi32(0, (int)elf, 0, 0); c.r[9] = _mm_set_epi32((int)a, (int)b, (int)x, (int)d);
        kz::spu_run(c, *p, p->link_base, function, Job::HERE); r = kz::spu_word0(c.r[3]); } while (r == 0x80410901);
}
void List::begin() {
    for (u32 i = 0; i < 16; i++) { fits(8); put((i * 4 + 0x1740) | 0x40000, 2); }
    coverage(1, 0); set8(0xA68, 0); alphas(7, 0); tested(3); fits(8); put(0x40A70, 1); culled(1); target(1); coloured(0xF); fits(16); put(0x40310, 0, 0x4036C, 0); fits(12); put(0x80314, 0x10001, 0x10001); fits(8); put(0x40320, 0x80068006); /* blended(0): elf06 has no table for it */ set8(0x328, 0); set8(0x348, 0);
    fits(32); put(0xC0330, 0x200, 0, 0xFF, 0xC0350, 0x200, 0, 0xFF); fits(32); put(0xC033C, 0x1E00, 0x1E00, 0x1E00, 0xC035C, 0x1E00, 0x1E00, 0x1E00);
    set8(0xA68, 1); fits(12); put(0x80A78); number(-16); number(-512); set8(0xA68, 0); set8(0x300, 0); fits(12); put(0x80384, 0); number(1); set8(0x380, 0);
}
void List::surfaces(const u8* q) {
    auto v = [&](u32 o) { return w(q + o); }; fits(0x78);
    put(0x200200, v(4), v(8), v(0xC), v(0x10), v(0x20), v(0x40), v(0x24), v(0x14), 0x4022C, v(0x44), 0x100280, v(0x18), v(0x1C), v(0x28), v(0x2C), 0x402B8, v(0x4C), 0x41D88, v(0x50), 0x41D7C, v(0xC) >> 12 & 15 ? 0xFFFF0001 : 0xFFFF0000,
        0x80194, v(0x30), v(0x48), 0x4018C, v(0x34), 0x801B4, v(0x38), v(0x3C));
}
void List::set_as(const u8* s) { // bits of its first word: 31 stencil, 30, 29 which sides are left out, 28 to 24 blending, 23 depth is written, 22 to 19 its test, 18 to 15 that of alpha, 14 to 7 against what; 6, 5
    const u32 v = w(s); const u16 c = (u16)h(s + 4); if (const u8 b = v >> 31; stencil != b) { stencil = b; set8(0x328, b); set8(0x348, b); } if (colours != c) { colours = c; coloured(c); }
    if (const u32 b = v >> 29 & 3; cull != b) { cull = b; culled(b); } if (const u32 b = v >> 24 & 31; blend != b) { blend = b; blended(b); } if (const u8 b = v >> 23 & 1; depth_write != b) { depth_write = b; fits(8); put(0x40A70, b); }
    if (const u32 b = v >> 19 & 15; depth != b) { depth = b; tested(b); } if (const u32 a = v >> 15 & 15, r = v >> 7 & 255; alpha != a || reference != r) { alpha = a; reference = (u8)r; alphas(a, r); }
    if (const u8 b = v >> 6 & 1; dither != b) { dither = b; set8(0xA68, b); } if (const u8 b = v >> 5 & 1; blend_all != b) { blend_all = b; coverage(!b, b); }
}

void List::stippled(u32 fade) { set8(0x147C, 1); fits(0x84); put(0x801480); for (u32 i = 0; i < 32; i++) put((fade & 16 ? 0 : NONE) ^ t.ls[tables.stipple + (fade & 15) * 4 + (i & 3)] * 0x01010101u); }
// The card has room for 512 instructions of vertex programs: twelve programs at most, one after the other; when there is no room for the next, it starts again from the front.
void List::vertex_program(const Program& v) {
    const u8* c = v.code; const u32 name = v.name(), n = h(c), jumps = h(c + 0x14); u32 i = 0; bool there = false; for (; i < 12; i++) { if (!vertex[i].name) break; if (vertex[i].name == name) { there = true; break; } }
    if (there && vertex_now == name) return; u32 place = there ? vertex[i].place : 0;
    if (!there) {
        if (i == 12 || jumps || vertex_used + n > 0x1FF) { memset(vertex, 0, sizeof vertex); vertex_used = 0; i = 0; } place = vertex_used;
        fits((n >> 1 & ~3u) + n * 16 + 12); put(0x41E9C, place); u8* const code_from = at; const u8* q = c + h(c + 0x12); u32 m = n; for (; m >= 8; m -= 8, q += 128) { put(0x800B80); memcpy(at, q, 128); at += 128; } if (m) { put(m << 20 | 0xB80); memcpy(at, q, m * 16); at += m * 16; }
        for (u32 x = 0; x < jumps; x++) { // where to, if the program was made for another place
            const u32 o = h(c + h(c + 0x10) + x * 2); u8* p = code_from + o + (o / 128 + 1) * 4; const u32 a = w(p + 8), b = w(p + 12), to = place - h(c + 2) + ((a & 63) << 3 | b >> 29); st32(p + 8, (a & ~63u) | (to >> 3 & 63)); st32(p + 12, (b & 0x1FFFFFFF) | to << 29);
        }
        vertex[i] = { name, place }; vertex_used += n;
    }
    const u32 m = h(c + 0x16); fits(m * 24 + 0x1C); put(0x41EA0, place, 0x81FF0); memcpy(at, c + 4, 8); at += 8; put(0x41EF8); memcpy(at, c + 12, 4); at += 4; const u8* q = c + (m * 4 + 0x27 & ~15u); for (u32 x = 0; x < m; x++) { put(0x141EFC); memcpy(at, c + 0x18 + x * 4, 4); at += 4; put16(q + x * 16); }
    vertex_now = name;
}
void List::fragment_used(const Program& f, u32 a) {
    bool local; const u32 o = offset(a, local), x = h(f.code + 6), y = h(f.code + 4) << 4; fits(0x3C); put(0x408E4, o | (local ? 1 : 2), 0x41D60, w(f.code + 8), 0x280B40); for (u32 i = 0; i < 10; i++) put((x >> i & 1) | (y >> i & 0x10));
}
void List::fragment_program(const Program& f, u32 ea_) { // with its constants. The same one with the same constants as one of the last 32: that is used again
    const u8 *c = f.code, *code = c + w(c + 0x10); const u32 n = h(f.p + 0xC), changes_ = k.changes; u32 sum = 0;
    const __m128i halves = _mm_setr_epi8(2, 3, 0, 1, 6, 7, 4, 5, 10, 11, 8, 9, 14, 15, 12, 13); // a constant in the code has the halves of each word the other way round
    auto& last = k.sums[ea_ >> 4 & 63]; auto same = [&] { if (last.run != k.run || last.ea != ea_ || last.n != changes_) return false; for (u32 x = 0; x < changes_; x++) { const u32 b = k.changed[x]; if (last.which[x] != b || _mm_movemask_epi8(_mm_cmpeq_epi32(last.v[x], k.constant[b & 0x1FFF].v)) != 0xFFFF) return false; } return true; };
    if (!n) {} else if (changes_ <= std::size(last.v) && same()) sum = last.sum; else { // (mostly the same constants as the last time with this program)
        __m128i s = _mm_set1_epi32((int)n); const u8* q = f.p + h(f.p + 0x12);
        for (u32 i = 0; i < n; i++, q += 12) { const u8* list = f.p + h(q + 10); for (u32 x = 0, m = h(q + 6); x < m; x++) { const u32 b = h(list + x * 2); if (b == 0xFFFF) continue; const u8* uses = c + w(c + 0x18 + b * 4); if (!h(uses)) continue;
            const auto& have = k.constant[b & 0x1FFF]; s = mixed(turned(have.of == k.now ? _mm_shuffle_epi8(have.v, halves) : _mm_loadu_si128((const __m128i*)(code + h(uses + 2) * 16))), s); } }
        const __m128i one = _mm_shuffle_epi32(s, 0x55), two = _mm_shuffle_epi32(s, 0xAA), three = _mm_shuffle_epi32(s, 0xFF); sum = (u32)_mm_cvtsi128_si32(mixed(three, mixed(two, mixed(one, s))));
        if (changes_ <= std::size(last.v)) { last.run = k.run; last.ea = ea_; last.n = changes_; last.sum = sum; for (u32 x = 0; x < changes_; x++) { last.which[x] = k.changed[x]; last.v[x] = k.constant[k.changed[x] & 0x1FFF].v; } }
    }
    const u32 name = f.name(); u32 a = 0, there = 0; for (u32 i = 0; i < 32 && !there; i += 8) if ((there = (u32)_mm256_movemask_ps(_mm256_castsi256_ps(_mm256_and_si256(_mm256_cmpeq_epi32(_mm256_load_si256((const __m256i*)(fragment_sum + i)), _mm256_set1_epi32((int)sum)), _mm256_cmpeq_epi32(_mm256_load_si256((const __m256i*)(fragment_name + i)), _mm256_set1_epi32((int)name))))))) a = fragment_ea[i + _tzcnt_u32(there)];
    if (!there) {
        const u32 bytes = w(c) + 15 & ~15u; a = room(bytes, 0x80); fragment_last = fragment_last + 1 & 31; fragment_ea[fragment_last] = a; fragment_name[fragment_last] = name; fragment_sum[fragment_last] = sum; u8* to = g_mem + a; memcpy(to, code, bytes);
        for (u32 x = 0; x < k.changes; x++) { const u32 b = k.changed[x]; const u8* uses = c + w(c + 0x18 + b * 4); const __m128i v = _mm_shuffle_epi8(k.constant[b & 0x1FFF].v, halves); for (u32 y = 0, m = h(uses); y < m; y++) _mm_storeu_si128((__m128i*)(to + h(uses + 2 + y * 2) * 16), v); }
        wrote(a, bytes);
    }
    if (a != fragment_now) { fragment_used(f, a); fragment_now = a; }
}
void List::stream(const Program& v, u32 from_) { // a stream: +10 for each element, four bytes: where in a vertex, type, how many, which of the buffers << 4; the buffers: +58 how far from one vertex to the next, +64 where; 14 each
    if (!from_) return; alignas(32) u8 b[0x90]; const u8* s = see(from_, 0x90, b); const u8* q = v.p + h(v.p + 0x10);
    for (u32 i = 0, n = h(v.p + 0xA); i < n; i++, q += 8) {
        const u8* e = s + 0x10 + w(q) * 4; if (!w(e)) continue; const u32 a = w(q + 4) & 15; const u8* buffer = s + (e[3] >> 4) * 20; const u32 how = e[2] << 4 | buffer[0x58] << 8 | e[1], where = w(buffer + 0x64);
        if (format[a] != how) { format[a] = how; fits(8); put((a * 4 + 0x1740) | 0x40000, how); }
        if (address[a] != where) { address[a] = where; bool local; const u32 o = offset(where, local); fits(8); put((a * 4 + 0x1680) | 0x40000, (local ? 0 : 0x80000000) | (o + e[0])); } used |= 1u << a;
    }
}
void List::streams(const Program& v, const u8* r) { const u32 had = used; used = 0; stream(v, w(r + 4)); stream(v, w(r + 8)); attributes_off(had & ~used); }
void List::attributes_off(u32 which) { for (u32 gone = which & 0xFFFF; gone; gone &= gone - 1) { const u32 a = _tzcnt_u32(gone); fits(8); put((a * 4 + 0x1740) | 0x40000, 2); address[a] = 0; format[a] = 0; } }
void List::ranges(u32 first, u32 n) { u32 i = first | 0xFF000000, m = n; for (; m >= 256; m -= 256, i += 256) put(i); if (m) put((m - 1) << 24 | (i & 0xFFFFFF)); put(0x41808, 0); }
void List::in_order(u32 what, u32 first, u32 n) { if (!n) return; const u32 parts = (n + 255) >> 8; fits((parts + 9) * 4); put(0x400C1714, 0, 0, 0, 0x41808, what, parts << 18 | 0x40001814); ranges(first, n); }
void List::by_index(u32 what, u32 o, u32 how, u32 first, u32 n) { if (!n) return; const u32 parts = (n + 255) >> 8; fits((parts + 8) * 4); put(0x8181C, o, how, 0x41808, what, parts << 18 | 0x40001824); ranges(first, n); }
void List::primitives(const u8* r) {
    const u32 what = own(tables.figure + (w(r) & 7) * 4), indices = w(r + 12), first = w(r + 16), n = w(r + 20) - first, plus = w(r + 24); if (!indices) return in_order(what, first, n);
    alignas(16) u8 b[0x30]; const u8* s = see(indices, 0x30, b); bool local; const u32 o = offset(w(s + 0x1C), local), kind_ = w(s + 0xC) == 3 ? 0 : 0x10; if (plus) { fits(8); put(0x4173C, plus); }
    by_index(what, o, (local ? 0u : 1u) | kind_, first, n); if (plus) { fits(8); put(0x4173C, 0); }
}
// The light on the object: a job for wws05, which makes a picture of it where the job's description lies now. The gate of this block opens after it. With KZ_PROBES_NATIVE=2 the picture is made at once: that gate does not open before this
// run is through with the block. The counter of all such jobs stays up by one from the first picture to the end of the run, as the engine does not free the points while it is.
void List::probes(const u8* r, u8* taken) {
    const __m128 one = _mm_castsi128_ps(_mm_setr_epi32(0, 0, 0, 0x3F800000)); auto w1 = [&](const u8* p) { return _mm_blend_ps(vec(p), one, 8); }; const u32 how = w(r + 0xB8) & 3;
    alignas(16) u8 where[16]; memcpy(where, r + 0x30, 16); if (how == 1 || how == 2) { const __m128 p = how == 1 ? vec(r + 0xA0) : _mm_mul_ps(_mm_add_ps(w1(r + 0x80), w1(r + 0x90)), _mm_set1_ps(0.5f)); native::Call::store(where, _mm_add_ps(_mm_add_ps(_mm_fmadd_ps(vec(r + 0x20), _mm_permute_ps(p, 0xAA), _mm_fmadd_ps(vec(r + 0x10), _mm_permute_ps(p, 0x55), _mm_mul_ps(vec(r), _mm_permute_ps(p, 0)))), vec(r + 0x30)), _mm_setzero_ps())); }
    const u32 a = room(0x100, 0x80); u8* q = g_mem + a; const u8* d = P + PROBE; alignas(32) u8 job[0xB0]; memcpy(job, d, 0xB0); memcpy(job + 0x80, where, 16); st32(job + 0x90, a); st32(job + 0xA0, gate); st32(job + 0xA4, 0); st32(taken, base_card + (a - base));
    if (probes::how == 2) { if (!here_used) { here_used = true; count(w(d + 0x78), 1); } if (here.light(job)) return wrote(a, 0x100); }
    memcpy(q, job, 0xB0);
    j.unread(a + 0x7C, 4); j.unread(a + 0x94, 12); j.unread(a + 0xA8, 8); // (the program leaves there what lay on its stack; wws05 does not look at it)
    wrote(a, 0xB0);
    waiting[waiting_n++] = a; if (waiting_n == at_once) hand_over();
}
// Their jobs go to the job manager several at a time: five lines are changed for that which all workers share. First the gate of the block and the counter for all of them are told. Then the jobs' entries: into the first free places of
// the list; how many there are is only told when 16 are full. Last its ready count, unless it is up already: that one with the program's own means, as the scheduler listens to them.
void List::hand_over() {
    const u32 n = waiting_n; if (!n) return; waiting_n = 0; const u8* d = P + PROBE; count(gate + 4, (int)n); count(w(d + 0x78), (int)n);
    alignas(64) u8 l[128]; const u32 list = w(d + 0x60); Job::look(list, l); u32 i = ld16(l + 0x70), group = i & ~15u, told = 0; const u32 entries = ld32(l + 0x3C);
    for (u32 x = 0; x < n;) { const u32 e = entries + i * 8; line_update(e & ~127u, [&](u8* q) { bool any = false; for (u32 o = e & 127; o < 128 && x < n; o += 8, i++) if (!ld64(q + o)) { st64(q + o, 0x00B00001ull << 32 | waiting[x++]); any = true; if ((i + 1 & ~15u) != group) told = i + 1, group = told & ~15u; } return any; }); }
    if (told) line_update(list & ~127u, [&](u8* q) { u8* m = q + (list & 127) + 0x70; if (told <= ld16(m)) return false; st16(m, (u16)told); return true; });
    const u32 spurs = ls32(t, 0x1C4); u8* ready = t.ls + 0x100 + w(d + 0x64); do { t.c.mfc = { 0x100, 0, spurs, 128, 0 }; kz::spu_mfc_command(t.c, 0xD0); if (*ready == 8) { t.res_ea = 0; break; } *ready = 8; kz::spu_mfc_command(t.c, 0xB4); } while (t.atomic_status);
}
void List::lit(const u8* r, const Program& v, const Program& f, const u8* to, float map_, u8* L) { // light and fog. q: +0 ..: the parameters that take them, 0: none
    const bool own = r[0xB7] & 2; // the camera's own things have a range of depth of their own
    if (const u32 b = !own; w(L + 0x150) != b) {
        st32(L + 0x150, b); const u32 x = w(L + 0xD0), y = w(L + 0xD4), wide = w(L + 0xD8) - x, high_ = w(L + 0xDC) - y; const float n = f32(L + 0xE0 + b * 4), m = f32(L + 0xE8 + b * 4); viewport(x, y, wide, high_, n, m); scissor(x, y, wide, high_);
    }
    const u8* q = to + (w(to + 0x14) & 0xFFFFFF); auto p = [&](u32 o) { return w(q + o); };
    if (p(8)) changes(f, p(8), L + 0x20, 1); if (p(0)) textured(p(0), L + 0xF0);
    if (p(0x1C)) { const float m = map_ * 256.f; const u32 most = (w(L + 0x134) >> 16 & 15) << 8, x = m > 0 ? m >= 4294967296.f ? NONE : (u32)_mm_cvttss_si64(_mm_set_ss(m)) : 0, y = std::min(most, x); st32(L + 0x13C, y << 7 | y << 19 | (w(L + 0x13C) & 0x8000007F)); textured(p(0x1C), L + 0x130); }
    if (p(0x20)) changes(f, p(0x20), L + 0xC0, 1);
    if (p(4)) changes(f, p(4), L, 1); if (p(12)) changes(f, p(12), L + 0x10, 1); if (p(0x10)) changes(f, p(0x10), L + 0x30, 4); if (p(0x14)) constants(v, p(0x14), L + 0x70, 1); if (p(0x18)) changes(f, p(0x18), L + 0x80, 1);
    if (p(0x30)) { fits(0x18); put(0x141EFC, h(v.parameter(p(0x30)) + 8), w(L + 0x154), 0, 0, 0); }
}
void List::lamp(const Program& v, const Program& f, const u8* q, const u8* l) { // what the programs of the forward pass ask of one of four lamps. q: the parameters that take it
    auto give = [&](u32 o, u32 from_, u32 rows) { if (const u32 p = w(q + o)) { if (p & 0x8000) changes(f, p, l + from_, rows); else constants(v, p, l + from_, rows); } };
    give(0, 0, 1); give(4, 0x10, 1); give(8, 0x20, 1); give(12, 0x40, 1); give(0x10, 0x50, 1); give(0x14, 0x60, 1); give(0x18, 0x30, 1); give(0x1C, 0x70, 4); if (const u32 p = w(q + 0x20)) textured(p, l + 0xB0);
}
void List::placed(const u8* r, const Program& v, const Program& f, const u8* to) { // its matrices
    const u8* q = to + (w(to + 0x10) & 0xFFFFFF); auto p = [&](u32 o) { return w(q + o); }; const bool own = r[0xB7] & 2; const Matrix m = matrix(r), seen = times(matrix(P + (own ? 0x1C0 : 0x140)), m);
    const bool in_view = p(4) || p(0x20), turned_ = p(0x18) || p(0x34); Matrix view, normal; if (in_view) view = times(matrix(P), m); if (turned_) normal = times(matrix(P + (own ? 0x200 : 0x180)), matrix(r + 0x40));
    if (p(0)) constant_matrix(v, p(0), seen); if (p(4)) constant_matrix(v, p(4), view); if (p(0x1C)) changes(f, p(0x1C), seen); if (p(8)) constants(v, p(8), r, 4); if (p(0x28)) changes(f, p(0x28), P + 0x240, 4); if (p(0x2C)) changes(f, p(0x2C), P + 0x280, 1); if (p(0x18)) constant_matrix(v, p(0x18), normal);
    if (!(p(0xC) | p(0x10) | p(0x30) | p(0x24) | p(0x20) | p(0x14) | p(0x34))) return; const u8* const other = P + (own ? 0x80 : 0x40); // (what is only passed on is not touched: -0 stays)
    if (p(0x20)) changes(f, p(0x20), view); if (p(0x24)) changes(f, p(0x24), r, 4); if (p(0xC)) constants(v, p(0xC), P + 0x240, 4); if (p(0x10)) constants(v, p(0x10), P + 0x280, 1);
    if (p(0x14)) constants(v, p(0x14), other, 4); if (p(0x30)) changes(f, p(0x30), other, 4); if (p(0x34)) changes(f, p(0x34), normal);
}
bool List::choose(const u8* r, u32 what, Choice& c) {
    c.ea = w(r + 0xE0); const u8* m = see(c.ea, 0x90, c.mesh); const u32 n = w(m + 0xC) >> 29; const u8* e = m + 0x14 + w(m + 0x14); u32 i = 0; for (; i < n && e[i * 0x1C + 0x1A] != what; i++) {}
    if (i == n) { static std::atomic<bool> said; if (!said.exchange(true)) kz_log("lists of commands: a mesh at %08X without a program for drawing of kind %u: left out", c.ea, what); return false; } // (the programs would take what lies before the first)
    c.program = e + i * 0x1C; c.setting = see(w(m + 0x10) + i * 0x30, 0x30, c.settings); return true;
}
void List::draw(const u8* r, const Choice& c, u8* light, const u8* lamps) {
    const u8 *e = c.program, *setting = c.setting; const u32 sizes = w(e + 12), s1 = (sizes >> 22) * 16, s2 = (sizes >> 11 & 0x7FF) * 16, s3 = (sizes & 0x7FF) * 16; Program v, f; v.is(see_large(w(e), s1, k.parts[0])); f.is(see_large(w(e + 4), s2, k.parts[1]));
    const u8 *list = w(e + 8) ? see(w(e + 8), s3, k.small[0]) : nullptr, *to = see(w(e + 0x14), e[0x1B] * 16, k.small[1]); k.now++; k.changes = 0;
    if (lamps) for (u32 i = 0; i < 4; i++) lamp(v, f, to + (w(to + 0x18 + i * 4) & 0xFFFFFF), lamps + i * 0xD0);
    lit(r, v, f, to, f32(setting + 0x10), light); set_as(setting);
    if (list) for (const u8 *q = list + 4, *stop = list + w(list), *last = list + s3; q < stop;) { // what the material gives
        const u32 a = w(q), words = a >> 16, p = a & 0xFFFF; if (!words) { textured(p, q + 4); q += 0x24; continue; }
        const u8* c = q + 4; const u32 rows = (words + 3) >> 2; alignas(16) u8 whole[0x400]; if (c + rows * 16 > last && rows <= sizeof whole / 16 && c < last) { const u32 have = (u32)(last - c); memcpy(whole, c, have); memcpy(whole + have, to, rows * 16 - have); c = whole; } // (of the last row the program takes what is not given from what lies behind it: where the parameters go)
        if (p & 0x8000) changes(f, p, c, rows); else constants(v, p, c, rows); q += 4 + words * 4;
    }
    placed(r, v, f, to); vertex_program(v); fragment_program(f, w(e + 4));
    // the card's own question whether anything of it was seen: asked, or answered from the last time
    const u32 ask = w(r + 0xEC), flags = w(r + 0xB8), at_ = asked(ask); if (ask == NONE) return figure(v, r + 0xC4);
    if (flags & 4) { if (ask != 0x807) { fits(16); put(0x40100, 0, 0x41E98, at_ | 0x2000000); } figure(v, r + 0xC4); if (ask != 0x807) { fits(16); put(0x40100, 0, 0x41E98, 0x1000000); } }
    else { if (ask != 0x807) { fits(8); put(0x417C8, 1); } figure(v, r + 0xC4); if (ask != 0x807) { fits(8); put(0x41800, at_ | 1u << 24); } }
}
// What the next objects need is asked for ahead: first the record, then what it names, then what the mesh names. Only that: what is read here is not used otherwise, and what the particles' update is just changing is left out.
void List::ahead(u32 ea, u32 kind, u32 how) const {
    const u8* r = g_mem + ea; auto want = [](u32 ea, u32 n) { if (ea) for (u32 l = ea & ~63u; l < ea + n; l += 64) _mm_prefetch((const char*)(g_mem + l), _MM_HINT_T0); }; if (!how) return want(ea, RECORD); if (kept(ea, RECORD)) return; const u32 m = kind > 2 ? w(r + 0xE0) : 0;
    if (how == 1) { want(w(r + 0xC8), 0x90); want(w(r + 0xCC), 0x90); want(w(r + 0xD0), 0x30); want(m, 0x90); return; }
    if (!m || kept(m, 0x90)) return; const u8* q = g_mem + m; const u8* e = q + 0x14 + w(q + 0x14); u32 i = 0; const u32 n = w(q + 0xC) >> 29; for (; i < n && e[i * 0x1C + 0x1A] != kind; i++) {} if (i == n) return; e += i * 0x1C; const u32 sizes = w(e + 12);
    want(w(e), std::min((sizes >> 22) * 16, 0x140u)); want(w(e + 4), std::min((sizes >> 11 & 0x7FF) * 16, 0x180u)); want(w(e + 8), (sizes & 0x7FF) * 16); want(w(e + 0x14), e[0x1B] * 16); want(w(q + 0x10) + i * 0x30, 0x30);
}
}
