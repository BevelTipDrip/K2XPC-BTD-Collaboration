# src/NAME: job_tapes.cpp and spurs.cpp with the changed runs, and visibility.cpp as it is in the checkout, or (old) as it was before this work
import re, sys, os, subprocess
S = '<scratch>'; C = '<workspace>/spu-work/animation'; R = C + '/runtime/src/'; src = open('<workspace>/kb/tools/spu/visibility/fuzz.py', encoding='utf-8').read()
def put(p, t):
    if not os.path.exists(p) or open(p, encoding='utf-8').read() != t: open(p, 'w', encoding='utf-8', newline='\n').write(t)
body = src.split("if sys.argv[1]=='on':\n")[1].split("else: s=re.sub")[0]; s = open(R + 'job_tapes.cpp', encoding='utf-8').read(); z = open(R + 'spurs.cpp', encoding='utf-8').read(); g = dict(s=s, z=z, I=S + '/fuzz.inc', re=re); exec('if 1:\n' + body, g); s, z = g['s'], g['z']
def fit(v): # lets the changed runs look at the hiders; the old version has none
    if 'Hiders hiders;' not in v: return v + '\nvoid fz_hiders(u32* to) { memset(to, 0, (32 * 13 * 4 + 1) * 4); }\n'
    a = 'Run& r = *own;'; assert v.count(a) == 1; v = v.replace(a, a + ' fz_look = &r.look;'); a = 'bool visibility(Job& j) {'; assert v.count(a) == 1; v = v.replace(a, 'const Look* fz_look;\n' + a)
    return v + '''
void fz_hiders(u32* to) { memset(to, 0, (32 * 13 * 4 + 1) * 4); if (!fz_look) return; const Hiders& h = fz_look->hiders; to[0] = h.n; for (u32 i = 0; i < h.n; i++) { u32 c = 0; for (u32 k = 0; k < h.deep[i / 8]; k++) { const Eight& e = h.side[i / 8][k]; u32 q[4]; memcpy(q, (float*)&e.a + i % 8, 4); memcpy(q + 1, (float*)&e.b + i % 8, 4); memcpy(q + 2, (float*)&e.c + i % 8, 4); memcpy(q + 3, (float*)&e.d + i % 8, 4); if (q[0] | q[1] | q[2] || q[3] != 0x3F800000) memcpy(to + 1 + i * 52 + c++ * 4, q, 16); } to[1 + i * 52 + 48] = c; } }
'''
for name in sys.argv[1:]:
    D = S + '/src/' + name; os.makedirs(D, exist_ok=True); put(D + '/job_tapes.cpp', s); put(D + '/spurs.cpp', z); put(D + '/visibility.cpp', fit(open(R + 'visibility.cpp', encoding='utf-8').read()) if name != 'old' else fit(subprocess.run(['git', '-C', C, 'show', 'fc21404:runtime/src/visibility.cpp'], capture_output=True, text=True, encoding='utf-8').stdout))
    put(D + '/visible.cpp', open(R + 'visible.cpp', encoding='utf-8').read() if name != 'old' else subprocess.run(['git', '-C', C, 'show', 'fc21404:runtime/src/visible.cpp'], capture_output=True, text=True, encoding='utf-8').stdout)
