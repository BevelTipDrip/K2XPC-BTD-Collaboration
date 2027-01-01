"""card_look (gpu/state.cpp, KZ_AHEAD_TIGHT) with made-up frames: takes the function out of the source, builds it alone and plays cases. py -3.14 aheadtest.py <path of runtime/src/gpu/state.cpp> ; needs clang++ (or CXX). Made 2026-12-31."""
import os, re, subprocess, sys, tempfile
s = open(sys.argv[1], encoding='utf-8').read()
i = s.index('static void card_look(u64 now) {')
f = s[i:s.index('\n}\n', i) + 3]
src = r'''
#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
using u64=uint64_t; using u32=uint32_t; std::atomic<u32> kz_refresh_ns{12500000}, kz_beat_blank{12500000}, kz_beat_count{1}; std::atomic<bool> kz_card_tight{false}; u64 stat_gpu_ns; static u64 T=1000000000;
static void kz_log(const char* f,...){ char b[200]; va_list a; va_start(a,f); vsnprintf(b,200,f,a); va_end(a); printf("      %6.1f s  %s\n",T/1e9-1,b); }
''' + f + r'''
static void play(double seconds,double share,double ms=12.5){ kz_beat_blank=(u32)(ms*1e6); for(u64 e=T+(u64)(seconds*1e9);T<e;){ T+=(u64)(ms*1e6); stat_gpu_ns+=(u64)(share*ms*1e6); card_look(T);} }
static int bad; static void is(bool want,const char* what){ const bool ok=kz_card_tight==want; bad+=!ok; printf("%s  %s: %d ahead\n",ok?"ok   ":"WRONG",what,kz_card_tight?2:1); }
int main(){ play(10,.60); is(false,"10 s at 60 %"); play(1.5,.75); is(false,"1.5 s at 75 %: not yet"); play(2,.75); is(true,"3.5 s at 75 %"); play(60,.66); is(true,"a minute at 66 %: between the lines, stays"); play(25,.50); is(true,"25 s at 50 %: not yet"); play(3,.75); play(25,.50); is(true,"a heavy moment begins the half minute anew");
 play(10,.50); is(false,"35 s at 50 %: back"); play(2.2,.90); is(true,"2.2 s at 90 %: at once"); play(40,.35,33.3); is(false,"a cut scene at 30 a second, 40 s"); play(3.5,.75); is(true,"and play again"); kz_refresh_ns=0; play(1,.75); is(false,"no screen to keep to"); play(20,.95); is(false,"and none later"); kz_refresh_ns=12500000; play(4,.95); is(true,"the screen is known again"); T+=20000000000ull; play(.5,.2); is(true,"20 s without a frame (loading)"); play(5,.5); is(true,"and after it"); printf("%d wrong\n",bad); return bad; }
'''
d = tempfile.mkdtemp(); p = os.path.join(d, 'a.cpp'); exe = os.path.join(d, 'a.exe'); open(p, 'w', encoding='utf-8').write(src)
r = subprocess.run([os.environ.get('CXX', 'clang++'), '-std=c++20', '-O1', p, '-o', exe], capture_output=True, text=True)
if r.returncode: sys.exit(r.stderr[:3000])
sys.exit(subprocess.run([exe], env=dict(os.environ, KZ_AHEAD_TIGHT='70')).returncode)
