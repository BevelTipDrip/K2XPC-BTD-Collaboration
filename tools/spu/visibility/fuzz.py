import sys,re
R='<workspace>/spu-work/sound/runtime/src/'; I='<scratch>/visibility/fuzz.inc'
p=R+'job_tapes.cpp'; s=open(p,encoding='utf-8').read(); q=R+'spurs.cpp'; z=open(q,encoding='utf-8').read()
if sys.argv[1]=='on':
    if '/*DBG*/' not in s:
        a="int play(int argc, char** argv) {"; s=s.replace(a,'/*DBG*/\n}\nvoid stage_help(Stage& g, u32 n); void stage_task(Stage& g, const job_tapes::Job& j, bool part, bool& bare); void stage_rest(Stage& g);\nnamespace job_tapes {\n#include "%s"\n/*DBG*/\n'%I+a)
        b="    static const bool cold ="; assert s.count(b)==1
        s=s.replace(b,"/*DBG*/ if (const char* e = getenv(\"TAPE_HELP\")) stage_help(*stage, atoi(e)); if (const char* e = getenv(\"TAPE_FUZZ\")) return fz::run(jobs, stage, (u32)atoi(e)); /*DBG*/\n"+b)
        d="                if (wrong++ || !s.say.empty()) continue; char b[96]; snprintf(b, sizeof b, \" leaves"; assert s.count(d)==1
        s=s.replace(d,'/*DBG*/ if (getenv("TAPE_ALL")) printf("job %u: %08X is %08X, not %08X, before %08X%s\\n", s.jobs - 1, ea + (i & ~3u), ld32((u8*)g + (i & ~3u)), ld32((u8*)l.d + (i & ~3u)), m.before.contains(ea) ? ld32((u8*)m.before.at(ea).d + (i & ~3u)) : 0, m.moved.contains(ea) ? " moved" : ""); /*DBG*/\n'+d)
        c="        if (least < 1e9) { s.us += least; s.first += first; s.timed++; }"; assert s.count(c)==1
        s=s.replace(c,'/*DBG*/ if (getenv("TAPE_TIMES")) printf("time %u %.2f %.2f\\n", s.jobs - 1, least, first); /*DBG*/\n'+c)
    if '/*DBG*/' not in z:
        a="static void run_policy(Worker& me, u32 wid) {"; assert z.count(a)==1
        z=z.replace(a,'''/*DBG*/
#include <thread>
void stage_help(Stage& g, u32 n) { for (u32 k = 0; k < n; k++) std::thread([&g, k] { auto* w = new Worker; w->in = &g.in; w->index = k + 1; for (;;) { u32 a, c; if (Shared* j = g.in.sights.any() ? g.in.sights.take(a, c) : nullptr) { sights_cast(*w, j->what, a, c, true); Shares::done(*j); } else _mm_pause(); } }).detach(); }
/*DBG*/
'''+a)
        b='static void CALLBACK task_fiber(void* p) {'; assert z.count(b)==1
        z=z.replace(b,'''/*DBG*/
void stage_task(Stage& g, const job_tapes::Job& j, bool part, bool& bare) { // the run as run_taskset begins it: its image from an ELF at 60000000, everything in the local store upside down before
    SpuThread& s = *g.w.spu; const u32 E = 0x60000000, set = (u32)ld64((u8*)j.ls.data() + LS_TASKSET + 0xB8), id = ld32((u8*)j.ls.data() + LS_TASKSET + 0xD4); u8* e = P(E); alignas(16) u8 args[16]; _mm_store_si128((__m128i*)args, _mm_shuffle_epi8(j.c.r[3], _mm_setr_epi8(15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0)));
    memset(e, 0, 0x200); st32(e + 24, 0x3078); st32(e + 28, 0x40); st16(e + 44, 2); auto seg = [&](u32 k, u32 o, u32 va, u32 fs, u32 ms) { u8* p = e + 0x40 + k * 32; st32(p, 1); st32(p + 4, o); st32(p + 8, va); st32(p + 16, fs); st32(p + 20, ms); }; seg(0, 0x1000, 0x3000, 0xb7b0, 0xb7b0); seg(1, 0, 0xe800, 0, 0x36f40 - 0xb800); memcpy(e + 0x1000, j.ls.data() + 0x3000, 0xb7b0);
    g.in.ea = (u32)ld64((u8*)j.ls.data() + LS_SPURS); g.w.num = 0; static Taskset ts; ts.ea = set; u8* info = P(set + T_INFO + id * T_INFO_SIZE); memcpy(info, args, 16); st64(info + 16, E); for (u32 i = 0; i < kSpuLsSize; i++) s.ls[i] = 0x7E; u32 entry; const SpuProgram* p; bare = false; const auto line = s.line_stored; task_load(s, g.w, 0, ts, id, entry, p, part ? &bare : nullptr); s.watch_line = 0; s.line_stored = nullptr; (void)line; if (entry != 0x3078 || strcmp(p->name, "elf13")) kz_log("another program"); s.c.program = p; s.owner = &g.w; }
void stage_rest(Stage& g) { task_image(*g.w.spu, P(0x60000000)); }
/*DBG*/
'''+b)
else: s=re.sub(r"/\*DBG\*/.*?/\*DBG\*/\n","",s,flags=re.S); z=re.sub(r"/\*DBG\*/.*?/\*DBG\*/\n","",z,flags=re.S)
open(p,'w',encoding='utf-8',newline='\n').write(s); open(q,'w',encoding='utf-8',newline='\n').write(z)
