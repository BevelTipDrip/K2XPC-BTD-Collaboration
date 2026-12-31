"""Every expression of tools/spurecomp/scalar.py against the vector instruction it stands for: writes a C++ program that compares word 0 of both for random and awkward operands.
  python3 tests/scalar/make.py > t.cpp && clang++ -std=c++20 -O1 -march=x86-64-v3 -fms-extensions -fdeclspec -Iruntime/include t.cpp && ./a.out"""
import os, random, re, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '../../tools/spurecomp'))
import spurecomp as S, scalar
from spu_isa import *
random.seed(3); class_g = type('G', (), dict(facts={}, est={}, an=type('A', (), dict(facts={}))(), p=type('P', (), dict(pic=0))(), unhandled={}, const_loads=0, constant=lambda s, a: None, addr=lambda s, a: hex(a)))
g = class_g(); expr = lambda i: S.Gen.expr1(g, i, set())
imms = {'ri7': list(range(128)), 'ri10': [0, 1, -1, 2, 15, 127, 128, 255, 256, 511, -512, -2, -128, -3] , 'ri16': [0, 1, 0x7fff, 0x8000, 0xffff, 0x1234, 0xf00f, 0xa5c3], 'ri18': [0, 1, 0x3ffff, 0x12345]}
F = {}
for n in ['il', 'ilh', 'ilhu', 'iohl', 'fsmbi']: F[n] = 'ri16'
F['ila'] = 'ri18'
for n in ['ai', 'sfi', 'andi', 'ori', 'xori', 'andhi', 'orhi', 'xorhi', 'andbi', 'orbi', 'xorbi', 'ceqi', 'cgti', 'clgti', 'ceqhi', 'ceqbi', 'mpyi', 'mpyui']: F[n] = 'ri10'
for n in ['roti', 'shli', 'rotmi', 'rotmai', 'shlqbyi', 'rotqbyi', 'rotqmbyi']: F[n] = 'ri7'
for n in ['a', 'sf', 'and', 'andc', 'or', 'orc', 'xor', 'nand', 'nor', 'eqv', 'ceq', 'cgt', 'clgt', 'ceqh', 'ceqb', 'mpy', 'mpyu', 'mpyh', 'mpys', 'xshw', 'xsbh', 'fsm', 'shl', 'rotm', 'rotma', 'rot']: F[n] = 'rr'
for n in ['mpya', 'selb']: F[n] = 'rrr'
print('#include "kz/spu_ops.h"\n#include <cstdio>\n#include <random>\nusing namespace kz; using namespace kz::spu;\nnamespace kz { void spu_fatal(const SpuContext&, uint32_t, const char*) { __builtin_trap(); } }')
print('static std::mt19937 rng(1); static uint32_t num() { static const uint32_t odd[] = {0, 1, 2, 15, 31, 32, 33, 63, 64, 0x7f, 0x80, 0xff, 0x100, 0x7fff, 0x8000, 0xffff, 0x10000, 0x7fffffff, 0x80000000, 0xffffffff, 0xffff0000, 0xff00ff00, 0x00ff00ff, 0x80808080, 0x01010101, 0xfffffffe}; uint32_t k = rng(); return k & 3 ? k & 4 ? rng() : odd[rng() % 26] : odd[rng() % 26] ^ odd[rng() % 26]; }')
print('static int wrong, checks; static void same(uint32_t x, uint32_t y, const char* what, uint32_t a, uint32_t b, uint32_t c, uint32_t t) { checks++; if (x != y && wrong++ < 20) printf("%s: %08x, vector %08x; operands %08x %08x %08x, target %08x\\n", what, x, y, a, b, c, t); }')
k = 0
for n, f in F.items():
    for v in (imms[f] if f in imms else [0]):
        i = Insn(0, 0, n, f, 4, 1, 2 if f in ('rr', 'rrr') else 0, 3 if f == 'rrr' else 0, v); e = scalar.word0(i, lambda r: f"s{r}")
        if e is None: continue
        print(f'static void t{k}() {{ for (int q = 0; q < 3000; q++) {{ uint32_t s1 = num(), s2 = num(), s3 = num(), s4 = num(); if (q % 5 == 0) s2 = s1; const uint32_t o = s4; V r1 = K(s1, num(), num(), num()), r2 = K(s2, num(), num(), num()), r3 = K(s3, num(), num(), num()), r4 = K(s4, num(), num(), num()); const uint32_t n = {e}; {expr(i)} same(n, w0(r4), "{n} {v}", s1, s2, s3, o); }} }}'); k += 1
print('int main() { _mm_setcsr(kSpuMxcsr); ' + ' '.join(f't{j}();' for j in range(k)))
print('  alignas(16) uint8_t ls[64]; for (auto& x : ls) x = (uint8_t)rng(); for (uint32_t q = 0; q < 32; q += 16) for (uint32_t n = 0; n < 64; n++) { const uint32_t v = w0(rotqby(ld(ls, q), pref(n))); same(word_at(ls, q, n), v, "word_at", q, n, 0, 0); same(part_at(ls, q, n), v, "part_at", q, n, 0, 0); if ((n & 15) <= 12) same(word(ls, q + (n & 15)), w0(rotqbyi(ld(ls, q), (int)n)), "word", q, n, 0, 0); }')
print(f'  printf("{k} forms, %d checks, %d wrong\\n", checks, wrong); return wrong != 0; }}')
