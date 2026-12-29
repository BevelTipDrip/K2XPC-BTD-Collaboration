// The forward pass's list of commands (1.29): elf07, "ForwardRenderingSPU", natively: what is transparent, particles too. KZ_FORWARD_NATIVE=1 (off unless set).
// Nothing is sorted here: the game hands the objects over in their order, and the particles' vertices are where wws05 and the particle update have put them. Objects are drawn as in the geometry pass, each with four lamps besides
// (lists.h has all of that). The program brought 500 KB in for some 80 objects, three of them at a time, and sent 260 KB out.
//
// All numbers are big-endian, offsets hexadecimal.
// The task's arguments: {list, how many, parameters | kind of list, description of where the commands go}. The list: addresses of records, up to the first 0.
// Kind 0, the picture in full: each object by its mesh's program 12, into what is being drawn to already.
// Kind 1, two pictures of smaller size (half, a quarter), later laid over the first: a record's bit 13 of +C0 puts it into the first, with program 13, else bit 14 into the second, with program 14. Those with bit 15 are drawn once more
//   when all are done, with program 15, into a third (what bends the picture behind it, most likely).
// The parameters (A00): matrices as in the geometry pass; +290 the job for the light probes; +308, +9F8 counters to be taken down at the end; +340 light and fog, +4A0 the same for the second picture; +600 where the two are drawn to,
//   54 each; +6B0 the four lamps, D0 each; +9FC the third picture's: light and fog, then where it is drawn to.
// A lamp: +0 to +60 numbers, +70 a matrix, +B0 a texture. Where a program's parameters go (lists.h) has for each lamp at +18 to +24 a table of nine parameters that take them.
#include "lists.h"
using namespace lists;

namespace {
constexpr Tables TABLES = { 0x131D0, 0x13170, 0x131B0, 0x131C0, 0x13460, 0x13470, 0x13490 }; constexpr u32 LAMPS = 0x6B0, THIRD = 0x1C0, AGAIN = 0x2800;

struct Forward : List {
    alignas(16) u8 third[THIRD], fog[2][16]; u32 picture = NONE, again = 0; // the fog's colours of both, as they came
    Forward(Job& j, u32 params, u32 desc) : List(j, work(), TABLES) { u8 d[0x90]; see(params, 0xA00, P); where(see(desc, sizeof d, d)); }

    void whole(u32 a), small(u32 a), once_more(u32 a), picture_is(const u8* light, const u8* q), run(u32 list, u32 n, u32 kind);
    void light_on(const u8* r, u8* light) { memcpy(light + 0xF0, light + 0x110, 4); if (r[0xB4] & 1) probes(r, light + 0xF0); }
    static u32 kind_of(u32 v) { return v & 0x80000 ? 0x13 : v & 0x100000 ? 0x14 : 0; }
    template <class F, class K> void each(u32 n, F f, K kind) { for (u32 i = 0; i < n; i++) { if (i + 7 < n) ahead(k.lists[i + 7], 0, 0); if (i + 5 < n) ahead(k.lists[i + 5], kind(k.lists[i + 5]), 1); if (i + 2 < n) ahead(k.lists[i + 2], kind(k.lists[i + 2]), 2); f(k.lists[i]); } }
};

void Forward::whole(u32 a) {
    alignas(32) u8 b[RECORD]; const u8* r = see(a, RECORD, b); light_on(r, P + LIGHT);
    if (const u32 fade = r[0xB4] >> 3; fade != 15) { const bool part = (fade & 15) < 15; if (part) stippled(fade); if (Choice c; choose(r, 0x12, c)) draw(r, c, P + LIGHT, P + LAMPS); if (part) set8(0x147C, 0); }
    drawn();
}
void Forward::picture_is(const u8* light, const u8* q) { surfaces(q); const u32 x = w(light + 0xD0), y = w(light + 0xD4), wide = w(light + 0xD8) - x, high_ = w(light + 0xDC) - y; viewport(x, y, wide, high_, 0, 1); scissor(x, y, wide, high_); }
void Forward::small(u32 a) {
    alignas(32) u8 b[RECORD]; const u8* r = see(a, RECORD, b); const u32 kinds = w(r + 0xC0), what = kind_of(kinds); if (kinds & 0x200000 && again < AGAIN) k.lists[again++] = a; if (!what) return; // (never more than have been read)
    const u32 i = what - 0x13; u8* const light = P + LIGHT + i * 0x160; light_on(r, light); if (i != picture) { picture = i; picture_is(light, P + 0x600 + i * 0x54); }
    if (Choice c; choose(r, what, c)) {
        // What is added to the picture has to fade to nothing in the fog, what multiplies it to one or to a half
        static constexpr u8 fades[10] = { 4, 0, 1, 2, 2, 4, 0, 1, 2, 2 }; static constexpr float to[3][4] = { { 1, 1, 1, 0 }, { 0.5f, 0.5f, 0.5f, 0 }, {} }; const u32 blending = c.setting[0] & 31, how = blending < 10 ? fades[blending] : 4;
        if (how < 3) native::Call::store(light + 0x80, _mm_loadu_ps(to[how])); else memcpy(light + 0x80, fog[i], 16);
        draw(r, c, light, P + LAMPS);
    }
    drawn();
}
void Forward::once_more(u32 a) { alignas(32) u8 b[RECORD]; const u8* r = see(a, RECORD, b); memcpy(third + 0xF0, third + 0x110, 4); if (Choice c; choose(r, 0x15, c)) draw(r, c, third); drawn(); }

void Forward::run(u32 list, u32 n, u32 kind) {
    begin(); u32 m = 0; for (n = std::min<u32>(n, std::size(k.lists)); m < n; m++) if (!(k.lists[m] = w(g_mem + list + m * 4))) break;
    if (!kind) each(m, [&](u32 a) { whole(a); }, [](u32) { return 0x12u; });
    else {
        see(w(P + 0x9FC), THIRD, third); memcpy(fog[0], P + LIGHT + 0x80, 16); memcpy(fog[1], P + LIGHT + 0x1E0, 16);
        const u32 behind = m + 1 < n ? w(g_mem + list + m * 4 + 4) : 0; each(m, [&](u32 a) { small(a); }, [](u32 a) { return kind_of(w(g_mem + a + 0xC0)); });
        if (alignas(16) u8 b[0x10]; behind && w(see(behind + 0xC0, 0x10, b)) & 0x200000 && again < AGAIN) k.lists[again++] = behind; // (the program had already looked at the one behind a 0)
        picture_is(third, third + 0x160); each(again, [&](u32 a) { once_more(a); }, [](u32) { return 0x15u; });
    }
    close(); count(w(P + 0x9F8), -1); count(w(P + 0x308), -1);
}

bool forward(Job& j) {
    SpuThread& t = j.t; alignas(16) u32 a[4]; _mm_store_si128((__m128i*)a, _mm_shuffle_epi32(t.c.r[3], 0x1B)); if (recorded(t) || (a[2] & 15) > 1 || a[1] > std::size(((Work*)nullptr)->lists)) return false;
    Rounding toward_zero; Forward f(j, a[2] & ~15u, a[3]); f.run(a[0], a[1], a[2] & 15); st32(t.ls + 0x2FD0, 0); return true;
}
const native::AddJob mine({ "elf07", 0x78, "KZ_FORWARD_NATIVE", "the forward pass's list", forward });
}
