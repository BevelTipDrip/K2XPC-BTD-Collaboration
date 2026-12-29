// The geometry pass's list of commands (1.29): elf08, "GeometryRenderingSPU", natively. KZ_GEOMETRY_NATIVE=1 (off unless set).
// The program goes through what is to be seen, sorts it, and writes the card's commands for each object: 1,100 draws, 2 MB, 10 million instructions a run. It brought 4.3 MB into its local store for that and sent everything out
// again from there. Here the programs are read where they lie, and the commands are written where the card reads them. What the card gets is the same to the last bit, also where the program puts
// its empty commands: it wrote in pieces of 16 KB, each filled up to 16 bytes, so the pieces are the same here.
//
// All numbers are big-endian, offsets hexadecimal.
// The task's arguments: {list, how many, parameters | flags, description of where the commands go}. The list: addresses of records. Flags not 0: nothing is drawn, the rest is done.
// A record (F0), one object: +0 its matrix, +40 a second one, +80 and +90 its box, +A0 the point that it is sorted by, +B4 bits 7 to 3 how far it is faded in (1F: all there, F: not at all), bit 0 light probes; +B7 bit 1 the camera's
//   own things (weapon, hands): other matrices, first in order; +B8 bits 1, 0 which point the probes are asked for; +C0 a bit for each kind of drawing that it takes part in (kinds 2 to 17); +C4 what is drawn: kind of figure, two
//   streams of vertices, indices, first and last, what is added to each index; +E0 its mesh; +EC the card's question whether it is to be seen (-1: none).
// A mesh (90): +C bits 31 to 29 how many programs, +10 a table with 30 for each: +0 how the card is set (set_as), +4 which colours are written, +10 a float for the light map; +14 how far from here the programs are, 1C each:
//   {vertex program, fragment program, constants, sizes, -, -> where the parameters go, -, -, kind, size of that / 10}.
// A program: +0 its name, +A how many attributes, +C how many parameters, +10 the attributes {which of the stream, which of the card}, +12 the parameters, C each: +6 how many registers, +8 the first of them, +A a list of them; +16
//   the code. The code of a vertex program: +0 how many instructions, +2 where it stands in the card, +4, +8, +C what goes in and out, +12 the instructions, +14 how many of them jump and +10 which, +16 how many constants, +18 where they go.
//   Of a fragment program: +0 size, +4, +6, +8 how it is set, +10 the instructions, +18 for each constant where it is used: how many times, then the instruction. A constant is written into the instructions.
// Constants: size, then {how many words << 16 | which parameter (8000: of the fragment program), the words} or {0 << 16 | unit + 1, a texture in 8 words}.
// Where the parameters go: +10 to a table for the matrices, +14 to one for light and fog: for each the parameter that takes it, or 0.
// The parameters (B00): matrices at +0, +40, +80, +140, +180, +1C0, +200, +240; +290 the job for the light probes (B0); +308, +AD8 counters to be taken down at the end; +340 light and fog; +4A0 how the card is set for each kind, 54
//   each; +A90 the program for depth alone; +AB0 the eye, +AC0 where it looks; +ADC, +AE0 to +AF4 the task that is started at the end (the lights).
// Where the commands go: halves.cpp. A block of 256 KB is filled from both ends: commands from the front, fragment programs and the probes' jobs from the back.
#include "halves.h"
#include "native.h"
#include "probes.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>
#include <thread>
using native::Job;

namespace {
constexpr u32 PARAMS = 0xB00, RECORD = 0xF0, MOST = 0x1400, PIECE = 0x3FFC, NONE = ~0u;
u32 w(const u8* p) { return ld32((u8*)p); }
u32 h(const u8* p) { return ld16((u8*)p); }
float f32(const u8* p) { const u32 v = w(p); float f; memcpy(&f, &v, 4); return f; }
__m128i turned(__m128i v) { return _mm_shuffle_epi8(v, _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12)); }
__m128 vec(const u8* p) { return native::Call::quad(p); }

// Tables of the program, read from its image in the local store
enum : u32 { BLEND = 0x12240 /* 18 for each: on, four factors, how they are joined */, STIPPLE = 0x124D0, SIDES = 0x12510, SIDE = 0x12520, ON = 0x12530, TEST = 0x12540, FIGURE = 0x12560 };

struct Entry { u32 key, what; }; // what: the record's address, and in the low four bits the kind of drawing - 2
struct Matrix { __m128 r[4]; };
Matrix matrix(const u8* p) { return { { vec(p), vec(p + 16), vec(p + 32), vec(p + 48) } }; }
// a row of b after the other through a, in the program's order: x, y, z, w
Matrix times(const Matrix& a, const Matrix& b) {
    const __m256 a0 = _mm256_broadcast_ps(&a.r[0]), a1 = _mm256_broadcast_ps(&a.r[1]), a2 = _mm256_broadcast_ps(&a.r[2]), a3 = _mm256_broadcast_ps(&a.r[3]); Matrix m;
    for (u32 k = 0; k < 4; k += 2) {
        const __m256 v = _mm256_set_m128(b.r[k + 1], b.r[k]);
        const __m256 o = _mm256_fmadd_ps(a3, _mm256_permute_ps(v, 0xFF), _mm256_fmadd_ps(a2, _mm256_permute_ps(v, 0xAA), _mm256_fmadd_ps(a1, _mm256_permute_ps(v, 0x55), _mm256_mul_ps(a0, _mm256_permute_ps(v, 0)))));
        _mm_store_ps((float*)&m.r[k], _mm256_castps256_ps128(o)); _mm_store_ps((float*)&m.r[k + 1], _mm256_extractf128_ps(o, 1));
    }
    return m;
}
void to_memory(u8* p, const Matrix& m) { for (u32 k = 0; k < 4; k++) native::Call::store(p + k * 16, _mm_add_ps(m.r[k], _mm_setzero_ps())); } // (no -0 on the SPU)

// Four numbers and what came before, mixed: the program knows a fragment program with its constants by the sum of this.
__m128i mixed(__m128i a, __m128i b) {
    const __m128i golden = _mm_set1_epi32((int)0x9E3779B9); __m128i c, x = _mm_xor_si128(_mm_sub_epi32(_mm_sub_epi32(a, golden), b), _mm_srli_epi32(b, 13)), y = _mm_xor_si128(_mm_sub_epi32(_mm_sub_epi32(golden, b), x), _mm_slli_epi32(x, 8));
    c = _mm_xor_si128(_mm_sub_epi32(_mm_sub_epi32(b, x), y), _mm_srli_epi32(y, 13)); x = _mm_xor_si128(_mm_sub_epi32(_mm_sub_epi32(x, y), c), _mm_srli_epi32(c, 12)); y = _mm_xor_si128(_mm_sub_epi32(_mm_sub_epi32(y, c), x), _mm_slli_epi32(x, 16));
    c = _mm_xor_si128(_mm_sub_epi32(_mm_sub_epi32(c, x), y), _mm_srli_epi32(y, 5)); x = _mm_xor_si128(_mm_sub_epi32(_mm_sub_epi32(x, y), c), _mm_srli_epi32(c, 3)); y = _mm_xor_si128(_mm_sub_epi32(_mm_sub_epi32(y, c), x), _mm_slli_epi32(x, 10));
    return _mm_xor_si128(_mm_sub_epi32(_mm_sub_epi32(c, x), y), _mm_srli_epi32(y, 15));
}

// ---- the parts of a program
struct Program { const u8 *p = nullptr, *code = nullptr; void is(const u8* at) { p = at; code = at + h(at + 0x16); } u32 name() const { return w(p); } const u8* parameter(u32 n) const { return p + h(p + 0x12) + ((n & 0x3FFF) - 1) * 12; } };

struct Work { // what is too large for the stack
    alignas(64) u8 first[PIECE + 0x80]; Entry queue[MOST], other[MOST]; alignas(64) u8 parts[2][0x8000], small[4][0x8000];
    // the constants of the fragment program at hand that are not as in its code: `of` == now. sums: of the last programs, and with which constants
    struct Constant { __m128i v; u32 of; }; alignas(64) Constant constant[0x2000]; u32 now = 0; u16 changed[0x2000]; u32 changes = 0, run = 0; struct Sum { u32 run = 0, ea, n, sum; u16 which[12]; __m128i v[12]; } sums[64];
};

struct Geometry {
    Job& j; SpuThread& t; Work& k;
    alignas(64) u8 P[PARAMS]; // the parameters: ours, as some change on the way
    // where the commands go
    u32 blocks, size, table, base, base_card, label, count_label, frame, semaphore, gate, back, end, mark, low, high, report, report_odd, vram, vram_size, map;
    u8 *from, *at, *limit; u32 ea; bool aside; // the piece being written, its address; aside: not there yet
    u32 pending = 0;                         // 1: a fragment program lies in this block that no command names yet; more: the mark that has to be reached before what the card has kept is let go
    // what the card has been told
    alignas(32) u8 texture[16][32] = {}; alignas(32) u32 fragment_name[32], fragment_sum[32], fragment_ea[32]; u32 fragment_last = 0, fragment_now = 0; // the last fragment programs, each with its constants
    u32 address[16] = {}, format[16] = {}, used = 0; struct { u32 name = 0, place = 0; } vertex[12]; u32 vertex_used = 0, vertex_now = 0;
    u32 kind = NONE, targets = 1, blend = 0, cull = 1, depth = 3, alpha = 7; u16 colours = 0xF; u8 blend_all = 0, dither = 0, reference = 0, depth_write = 1, stencil = 0;

    bool kept(u32 ea, u32 n) const { return t.before >= before::READS && before::any(ea, n); }
    // The small things are looked at once, all of each at a moment, as the program did, for the game may be changing them. While the particles of the next update are being worked out, the state before it is what the lists show
    // (before.h): what is there is taken first, then what is kept is put over it.
    const u8* see(u32 ea, u32 n, u8* to) const { memcpy(to, g_mem + ea, n); if (kept(ea, n)) before::show_kept(to, ea, n); return to; }
    // Programs: nobody writes into them, so they are read where they lie (unless a line of them is kept all the same)
    const u8* see_large(u32 ea, u32 n, u8* to) const { return kept(ea, n) ? see(ea, n, to) : g_mem + ea; }
    void add_kept(u32 ea, const u8* now, const u8* was, u32 n) { if (t.before >= before::READS && ea - before::LOW < before::END - before::LOW && before::active.load(std::memory_order_relaxed)) before::add_kept(ea, now, was, n); }
    void wrote(u32 ea, u32 n) { j.wrote(ea, n); add_kept(ea, g_mem + ea, nullptr, n); }
    template <class F> u32 change(u32 ea, F f) { // a word that others change, too; what it was
        u8 was[4], now[4]; line_update(ea & ~127u, [&](u8* l) { u8* p = l + (ea & 127); memcpy(was, p, 4); st32(now, f(ld32(p))); memcpy(p, now, 4); return true; }); add_kept(ea, now, was, 4); return ld32(was);
    }
    u32 count(u32 ea, int by) { return change(ea, [by](u32 v) { return v + by; }); }

    // ---- where the commands go
    u32 offset(u32 a, bool& local) const { local = a - vram < vram_size; if (local) return a - vram; if (a - base < blocks * size) return base_card + (a - base); return (u32)h(g_mem + map + (a >> 20) * 2) << 20 | (a & 0xFFFFF); }
    u32 offset(u32 a) const { bool l; return offset(a, l); }
    void put(u32 v) { st32(at, v); at += 4; }
    template <class... V> void put(u32 a, u32 b, V... v) { put(a); put(b, v...); }
    void number(float v) { u32 b; memcpy(&b, &v, 4); put(b == 0x80000000 ? 0 : b); }
    void put16(const u8* p) { _mm_storeu_si128((__m128i*)at, _mm_loadu_si128((const __m128i*)p)); at += 16; }
    void fits(u32 bytes) { if (at + bytes > limit) [[unlikely]] next(false); }
    void piece() { // the next one. The first of a block shares a line with the block's gate, whose count others change: it goes there in one go
        aside = !((ea ^ gate) & ~127u); from = at = aside ? k.first + (ea & 15) : g_mem + ea; limit = from + PIECE;
    }
    void send() { while ((at - from) & 15) put(0); if (const u32 n = (u32)(at - from)) { if (aside) memcpy(g_mem + ea, from, n); wrote(ea, n); ea += n; } piece(); }
    void next(bool other_block) { if (other_block || ea + ((u32)(at - from) + 15 & ~15u) + 0x4000 > end) block(); else send(); }
    void open(u32 g) { if (count(g + 4, -1) != 1) return; alignas(64) u8 l[128]; Job::look(g + 8, l); const u32 v = ld32(l + (g + 8 & 127)); change(g, [v](u32) { return v; }); } // the last one that writes behind a gate opens it
    u32 claim(u32 m) { // a free block, as the program finds it; there may be none for a while
        line_update(count_label & ~127u, [&](u8* l) { const u32 v = ld32(l + (count_label & 127)); if (!v) return false; st32(l + (count_label & 127), v - 1); return true; });
        for (u32 round = 0;; round++) {
            alignas(64) u8 l[128]; Job::look(label, l); const u32 card = ld32(l + (label & 127)), f = card >> 28;
            for (u32 i = 0; i < blocks; i++) {
                if (!(i & 31)) { Job::look(table + i * 4, l); if ((table & 127) != 0) for (u32 q = 0; q < 32 && i + q < blocks; q++) memcpy(l + q * 4, g_mem + table + (i + q) * 4, 4); }
                const u32 e = ld32(l + (i & 31) * 4), g = e >> 28, lately = f + (g > f ? 16 : 0); if (!(g == lately ? e <= card : g + 10 >= lately)) continue;
                const u32 a = table + i * 4; if (line_update(a & ~127u, [&](u8* q) { if (ld32(q + (a & 127)) != e) return false; st32(q + (a & 127), (frame & 0xF0000000) | m); return true; })) return base + i * size;
            }
            for (int i = 0; i < 64; i++) _mm_pause(); if (round > 100) std::this_thread::yield();
        }
    }
    void block() { // on to another block: the last command jumps there. (What waits belongs to this one's gate.) It begins with a gate, {a jump to itself, how many still write, the jump that replaces it, 0}, and then the gate before it opens
        hand_over(); const u32 done = mark; mark = low > mark + 1 ? low : std::min(mark + 1, high); const u32 b = claim(mark), before = gate; limit += 4;
        put(0x20000000 | offset(b)); gate = b; send(); ea = b; end = b + size; piece(); // (this one's commands may still lie aside: gate is the new one from here on, so that the next piece does)
        if (high > done) { if (!pending) forget(done); else pending = std::max(pending, done); }
        gate = ea + (u32)(at - from); put(0x20000000 | offset(gate)); put(1u, 0x20000000 | offset(gate + 12)); send(); if (before) open(before);
    }
    void no_fragments() { memset(fragment_name, 0xFF, sizeof fragment_name); memset(fragment_sum, 0xFF, sizeof fragment_sum); memset(fragment_ea, 0, sizeof fragment_ea); fragment_now = 0; }
    void forget(u32 m) { // the card is through with the block of this mark: its label says so from here on, and nothing that it had kept counts any more
        memset(texture, 0, sizeof texture); no_fragments(); memset(address, 0, sizeof address);
        fits(8); put(0x41800, asked(0x401) | 1u << 24); fits(8); put(0x41D6C, semaphore << 4); fits(8); put(0x41D74, m | (frame & 0xF0000000));
        fits(8); put(0x41FD8, 1); fits(8); put(0x41FD8, 2); fits(8); put(0x41714, 0); fits(8); put(0x41710, 0);
    }
    u32 asked(u32 n) const { return ((report_odd * 0x403 + n) << 4) + report; } // where the card puts the answer to its n-th question: by turns of two frames
    u32 room(u32 n, u32 align) { // at the end of the block. (Not in one that has no place for a piece of commands any more)
        const u32 m = ~(align - 1); u32 a = (end - n) & m; if (ea + 0x4000 > a) { next(true); a = (end - n) & m; } end = a; pending = std::max((int)pending, 1); return a;
    }

    // ---- constants
    void constants(const Program& f, u32 which, const u8* v, u32 n) { // of a vertex program
        u32 reg = h(f.parameter(which) + 8); fits((n & ~7u) + n * 16 + 8); for (; n >= 8; n -= 8, reg += 8, v += 128) { put(0x841EFC, reg); memcpy(at, v, 128); at += 128; }
        if (n) { put((n * 16 + 4) << 16 | 0x1EFC, reg); for (u32 i = 0; i < n; i++) put16(v + i * 16); }
    }
    void constant_matrix(const Program& v, u32 n, const Matrix& m) { fits(0x48); put(0x441EFC, h(v.parameter(n) + 8)); to_memory(at, m); at += 64; }
    // of the fragment program: put down, and written into its code if that is needed
    void changes(const Program& f, u32 n, const u8* v, u32 rows) {
        const u8* list = f.p + h(f.parameter(n) + 10);
        for (u32 i = 0; i < rows; i++, v += 16) { const u32 c = h(list + i * 2); if (c == 0xFFFF || !h(f.code + w(f.code + 0x18 + c * 4))) continue; auto& q = k.constant[c & 0x1FFF]; q.v = _mm_loadu_si128((const __m128i*)v); if (q.of != k.now) { q.of = k.now; k.changed[k.changes++] = (u16)c; } }
    }
    void changes(const Program& f, u32 n, const Matrix& m) { alignas(16) u8 b[64]; to_memory(b, m); changes(f, n, b, 4); }

    // ---- how the card is set
    u32 own(u32 at_) const { return ls32(t, at_); }
    void set8(u32 reg, u32 v) { fits(8); put(0x40000 | reg, v & 255); }
    void blended(u32 b) { auto q = [&](u32 i) { return own(BLEND + b * 24 + i * 4); }; fits(16); put(0x40310, q(0) & 1, 0x4036C, q(0) & 14); fits(12); put(0x80314, q(3) << 16 | q(1), q(4) << 16 | q(2)); fits(8); put(0x40320, q(5) << 16 | q(5)); }
    void coloured(u32 c) { fits(16); put(0x40324, (c & 1) << 24 | (c & 2) << 15 | (c & 4) << 6 | (c & 8) >> 3, 0x40370, c & 0xFFF0); }
    void culled(u32 c) { set8(0x183C, t.ls[SIDES + c]); fits(8); put(0x41830, 0x404); fits(8); put(0x41834, own(SIDE + c * 4)); }
    void tested(u32 d) { set8(0xA74, t.ls[ON + d]); fits(8); put(0x40A6C, own(TEST + d * 4)); }
    void alphas(u32 a, u32 r) { set8(0x304, t.ls[ON + a]); fits(12); put(0x80308, own(TEST + a * 4), r); }
    void coverage(u32 a, u32 b) { fits(8); put(0x41D78, a | b << 4); }
    void target(u32 v) { fits(8); put(0x40220, v > 1 ? v | 0x10 : v); }
    void textured(u32 n, const u8* q) { // unit n - 1
        const u32 u = (n & 0x3FFF) - 1; const __m256i v = _mm256_loadu_si256((const __m256i*)q); if (u < 16) { if (_mm256_movemask_epi8(_mm256_cmpeq_epi32(v, _mm256_load_si256((const __m256i*)texture[u]))) == -1) return; _mm256_store_si256((__m256i*)texture[u], v); }
        fits(0x28); put((u * 32 + 0x1A00) | 0x1C0000); _mm256_storeu_si256((__m256i*)at, v); at += 28; put((u * 4 + 0x1840) | 0x40000); memcpy(at, q + 28, 4); at += 4;
    }
    void begin(); void of_kind(u32 n); void as_alone(); void hand_over(); void ahead(u32 what, u32 how);
    const u32 at_once = line_others ? 1 : 8; u32 waiting[8], waiting_n = 0; // jobs for the light probes. (A tape is played look by look)
    probes::Here here; bool here_used = false; // or their work done here (KZ_PROBES_NATIVE=2)
    void set_as(const u8* s);

    // ---- one object
    void vertex_program(const Program& v); void fragment_program(const Program& f, u32 ea_); void fragment_used(const Program& f, u32 ea); void stream(const Program& v, u32 ea); void figure(const Program& v, const u8* r); void probes(const u8* r);
    void lit(const u8* r, const Program& v, const Program& f, const u8* to, float map_); void placed(const u8* r, const Program& v, const Program& f, const u8* to);
    void draw(const u8* r, u32 what), depth_only(const u8* r), object(u32 what);
    u32 sort(u32 list, u32 n); void finish(u32 sp); void run(u32 list, u32 n, bool none);
    alignas(16) u8 after[0x30]; // for the task that comes after
    Geometry(Job& j, Work& k, u32 params, u32 desc) : j(j), t(j.t), k(k) {
        u8 d[0x90]; see(desc, sizeof d, d); see(params, PARAMS, P); blocks = w(d); size = w(d + 4); table = w(d + 8); base = w(d + 0xC); base_card = w(d + 0x10); semaphore = w(d + 0x14); label = w(d + 0x18); frame = w(d + 0x1C); count_label = w(d + 0x24); gate = w(d + 0x30); back = w(d + 0x34);
        report_odd = w(d + 0x3C) & 1; ea = w(d + 0x44); end = w(d + 0x48); mark = w(d + 0x4C); low = w(d + 0x50); high = w(d + 0x54); report = w(d + 0x60); vram = w(d + 0x78); vram_size = w(d + 0x7C); map = w(d + 0x80); no_fragments(); piece();
    }
};

void Geometry::begin() { // what the program tells the card before anything else
    for (u32 i = 0; i < 16; i++) { fits(8); put((i * 4 + 0x1740) | 0x40000, 2); }
    coverage(1, 0); set8(0xA68, 0); alphas(7, 0); tested(3); fits(8); put(0x40A70, 1); culled(1); target(1); coloured(0xF); blended(0); set8(0x328, 0); set8(0x348, 0);
    fits(32); put(0xC0330, 0x200, 0, 0xFF, 0xC0350, 0x200, 0, 0xFF); fits(32); put(0xC033C, 0x1E00, 0x1E00, 0x1E00, 0xC035C, 0x1E00, 0x1E00, 0x1E00);
    set8(0xA68, 1); fits(12); put(0x80A78); number(-16); number(-512); set8(0xA68, 0); set8(0x300, 0); fits(12); put(0x80384, 0); number(1); set8(0x380, 0);
}
void Geometry::of_kind(u32 n) { // from one kind of drawing to the next: the card's targets, and how many of them take colour
    const u8* q = P + 0x4A0 + n * 0x54; auto v = [&](u32 o) { return w(q + o); }; fits(0x78);
    put(0x200200, v(4), v(8), v(0xC), v(0x10), v(0x20), v(0x40), v(0x24), v(0x14), 0x4022C, v(0x44), 0x100280, v(0x18), v(0x1C), v(0x28), v(0x2C), 0x402B8, v(0x4C), 0x41D88, v(0x50), 0x41D7C, v(0xC) >> 12 & 15 ? 0xFFFF0001 : 0xFFFF0000,
        0x80194, v(0x30), v(0x48), 0x4018C, v(0x34), 0x801B4, v(0x38), v(0x3C));
    if (const u32 m = (1u << _mm_popcnt_u32((n - 2) & 255)) - 1; m != targets) { targets = m; target(m); } blended(blend); kind = n;
}
void Geometry::as_alone() { // for depth alone
    if (stencil) { stencil = 0; set8(0x328, 0); set8(0x348, 0); } if (colours) { colours = 0; coloured(0); } if (cull != 1) { cull = 1; culled(1); } if (blend) { blend = 0; blended(0); } if (!depth_write) { depth_write = 1; fits(8); put(0x40A70, 1); }
    if (depth != 3) { depth = 3; tested(3); } if (reference || alpha != 7) { alpha = 7; reference = 0; alphas(7, 0); } if (dither) { dither = 0; set8(0xA68, 0); } if (blend_all) { blend_all = 0; coverage(1, 0); }
}
void Geometry::set_as(const u8* s) { // bits of its first word: 31 stencil, 30, 29 which sides are left out, 28 to 24 blending, 23 depth is written, 22 to 19 its test, 18 to 15 that of alpha, 14 to 7 against what; 6, 5
    const u32 v = w(s); const u16 c = (u16)h(s + 4); if (const u8 b = v >> 31; stencil != b) { stencil = b; set8(0x328, b); set8(0x348, b); } if (colours != c) { colours = c; coloured(c); }
    if (const u32 b = v >> 29 & 3; cull != b) { cull = b; culled(b); } if (const u32 b = v >> 24 & 31; blend != b) { blend = b; blended(b); } if (const u8 b = v >> 23 & 1; depth_write != b) { depth_write = b; fits(8); put(0x40A70, b); }
    if (const u32 b = v >> 19 & 15; depth != b) { depth = b; tested(b); } if (const u32 a = v >> 15 & 15, r = v >> 7 & 255; alpha != a || reference != r) { alpha = a; reference = (u8)r; alphas(a, r); }
    if (const u8 b = v >> 6 & 1; dither != b) { dither = b; set8(0xA68, b); } if (const u8 b = v >> 5 & 1; blend_all != b) { blend_all = b; coverage(!b, b); }
}

// The card has room for 512 instructions of vertex programs: twelve programs at most, one after the other; when there is no room for the next, it starts again from the front.
void Geometry::vertex_program(const Program& v) {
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
void Geometry::fragment_used(const Program& f, u32 a) {
    bool local; const u32 o = offset(a, local), x = h(f.code + 6), y = h(f.code + 4) << 4; fits(0x3C); put(0x408E4, o | (local ? 1 : 2), 0x41D60, w(f.code + 8), 0x280B40); for (u32 i = 0; i < 10; i++) put((x >> i & 1) | (y >> i & 0x10));
}
void Geometry::fragment_program(const Program& f, u32 ea_) { // with its constants. The same one with the same constants as one of the last 32: that is used again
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
void Geometry::stream(const Program& v, u32 from_) { // a stream: +10 for each element, four bytes: where in a vertex, type, how many, which of the buffers << 4; the buffers: +58 how far from one vertex to the next, +64 where; 14 each
    if (!from_) return; alignas(32) u8 b[0x90]; const u8* s = see(from_, 0x90, b); const u8* q = v.p + h(v.p + 0x10);
    for (u32 i = 0, n = h(v.p + 0xA); i < n; i++, q += 8) {
        const u8* e = s + 0x10 + w(q) * 4; if (!w(e)) continue; const u32 a = w(q + 4) & 15; const u8* buffer = s + (e[3] >> 4) * 20; const u32 how = e[2] << 4 | buffer[0x58] << 8 | e[1], where = w(buffer + 0x64);
        if (format[a] != how) { format[a] = how; fits(8); put((a * 4 + 0x1740) | 0x40000, how); }
        if (address[a] != where) { address[a] = where; bool local; const u32 o = offset(where, local); fits(8); put((a * 4 + 0x1680) | 0x40000, (local ? 0 : 0x80000000) | (o + e[0])); } used |= 1u << a;
    }
}
void Geometry::figure(const Program& v, const u8* r) { // r: from +C4 of the record
    const u32 had = used; used = 0; stream(v, w(r + 4)); stream(v, w(r + 8));
    for (u32 gone = had & ~used & 0xFFFF; gone; gone &= gone - 1) { const u32 a = _tzcnt_u32(gone); fits(8); put((a * 4 + 0x1740) | 0x40000, 2); address[a] = 0; format[a] = 0; }
    const u32 what = own(FIGURE + (w(r) & 7) * 4), indices = w(r + 12), first = w(r + 16), n = w(r + 20) - first, plus = w(r + 24), parts = (n + 255) >> 8;
    auto pieces = [&] { u32 i = first | 0xFF000000, m = n; for (; m >= 256; m -= 256, i += 256) put(i); if (m) put((m - 1) << 24 | (i & 0xFFFFFF)); put(0x41808, 0); };
    if (!indices) { if (!n) return; fits((parts + 9) * 4); put(0x400C1714, 0, 0, 0, 0x41808, what, parts << 18 | 0x40001814); pieces(); return; }
    alignas(16) u8 b[0x30]; const u8* s = see(indices, 0x30, b); bool local; const u32 o = offset(w(s + 0x1C), local), kind_ = w(s + 0xC) == 3 ? 0 : 0x10; if (plus) { fits(8); put(0x4173C, plus); }
    if (n) { fits((parts + 8) * 4); put(0x8181C, o, (local ? 0u : 1u) | kind_, 0x41808, what, parts << 18 | 0x40001824); pieces(); } if (plus) { fits(8); put(0x4173C, 0); }
}
// The light on the object: a job for wws05, which makes a picture of it where the job's description lies now. The gate of this block opens after it. With KZ_PROBES_NATIVE=2 the picture is made at once: that gate does not open before this
// run is through with the block. The counter of all such jobs stays up by one from the first picture to the end of the run, as the engine does not touch what they read while it is.
void Geometry::probes(const u8* r) {
    const __m128 one = _mm_castsi128_ps(_mm_setr_epi32(0, 0, 0, 0x3F800000)); auto w1 = [&](const u8* p) { return _mm_blend_ps(vec(p), one, 8); }; const u32 how = w(r + 0xB8) & 3;
    alignas(16) u8 where[16]; memcpy(where, r + 0x30, 16); if (how == 1 || how == 2) { const __m128 p = how == 1 ? vec(r + 0xA0) : _mm_mul_ps(_mm_add_ps(w1(r + 0x80), w1(r + 0x90)), _mm_set1_ps(0.5f)); native::Call::store(where, _mm_add_ps(_mm_add_ps(_mm_fmadd_ps(vec(r + 0x20), _mm_permute_ps(p, 0xAA), _mm_fmadd_ps(vec(r + 0x10), _mm_permute_ps(p, 0x55), _mm_mul_ps(vec(r), _mm_permute_ps(p, 0)))), vec(r + 0x30)), _mm_setzero_ps())); }
    const u32 a = room(0x100, 0x80); u8* q = g_mem + a; const u8* d = P + 0x290; alignas(32) u8 job[0xB0]; memcpy(job, d, 0xB0); memcpy(job + 0x80, where, 16); st32(job + 0x90, a); st32(job + 0xA0, gate); st32(job + 0xA4, 0); st32(P + 0x430, base_card + (a - base));
    if (probes::how == 2) { if (!here_used) { here_used = true; count(w(d + 0x78), 1); } if (here.light(job)) return wrote(a, 0x100); }
    memcpy(q, job, 0xB0);
    j.unread(a + 0x7C, 4); j.unread(a + 0x94, 12); j.unread(a + 0xA8, 8); // (the program leaves there what lay on its stack; wws05 does not look at it)
    wrote(a, 0xB0);
    waiting[waiting_n++] = a; if (waiting_n == at_once) hand_over();
}
// Their jobs go to the job manager several at a time: five lines are changed for that which all workers share. First the gate of the block and the counter for all of them are told. Then the jobs' entries: into the first free places of
// the list; how many there are is only told when 16 are full. Last its ready count, unless it is up already: that one with the program's own means, as the scheduler listens to them.
void Geometry::hand_over() {
    const u32 n = waiting_n; if (!n) return; waiting_n = 0; const u8* d = P + 0x290; count(gate + 4, (int)n); count(w(d + 0x78), (int)n);
    alignas(64) u8 l[128]; const u32 list = w(d + 0x60); Job::look(list, l); u32 i = ld16(l + 0x70), group = i & ~15u, told = 0; const u32 entries = ld32(l + 0x3C);
    for (u32 x = 0; x < n;) { const u32 e = entries + i * 8; line_update(e & ~127u, [&](u8* q) { bool any = false; for (u32 o = e & 127; o < 128 && x < n; o += 8, i++) if (!ld64(q + o)) { st64(q + o, 0x00B00001ull << 32 | waiting[x++]); any = true; if ((i + 1 & ~15u) != group) told = i + 1, group = told & ~15u; } return any; }); }
    if (told) line_update(list & ~127u, [&](u8* q) { u8* m = q + (list & 127) + 0x70; if (told <= ld16(m)) return false; st16(m, (u16)told); return true; });
    const u32 spurs = ls32(t, 0x1C4); u8* ready = t.ls + 0x100 + w(d + 0x64); do { t.c.mfc = { 0x100, 0, spurs, 128, 0 }; kz::spu_mfc_command(t.c, 0xD0); if (*ready == 8) { t.res_ea = 0; break; } *ready = 8; kz::spu_mfc_command(t.c, 0xB4); } while (t.atomic_status);
}
void Geometry::lit(const u8* r, const Program& v, const Program& f, const u8* to, float map_) { // light and fog. q: +0 ..: the parameters that take them, 0: none
    u8* const L = P + 0x340; const bool own = r[0xB7] & 2; // the camera's own things have a range of depth of their own
    if (const u32 b = !own; w(L + 0x150) != b) {
        st32(L + 0x150, b); const u32 x = w(L + 0xD0), y = w(L + 0xD4), wide = w(L + 0xD8) - x, high_ = w(L + 0xDC) - y; const float n = f32(L + 0xE0 + b * 4), m = f32(L + 0xE8 + b * 4), hw = (float)wide * 0.5f, hh = (float)high_ * 0.5f;
        fits(0x3C); put(0x80A00, wide << 16 | x, high_ << 16 | y, 0x80394); number(n); number(m); put(0x200A20); number(hw + (float)x); number(hh + (float)y); number((n + m) * 0.5f); put(0); number(hw); { u32 bits; memcpy(&bits, &hh, 4); put(bits ^ 0x80000000); } number((m - n) * 0.5f); put(0);
        fits(12); put(0x808C0, wide << 16 | x, high_ << 16 | y);
    }
    const u8* q = to + (w(to + 0x14) & 0xFFFFFF); auto p = [&](u32 o) { return w(q + o); };
    if (p(8)) changes(f, p(8), L + 0x20, 1); if (p(0)) textured(p(0), L + 0xF0);
    if (p(0x1C)) { const float m = map_ * 256.f; const u32 most = (w(L + 0x134) >> 16 & 15) << 8, x = m > 0 ? m >= 4294967296.f ? NONE : (u32)_mm_cvttss_si64(_mm_set_ss(m)) : 0, y = std::min(most, x); st32(L + 0x13C, y << 7 | y << 19 | (w(L + 0x13C) & 0x8000007F)); textured(p(0x1C), L + 0x130); }
    if (p(0x20)) changes(f, p(0x20), L + 0xC0, 1);
    if (p(4)) changes(f, p(4), L, 1); if (p(12)) changes(f, p(12), L + 0x10, 1); if (p(0x10)) changes(f, p(0x10), L + 0x30, 4); if (p(0x14)) constants(v, p(0x14), L + 0x70, 1); if (p(0x18)) changes(f, p(0x18), L + 0x80, 1);
    if (p(0x30)) { fits(0x18); put(0x141EFC, h(v.parameter(p(0x30)) + 8), w(L + 0x154), 0, 0, 0); }
}
void Geometry::placed(const u8* r, const Program& v, const Program& f, const u8* to) { // its matrices
    const u8* q = to + (w(to + 0x10) & 0xFFFFFF); auto p = [&](u32 o) { return w(q + o); }; const bool own = r[0xB7] & 2; const Matrix m = matrix(r), seen = times(matrix(P + (own ? 0x1C0 : 0x140)), m);
    const bool in_view = p(4) || p(0x20), turned_ = p(0x18) || p(0x34); Matrix view, normal; if (in_view) view = times(matrix(P), m); if (turned_) normal = times(matrix(P + (own ? 0x200 : 0x180)), matrix(r + 0x40));
    if (p(0)) constant_matrix(v, p(0), seen); if (p(4)) constant_matrix(v, p(4), view); if (p(0x1C)) changes(f, p(0x1C), seen); if (p(8)) constants(v, p(8), r, 4); if (p(0x28)) changes(f, p(0x28), P + 0x240, 4); if (p(0x2C)) changes(f, p(0x2C), P + 0x280, 1); if (p(0x18)) constant_matrix(v, p(0x18), normal);
    if (!(p(0xC) | p(0x10) | p(0x30) | p(0x24) | p(0x20) | p(0x14) | p(0x34))) return; const u8* const other = P + (own ? 0x80 : 0x40); // (what is only passed on is not touched: -0 stays)
    if (p(0x20)) changes(f, p(0x20), view); if (p(0x24)) changes(f, p(0x24), r, 4); if (p(0xC)) constants(v, p(0xC), P + 0x240, 4); if (p(0x10)) constants(v, p(0x10), P + 0x280, 1);
    if (p(0x14)) constants(v, p(0x14), other, 4); if (p(0x30)) changes(f, p(0x30), other, 4); if (p(0x34)) changes(f, p(0x34), normal);
}
void Geometry::draw(const u8* r, u32 what) {
    alignas(16) u8 b[0x90], settings[0x30]; const u8* m = see(w(r + 0xE0), 0x90, b); const u32 n = w(m + 0xC) >> 29; const u8* e = m + 0x14 + w(m + 0x14); u32 i = 0; for (; i < n && e[i * 0x1C + 0x1A] != what; i++) {}
    if (i == n) { static std::atomic<bool> said; if (!said.exchange(true)) kz_log("KZ_GEOMETRY_NATIVE: a mesh at %08X without a program for drawing of kind %u: left out", w(r + 0xE0), what); return; } e += i * 0x1C; // (the program would take what lies before the first)
    const u32 sizes = w(e + 12), s1 = (sizes >> 22) * 16, s2 = (sizes >> 11 & 0x7FF) * 16, s3 = (sizes & 0x7FF) * 16; Program v, f; v.is(see_large(w(e), s1, k.parts[0])); f.is(see_large(w(e + 4), s2, k.parts[1]));
    const u8 *list = w(e + 8) ? see(w(e + 8), s3, k.small[0]) : nullptr, *to = see(w(e + 0x14), e[0x1B] * 16, k.small[1]), *setting = see(w(m + 0x10) + i * 0x30, 0x30, settings);
    k.now++; k.changes = 0; lit(r, v, f, to, f32(setting + 0x10)); set_as(setting);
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
void Geometry::depth_only(const u8* r) { // one program for all
    const u8* e = P + 0xA90; const u32 sizes = w(e + 12); Program v, f; v.is(see_large(w(e), (sizes >> 22) * 16, k.parts[0])); f.is(see_large(w(e + 4), (sizes >> 11 & 0x7FF) * 16, k.parts[1])); as_alone();
    constant_matrix(v, w(e + 0x14), times(matrix(P + (r[0xB7] & 2 ? 0x1C0 : 0x140)), matrix(r))); vertex_program(v); if (f.name() != fragment_now) { fragment_now = f.name(); fragment_used(f, f.name()); } figure(v, r + 0xC4);
}
void Geometry::object(u32 what) {
    alignas(32) u8 b[RECORD]; const u8* r = see(what & ~15u, RECORD, b); const u32 n = (what & 15) + 2; if (!(w(r + 0xC0) >> n & 1)) return; memcpy(P + 0x430, P + 0x450, 4); if (r[0xB4] & 1) probes(r); if (n != kind) of_kind(n);
    if (const u32 fade = r[0xB4] >> 3; fade != 15) {
        const bool part = (fade & 15) < 15; if (part) { set8(0x147C, 1); fits(0x84); put(0x801480); for (u32 i = 0; i < 32; i++) put((fade & 16 ? 0 : NONE) ^ t.ls[STIPPLE + (fade & 15) * 4 + (i & 3)] * 0x01010101u); }
        if (kind == 2) depth_only(r); else draw(r, n); if (part) set8(0x147C, 0);
    }
    if (pending > 1) forget(pending); pending = 0;
}

// What the next objects need is asked for ahead: first the record, then what it names, then what the mesh names. Only that: what is read here is not used otherwise, and what the particles' update is just changing is left out.
void Geometry::ahead(u32 what, u32 how) {
    const u8* r = g_mem + (what & ~15u); auto want = [](u32 ea, u32 n) { if (ea) for (u32 l = ea & ~63u; l < ea + n; l += 64) _mm_prefetch((const char*)(g_mem + l), _MM_HINT_T0); }; if (!how) return want(what & ~15u, RECORD); if (kept(what & ~15u, RECORD)) return; const u32 kind_ = (what & 15) + 2, m = kind_ > 2 ? w(r + 0xE0) : 0;
    if (how == 1) { want(w(r + 0xC8), 0x90); want(w(r + 0xCC), 0x90); want(w(r + 0xD0), 0x30); want(m, 0x90); return; }
    if (!m || kept(m, 0x90)) return; const u8* q = g_mem + m; const u8* e = q + 0x14 + w(q + 0x14); u32 i = 0; const u32 n = w(q + 0xC) >> 29; for (; i < n && e[i * 0x1C + 0x1A] != kind_; i++) {} if (i == n) return; e += i * 0x1C; const u32 sizes = w(e + 12);
    want(w(e), std::min((sizes >> 22) * 16, 0x140u)); want(w(e + 4), std::min((sizes >> 11 & 0x7FF) * 16, 0x180u)); want(w(e + 8), (sizes & 0x7FF) * 16); want(w(e + 0x14), e[0x1B] * 16); want(w(q + 0x10) + i * 0x30, 0x30);
}

u32 Geometry::sort(u32 list, u32 n) { // from the front to the back within each kind, the camera's own things first. The key is a float: kind * 8192 + 4096 + how far, those behind the eye after all others
    const __m128 eye = vec(P + 0xAB0), looks = vec(P + 0xAC0), one = _mm_set1_ps(1), half = _mm_set1_ps(0.5f), far_ = _mm_set1_ps(4096), none = _mm_setzero_ps(), least = _mm_castsi128_ps(_mm_set1_epi32(0x00800000)); u32 m = 0; u32 count_[4][256] = {};
    for (u32 i = 0; i < n; i++) {
        const u32 a = w(g_mem + list + i * 4); if (!a) break; if (i + 8 < n) { const u32 p = w(g_mem + list + (i + 8) * 4); _mm_prefetch((const char*)(g_mem + p), _MM_HINT_T0); _mm_prefetch((const char*)(g_mem + p + 0xA0), _MM_HINT_T0); _mm_prefetch((const char*)(g_mem + p + 0xC0), _MM_HINT_T0); }
        alignas(32) u8 r[RECORD]; see(a, 0x40, r); see(a + 0xA0, 0x30, r + 0xA0); const u32 kinds = w(r + 0xC0) & 0x3FFFC; if (!kinds) continue; __m128 d = none;
        if (!(r[0xB7] & 2)) {
            const __m128 p = vec(r + 0xA0), v = _mm_sub_ps(_mm_add_ps(_mm_fmadd_ps(vec(r + 0x20), _mm_permute_ps(p, 0xAA), _mm_fmadd_ps(vec(r + 0x10), _mm_permute_ps(p, 0x55), _mm_mul_ps(vec(r), _mm_permute_ps(p, 0)))), vec(r + 0x30)), eye);
            auto sum = [](__m128 q) { return _mm_add_ss(_mm_add_ss(q, _mm_movehdup_ps(q)), _mm_movehl_ps(q, q)); }; const __m128 ahead = sum(_mm_mul_ps(v, looks)), q = sum(_mm_mul_ps(v, v)), some = _mm_cmp_ss(q, least, _CMP_GT_OQ);
            const __m128 s = _mm_div_ss(one, _mm_sqrt_ss(_mm_blendv_ps(one, q, some))); d = _mm_and_ps(some, _mm_mul_ss(_mm_fmadd_ss(_mm_fnmadd_ss(q, _mm_mul_ss(s, s), one), _mm_mul_ss(s, half), s), q)); // the root, with the program's one step
            d = _mm_max_ss(_mm_min_ss(d, far_), none); if (_mm_comigt_ss(none, ahead)) d = _mm_sub_ss(far_, d); d = _mm_add_ss(d, far_);
        }
        for (u32 q = kinds; q; q &= q - 1) { const u32 c = _tzcnt_u32(q) - 2; if (m == MOST) break; const u32 key = (u32)_mm_cvtsi128_si32(_mm_castps_si128(_mm_fmadd_ss(_mm_cvtsi32_ss(none, c ? (int)(16 - c) : 0), _mm_set_ss(8192), d))) ^ 0x80000000; k.queue[m++] = { key, a | c }; for (u32 x = 0; x < 4; x++) count_[x][key >> x * 8 & 255]++; }
    }
    Entry *a = k.queue, *b = k.other; for (u32 x = 0; x < 4; x++) { u32 at_ = 0; for (u32& c : count_[x]) { const u32 v = c; c = at_; at_ += v; } for (u32 i = 0; i < m; i++) b[count_[x][a[i].key >> x * 8 & 255]++] = a[i]; std::swap(a, b); } return m;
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
        n = sort(list, n); u32 i = 0, stop = n; if (t.half && t.half != SHADOW_LATER) { const u32 part = (u32)t.half >> 8, parts = (u32)t.half & 255; i = n * (part - 1) / parts; stop = n * part / parts; } // halves.h: as spu_entered cuts it
        for (; i < stop; i++) { if (i + 9 < stop) ahead(k.queue[i + 9].what, 0); if (i + 6 < stop) ahead(k.queue[i + 6].what, 1); if (i + 3 < stop) ahead(k.queue[i + 3].what, 2); object(k.queue[i].what); }
    }
    hand_over(); if (here_used) count(w(P + 0x290 + 0x78), -1); if (back) { limit += 4; put(0x20000000 | offset(back)); } send(); if (gate) open(gate);
}

bool geometry(Job& j) {
    SpuThread& t = j.t; if (t.touch || t.dma) { static std::atomic<bool> said; if (!said.exchange(true)) kz_log("KZ_GEOMETRY_NATIVE: left to the program where its transfers are recorded"); return false; }
    alignas(16) u32 a[4]; _mm_store_si128((__m128i*)a, _mm_shuffle_epi32(t.c.r[3], 0x1B)); const u32 params = a[2] & ~15u, desc = a[3]; static thread_local std::unique_ptr<Work> work; if (!work) work = std::make_unique<Work>(); const u32 sp = j.word(1) & kz::kSpuLsMask;
    const u32 was = _mm_getcsr(); _mm_setcsr(kz::kSpuMxcsr); work->run++; Geometry g(j, *work, params, desc); g.run(a[0], a[1], a[2] & 15); g.finish(sp); st32(t.ls + 0x2FD0, 0); _mm_setcsr(was); return true; // 2FD0: how it ended
}
const native::AddJob mine({ "elf08", 0xA8, "KZ_GEOMETRY_NATIVE", "the geometry pass's list", geometry });
}
