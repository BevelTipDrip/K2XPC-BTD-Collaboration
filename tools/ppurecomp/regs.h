// Sets of registers and the analysis in regs.cpp.
#pragma once
#include "emit.h"
#include <initializer_list>
constexpr u32 LR = 128, CTR = 129, CA = 130, NREGS = 131, NONE = ~0u; // 0-31 r, 32-63 f, 64-95 v, 96-127 condition bits
struct B {
    u64 w[3]{};
    static B of(std::initializer_list<u32> l) { B s; for (u32 r : l) s.add(r); return s; }
    void add(u32 r) { w[r >> 6] |= 1ull << (r & 63); } void del(u32 r) { w[r >> 6] &= ~(1ull << (r & 63)); } bool has(u32 r) const { return w[r >> 6] >> (r & 63) & 1; } bool any() const { return w[0] | w[1] | w[2]; }
    B operator|(const B& o) const { return { { w[0] | o.w[0], w[1] | o.w[1], w[2] | o.w[2] } }; } B operator&(const B& o) const { return { { w[0] & o.w[0], w[1] & o.w[1], w[2] & o.w[2] } }; } B operator-(const B& o) const { return { { w[0] & ~o.w[0], w[1] & ~o.w[1], w[2] & ~o.w[2] } }; }
    B& operator|=(const B& o) { return *this = *this | o; } bool operator==(const B&) const = default;
};
std::string names(B s);
std::string plain_text(u32 a);                      // emit.cpp: the statement for a plain instruction, on the context
void regs_add(u32 start, const Func& f, bool taken); // taken: its address is in a descriptor, so anybody may call it
void regs_import(u32 stub, bool returns);
void regs_entry(u32 fn);                            // where the program starts: nobody cares what it leaves behind
void regs_also_reads(u32 fn, u32 reg);              // a hook in the runtime looks at this register too
void regs_solve();
void regs_poison();                                 // for tests: what nobody should read holds nonsense
bool regs_emit(std::string& out, const Func& f);    // false: one of the routines that switch stacks, which work on the context
