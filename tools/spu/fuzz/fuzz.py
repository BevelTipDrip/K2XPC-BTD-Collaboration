# scratch: changed jobs; the translated program's result is the measure, not the tape
p='<workspace>/spu-work/sound/runtime/src/job_tapes.cpp'; s=open(p,encoding='utf-8').read()
def rep(a,b,n=1):
    global s
    assert s.count(a)==n,(s.count(a),a); s=s.replace(a,b)
rep("static u32 steps; static void guard(u32 ea, u32 size) {", """static u32 steps; static Image* wide_; static u8* page_at(u32 ea); static void guard(u32 ea, u32 size) { if (wide_) { for (u32 l = ea & ~127u; l < ea + size; l += 128) if (!wide_->before.contains(l) && !wide_->after.contains(l)) { if (l < 0x10000 || l >= 0xF0000000) { strange = l; throw Left(); } Line& b = wide_->before[l]; u8* g = page_at(l); for (u32 i = 0; i < 128; i++) { const u32 h = (l + i) * 2654435761u; static const bool twenty = getenv("KZ_REVERB_NATIVE"); b.set(i, twenty ? (i & 3) == 0 ? (u8)(0x3C | (h >> 20 & 0x81)) : (u8)(h >> 24) : (i & 15) == 0 ? (h >> 20 & 0x4F) : (u8)(h >> 24)); g[i] = b.d[i]; } } return; }""")
rep("int play(int argc, char** argv) {", open('<scratch>/mutate.inc').read() + "\nint play(int argc, char** argv) { if (getenv(\"FUZZ\")) return fuzz(argc, argv);")
rep("#include <algorithm>", "#include <algorithm>\n#include <bit>\n#include <random>")
open(p,'w',encoding='utf-8',newline='\n').write(s)
