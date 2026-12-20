// PPU static recompiler: ELF64 big-endian PowerPC executable -> C++.
// usage: ppurecomp <eboot.elf> <outdir> [hooks.txt] [--jobs N]     N threads, all of them without it; the output is the same
//        ppurecomp --words <eboot.elf> <out.txt>     distinct reachable instruction words: word, count, first address
//        ppurecomp --snippets <in.txt> <out.cpp>     translate loose instruction sequences for tests/ppu
#include "emit.h"
#include "regs.h"
#include <filesystem>
#include <fstream>
#include <thread>

std::vector<u8> elf;
std::vector<Seg> segs;
u32 text_lo, text_hi;
std::map<u32, Table> tables;
std::map<u32, u32> unhandled;
u32 fn_setjmp, fn_longjmp, fn_save, fn_restore;

static std::set<u32> starts;
static std::map<u32, u32> stubs; // stub address -> import index
struct Imp { std::string lib; u32 nid, slot, stub; };
static std::vector<Imp> imps;

// These routines replace the stack pointer and return somewhere other than their caller, which a plain translation
// cannot do on host stacks. They are found by their opening instructions, so any build of the game works.
static void find_stack_switchers() {
    static const struct { const char* name; u32* at; u32 w[4]; } sig[] = {
        {"setjmp", &fn_setjmp, {0x3863000F, 0x786306E4, 0xF8230000, 0xF8430008}},
        {"longjmp", &fn_longjmp, {0x3863000F, 0x786306E4, 0xE8230000, 0xE8430008}},
        // the engine's own cooperative threads: save all registers to r3, and load all registers including stack and return address from r3
        {"context save", &fn_save, {0xF9C30000, 0xF9E30008, 0xFA030010, 0xFA230018}},
        {"context restore", &fn_restore, {0xE9830210, 0x7D838120, 0xE9C30000, 0xE9E30008}} };
    for (auto& s : sig) for (u32 a = text_lo; a + 16 <= text_hi; a += 4) {
        if (word(a) != s.w[0] || word(a + 4) != s.w[1] || word(a + 8) != s.w[2] || word(a + 12) != s.w[3]) continue;
        if (*s.at) { fprintf(stderr, "two candidates for %s: %08X and %08X\n", s.name, *s.at, a); exit(1); }
        *s.at = a; printf("%s at %08X\n", s.name, a);
    }
    if (!fn_setjmp != !fn_longjmp) { fprintf(stderr, "setjmp and longjmp must come as a pair\n"); exit(1); }
    if (!fn_save != !fn_restore) { fprintf(stderr, "context save and restore must come as a pair\n"); exit(1); }
}

static void find_tables() {
    for (u32 a = text_lo; a < text_hi; a += 4) {
        if (word(a) != 0x4E800420) continue;
        if (a < text_lo + 16) continue;
        // {lwzx ; extsw | lwax} ; add ; mtctr ; bctr, with the table right behind
        bool tail = (word(a - 4) & 0xFC1FFFFF) == 0x7C0903A6 && (word(a - 8) & 0xFC0007FE) == 0x7C000214;
        bool plain = (word(a - 12) & 0xFC00FFFE) == 0x7C0007B4 && (word(a - 16) & 0xFC0007FE) == 0x7C00002E;
        bool fused = (word(a - 12) & 0xFC0007FE) == 0x7C0002AA;
        if (!tail || !(plain || fused)) { printf("indirect jump without a table at %08X\n", a); continue; }
        Table t{ a + 4, {} };
        u32 lim = text_hi;
        for (u32 p = a + 4; p < lim; p += 4) {
            s32 o = (s32)word(p);
            u32 d = t.base + o;
            if (!o || !in_text(d) || abs(o) > 0x40000) break;
            if (o > 0) lim = std::min(lim, d);
            t.targets.push_back(d);
        }
        if (t.targets.empty()) { fprintf(stderr, "empty jump table at %x\n", a); exit(1); }
        tables[a] = t;
    }
}

// Reachable instructions of the function at `start`, confined to [start, end).
// Addresses outside that range that are called or jumped to go to `found`.
static Func walk(u32 start, u32 end, std::vector<u32>& found) {
    Func f{ start, end, {}, {} };
    std::vector<u32> wl{ start };
    auto go = [&](u32 t) {
        if (t >= start && t < end) { f.labels.insert(t); wl.push_back(t); }
        else if (in_text(t)) found.push_back(t);
    };
    while (!wl.empty()) {
        u32 a = wl.back(); wl.pop_back();
        while (a < end && f.code.insert(a).second) {
            u32 w = word(a);
            if (is_branch(w)) {
                u32 op = w >> 26; bool lk = w & 1;
                if (op == 16 || op == 18) {
                    u32 t = btarget(a, w);
                    if (!lk) go(t);
                    else if (t != a + 4 && in_text(t)) found.push_back(t);
                }
                auto it = tables.find(a);
                if (it != tables.end()) for (u32 t : it->second.targets) go(t);
                if (!lk && always(w)) break;
            }
            a += 4;
        }
    }
    return f;
}

// Test mode. Each input line is "<address> <word>..." in hex. Every line becomes a function that goes through emit()
// exactly like game code; every address it can leave to becomes a recorder, sub_T -> kz_test_pc(ctx, T).
static int snippets(const char* in, const char* outp) {
    std::map<u32, u32> mem;
    std::vector<Func> fns;
    std::ifstream f(in);
    for (std::string line; std::getline(f, line);) {
        char* p = line.data();
        u32 a = strtoul(p, &p, 16), s = a;
        for (;;) { char* q; u32 w = strtoul(p, &q, 16); if (q == p) break; p = q; mem[a] = w; a += 4; }
        if (a != s) fns.push_back({ s, a, {}, {} });
    }
    if (fns.empty()) { fprintf(stderr, "no snippets in %s\n", in); return 1; }
    u32 lo = mem.begin()->first, hi = mem.rbegin()->first + 4;
    elf.assign(hi - lo, 0);
    for (auto& m : mem) for (int i = 0; i < 4; i++) elf[m.first - lo + i] = (u8)(m.second >> (24 - 8 * i));
    segs = { { 1, 0, lo, hi - lo } };
    text_lo = 0x10000; text_hi = 0x8000000;
    std::set<u32> exits;
    std::string body, tab;
    for (auto& fn : fns) {
        std::vector<u32> found;
        fn = walk(fn.start, fn.end, found);
        exits.insert(found.begin(), found.end());
        if (fn.falls_out()) exits.insert(fn.end);
        emit(body, fn);
        tab += F("  {0x%X, sub_%08X},\n", fn.start, fn.start);
    }
    for (auto& u : unhandled) fprintf(stderr, "unhandled %08X at %08X\n", u.second, u.first);
    std::ofstream o(outp, std::ios::binary);
    o << "// Generated by ppurecomp --snippets. Do not edit.\n#include <kz/ppu_ops.h>\nvoid kz_test_pc(PPUContext& ctx, u32 pc);\n\n";
    for (u32 t : exits) o << F("static PPU_FUNC(sub_%08X) { kz_test_pc(ctx, 0x%X); }\n", t, t);
    for (auto& fn : fns) o << F("static PPU_FUNC(sub_%08X);\n", fn.start);
    size_t at = 0; // give the snippets internal linkage so several generated files can share recorder names
    for (std::string k = "PPU_FUNC(sub_"; (at = body.find(k, at)) != std::string::npos; at += k.size() + 7) body.insert(at, "static ");
    o << "\n" << body << "extern const PPUFuncEntry KZ_SNIPPETS[] = {\n" << tab << "  {0, nullptr} };\n";
    if (!o) { fprintf(stderr, "write failed: %s\n", outp); return 1; }
    return unhandled.empty() ? 0 : 1;
}

int main(int argc, char** argv) {
    jobs = std::max(1u, std::thread::hardware_concurrency());
    if (argc > 2 && std::string(argv[argc - 2]) == "--jobs") { jobs = (unsigned)std::max(1, atoi(argv[argc - 1])); argc -= 2; }
    const std::string mode = argc == 4 ? argv[1] : "";
    if (mode == "--snippets") return snippets(argv[2], argv[3]);
    const bool with_hooks = argc == 4 && mode.rfind("--", 0) != 0;
    if (argc != 3 && !with_hooks && mode != "--words") { fprintf(stderr, "usage: ppurecomp [--words] <eboot.elf> <out> [hooks.txt] | --snippets <in.txt> <out.cpp>  [--jobs N]\n"); return 2; }
    if (with_hooks) { // one address per line, then what it is
        std::ifstream h(argv[3]); if (!h) { fprintf(stderr, "cannot open %s\n", argv[3]); return 1; }
        for (std::string line; std::getline(h, line);) if (u32 a = (u32)strtoul(line.c_str(), nullptr, 16)) { hooked.insert(a); if (size_t k = line.find("[r"); k != std::string::npos) regs_also_reads(a, (u32)atoi(line.c_str() + k + 2)); } // "[r31]": the hook looks at that register of its caller
    } else if (!mode.empty()) argv++;
    {
        std::ifstream in(argv[1], std::ios::binary);
        if (!in) { fprintf(stderr, "cannot open %s\n", argv[1]); return 1; }
        elf.assign(std::istreambuf_iterator<char>(in), {});
    }
    if (elf.size() < 64 || rd32(0) != 0x7F454C46 || elf[4] != 2 || rd16(18) != 21) { fprintf(stderr, "not a PPC64 big-endian ELF\n"); return 1; }
    u64 entry = rd64(24), ph = rd64(32), sh = rd64(40);
    u32 pn = rd16(56), sn = rd16(60), libs = 0, libe = 0;
    for (u32 i = 0; i < pn; i++) {
        size_t p = ph + i * 56;
        segs.push_back({ rd32(p), rd64(p + 8), rd64(p + 16), rd64(p + 32) });
        if (rd32(p) == 0x60000002) { size_t o = rd64(p + 8); libs = rd32(o + 24); libe = rd32(o + 28); }
    }
    text_lo = ~0u;
    for (u32 i = 0; i < sn; i++) {
        size_t s = sh + i * 64;
        if (rd32(s + 4) != 1 || !(rd64(s + 8) & 4)) continue;
        u32 va = (u32)rd64(s + 16), sz = (u32)rd64(s + 32);
        text_lo = std::min(text_lo, va); text_hi = std::max(text_hi, va + sz);
    }
    if (!text_hi) { fprintf(stderr, "no executable sections\n"); return 1; }
    text_hi &= ~3u;

    for (u32 p = libs; p < libe;) {
        size_t o = foff(p);
        u32 sz = elf[o] ? elf[o] : 0x2C, n = rd16(o + 6);
        std::string lib = (const char*)&elf[foff(rd32(o + 16))];
        for (u32 i = 0; i < n; i++) {
            u32 slot = rd32(o + 24) + i * 4, stub = rd32(foff(slot));
            stubs[stub] = (u32)imps.size();
            imps.push_back({ lib, rd32(foff(rd32(o + 20) + i * 4)), slot, stub });
        }
        p += sz;
    }
    find_tables();
    find_stack_switchers();

    // Function descriptors are {code, toc} pairs in the section that holds the entry descriptor.
    u32 toc = rd32(foff(entry + 4)), opd = 0, opdn = 0;
    for (u32 i = 0; i < sn; i++) {
        size_t s = sh + i * 64; u64 va = rd64(s + 16), sz = rd64(s + 32);
        if (rd32(s + 4) == 1 && entry >= va && entry < va + sz) { opd = (u32)va; opdn = (u32)sz / 8; }
    }
    for (u32 i = 0; i < opdn; i++) {
        size_t o = foff(opd + i * 8);
        if (rd32(o + 4) == toc && in_text(rd32(o))) starts.insert(rd32(o));
    }
    size_t nopd = starts.size(); const std::set<u32> in_descriptors = starts;
    for (auto& s : stubs) starts.insert(s.first);

    // Walking a function reveals callees and tail-call targets, which can split other ranges. Iterate to a fixpoint.
    auto end_of = [&](u32 s) { auto it = starts.upper_bound(s); return it == starts.end() ? text_hi : *it; };
    std::vector<u32> wl(starts.begin(), starts.end());
    while (!wl.empty()) {
        std::vector<u32> next;
        for (u32 s : wl) {
            if (stubs.count(s)) continue;
            std::vector<u32> fnd;
            u32 end = end_of(s);
            Func f = walk(s, end, fnd);
            if (f.falls_out() && in_text(end)) fnd.push_back(end);
            for (u32 t : fnd) if (starts.insert(t).second) {
                next.push_back(t);
                auto it = starts.find(t);
                if (it != starts.begin()) next.push_back(*--it);
            }
        }
        wl.swap(next);
    }

    if (!mode.empty() && !with_hooks) {
        std::map<u32, std::pair<u32, u32>> words;
        for (u32 s : starts) if (!stubs.count(s)) {
            std::vector<u32> d;
            for (u32 a : walk(s, end_of(s), d).code) { auto& e = words.try_emplace(word(a), 0, a).first->second; e.first++; }
        }
        std::ofstream o(argv[2], std::ios::binary);
        for (auto& w : words) o << F("%08X %u %X\n", w.first, w.second.first, w.second.second);
        return o ? 0 : 1;
    }

    namespace fs = std::filesystem;
    fs::path out = argv[2];
    fs::create_directories(out);
    for (u32 h : hooked) if (!starts.count(h) || stubs.count(h)) { fprintf(stderr, "hook %08X is not the start of a function\n", h); return 1; }
    const bool in_variables = !getenv("KZ_PPU_PLAIN"); if (getenv("KZ_PPU_POISON")) regs_poison(); // for comparisons and tests
    if (in_variables) { for (u32 s : starts) if (stubs.count(s)) regs_import(s, imps[stubs[s]].nid != 0xE6F2C1E7 /* sys_process_exit */); else { std::vector<u32> d; regs_add(s, walk(s, end_of(s), d), in_descriptors.count(s) != 0); } regs_entry(rd32(foff(entry))); regs_solve(); }
    std::set<std::string> stale;
    for (auto& e : fs::directory_iterator(out)) if (std::string n = e.path().filename().string(); n.rfind("ppu_", 0) == 0) stale.insert(n);
    auto write = [&](const std::string& n, const std::string& s) { // unchanged files keep their time, so a new hook rebuilds only what it touches
        if (std::ifstream o(out / n, std::ios::binary); o && std::string(std::istreambuf_iterator<char>(o), {}) == s) return;
        std::ofstream o(out / n, std::ios::binary); o << s;
        if (!o) { fprintf(stderr, "write failed: %s\n", n.c_str()); exit(1); }
    };
    const std::string head = "// Generated by ppurecomp. Do not edit.\n#include \"ppu_funcs.h\"\n\n";
    std::string tab, decl = "// Generated by ppurecomp. Do not edit.\n#pragma once\n#include <kz/ppu_ops.h>\n\n";
    struct Item { u32 at; Func f; }; std::vector<std::vector<Item>> files(1); // which functions go into which file
    u32 big_at = 0; size_t cnt = 0, total = 0, biggest = 0;
    for (u32 s : starts) {
        decl += F("PPU_FUNC(sub_%08X);\n", s);
        tab += F("  {0x%X, sub_%08X},\n", s, s);
        if (cnt > 8000) { files.emplace_back(); cnt = 0; }
        if (stubs.count(s)) { files.back().push_back({ s, {} }); cnt += 4; continue; }
        std::vector<u32> d;
        Func f = walk(s, end_of(s), d);
        cnt += f.code.size(); total += f.code.size();
        if (f.code.size() > biggest) { biggest = f.code.size(); big_at = s; }
        files.back().push_back({ s, std::move(f) });
    }
    for (size_t k = 0; k < files.size(); k++) stale.erase(F("ppu_%04u.cpp", (u32)k));
    each(files.size(), 1, [&](size_t k) {
        std::string buf = head;
        for (const Item& i : files[k]) {
            if (auto it = stubs.find(i.at); it != stubs.end()) // the original stub saves r2 at 40(r1); callers reload it after the call
                buf += F("PPU_FUNC(sub_%08X) { st64(base + (u32)(ctx.r[1] + 40), ctx.r[2]); kz_import(ctx, base, %u); } // %s %08X\n\n",
                         i.at, it->second, imps[it->second].lib.c_str(), imps[it->second].nid);
            else if (!in_variables || !regs_emit(buf, i.f)) emit(buf, i.f);
        }
        write(F("ppu_%04u.cpp", (u32)k), buf);
    });
    stale.erase("ppu_funcs.h"); stale.erase("ppu_table.cpp");
    write("ppu_funcs.h", decl);
    std::string t = head + F("extern const u32 kz_text_begin = 0x%X, kz_text_end = 0x%X;\n", text_lo, text_hi);
    t += "extern const PPUFuncEntry kz_func_entries[] = {\n" + tab + "};\n" + F("extern const u32 kz_func_count = %zu;\n", starts.size());
    t += "extern const PPUImportEntry kz_imports[] = {\n";
    for (auto& i : imps) t += F("  {\"%s\", 0x%08X, 0x%X, 0x%X},\n", i.lib.c_str(), i.nid, i.slot, i.stub);
    t += "};\n" + F("extern const u32 kz_import_count = %zu;\n", imps.size());
    write("ppu_table.cpp", t);
    for (auto& n : stale) fs::remove(out / n);

    printf("text %08X-%08X  descriptor functions %zu  total functions %zu  imports %zu  jump tables %zu\n", text_lo, text_hi, nopd, starts.size(), imps.size(), tables.size());
    printf("instructions %zu  largest function %08X (%zu)  files %zu\n", total, big_at, biggest, files.size());
    printf("unhandled instructions %zu\n", unhandled.size());
    int k = 0;
    for (auto& u : unhandled) if (k++ < 60) printf("  %08X %08X\n", u.first, u.second);
}
