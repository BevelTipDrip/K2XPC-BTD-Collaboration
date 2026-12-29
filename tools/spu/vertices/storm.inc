// scratch: one job on several threads at once (natively, or half of them translated): the lock of the light, the counters, the lock of the card
static u32 no_manager(SpuThread& t, u32) { return spu_word0(t.c.r[0]) & kSpuLsMask; }
static u32 some_tag(SpuThread& t, u32) { t.c.r[3] = spu_pref(5); return spu_word0(t.c.r[0]) & kSpuLsMask; }
static int storm(const std::vector<Job>& jobs) {
    const u32 T = 8, N = (getenv("KZ_STORM_N") ? atoi(getenv("KZ_STORM_N")) : 4000) / T; const bool mix = getenv("KZ_STORM_MIX"); std::vector<Stage*> st; for (u32 k = 0; k < T; k++) st.push_back(stage_new()); u32 bad = 0, lit = 0, ran = 0; u8* g = g_mem; const auto w = [&](u32 ea) { return ld32(g + ea); };
    for (u32 which = 0; which < jobs.size(); which += atoi(getenv("KZ_STORM"))) {
        const Job& j = jobs[which]; const Image m = image_of(j); current = &m; lay_out(m); SpuThread& a = stage_set(*st[0], j, nullptr); const u32 args = ls32(a, spu_word0(a.c.r[3]) + 0x20) & ~15u, sys = ls32(a, args), cam = ls32(a, args + 4), obj = w(sys + 0x14), lock = w(cam + 0x134), to = w(w(sys + 4) + 0x64); lit += g[w(sys + 0x10) + 0x9EC] != 0;
        u32 size = 0; for (const u8* p = j.tape.data(), * e = p + j.tape.size(); p + 16 <= e;) { u32 h[4]; memcpy(h, p, 16); if (h[0] == 5) size += h[3]; p += 16 + h[3]; } std::vector<u8> right(size);
        a.ext = some_tag; a.res_ea = 0; a.c.mem = nullptr; st32(g + obj + 0x200, 1); st32(g + lock + 4, 9); spu_run(a.c, *j.program, j.base, j.target, j.ret); memcpy(right.data(), g + to, size); memset(g + to, 0x33, size);
        st32(g + obj + 0x200, 1); st32(g + obj + 0x220, N * T + 5); st32(g + lock, 0xAAAAAAAA); st32(g + lock + 4, N * T); st32(g + lock + 8, 0x12345678); st32(g + sys + 0x20, 2); std::atomic<u32> go{ 0 }, native_n{ 0 }, early{ 0 }; std::vector<std::thread> th;
        for (u32 k = 0; k < T; k++) th.emplace_back([&, k] { SpuThread& t = stage_set(*st[k], j, nullptr); t.res_ea = 0; t.c.mem = nullptr; t.ext = no_manager; const SpuVec r3 = t.c.r[3]; go++; while (go < T) _mm_pause(); for (u32 n = 0; n < N; n++) { if (w(lock) != 0xAAAAAAAA) early++; if (mix && k & 1) { SpuThread& u = stage_set(*st[k], j, nullptr); u.ext = some_tag; u.res_ea = 0; u.c.mem = nullptr; spu_run(u.c, *j.program, j.base, j.target, j.ret); continue; } t.c.r[3] = r3; if (native::job(t, *j.program, j.base, j.target)) native_n++; } });
        for (auto& t : th) t.join(); u32 off = 0; for (u32 i = 0; i < size; i++) off += g[to + i] != right[i]; ran++;
        const bool ok = w(obj + 0x200) == 1 && w(obj + 0x220) == 5 && w(lock) == 0x12345678 && w(lock + 4) == 0 && w(sys + 0x20) == 0 && off <= 14 && !early && native_n == (mix ? N * T / 2 : N * T); if (!ok && bad++ < 6) printf("storm, job %u: %u natively, light's lock %u, counter %u, lock %08X %u, state %u, %u bytes off, %u early\n", which, native_n.load(), w(obj + 0x200), w(obj + 0x220), w(lock), w(lock + 4), w(sys + 0x20), off, early.load());
    }
    printf("storm: %u jobs (%u lit), %u times each on %u threads%s: %u wrong\n", ran, lit, N * T, T, mix ? ", every second one translated" : "", bad); return 0;
}
