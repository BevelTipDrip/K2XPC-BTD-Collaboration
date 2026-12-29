import sys,re
p='runtime/src/job_tapes.cpp'; s=open(p,encoding='utf-8').read()
CODE=r'''/*DBG*/
static u64 fz; static u32 fr(u32 n) { fz ^= fz << 13; fz ^= fz >> 7; fz ^= fz << 17; return n ? (u32)((fz >> 11) % n) : 0; }
static void fuzz_commit(u32 ea, u32 size) { for (u32 l = ea & ~4095u; l < ea + size; l += 4096) page_at(l); }
static u32 G(u32 ea) { return ld32(g_mem + ea); } static u32 H(u32 ea) { return ld16(g_mem + ea); }
static u32 fcount[64]; static const char* const fname[] = { "fade", "own", "how", "ask", "plus", "noindex", "range", "kinds", "setting", "colours", "lit", "placed", "list", "reloc", "stream2", "eightrows", "half", "none", "view", "name", "indextype", "figure", "video", "wait", "kept" };
static u32 f_label, f_step, f_every, f_looks; static bool f_wait; static void fuzz_others(u32 ea, u32) { if (f_wait && (ea & ~127u) == (f_label & ~127u) && ++f_looks % f_every == 0) st32(g_mem + f_label, G(f_label) + f_step); }
static std::vector<std::pair<u32, u32>> f_kept; static std::vector<u8> f_new, f_seen;
static void fuzz_keep() { if (f_kept.empty()) return; before::begin(1, 0); size_t o = 0; for (auto [a, n] : f_kept) { before::keep(a, n); memcpy(g_mem + a, &f_new[o], n); o += n; } }
static std::vector<u8> fuzz_kept() { std::vector<u8> v; if (f_kept.empty()) return v; for (auto [a, n] : f_kept) { const size_t o = v.size(); v.resize(o + n); before::show_kept(&v[o], a, n); } before::end(); return v; }
static void hit0(u32 k) { fcount[k]++; }
static void fuzz_memory(Job& j, int& half) { // the memory is laid out; change it
    u8* a = &j.ls[0x2780]; const u32 list = ld32(a), n = ld32(a + 4), P = ld32(a + 8) & ~15u, D = ld32(a + 12); half = 0;
    { const u32 t = G(D + 8), c = G(G(D + 0x18)); for (u32 i = 0; i < G(D); i++) { page_at(t + i * 4); st32(g_mem + t + i * 4, c); } } // all blocks free
    f_wait = false; if (!fr(3)) { hit0(23); const u32 t = G(D + 8), l = G(D + 0x18), c = G(l); f_wait = true; f_label = l; f_step = 1 + fr(60); f_every = 1 + fr(3); f_looks = 0; for (u32 i = 0; i < G(D); i++) st32(g_mem + t + i * 4, c + 20 + fr(400)); if (!fr(3)) { const u32 q = G(D + 0x24); page_at(q); st32(g_mem + q, fr(2)); } if (!fr(3)) st32(g_mem + D + 0x54, G(D + 0x50) + fr(3)); }
    const u32 much = 1 + fr(12);
    std::unordered_map<u32, u32> mesh; // meshes: their kinds move together with the masks of the records
    auto hit = [&](u32 k) { fcount[k]++; return true; };
    for (u32 i = 0; i < n; i++) { const u32 r = G(list + i * 4); if (!r) break; const u32 m = G(r + 0xE0); if (!there[r >> 12] || !there[(r + 0xEF) >> 12]) continue;
        if (!fr(much) && m && there[m >> 12] && there[(m + 0x8F) >> 12] && current->before.contains(m & ~127u)) {
            u32 seed; if (auto q = mesh.find(m); q != mesh.end()) seed = q->second; else { seed = fr(16); mesh[m] = seed; const u32 e = m + 0x14 + G(m + 0x14), c = G(m + 0xC) >> 29; for (u32 x = 0; x < c; x++) { u8& k = g_mem[e + x * 0x1C + 0x1A]; if (k >= 3) k = 3 + (k - 3 + seed) % 15; } }
        }
    }
    for (u32 i = 0; i < n; i++) { const u32 r = G(list + i * 4); if (!r) break; const u32 m = G(r + 0xE0); if (!there[r >> 12] || !there[(r + 0xEF) >> 12]) continue; const bool drawn = m && there[m >> 12] && there[(m + 0x8F) >> 12] && current->before.contains(m & ~127u);
        if (auto q = mesh.find(m); q != mesh.end() && q->second && drawn) { u32 v = G(r + 0xC0), o = v & 4; for (u32 k = 3; k < 18; k++) if (v >> k & 1) o |= 1u << (3 + (k - 3 + q->second) % 15); st32(g_mem + r + 0xC0, o); hit(7); }
        if (fr(much)) continue;
        if (!fr(3)) g_mem[r + 0xB4] = (u8)(fr(32) << 3 | (g_mem[r + 0xB4] & 7)), hit(0); if (!fr(3)) g_mem[r + 0xB7] ^= 2, hit(1); if (!fr(2)) st32(g_mem + r + 0xB8, (G(r + 0xB8) & ~7u) | fr(8)), hit(2);
        if (!fr(3)) st32(g_mem + r + 0xEC, fr(4) ? fr(0x400) : 0x807), hit(3); if (!fr(3)) st32(g_mem + r + 0xDC, fr(3) ? fr(100000) : 0), hit(4); if (!fr(6)) st32(g_mem + r + 0xD0, 0), hit(5);
        if (!fr(4)) { const u32 f = fr(5000); st32(g_mem + r + 0xD4, f); st32(g_mem + r + 0xD8, f + (fr(3) ? fr(3000) : fr(5) * 256)); hit(6); } if (!fr(4)) st32(g_mem + r + 0xC4, fr(7)), hit(21);
        if (!fr(4) && G(r + 0xC8)) st32(g_mem + r + 0xCC, fr(2) ? 0 : G(r + 0xC8)), hit(14); if (const u32 x = G(r + 0xD0); x && !fr(6) && there[x >> 12]) { st32(g_mem + x + 0xC, fr(5)), hit(20); if (!fr(3)) st32(g_mem + x + 0x1C, 0xC0000000 + fr(0xF000000)), hit(22); }
        for (u32 o : { 0xC8u, 0xCCu }) if (const u32 x = G(r + o); x && !fr(8) && there[x >> 12] && there[(x + 0x8F) >> 12]) st32(g_mem + x + 0x64, 0xC0000000 + fr(0xF000000)), hit(22);
        if (!drawn) continue; const u32 c = G(m + 0xC) >> 29, e0 = m + 0x14 + G(m + 0x14), T = G(m + 0x10);
        for (u32 x = 0; x < c; x++) { const u32 e = e0 + x * 0x1C, S = T + x * 0x30, vp = G(e), fp = G(e + 4), q = G(e + 0x14); if (!there[S >> 12] || !vp || !fp || !q || !current->before.contains(vp & ~127u) || !current->before.contains(fp & ~127u) || !current->before.contains(q & ~127u)) continue; // (only what is loaded on the tape)
            if (!fr(3)) st32(g_mem + S, fr(2) ? G(S) ^ 1u << fr(32) : (u32)fz & 0xFFFFFFFF), hit(8); if (!fr(4)) st16(g_mem + S + 4, (u16)fr(65536)), hit(9);
            const u32 nv = H(vp + 0xC), nf = H(fp + 0xC); auto V = [&] { return nv ? 1 + fr(nv) : 0; }; auto F = [&](u32 rows) -> u32 { for (int tries = 0; tries < 12 && nf; tries++) { const u32 z = fr(nf); if (H(fp + H(fp + 0x12) + z * 12 + 6) >= rows) return z + 1; } return 0; };
            const u32 L = q + (G(q + 0x14) & 0xFFFFFF), M = q + (G(q + 0x10) & 0xFFFFFF); if (!there[L >> 12] || !there[M >> 12]) continue;
            if (!fr(3)) { hit(10); for (u32 o : { 0u, 4u, 8u, 12u, 0x10u, 0x14u, 0x18u, 0x1Cu, 0x20u, 0x30u }) if (!fr(3)) st32(g_mem + L + o, !fr(3) ? 0 : o == 0 || o == 0x1C ? 1 + fr(16) : o == 0x14 || o == 0x30 ? V() : F(o == 0x10 ? 4 : 1)); }
            if (!fr(3)) { hit(11); for (u32 o = 0; o < 0x38; o += 4) if (!fr(3)) st32(g_mem + M + o, !fr(3) ? 0 : o == 0x1C || o == 0x20 || o == 0x24 || o == 0x28 || o == 0x30 || o == 0x34 ? F(4) : o == 0x2C ? F(1) : V()); }
            if (const u32 z = G(e + 8); z && current->before.contains(z & ~127u) && !fr(3)) { const u32 stop = z + G(z); for (u32 at = z + 4; at < stop;) { const u32 h_ = G(at), words = h_ >> 16; if (!words) { if (!fr(6) && stop - at > 0x90 && nv) { const u32 all = (stop - at - 4) / 4; st32(g_mem + at, all << 16 | V()); hit(15); at = stop; continue; } if (!fr(4)) st32(g_mem + at, 1 + fr(16)), hit(12); at += 0x24; continue; }
                if (!fr(4)) { const u32 rows = (words + 3) >> 2; st32(g_mem + at, words << 16 | (fr(2) && F(rows) ? 0x8000 | F(rows) : V())); if (!(G(at) & 0xFFFF)) st32(g_mem + at, h_); hit(12); }
                if (!fr(2) && stop - at > 0x90 && nv) { const u32 all = (stop - at - 4) / 4; st32(g_mem + at, all << 16 | V()); hit(15); at = stop; continue; } at += 4 + words * 4; } }
            if (!fr(20)) { const u32 c_ = vp + H(vp + 0x16), k = H(c_), u = c_ + H(c_ + 0x12); if (k > 8) { const u32 list_ = u + (k - 1) * 16; st16(g_mem + c_ + 0x14, (u16)(1 + fr(3))); st16(g_mem + c_ + 0x10, (u16)(list_ - c_)); for (u32 y = 0; y < 4; y++) st16(g_mem + list_ + y * 2, (u16)(fr(k - 1) * 16)); st16(g_mem + c_ + 2, (u16)fr(300)); hit(13); } }
            if (!fr(30)) st32(g_mem + vp, G(vp) ^ fr(4)), hit(19);
        }
    }
    if (!fr(3)) { st32(g_mem + P + 0x490, fr(3)); st32(g_mem + P + 0x410, fr(2000)); st32(g_mem + P + 0x414, fr(2000)); st32(g_mem + P + 0x418, fr(4000)); hit(18); } if (!fr(3)) st32(g_mem + P + 0x474, (u32)fz);
    f_kept.clear(); f_new.clear(); if (!fr(3)) { hit0(24); std::vector<u32> lines; for (auto& [l, q] : current->before) if (l >= 0x21A00000 && l < 0x40000000 && !current->moved.contains(l) && l != (P & ~127u)) lines.push_back(l); std::sort(lines.begin(), lines.end()); const u32 most_ = 1 + fr(600); for (u32 i = 0; i < most_; i++) { const u32 l = lines[fr((u32)lines.size())], o = fr(32) * 4, n_ = std::min(4 + fr(16) * 4, 128 - o); f_kept.push_back({ l + o, n_ }); for (u32 k = 0; k < n_; k++) f_new.push_back((u8)fr(256)); } }
    if (!fr(4)) { const u32 parts = 2 + fr(3); half = (int)((1 + fr(parts)) << 8 | parts); hit(16); } if (!fr(25)) { st32(a + 8, ld32(a + 8) | 1); j.c.r[3] = _mm_or_si128(j.c.r[3], _mm_set_epi32(0, 0, 1, 0)); hit(17); }
}
static int plain(std::vector<Job>& jobs, Stage* stage, u32 rounds) { // times without the replay of what others did; all blocks are free
    double sum[2][2] = {}; for (Job& j : jobs) { const Image m = image_of(j); current = &m; for (u32 how = 0; how < 2; how++) { double least = 1e9; for (u32 k = 0; k < rounds; k++) { lay_out(m); u8* a = &j.ls[0x2780]; const u32 D = ld32(a + 12), t_ = G(D + 8), c = G(G(D + 0x18)); for (u32 i = 0; i < G(D); i++) { page_at(t_ + i * 4); st32(g_mem + t_ + i * 4, c); }
        for (u32 i = 0; i < G(D); i++) fuzz_commit(G(D + 12) + i * G(D + 4), G(D + 4)); if (!k) out_of_cache(m); SpuThread& t = stage_set(*stage, j, &m.answers); t.res_ea = 0; t.c.mem = g_mem; if (getenv("PLAIN_KEPT")) { t.c.mem = nullptr; t.before = before::READS; before::begin(1, 0); std::vector<u32> L; for (auto& [l, q] : m.before) if (l >= 0x21A00000 && l < 0x40000000) L.push_back(l); fz = 88172645463325252ull; for (u32 i = 0; i < (u32)atoi(getenv("PLAIN_KEPT")); i++) before::keep(L[fr((u32)L.size())] + fr(8) * 16, 16); } const auto t0 = std::chrono::steady_clock::now(); if (how) native_job(t, j); else spu_run(t.c, *j.program, j.base, j.target, j.ret); const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count(); t.before = 0; before::end(); if (!k) sum[how][1] += us; least = std::min(least, us); } sum[how][0] += least; } }
    printf("plain: translated %.1f, cold %.1f; native %.1f, cold %.1f us a run\n", sum[0][0] / jobs.size(), sum[0][1] / jobs.size(), sum[1][0] / jobs.size(), sum[1][1] / jobs.size()); return 0;
}
static int fuzz(std::vector<Job>& jobs, Stage* stage, u32 rounds) { if (getenv("FUZZ_PLAIN")) return plain(jobs, stage, rounds);
    u32 bad = 0, runs = 0, left = 0; std::unordered_map<u32, std::vector<u8>> was, theirs;
    for (u32 round = 0; round < rounds; round++) for (Job& orig : jobs) {
        const u32 number_ = round * 1000 + (u32)(&orig - jobs.data()); if (const char* one_ = getenv("FUZZ_ONE"); one_ && atoi(one_) != (int)number_) continue; fz = number_ * 0x9E3779B97F4A7C15ull + 88172645463325252ull; for (int i = 0; i < 8; i++) fr(1);
        Job j = orig; const Image m = image_of(j); current = &m; lay_out(m); int half; fuzz_memory(j, half); std::vector<u32> pages; for (u32 k = 0x10000 >> 12; k < (1u << 20); k++) if (there[k]) pages.push_back(k); was.clear(); for (u32 k : pages) was[k].assign(g_mem + ((u64)k << 12), g_mem + ((u64)k << 12) + 4096);
        fcount[63]++; std::vector<std::pair<u32, u32>> unread; native::Job::leftovers = &unread; bool ok = true;
        { SpuThread& t = stage_set(*stage, j, &m.answers); t.half = half; t.res_ea = 0; t.c.mem = nullptr; t.guard = fuzz_commit; t.others = line_others = fuzz_others; if (!f_kept.empty()) t.before = before::READS; fuzz_keep(); f_looks = 0; spu_run(t.c, *j.program, j.base, j.target, j.ret); t.guard = nullptr; t.half = 0; t.before = 0; t.others = line_others = nullptr; f_seen = fuzz_kept(); }
        std::vector<u32> pages2; for (u32 k = 0x10000 >> 12; k < (1u << 20); k++) if (there[k]) pages2.push_back(k); theirs.clear(); for (u32 k : pages2) { u8* g = g_mem + ((u64)k << 12); theirs[k].assign(g, g + 4096); if (auto w = was.find(k); w != was.end()) memcpy(g, w->second.data(), 4096); else memset(g, 0, 4096); }
        { SpuThread& t = stage_set(*stage, j, &m.answers); t.half = half; t.res_ea = 0; outside = 0; line_others = f_wait ? fuzz_others : nullptr; t.others = fuzz_others; if (!f_kept.empty()) t.before = before::READS; fuzz_keep(); f_looks = 0; const int r = native_job(t, j); t.half = 0; t.before = 0; t.others = line_others = nullptr; if (fuzz_kept() != f_seen) { printf("fuzz %u: what is kept differs\n", number_); ok = false; bad++; } if (r < 0) { printf("fuzz %u: %s %08X, which the program did not\n", number_, outside_put ? "writes" : "reads", outside); bad++; ok = false; } else if (!r) left++; }
        runs++; if (!ok) continue; for (auto [a, n] : unread) for (u32 i = 0; i < n; i++) if (auto q = theirs.find((a + i) >> 12); q != theirs.end()) g_mem[a + i] = q->second[(a + i) & 4095];
        u32 d = 0; for (u32 k : pages2) { const u8 *g = g_mem + ((u64)k << 12), *o = theirs[k].data(); if (!memcmp(g, o, 4096)) continue; for (u32 i = 0; i < 4096; i += 4) if (memcmp(g + i, o + i, 4)) { if (d++ < (getenv("FUZZ_ONE") ? 40u : 1u)) printf("fuzz %u: %08X at %08X, not %08X\n", number_, ld32((u8*)g + i), (k << 12) + i, ld32((u8*)o + i)); } } if (d) { bad++; printf("fuzz %u: %u words (half %X)\n", number_, d, half); }
    }
    printf("%u runs, %u different, %u given back\n", runs, bad, left); for (u32 i = 0; i < std::size(fname); i++) printf(" %s %u", fname[i], fcount[i]); printf("\n"); return 0;
}
/*DBG*/
'''
if sys.argv[1]=='on':
    assert '/*DBG*/' not in s
    a="int play(int argc, char** argv) {"; s=s.replace(a,CODE+a)
    b="    const double part = near_ ?"; assert s.count(b)==1
    s=s.replace(b,"/*DBG*/ if (const char* e = getenv(\"TAPE_FUZZ\")) return fuzz(const_cast<std::vector<Job>&>(jobs), stage, (u32)atoi(e)); /*DBG*/\n"+b)
else: s=re.sub(r"/\*DBG\*/.*?/\*DBG\*/\n","",s,flags=re.S)
open(p,'w',encoding='utf-8',newline='\n').write(s)
