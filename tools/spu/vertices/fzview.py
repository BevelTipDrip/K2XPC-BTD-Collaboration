p=r'<scratch>\particles\w01\fz\fuzz.inc'; s=open(p).read()
a='if (z.P(30)) z.w(lock + 4, 1 + z.R(3)); }'
if 'how_' not in s:
    assert s.count(a)==1
    s=s.replace(a,'if (z.P(30)) z.w(lock + 4, 1 + z.R(3)); if (z.P(10)) { const u32 how_ = z.R(4); for (u32 i = 0; i < 4; i++) z.tame(cam + 0xBC + i * 16, how_ == 0 ? 0.f : how_ == 1 ? z.F(-1e-4f, 1e-4f) : how_ == 2 ? z.F(-1e-30f, 1e-30f) : z.F(-2, 2)); } }')
    open(p,'w').write(s)
