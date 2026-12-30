// SPU instructions, and where the SPU programs are inside the game's PPU executable (read only): spu_isa.py and programs.py
#include "spu_recomp.h"

namespace spurecomp {
struct Entry { const char* name; Form form; u16 code; };
static constexpr Entry TAB[] = {
#define X(n, f, c) { #n, f, c },
#include "spu_ops.inc"
#undef X
};
static constexpr OpSet REL_BR("br brsl brz brnz brhz brhnz"), ABS_BR("bra brasl"),
    NO_EFFECT("lnop nop hbr hbra hbrr sync dsync stop stopd"), CHANNEL_IN("rdch rchcnt mfspr fscrrd"),
    RA_ONLY("bi biz binz bihz bihnz bisl bisled gb gbh gbb fsm fsmh fsmb frest frsqest orx clz xswd xshw cntb xsbh fesd frds fscrwr iret"),
    RT_READ = OpSet("iohl addx sfx cgx bgx mpyhha mpyhhau dfma dfms dfnms dfnma") | STORES | COND_BR | IND_COND,
    NO_DEF = STORES | COND_BR | IND_COND | NO_EFFECT | OpSet("br bra bi iret wrch mtspr heq heqi hgt hgti hlgt hlgti fscrwr");

// Opcodes are 4, 7, 8, 9, 10 or 11 bits long; the shorter ones are looked up first
struct Decoder {
    using s16 = int16_t; std::vector<s16> t[6]; static constexpr int SHIFT[6] = { 28, 25, 24, 23, 22, 21 };
    Decoder() { for (int k = 0; k < 6; k++) t[k].assign((size_t)1 << (32 - SHIFT[k]), -1); static constexpr int AT[] = { 5, 5, 4, 2, 3, 1, 0 }; for (int o = 0; o < OPS; o++) t[AT[TAB[o].form]][TAB[o].code] = (s16)o; }
};
bool decode(u32 w, u32 pc, Insn& i) {
    static const Decoder d; int o = -1; for (int k = 0; k < 6 && o < 0; k++) o = d.t[k][w >> Decoder::SHIFT[k]]; if (o < 0) return false;
    const u8 rt = w & 127, ra = w >> 7 & 127, rb = w >> 14 & 127; i = { pc, w, (Op)o, TAB[o].form, rt, ra, 0, 0, 0 };
    switch (i.f) {
    case RRR: i.rt = w >> 21 & 127; i.rb = rb; i.rc = rt; break;
    case RI18: i.ra = 0; i.imm = w >> 7 & 0x3ffff; break;
    case RI16: i.ra = 0; i.imm = w >> 7 & 0xffff; break;
    case RI10: i.imm = sx(w >> 14 & 0x3ff, 10); break;
    case RI8: i.imm = w >> 14 & 0xff; break;
    case RI7: i.imm = w >> 14 & 127; break;
    case RR: if (i.n == I_stop) { i.rt = i.ra = 0; i.imm = w & 0x3fff; } else i.rb = rb;
    }
    return true;
}
int target(const Insn& i) { return REL_BR[i.n] ? pcrel(i) : ABS_BR[i.n] ? absaddr(i) : -1; }

Regs uses(const Insn& i) {
    Regs s; auto put = [&](u8 r) { int k = 0; while (k < s.n && s.r[k] < r) k++; if (k < s.n && s.r[k] == r) return; for (int j = s.n; j > k; j--) s.r[j] = s.r[j - 1]; s.r[k] = r; s.n++; };
    if (NO_EFFECT[i.n] || CHANNEL_IN[i.n]) return s;
    if (i.n == I_wrch || i.n == I_mtspr) { put(i.rt); return s; }
    if (i.f == RRR) { put(i.ra); put(i.rb); put(i.rc); } else if (i.f == RR) { put(i.ra); if (!RA_ONLY[i.n]) put(i.rb); } else if (i.f == RI7 || i.f == RI8 || i.f == RI10) put(i.ra);
    if (RT_READ[i.n]) put(i.rt);
    return s;
}
int def(const Insn& i) { return NO_DEF[i.n] ? -1 : i.rt; }

std::string text(const Insn& i) {
    const char* n = NAME[i.n]; const int t = target(i), rt = i.rt, ra = i.ra, rb = i.rb, rc = i.rc;
    switch (i.n) {
    case I_stop: return S("stop ", h(i.imm));
    case I_lnop: case I_nop: case I_sync: case I_dsync: case I_hbr: case I_hbra: case I_hbrr: return n;
    case I_rdch: case I_rchcnt: case I_wrch: return S(n, " $ch", ra, ", $", rt);
    case I_br: case I_bra: return S(n, " ", h(t));
    case I_lqr: case I_stqr: return S(n, " $", rt, ", ", h(pcrel(i)));
    case I_lqa: case I_stqa: return S(n, " $", rt, ", ", h(absaddr(i)));
    case I_lqd: case I_stqd: return S(n, " $", rt, ", ", i.imm * 16, "($", ra, ")");
    case I_bi: return S("bi $", ra);
    default: break;
    }
    if (t >= 0) return S(n, " $", rt, ", ", h(t));
    if (i.f == RRR) return S(n, " $", rt, ", $", ra, ", $", rb, ", $", rc);
    if (i.f == RR) return RA_ONLY[i.n] ? S(n, " $", rt, ", $", ra) : S(n, " $", rt, ", $", ra, ", $", rb);
    if (i.f == RI16 || i.f == RI18) return S(n, " $", rt, ", ", h(i.imm));
    return S(n, " $", rt, ", $", ra, ", ", i.imm);
}

// ---- where the programs are
struct Reader {
    const std::vector<u8>& d; const u8* at(u64 o, u64 n) const { if (o > d.size() || n > d.size() - o) die("the executable ends inside of a table"); return d.data() + o; }
    u32 w(u64 o) const { const u8* p = at(o, 4); return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; } u64 q(u64 o) const { return (u64)w(o) << 32 | w(o + 4); }
    u32 h16(u64 o) const { const u8* p = at(o, 2); return p[0] << 8 | p[1]; } std::string str(u64 o, u64 end) const { std::string s; for (; o < end && o < d.size() && d[o]; o++) s += (char)d[o]; return s; }
    std::vector<u8> part(u64 o, u64 n) const { const u8* p = at(o, n); return { p, p + n }; }
};

static bool elf(const Reader& d, u32 off, Program& p) {
    if (d.h16(off + 16) != 2 || d.h16(off + 18) != 23) return false;
    const u32 ph = d.w(off + 28), sh = d.w(off + 32), pn = d.h16(off + 44), sn = d.h16(off + 48), names = d.h16(off + 50);
    struct Sect { u32 v[10]; }; struct Seg { u32 v[8]; }; std::vector<Sect> S(sn); std::vector<Seg> P(pn), load;
    for (u32 k = 0; k < sn; k++) for (int j = 0; j < 10; j++) S[k].v[j] = d.w((u64)off + sh + k * 40 + j * 4);
    for (u32 k = 0; k < pn; k++) { for (int j = 0; j < 8; j++) P[k].v[j] = d.w((u64)off + ph + k * 32 + j * 4); if (P[k].v[0] == 1) load.push_back(P[k]); }
    if (load.empty()) die("an SPU program without a segment");
    p.kind = ELF; p.file_off = off; p.entry = d.w(off + 24); p.base = ~0u; u32 end = 0, top = 0;
    for (auto& x : load) { p.base = std::min(p.base, x.v[2]); end = std::max(end, x.v[2] + x.v[4]); top = std::max(top, x.v[2] + x.v[5]); }
    p.mem_size = top - p.base; p.image.assign(end - p.base, 0); for (auto& x : load) memcpy(p.image.data() + (x.v[2] - p.base), d.at((u64)off + x.v[1], x.v[4]), x.v[4]); p.img_off = off + load[0].v[1];
    u32 last = sh + sn * 40; for (auto& s : S) last = std::max(last, s.v[4] + (s.v[1] != 8 ? s.v[5] : 0)); p.file_end = off + last;
    for (auto& s : S) {
        const std::string n = d.str((u64)off + S.at(names).v[4] + s.v[0], ~0ull); const s64 a = s.v[3], e = a + s.v[5];
        if (n == ".text") p.text.push_back({ a, e });
        if (n == ".rodata") p.ro.push_back({ a, e });
        if (n == ".SpuGUID") p.guid = d.part((u64)off + s.v[4], 16);
        if ((n.starts_with(".ctors") || n.starts_with(".dtors")) && s.v[1] == 1) for (s64 x = a; x < e; x += 4) if (const s64 w = p.word(x); w != 0 && w != 0xffffffff) { if (w < 0) die("constructors outside of the image"); p.roots.push_back(w); }
        if (s.v[1] == 7) p.label = d.str((u64)off + s.v[4] + 20, (u64)off + s.v[4] + s.v[5]);
    }
    return true;
}

std::vector<Program> scan(const std::vector<u8>& data) {
    const Reader d{ data }; const u64 size = data.size(); std::vector<Program> progs; auto two = [](u64 n) { return S(n < 10 ? "0" : "", (s64)n); };
    for (u64 i = 0; i + 6 <= size; i++) if (data[i] == 0x7f && !memcmp(&data[i], "\x7f" "ELF\x01\x02", 6)) { Program p; if (elf(d, (u32)i, p)) { p.name = "elf" + two(progs.size()); progs.push_back(std::move(p)); } i += 3; }
    // Raw images start with the 16-byte SPU GUID (four "ila $2" words), 128-byte aligned.
    std::vector<u64> starts; auto ila = [&](const u8* q, u8 last) { return (q[0] == 0x42 || q[0] == 0x43) && q[3] == last; };
    for (u64 i = 0; i + 16 <= size;) { const u8* q = &data[i]; if (!(ila(q, 0x02) && ila(q + 4, 0x82) && ila(q + 8, 0x02) && ila(q + 12, 0x82))) { i++; continue; } if (i % 128 == 0 && std::none_of(progs.begin(), progs.end(), [&](const Program& p) { return p.file_off <= i && i < p.file_end; })) starts.push_back(i); i += 16; }
    // 0xE40000 is the end of the programs in 1.01's EBOOT. A WWS job says how long its code is: only another program or the end of the file may cut it short, not 0xE40000 (in 1.29 wws31 starts at
    // 0xE3BB00 with 0x137A0 bytes of code, and was cut to 0x4500: "branch to an address that was not recompiled" at its calls past that, 0xFD50 after the bridge in Corinth Sands).
    std::set<u64> real(starts.begin(), starts.end()); for (auto& p : progs) real.insert(p.file_off); std::set<u64> bounds = real; real.insert(size); bounds.insert(size > 0xe40000 ? 0xe40000 : size);
    int jobs = 0, policies = 0;
    for (u64 o : starts) {
        auto end = [&](const std::set<u64>& s) { const auto i = s.upper_bound(o); if (i == s.end()) die("an SPU program at the end of the file"); return (u32)(*i - o); };
        u32 hdr[8]; for (int k = 0; k < 8; k++) hdr[k] = d.w(o + 16 + 4 * k); Program p; p.file_off = p.img_off = (u32)o; p.guid = d.part(o, 16); u32 n;
        if (hdr[4] == 0xc0dec0de) { // Modules linked at the job area base (0x4000) use absolute addresses; those linked at 0 relocate.
            p.kind = WWS; p.base = hdr[6]; p.pic = !p.base; n = std::min(hdr[1], end(real)); p.mem_size = hdr[1] + hdr[2]; p.entry = p.base + hdr[0]; p.text = { { p.base + 0x30, (s64)p.base + n } }; p.name = "wws" + two(jobs++);
        } else if (hdr[0] == 0x4400a850) { p.kind = SPURSJOB; p.pic = true; p.base = 0; p.mem_size = n = end(bounds); p.entry = 0x10; p.text = { { 0x10, n } }; p.name = "spursjob"; // SPURS job chain binary, linked at 0
        } else { p.kind = POLICY; p.base = 0xa00; p.mem_size = n = end(bounds); p.entry = 0xa10; p.text = { { 0xa10, 0xa00 + (s64)n } }; p.name = S("policy", policies++); if (p.name == "policy0") p.roots = { 0xa2c }; } // SPURS policy modules run at 0xA00. The WWS job manager builds "bra 0xa2c" in a register and stores it at address 0 as its interrupt vector.
        p.image = d.part(o, n); progs.push_back(std::move(p));
    }
    std::set<std::string> seen; for (auto& p : progs) { if (!seen.insert(p.name).second) die("two programs named " + p.name); if (!p.guid.empty() && p.guid.size() != 16) die(p.name + ": no GUID"); } return progs;
}
}
