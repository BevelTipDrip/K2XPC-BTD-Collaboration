// The mixer of the game's sound (wws27, "Snd.Amadeus"), a whole job done natively (native.h): KZ_MIX_NATIVE=1. One run for every 256 samples (5.3 ms) of music, or two when it is late. The mixer is entered at ten other places, too: those
// are its own functions, which the modules below call, and they stay as they are.
//
// What it is: a small machine that carries out a list of commands made by the main thread: get a block, make room for a bus, run a module on it, add a bus to the one below with a loudness for each pair of channels, put it into memory.
// Modules are programs of their own that the mixer loads next to itself, 80 KB for the largest, for every run: the music (wws31: a decoder for MP3 with six channels, whose samples it then brings to 48 kHz) and two that make a bus louder
// or softer over time (wws26, wws25). Most runs only take samples that are there; one in 4.5 has to decode the next 1152 of them (mp3s.cpp).
// Left to the original: a fade while it goes on, a song that begins or ends or goes on in the next piece of 64 KB, commands 1, 9 and A, all that was not seen.
//
// The program copied all of that into its local store and back, 100 KB a run and 150 when it decoded. Here samples are read where they lie, and the buses are never more than what the second level of the cache holds. The arithmetic is the console's: cut off instead of
// rounded, in the program's order: the place between two samples and the last four of them go on into the next job.
//
// The job's parameters (context + 20): 0 how many commands, 8 where it writes how long it took, E KB of room. Buffers of the job: 1 the commands.
// A command is two words. The first: its kind in the top four bits, below that what it is about; the second an address, a number, or what was there before. A place (6 bits): 20 + n the n-th bus from the bottom, the one just taken away
// included; 0 room for one more; 1 to 4 blocks of up to 200 bytes; 5 the bus that was put there or taken away last.
//   0 begin: no buses      2 a new bus {number 20..27, size / 80 at 10..19}: empty when its number comes for the first time (FF: whatever is there), else from memory      3 take the last one away {size / 80 at 0..9}, into memory if there is an address
//   4 cut off at -1 and 1 {from 22, to 16, how many numbers 0..15}      5 get, 6 put a block {size / 10 at 6..23, place 0..5}      7 wait      8 eight channels side by side {from 22, to 16, channels 12, samples / 10 at 0..11}
//   B times a number      C add {from 22, to 16, channels 12, samples / 10 at 0..11; in the second word at 12..15 the block with the loudnesses, eight for each channel that comes in; 0: each to its own}      D load a module      E run it
#include "mp3s.h"
#include "native.h"
#include <kz/spu_ops.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstring>
using kz::kSpuLsSize;

namespace {
using V = __m128; using W = __m256;
constexpr u32 N = 256, PART = N * 4, LEVELS = 6, CHANNELS = 8, BUS = CHANNELS * PART, COMMANDS = 128, BLOCKS = 24, BLOCK = 0x200, MOST = 1024; // samples a run, bytes of a channel, buses, .., .., of commands, blocks, .., samples that a run may need
const __m256i TURN = _mm256_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12, 3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
u32 word(const u8* p) { return ld32((u8*)p); }
float num(const u8* p) { return std::bit_cast<float>(word(p)); }
void set(u8* p, u32 v) { st32(p, v); }
void set(u8* p, float v) { st32(p, std::bit_cast<u32>(v + 0.f)); }                  // (+ 0: the console knows no -0)
W eight(const u8* p) { return _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*)p), TURN)); }
void eight(u8* p, W v) { _mm256_storeu_si256((__m256i*)p, _mm256_shuffle_epi8(_mm256_castps_si256(_mm256_add_ps(v, _mm256_setzero_ps())), TURN)); }
W all(float v) { return _mm256_set1_ps(v); }
bool small(float v) { return std::fabs(v) < 1e6f; }
float fused(float a, float b, float c) { return _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(a), _mm_set_ss(b), _mm_set_ss(c))); }

struct Block { u32 ea, size; bool changed, put; alignas(32) u8 d[BLOCK]; };         // what modules keep: changed here, and in memory when the list says so. Nothing is written before the whole list is known to be one that we can do
enum Kind : u8 { NEW, FROM, INTO, CUT, SIDE, TIMES, ADD, MUSIC };
struct Step { Kind kind; u8 from, to, channels; u32 count, ea; float by; const u8* gains; };
struct Tune { u8* own; u32 have[CHANNELS]; float step, between; u32 kept, keep, used, needed, there; bool decodes; mp3s::Song song; }; // a run of the music: its block, where its samples lie; where it is; how many it keeps from the last time and for the next, has used, needs, and are there. More are needed: a frame
struct Work { alignas(64) float x[LEVELS + 2][CHANNELS * N], in[8 + MOST + 32]; Block block[BLOCKS]; Step step[COMMANDS]; Tune tune[4]; s16 frame[CHANNELS][mp3s::FRAME]; };
Work& work() { static thread_local Work* const w = new (_mm_malloc(sizeof(Work), 64)) Work; return *w; }

// how four neighbours are weighed, for 256 places between two samples: the music module knows it by heart
struct Known { alignas(64) float weigh[256][4]; Known(const u8* w) { for (u32 i = 0; i < 1024; i++) weigh[0][i] = num(w + i * 4); } };
void pitch(float* to, const float* s, float step, float from, const Known& k) {     // (as in synth.cpp)
    const V steps = _mm_set1_ps(4.f * step); V at = _mm_fmadd_ps(_mm_setr_ps(0, 1, 2, 3), _mm_set1_ps(step), _mm_set1_ps(from));
    for (u32 i = 0; i < N; i += 8) {
        const V next = _mm_add_ps(at, steps); const W both = _mm256_set_m128(next, at); at = _mm_add_ps(next, steps);
        alignas(32) u32 a[8], n[8]; _mm256_store_si256((__m256i*)a, _mm256_cvttps_epi32(both)); _mm256_store_si256((__m256i*)n, _mm256_and_si256(_mm256_srli_epi32(_mm256_cvttps_epi32(_mm256_mul_ps(both, all(4096))), 4), _mm256_set1_epi32(255)));
        auto tap = [&](u32 q) { return _mm256_mul_ps(_mm256_set_m128(_mm_load_ps(k.weigh[n[q + 4]]), _mm_load_ps(k.weigh[n[q]])), _mm256_set_m128(_mm_loadu_ps(s + a[q + 4]), _mm_loadu_ps(s + a[q]))); };
        auto half = [](W x, W y) { return _mm256_add_ps(_mm256_shuffle_ps(x, y, 0x44), _mm256_shuffle_ps(x, y, 0xEE)); }; const W a0 = half(tap(0), tap(1)), a1 = half(tap(2), tap(3));
        _mm256_store_ps(to + i, _mm256_add_ps(_mm256_add_ps(_mm256_shuffle_ps(a0, a1, 0xDD), _mm256_shuffle_ps(a0, a1, 0x88)), _mm256_setzero_ps()));
    }
}

// ---- first look: is it a list as we know it? It is gone through as if it were done, down to where each module stands afterwards. Nothing is written and nothing asked
enum Module { NONE, MUSIC_, RISE, FALL };
const kz::SpuProgram* program(const char* name) { using namespace kz; for (u32 k = 0; k < kSpuProgramCount; k++) if (!strcmp(kSpuPrograms[k]->name, name)) return kSpuPrograms[k]; return nullptr; }
Module module(u32 ea) {
    static const kz::SpuProgram* const known[3] = { program("wws31"), program("wws26"), program("wws25") };
    if (ea & 15 || ea < 0x10000) return NONE; for (u32 k = 0; k < 3; k++) if (known[k] && !memcmp(g_mem + ea, known[k]->guid, 16)) return Module(k + 1); return NONE;
}
struct List {
    Work& w; u32 blocks = 0, steps = 0, tunes = 0, depth = 0, last = ~0u, seen[8] = {}; u8 top = 0; struct Slot { u32 ea = 0, size = 0; } slot[5]; u32 size[LEVELS] = {}; bool popped = false; Module loaded = NONE; u32 code = 0; bool decoding = false; struct Put { u32 ea, size; } puts[8]; u32 put = 0;
    List(Work& w) : w(w) {}
    // a place as a bus: LEVELS is the room for one more
    int place(u32 p) const { if (p & 32) { p &= 31; return p < depth || (p == depth && popped && p < LEVELS) ? (int)p : -1; } return p == 0 ? (int)LEVELS : p == 5 && last != ~0u && (last < depth || (last == depth && popped)) ? (int)last : -1; }
    u32 room(int p) const { return p == (int)LEVELS ? 0x2000 : size[p]; }
    Block* block(u32 k) { // the one that lies at place k
        const Slot& s = slot[k]; if (!s.ea) return nullptr; for (u32 i = 0; i < blocks; i++) if (w.block[i].ea == s.ea) return w.block[i].size == s.size ? &w.block[i] : nullptr;
        if (blocks == BLOCKS) return nullptr; Block& b = w.block[blocks++]; b.ea = s.ea; b.size = s.size; b.changed = b.put = false; memcpy(b.d, g_mem + s.ea, s.size); return &b;
    }
    Step& add(Kind k) { Step& s = w.step[steps++]; s = {}; s.kind = k; return s; }
    bool module_run(u32 a, u32 b); bool music(int to, u32 n); bool frame(Tune& t, const u8* p, const u8* say, Block* in, Block* s); bool louder(int on, u32 channels, bool counts); bool look(native::Job& j, const u8* c, u32 n);
};
bool List::louder(int on, u32 channels, bool counts) { // both modules hold a loudness when no fade goes on. Settings: 0 its number. State: 0 the same, 1C the loudness to come to, 20 the one it has, 2C how far the fade is, 30 how long it is; 38 where the next one begins, 3C where we are
    const u8* p = slot[4].ea ? g_mem + slot[4].ea : nullptr; Block* s = block(3); if (!p || !s || s->size < 0x80 || slot[4].size < 0x80 || word(p) != word(s->d)) return native::no("a fade's blocks");
    const u32 place_ = word(s->d + 0x3C); if (counts && (s32)word(s->d + 0x38) <= (s32)(place_ + N)) return native::no("a fade that begins"); const s32 done = (s32)word(s->d + 0x2C), length = (s32)word(s->d + 0x30); if (done < 0 || done > 0x7FFFF000 || length > done) return native::no("a fade that goes on");
    const float g = num(s->d + 0x1C); if (!small(g) || !channels || channels * PART > room(on)) return native::no("a fade's loudness"); memcpy(s->d + 0x20, s->d + 0x1C, 4); if (counts) set(s->d + 0x3C, place_ + N); s->changed = true;
    Step& t = add(TIMES); t.from = t.to = (u8)on; t.channels = (u8)channels; t.by = g; return true;
}
// The music. Settings: 0 its number, 14 channels * 2 (and the pitch it was made at). State: 0 the same, 10 the last four samples of each channel; 90 how far one of our samples is in its own, 94 the place between two of them, 98 01: does it have to be brought to
// our pitch, 9C how many are kept for the next time, A0 how many were for this one; A4 how many are decoded, A8 how many of them are used, B0 where they lie, 16-bit numbers, for each channel. Block 1: 10 so many samples of silence first. Block 2: whether it goes on
bool List::music(int to, u32 n) {
    const u8 *const p = slot[4].ea ? g_mem + slot[4].ea : nullptr, *const say = slot[2].ea ? g_mem + slot[2].ea : nullptr; Block *const s = block(3), *const in = block(1); if (!p || !say || !s || !in || slot[4].size < 0x80 || slot[2].size < 0x20 || s->size != BLOCK || in->size < 0x80 || n != N || tunes == std::size(w.tune)) return native::no("music: its blocks");
    u8* const d = s->d; const u32 channels = word(p + 0x14) >> 1 & 127; if (word(p) != word(d) || word(in->d) != word(say) || (s32)word(in->d) > 2 || (word(in->d + 0x14) ^ word(say + 0x1C)) & 0xFFFF || word(in->d + 0x10) || !channels || channels > CHANNELS || channels * PART > room(to) || !d[0x98]) return native::no("music that begins or ends, or with silence first");
    Tune& t = w.tune[tunes]; t.own = d; t.step = num(d + 0x90); t.between = num(d + 0x94); t.kept = word(d + 0xA0); if (!(t.step > 0) || !(t.step < 3.9f) || !(t.between >= 0) || !(t.between < 1.f) || (t.kept != 3 && t.kept != 4)) return native::no("music: its pitch or its place");
    const float end = fused((float)N, t.step, t.between), whole = (float)(int)end; t.needed = (u32)(int)end; const u32 all_ = word(d + 0xA4); t.used = word(d + 0xA8); t.keep = end - whole > 0 ? 4 : 3; if (t.needed < t.keep || t.needed + 40 > MOST || t.used > all_ || all_ > mp3s::FRAME) return native::no("music: how many samples it needs"); t.there = std::min(all_ - t.used, t.needed);
    if (t.kept == 3 && (t.between != 0 || (float)(N - 1) * t.step >= (float)t.needed)) return native::no("music: one sample more"); // (it would look at one more)
    for (u32 c = 0; c < channels; c++) { t.have[c] = word(d + 0xB0 + c * 4); if (t.have[c] < 0x10000 || t.have[c] & 1 || t.have[c] >= 0xE0000000) return native::no("music: where its samples are"); for (u32 i = 0; i < 16; i += 4) if (!small(num(d + 0x10 + c * 16 + i))) return native::no("music: its last samples"); }
    t.decodes = t.there < t.needed; if (t.decodes && !frame(t, p, say, in, s)) return false;
    set(d + 0x94, end - whole); set(d + 0x9C, t.keep); set(d + 0xA0, t.keep); if (t.decodes) { set(d + 0xA4, mp3s::FRAME - (t.needed - t.there)); set(d + 0xA8, 0u); } else set(d + 0xA8, t.used + t.needed); s->changed = in->changed = true; Step& q = add(MUSIC); q.to = (u8)to; q.channels = (u8)channels; q.count = tunes++; q.ea = code; return true;
}
// The next frame. Settings: 10 its size, 1C the decoder's tables, 20 what the song is, 24 and 28 tables of the surround part. State: AC, CC what goes on in both parts. Where the song is read: block 1: 4 which piece (they go round), 20 for each {how far we are, its size, .., 4: it has begun};
// block 2: 8 how many pieces go round, C how many there have been, 20 for each 20 {.., where it is, ..}
bool List::frame(Tune& t, const u8* p, const u8* say, Block* in, Block* s) {
    if (decoding) return native::no("music: two frames in a run"); const u32 round = word(say + 8), turn = word(in->d + 4); if (!round || round > 4 || word(say + 12) == turn || slot[2].size < 0x20 + round * 32) return native::no("music: no more pieces"); u8* const e = in->d + 0x20 + turn % round * 16; const u32 at = word(e), size = word(p + 0x10) & 0xFFFFFF, piece = word(say + 0x24 + turn % round * 32);
    if (!(word(e + 12) & 4) || word(e + 12) & ~15u || size < 0x200 || size > 0x1000 || at + size >= word(e + 4) || piece < 0x10000 || word(p + 0x14) != 0xAC440D) return native::no("music that goes on in the next piece, or of another kind"); const u32 where[] = { word(p + 0x1C), word(p + 0x20), word(p + 0x24), word(p + 0x28), word(s->d + 0xAC), word(s->d + 0xCC) }; for (u32 a : where) if (a < 0x10000 || a & 127) return native::no("music: its tables");
    t.song = { g_mem + piece + at, g_mem + where[1], g_mem + where[0], g_mem + where[2], g_mem + where[3], g_mem + code, size, g_mem + where[4], g_mem + where[5], s->d }; if (!mp3s::read(t.song)) return false; set(e, at + size); decoding = true; return true;
}
bool List::module_run(u32 a, u32 b) {
    if (loaded == MUSIC_) { const int to = place(a >> 16 & 63); return to >= 0 ? music(to, b & 0xFFFF) : native::no("music: where it goes"); }
    const int on = place(a >> 22 & 63); if (on < 0 || (a & 0xFFF) << 4 != N) return native::no("a fade: of what"); return loaded == RISE ? louder(on, a >> 12 & 15, true) : loaded == FALL ? louder(on, a >> 12 & 15, false) : native::no("no module to run");
}
bool List::look(native::Job& j, const u8* c, u32 n) {
    for (u32 k = 0; k < n; k++, c += 8) {
        const u32 a = word(c), b = word(c + 4), wide = (a & 0xFFF) << 4, channels = a >> 12 & 15; const int from = place(a >> 22 & 63), to = place(a >> 16 & 63);
        switch (a >> 28) {
        case 0: depth = 0; last = ~0u; popped = false; memset(seen, 0, sizeof seen); break;
        case 2: {
            const u32 bytes = (a >> 10 & 0x3FF) << 7, id = a >> 20 & 255; if (depth == LEVELS || !bytes || bytes > BUS || bytes % PART) return native::no("a bus"); size[depth] = bytes; Step& s = add(NEW); s.to = (u8)depth; s.channels = (u8)(bytes / PART); s.ea = id;
            if (id != 255) { if (seen[id >> 5] >> (id & 31) & 1) { bool ours = false; for (u32 i = 0; i < put; i++) ours |= puts[i].ea == b && puts[i].size == bytes; if (!ours) return native::no("a bus from memory that is not of this list"); s.kind = FROM; s.ea = b; } seen[id >> 5] |= 1u << (id & 31); } last = depth++; popped = false; break; }
        case 3: {
            if (!depth) return native::no("no bus to take away"); last = --depth; popped = true; const u32 bytes = (a & 0x3FF) << 7; if ((a >> 20 & 255) == 255 || !b) break;
            if (b & 127 || b < 0x10000 || bytes > size[depth] || !bytes || bytes % PART || put == std::size(puts)) return native::no("a bus into memory"); Step& s = add(INTO); s.from = (u8)depth; s.channels = (u8)(bytes / PART); s.ea = b; puts[put++] = { b, bytes }; break; }
        case 4: { const u32 many = a & 0xFFFF; if (from < 0 || to < 0 || !many || many % N || many * 4 > std::min(room(from), room(to))) return native::no("command 4"); Step& s = add(CUT); s.from = (u8)from; s.to = (u8)to; s.channels = (u8)(many / N); break; }
        case 5: case 6: {
            const u32 bytes = (a >> 6 & 0x3FFFF) << 4, at = a & 63; if (at < 1 || at > 4 || bytes > BLOCK || !bytes || b & 15 || b < 0x10000) return native::no("a block");
            if (a >> 28 == 5) { for (u32 i = 0; i < blocks; i++) if (w.block[i].ea == b && w.block[i].changed && !w.block[i].put) return native::no("a block got again before it was put"); for (u32 i = 0; i < put; i++) if (b < puts[i].ea + puts[i].size && puts[i].ea < b + bytes) return native::no("a block out of a bus"); slot[at] = { b, bytes }; }
            else { if (slot[at].ea != b || slot[at].size != bytes) return native::no("a block put where it was not got"); for (u32 i = 0; i < blocks; i++) if (w.block[i].ea == b) w.block[i].put = true; } break; }
        case 7: break;
        case 8: if (from < 0 || to < 0 || from == to || channels != CHANNELS || wide != N || room(from) != BUS || room(to) != BUS) return native::no("command 8"); { Step& s = add(SIDE); s.from = (u8)from; s.to = (u8)to; } break;
        case 11: { const u32 many = a & 0xFFFF; const float g = std::bit_cast<float>(b); if (from < 0 || to < 0 || !many || many % N || many * 4 > std::min(room(from), room(to)) || !small(g)) return native::no("command B"); Step& s = add(TIMES); s.from = (u8)from; s.to = (u8)to; s.channels = (u8)(many / N); s.by = g; break; }
        case 12: {
            if (from < 0 || to < 0 || from == to || !channels || wide != N || channels * PART > room(from)) return native::no("command C"); const u32 at = b >> 12 & 15; Step& s = add(ADD); s.from = (u8)from; s.to = (u8)to; s.channels = (u8)channels; const u32 there = room(to) / PART;
            if (at) { if (at > 4 || !slot[at].ea || slot[at].size < channels * 32) return native::no("command C: its loudnesses"); s.gains = g_mem + slot[at].ea; for (u32 i = 0; i < channels * 8; i++) if (const float g = num(s.gains + i * 4); !small(g) || (g != 0 && (i & 7) >= there)) return native::no("command C: its loudnesses"); } else if (channels != 6 || there < 6) return native::no("command C without loudnesses"); break; } // (what goes to which channel by itself was only seen with six)
        case 13: loaded = module(b); code = b; if (loaded == NONE) return native::no("another module"); break;
        case 14: if (!module_run(a, b)) return false; break;
        default: return native::no("another command");
        }
    }
    for (u32 i = 0; i < blocks; i++) if (w.block[i].changed && !w.block[i].put) return native::no("a block changed and not put"); return true;
}

// ---- the work
struct Doing {
    Work& w; u32 zero[LEVELS + 2] = {}, same[LEVELS + 2] = {}; // zero: a bit for each channel in which there is nothing; same: where in memory the bus has just been put, as long as it has not been changed
    float* of(u32 bus, u32 c) const { return w.x[bus] + c * N; }
    float* real(u32 bus, u32 c) { float* x = of(bus, c); if (zero[bus] >> c & 1) { memset(x, 0, PART); zero[bus] &= ~(1u << c); } return x; }
    void add(const Step& s) {
        for (u32 o = 0; o < CHANNELS; o++) {
            float* const to = of(s.to, o); const float* from[CHANNELS * 2]; float by[CHANNELS * 2]; u32 n = 0; for (u32 i = 0; i < s.channels; i++) { const float g = s.gains ? num(s.gains + i * 32 + o * 4) : i == o ? 1.f : 0.f; if (g != 0 && !(zero[s.from] >> i & 1)) { from[n] = of(s.from, i); by[n++] = g; } }
            if (!n) continue; const bool empty = zero[s.to] >> o & 1; zero[s.to] &= ~(1u << o);
            for (u32 i = 0; i < N; i += 16) { W p = empty ? _mm256_setzero_ps() : _mm256_load_ps(to + i), q = empty ? _mm256_setzero_ps() : _mm256_load_ps(to + i + 8); for (u32 k = 0; k < n; k++) { const W g = all(by[k]); p = _mm256_fmadd_ps(_mm256_load_ps(from[k] + i), g, p); q = _mm256_fmadd_ps(_mm256_load_ps(from[k] + i + 8), g, q); } _mm256_store_ps(to + i, p); _mm256_store_ps(to + i + 8, q); }
        }
    }
    void music(native::Job& j, const Step& s) {
        const Tune& t = w.tune[s.count]; static const Known known(g_mem + s.ea + 0x11D10); float* const in = w.in + 8; const __m128i turn = _mm_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14); const u32 more = t.needed - t.there;
        if (t.decodes) { const u32 core = (u32)(t.song.core - g_mem), room = (u32)(t.song.room - g_mem); mp3s::sound(t.song, j.out(core, 0x2680), j.out(room, 0x2A80), t.own, w.frame); j.wrote(core, 0x2680); j.wrote(room, 0x2A80); }
        for (u32 c = 0; c < s.channels; c++) {
            u8* const last = t.own + 0x10 + c * 16; for (u32 i = 0; i < t.kept; i++) in[(int)i - (int)t.kept] = num(last + i * 4); const u8* p = g_mem + t.have[c] + t.used * 2; const auto wide = [](__m128i v) { return _mm256_mul_ps(_mm256_cvtepi32_ps(_mm256_cvtepi16_epi32(v)), all(1.f / 32768)); };
            u32 i = 0; for (; i + 8 <= t.there; i += 8) _mm256_storeu_ps(in + i, wide(_mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)(p + i * 2)), turn))); for (; i < t.there; i++) in[i] = (float)(s16)_byteswap_ushort(*(const u16*)(p + i * 2)) * (1.f / 32768);
            if (more) { // the rest of the new ones goes to where the old ones were
                const s16* const f = w.frame[c]; for (u32 k = 0; k < more; k += 8) _mm256_storeu_ps(in + t.there + k, wide(_mm_loadu_si128((const __m128i*)(f + k)))); const u32 left = mp3s::FRAME - more, size = left * 2 + 127 & ~127u; u8* const o = j.out(t.have[c], size); u32 k = 0; for (; k + 8 <= left; k += 8) _mm_storeu_si128((__m128i*)(o + k * 2), _mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)(f + more + k)), turn)); for (; k < left; k++) *(u16*)(o + k * 2) = _byteswap_ushort((u16)f[more + k]);
                j.unread(t.have[c] + left * 2, size - left * 2); j.wrote(t.have[c], size); }
            for (u32 k = 0; k < t.keep; k++) set(last + k * 4, in[t.needed - t.keep + k]); pitch(of(s.to, c), in - t.kept, t.step, t.between, known); zero[s.to] &= ~(1u << c);
        }
    }
    void side(const Step& s) { // the only bus with eight numbers for each sample: it can only be written out after this
        const float* x[8]; for (u32 c = 0; c < 8; c++) x[c] = real(s.from, c); float* to = w.x[s.to]; zero[s.to] = 0;
        for (u32 i = 0; i < N; i += 8, to += 64) {
            W r[8]; for (u32 c = 0; c < 8; c++) r[c] = _mm256_load_ps(x[c] + i); W a[8], b[8]; for (u32 k = 0; k < 8; k += 2) { a[k] = _mm256_unpacklo_ps(r[k], r[k + 1]); a[k + 1] = _mm256_unpackhi_ps(r[k], r[k + 1]); }
            for (u32 k = 0; k < 8; k += 4) { b[k] = _mm256_shuffle_ps(a[k], a[k + 2], 0x44); b[k + 1] = _mm256_shuffle_ps(a[k], a[k + 2], 0xEE); b[k + 2] = _mm256_shuffle_ps(a[k + 1], a[k + 3], 0x44); b[k + 3] = _mm256_shuffle_ps(a[k + 1], a[k + 3], 0xEE); }
            for (u32 k = 0; k < 4; k++) { _mm256_store_ps(to + k * 8, _mm256_permute2f128_ps(b[k], b[k + 4], 0x20)); _mm256_store_ps(to + 32 + k * 8, _mm256_permute2f128_ps(b[k], b[k + 4], 0x31)); }
        }
    }
    void run(native::Job& j, const Step& s) {
        const u32 what = s.ea + s.channels; if (s.kind == FROM && same[s.to] == what) return; if (s.kind == INTO) same[s.from] = what; else same[s.to] = 0; // (a bus is often put away and fetched again at once)
        switch (s.kind) {
        case NEW: zero[s.to] = s.ea == 255 ? 0 : 255; break;
        case FROM: { const u8* p = g_mem + s.ea; float* x = w.x[s.to]; for (u32 i = 0; i < s.channels * N; i += 8) _mm256_store_ps(x + i, eight(p + i * 4)); zero[s.to] = 0; break; }
        case INTO: { u8* p = j.out(s.ea, s.channels * PART); for (u32 c = 0; c < s.channels; c++, p += PART) if (zero[s.from] >> c & 1) memset(p, 0, PART); else { const float* x = of(s.from, c); for (u32 i = 0; i < N; i += 8) eight(p + i * 4, _mm256_load_ps(x + i)); } j.wrote(s.ea, s.channels * PART); break; }
        case CUT: for (u32 c = 0; c < s.channels; c++) if (zero[s.from] >> c & 1) zero[s.to] |= 1u << c; else { const float* x = of(s.from, c); float* y = of(s.to, c); for (u32 i = 0; i < N; i += 8) { const W v = _mm256_load_ps(x + i); _mm256_store_ps(y + i, _mm256_min_ps(_mm256_max_ps(v, all(-1.f)), all(1.f))); } zero[s.to] &= ~(1u << c); } break;
        case SIDE: side(s); break;
        case TIMES: for (u32 c = 0; c < s.channels; c++) if (zero[s.from] >> c & 1 || s.by == 0) zero[s.to] |= 1u << c; else if (s.from != s.to || s.by != 1.f) { const float* x = of(s.from, c); float* y = of(s.to, c); for (u32 i = 0; i < N; i += 8) _mm256_store_ps(y + i, _mm256_mul_ps(_mm256_load_ps(x + i), all(s.by))); zero[s.to] &= ~(1u << c); } break;
        case ADD: add(s); break;
        case MUSIC: music(j, s); break;
        }
    }
};

bool mix(native::Job& j) {
    const u32 user = j.ls32(j.context + 0x20) & (kSpuLsSize - 1), count = j.ls32(user), took = j.ls32(user + 8), begin = j.buffer(1); if (!count || count > COMMANDS || took & 127 || (took && took < 0x10000) || begin < 0x4000 || begin + count * 8 > kSpuLsSize) return native::no("arguments");
    Work& w = work(); List l(w); if (!l.look(j, j.input(begin, count * 8), count)) return false; const u32 t0 = took ? kz::spu_rdch(j.c, 8) : 0;

    // ---- it is. What the program asks of the job manager, in its order: the commands, its room (as it asks for it, from its stack), where that lies, two numbers for transfers; and that it has what it needs
    const u32 stack = j.word(1) - 0x3C0 & (kSpuLsSize - 16); static const u32 room[8] = { 0x8460, 0, 0xA440, 0, 0xC00, 0, 0, 0 }; j.manager(0x34, { 0, 1, 0, 1 }); for (u32 k = 0; k < 8; k++) st32(j.at(stack + k * 4), room[k]);
    j.manager(0x30, { stack }); j.manager(0x34, { 0, 3, 0, 1 }); j.manager(0x34, { 0, 2, 0, 1 }); const u32 one = j.manager(0x3C, {}), two = j.manager(0x3C, {});
    Doing d{ w }; for (u32 k = 0; k < l.steps; k++) d.run(j, w.step[k]);
    for (u32 k = 0; k < l.blocks; k++) if (const Block& b = w.block[k]; b.changed) { memcpy(j.out(b.ea, b.size), b.d, b.size); j.wrote(b.ea, b.size); }
    for (u32 k = 0; k < l.tunes; k++) if (const Tune& t = w.tune[k]; t.decodes) { const u32 pieces = ((Block*)(t.own - offsetof(Block, d)))->ea + 0x108; j.unread(pieces + 0x20, 4); for (u32 i = 2; i < 8; i++) j.unread(pieces + i * 0x14 + 4, 16); } // (what the original never sets)
    j.manager(0x44, {}); if (took) { set(j.out(took, 4), (t0 - kz::spu_rdch(j.c, 8)) * 40); j.unread(took, 128); j.wrote(took, 4); } j.manager(0x40, { one }); j.manager(0x40, { two }); return true;
}
__declspec(noinline) bool as_the_console(native::Job& j) { return mix(j); }
constinit native::Reasons given_back{ "KZ_MIX_NATIVE" };
bool run(native::Job& j) { const u32 was = _mm_getcsr(); _mm_setcsr(kz::kSpuMxcsr); const bool done = as_the_console(j); _mm_setcsr(was); return given_back.done(done); } // numbers are cut off, not rounded
const native::AddJob mine({ "wws27", 0x30, "KZ_MIX_NATIVE", "mixer", run });
}
