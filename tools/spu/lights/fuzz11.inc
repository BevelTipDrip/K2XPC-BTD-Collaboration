static u32 c11[16];
static void fuzz_schedule(Job& j) {
    u8* a = &j.ls[0x2780]; const u32 A = ld32(a), I = ld32(a + 4), F = ld32(a + 8), list = G(I + 0x1C); u32 n = G(I + 0x18); f_kept.clear(); f_new.clear(); f_wait = false; fuzz_commit(G(A + 0x70), 0x1010); fuzz_commit(G(A + 0x74), 0x1010);
    std::vector<u32> L; for (u32 i = 0; i < n; i++) L.push_back(G(list + i * 4)); if (L.empty()) return;
    if (!fr(3)) { c11[0]++; n = fr(4) ? fr(n + 1) : 0; W(I + 0x18, n); } if (!fr(3)) { c11[1]++; for (u32 i = 0; i < n; i++) if (!fr(3)) W(list + i * 4, L[fr((u32)L.size())]); }
    const u32 much = 1 + fr(6), all = fr(6), odd = !fr(12), few = fr(3); const float ex = GF(A + 0x50), ey = GF(A + 0x54), ez = GF(A + 0x58); std::unordered_set<u32> done;
    for (u32 r : L) { if (!done.insert(r).second || fr(much)) continue; page_at(r); page_at(r + 0xEF); u32 v = G(r + 0xB4);
        const u32 step = getenv("FUZZ_GAPS") && fr(2) ? 15 : few ? fr(3) : fr(16); u32 how = fr(3); if (!how && fr(2)) how = 1 + fr(2); if (odd && !fr(9)) how = 3; if (getenv("FUZZ_GAPS") && !fr(3)) { how = 3; } if (!fr(2)) { c11[2]++; v = (v & ~0x1F8000u) | step << 17 | how << 15; } if (!fr(4)) v = fr(3) ? v & ~0x4000u : v | 0x4000; W(r + 0xB4, v);
        if (!all || !fr(3)) { c11[3]++; W(r + 0xC0, (G(r + 0xC0) & ~0x3C0000u) | (all ? fr(16) : 1 + fr(15)) << 18); if (!all) W(r + 0xB4, G(r + 0xB4) & ~0x4000u); }
        if (!fr(3)) { c11[4]++; turn(r, ex + ff(-40, 40), ey + ff(-40, 40), ez + ff(-40, 40), false); for (u32 o = 0xA0; o < 0xAC; o += 4) WF(r + o, fr(5) ? ff(-3, 3) : 0); } if (!fr(9)) { c11[5]++; for (u32 o = 0; o < 0x40; o += 4) W(r + o, G(L[0] + o)); for (u32 o = 0xA0; o < 0xB0; o += 4) W(r + o, G(L[0] + o)); }
        if (!fr(80)) { c11[6]++; static const u32 odd_[] = { 0x80000000, 0x7F000000, 0xFF000000, 0x7F7FFFFF, 1, 0x00800000, 0x7FFFFFFF, 0x5F000000, 0x1F000000, 0x7F800000, 0x7FC00000 }; W(r + (fr(2) ? fr(16) * 4 : 0xA0 + fr(4) * 4), odd_[fr(11)]); }
    }
    if (!fr(3)) { c11[7]++; for (u32 o = 0x50; o < 0x5C; o += 4) WF(A + o, GF(A + o) + ff(-20, 20)); for (u32 o = 0x60; o < 0x6C; o += 4) WF(A + o, ff(-1, 1)); } if (!fr(4)) c11[8]++, W(A + 0x78, fr(2) ? 8 : fr(9));
    if (!fr(4)) { c11[9]++; W(A + 0x7C, 0); const u32 p = G(A + 0x10), from = G(A + 8), to = G(A + 0x20); fuzz_commit(p + 0xA00, 0x20); fuzz_commit(to, 0x80); for (u32 o = 0; o < 0x80; o += 4) W(to + o, G(from + o)); }
    if (!fr(3)) { c11[10]++; W(F, 0); f_wait = true; f_label = F; f_step = 1 + fr(9); f_every = 1 + fr(5); f_looks = 0; }
    if (!fr(4)) { c11[11]++; std::vector<u32> lines; for (u32 r : L) for (u32 l = r & ~127u; l < r + 0xF0; l += 128) if (l >= 0x21A00000 && l < 0x40000000) lines.push_back(l); if (!lines.empty()) for (u32 i = 0, m = 1 + fr(200); i < m; i++) { const u32 l = lines[fr((u32)lines.size())], o = fr(32) * 4, n_ = std::min(4 + fr(16) * 4, 128 - o); f_kept.push_back({ l + o, n_ }); for (u32 k = 0; k < n_; k++) f_new.push_back((u8)fr(256)); } }
    if (getenv("GDBG")) { printf("changed:"); for (u32 c : c11) printf(" %u", c); printf("\n"); }
}
