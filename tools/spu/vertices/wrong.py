# deliberate mistakes in the scratch copy: does the test with changed jobs find each?
import os,subprocess,sys
S=os.path.dirname(os.path.abspath(__file__)); SP=S+r'\particle_vertices_fz.cpp'
M=[('sign of the way in the picture','k(-1), k(1)); V3 a, b;','k(1), k(-1)); V3 a, b;'),
('far fading from the wrong end','k(1) - part(d[2], d[3], s.far_part[1])','k(1) - part(d[1], d[3], s.far_part[1])'),
('shade constant','k(0.799999952f)','k(0.8f)'),
('last key of a curve','i < 8; i++) { go = both','i < 7; i++) { go = both'),
('side the other way','unit(cross(unit(v), unit(v3(s.eye) - at)))','unit(cross(unit(v3(s.eye) - at), unit(v)))'),
('too short for a direction not noticed','void has_none(N square, const V3& v) { if constexpr (!N::EXACT)','void has_none(N square, const V3& v) { if constexpr (false)'),
('out of bounds not noticed','void within(N x, float most) { if constexpr (!N::EXACT)','void within(N x, float most) { if constexpr (false)'),
('-0','return bits(_mm256_add_ps(a.v, _mm256_setzero_ps())); }','return bits(a.v); }'),
('threshold of turning round','above(k(.25f), number)','above(k(.2501f), number)'),
('not seen','size * k(-2)','size * k(-2.01f)'),
('lock','ea_lock',''),
('middle of the box','* k(s.dim), k(.5f), k(.5f)','* k(s.dim), k(.5f), k(.5001f)'),
('light from above','if (s.from_above > 0)','if (s.from_above > 1)'),
('fma as two steps','l = fma(h(8), b8, l);','l = h(8) * b8 + l;'),
('w too near 0 in the picture','_mm256_set1_ps(0x1p-10f), _CMP_NGT_UQ)','_mm256_set1_ps(0), _CMP_LT_OQ)')]
b=open(S+r'\build.py',encoding='utf-8').read()
for i,(n,x,y) in enumerate(M):
    if x=='ea_lock': x,y='if (count(j, lock + 4, ~0u) == 1)','if (count(j, lock + 4, ~0u) == 2)'
    open(S+r'\one.py','w',encoding='utf-8').write('v=open(%r,encoding="utf-8").read()\nassert v.count(%r)==1, %r\nopen(%r,"w",encoding="utf-8").write(v.replace(%r,%r))\n'%(SP,x,n,SP,x,y))
    open(S+r'\build_wrong.py','w',encoding='utf-8').write(b.replace('q=lambda t:','exec(open(S+r"\\one.py").read())\nq=lambda t:',1))
    r=subprocess.run([sys.executable,'-B',S+r'\build_wrong.py'],capture_output=True,text=True)
    if r.returncode: print(n,'BUILD',(r.stdout+r.stderr)[-400:]); continue
    o=subprocess.run([r'C:\Program Files\Git\bin\bash.exe',S.replace('\\','/')+'/fz.sh','6000',str(i*7000)],capture_output=True,text=True,encoding='utf-8',errors='replace').stdout
    print('%-45s'%n,[l for l in o.split('\n') if l.startswith('fuzz')][:1])
