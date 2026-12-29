# where the loop's time goes: make, rows, lines
SP=r'<scratch>\particles\w01\fz\particle_vertices_fz.cpp'
v=open(SP,encoding='utf-8').read()
def rep(a,b):
    global v
    assert v.count(a)==1,(v.count(a),a); v=v.replace(a,b)
rep('namespace {\nusing F8','''#include <vector>
#include <algorithm>
static std::vector<unsigned> pb[6]; static thread_local unsigned long long pt; static void Q_(int i) { const auto n = __rdtsc(); if (i) pb[i].push_back((unsigned)(n - pt)); pt = __rdtsc(); }
struct PfEnd { ~PfEnd() { for (int i=1;i<5;i++) { auto& x=pb[i]; if (x.empty()) continue; unsigned long long s=0; for (auto e : x) s+=e; std::sort(x.begin(),x.end()); printf(" %d: mean %llu, p10 %u, p50 %u, p90 %u (%zu)\\n", i, s/x.size(), x[x.size()/10], x[x.size()/2], x[x.size()*9/10], x.size()); } } } pf_end;
namespace {
using F8''')
i=v.index('fz_batches++; if ('); v=v[:i]+'Q_(0); '+v[i:]
rep(' pen.add(s, e, std::min(s.count - i, 8u));',' Q_(1); pen.add(s, e, std::min(s.count - i, 8u));')
rep('have = (u32)(p - kept); lines(have & ~63u);','have = (u32)(p - kept); Q_(2); lines(have & ~63u); Q_(3);')
open(SP,'w',encoding='utf-8').write(v)
