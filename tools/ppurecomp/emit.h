// Shared by the ELF/control-flow part (main.cpp) and the instruction translator (emit.cpp).
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t; using s32 = int32_t; using s64 = int64_t;

struct Seg { u32 type; u64 off, va, fsz; };
struct Table { u32 base; std::vector<u32> targets; };

extern std::vector<u8> elf;
extern std::vector<Seg> segs;
extern u32 text_lo, text_hi;              // executable sections, half-open
extern std::map<u32, Table> tables;       // jump tables by bctr address
extern std::map<u32, u32> unhandled;      // address -> word
extern std::set<u32> hooked;              // functions the runtime replaces: emitted as orig_X, and sub_X is native
extern u32 fn_setjmp, fn_longjmp, fn_save, fn_restore; // library routines that switch stacks, 0 when absent

inline u32 rd32(size_t o) {
    if (o + 4 > elf.size()) { fprintf(stderr, "read past end of file: %zx\n", o); exit(1); }
    return (u32)elf[o] << 24 | elf[o + 1] << 16 | elf[o + 2] << 8 | elf[o + 3];
}
inline u16 rd16(size_t o) { return (u16)(rd32(o) >> 16); }
inline u64 rd64(size_t o) { return (u64)rd32(o) << 32 | rd32(o + 4); }
inline size_t foff(u64 va) {
    for (auto& s : segs) if (s.type == 1 && va >= s.va && va < s.va + s.fsz) return (size_t)(s.off + va - s.va);
    fprintf(stderr, "unmapped address %llx\n", (unsigned long long)va); exit(1);
}
inline u32 word(u32 a) { return rd32(foff(a)); }
inline bool in_text(u32 a) { return a >= text_lo && a < text_hi && !(a & 3); }
inline s32 sx(u32 v, int bits) { return (s32)(v << (32 - bits)) >> (32 - bits); }

inline bool is_branch(u32 w) { u32 op = w >> 26, xo = w >> 1 & 1023; return op == 16 || op == 18 || (op == 19 && (xo == 16 || xo == 528)); }
inline u32 btarget(u32 a, u32 w) { s32 d = w >> 26 == 18 ? sx(w & 0x3FFFFFC, 26) : sx(w & 0xFFFC, 16); return (w & 2) ? (u32)d : a + d; }
inline bool always(u32 w) { return w >> 26 == 18 || ((w >> 21) & 0x14) == 0x14; }

struct Func {
    u32 start, end;
    std::set<u32> code, labels;
    // true when control can run past the end of the range into whatever follows
    bool falls_out() const {
        u32 a = *code.rbegin(), w = word(a);
        return !(is_branch(w) && !(w & 1) && always(w));
    }
};

std::string F(const char* fmt, ...);
extern unsigned jobs;                     // threads to use (--jobs)
void each(size_t n, size_t grain, const std::function<void(size_t)>& f); // f(0) .. f(n - 1) on all of them, in no order: f may change only what belongs to its own number
void emit(std::string& out, const Func& f);
