import subprocess,sys
p='<workspace>/spu-work/sound/runtime/src/visibility.cpp'; good=open(p,encoding='utf-8').read(); S='<scratch>/visibility'
W=[('no room: less than','if (i && m >= room)','if (i && m > room)'),('5 % the other way','0x3F733333','0x3F7AE148'),('the last four in order','for (u32 b = 0; b < 4; b++) { const u32 i = full + b < tree.count ? full + b : full >= 4 ? full - 4 + b : tree.count; if (i < tree.count) take(i); }','for (u32 i = late; i < tree.count; i++) take(i);'),
('volumes of the same level','add(part, start);','add(part, end);'),('turned edges','turned == sun;','turned != sun;'),('fade 14','if ((s32)(detail & ~16u) <= 14)','if ((s32)(detail & ~16u) <= 13)'),('eye in the opening','0.00999999978f','0.005f'),('smaller rooms','> -1)) continue; // from outside','> 0)) continue; // from outside'),('a joined volume stays closed','close(1); walk.go(planes, n, v, 0); close(0);','walk.go(planes, n, v, 0);'),
('second view first','for (u32 q = std::size(s.b); q--;) while (s.b[q]) { k = q * 64 + 63 - (u32)_lzcnt_u64(s.b[q]);','for (u32 q = 0; q < std::size(s.b); q++) while (s.b[q]) { k = q * 64 + (u32)_tzcnt_u64(s.b[q]);')]
sh=r'C:\Program Files\Git\bin\bash.exe'
try:
    for name,a,b in W[int(sys.argv[1]):int(sys.argv[2])]:
        assert good.count(a)==1,(name,good.count(a)); open(p,'w',encoding='utf-8',newline='\n').write(good.replace(a,b))
        o=subprocess.run([sh,'-c','cd "%s"; sh build.sh | grep error; sh fz.sh 60 | grep "runs,"'%S],capture_output=True,text=True).stdout; t=subprocess.run([sh,'-c','cd "%s"; sh play.sh --set KZ_VISIBILITY_NATIVE=1 --rounds 1 | grep "of 40" | tail -1'%S],capture_output=True,text=True).stdout
        print(name,'| changed:',o.strip()[:40],'| tape:',' '.join(t.split()[4:8]),flush=True)
finally: open(p,'w',encoding='utf-8',newline='\n').write(good)
