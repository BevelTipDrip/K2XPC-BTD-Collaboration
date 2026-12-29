import re,sys
SP=r'<scratch>\particles\w01\fz\particle_vertices_fz.cpp'
v=open(SP,encoding='utf-8').read()
def rep(a,b):
    global v
    assert v.count(a)==1,(v.count(a),a); v=v.replace(a,b)
rep('namespace {\nusing F8','''#include <vector>
#include <algorithm>
static unsigned long long pf[8]; static std::vector<std::vector<unsigned long long>> pfc(8), pfh(8); static int pf_guard=0; static inline void P_(int i){ pf[i]=__rdtsc(); }
struct PfEnd { ~PfEnd() { for (auto* w : { &pfc, &pfh }) { printf(w == &pfc ? "first: " : "later: "); for (int i=1;i<7;i++) { auto& x=(*w)[i]; if (x.empty()) continue; unsigned long long s=0; for (auto e : x) s+=e; std::sort(x.begin(),x.end()); printf(" %d: %llu/%llu", i, s/x.size(), x[x.size()/2]); } printf("  (%zu)\\n", (*w)[1].size()); } } } pf_end;
namespace {
using F8''')
rep('System s; if (!known(j, s)) return false; work(j, s); return true;','System s; P_(0); if (!known(j, s)) return false; P_(1); work(j, s); P_(6); if (j.t.guard) pf_guard=1; else if (!line_others) { auto& w = pf_guard ? pfc : pfh; pf_guard=0; for (int i=1;i<7;i++) w[i].push_back(pf[i]-pf[i-1]); } else pf_guard=0; return true;')
rep('j.manager(0x44, { j.context + 0x44, 0x44 }); ','j.manager(0x44, { j.context + 0x44, 0x44 }); P_(2); ')
rep('if (s.lit) light(j, s); ','if (s.lit) light(j, s); P_(3); ')
rep('    pen.end(); ','    P_(4); pen.end(); ')
rep('j.unread(s.to + all, size - all); ','j.unread(s.to + all, size - all); P_(5); ')
open(SP,'w',encoding='utf-8').write(v)
