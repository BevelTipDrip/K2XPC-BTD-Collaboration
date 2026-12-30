// The shaders of the player's own copy, ready for the renderer (K2XPC.exe --collect-shaders, called by game_build.cpp): prepare.py, extract.py, sho.py (tools/shaders), psarc.py and pspatch.py in one.
//   1. Every RSX program from the player's data_ps3.psarc and EBOOT.elf, and from the map packs (decrypted). packs.txt beside PROGRAMS says which packs are in it: "N:size" each, with a ! when one could not be read.
//   2. They are written as the renderer's program pack to PROGRAMS.
//   3. LIST.k2x (tools/shaders/pipeline_list.py: render states, programs named by hash) is filled in with that code, and the pipelines are added to GPU_DIR/pipelines.bin, which the renderer prepares.
// Everything is read from the player's files and written on their PC. tests/spurecomp/same.sh compares what it writes with what the scripts write.
#include "setup.h"
#include "digest.h"
#include "../../runtime/src/inflate_fast.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <stdexcept>
#include <thread>

namespace fs = std::filesystem;
namespace setup {
namespace {
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t; using Bytes = std::vector<u8>;
[[noreturn]] void die(const std::string& s) { throw std::runtime_error(s); }
u64 be(const u8* p, int n) { u64 v = 0; while (n--) v = v << 8 | *p++; return v; }
void put32(Bytes& o, u32 v) { for (int k = 0; k < 4; k++) o.push_back((u8)(v >> 8 * k)); }
void put16(Bytes& o, u32 v) { o.push_back((u8)v); o.push_back((u8)(v >> 8)); }
u32 le32(const u8* p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
template <class A> void append(Bytes& o, const A& x) { o.insert(o.end(), x.begin(), x.end()); }
Bytes whole(const fs::path& p) { std::ifstream f(p, std::ios::binary); if (!f) die("cannot open " + shown(p)); return Bytes((std::istreambuf_iterator<char>(f)), {}); }
void replace(const fs::path& p, const Bytes& d) { // never half a file under the real name
    fs::path tmp = p; tmp += ".tmp"; { std::ofstream f(tmp, std::ios::binary); f.write((const char*)d.data(), (std::streamsize)d.size()); f.close(); if (!f) die("cannot write " + shown(tmp) + ": is the drive full?"); } fs::rename(tmp, p);
}

// ---- the game's archives (PSARC), read only
struct Entry { u32 block; u64 size, offset; std::string name; };
struct Archive {
    fs::path path; u32 block_size = 0; std::vector<Entry> entries; std::vector<u32> blocks;
    explicit Archive(const fs::path& file) : path(file) {
        std::ifstream f(path, std::ios::binary); u8 h[32]; if (!f.read((char*)h, 32) || memcmp(h, "PSAR", 4)) die("not a PSARC file: " + shown(path)); if (memcmp(h + 8, "zlib", 4)) die("unknown compression in " + shown(path));
        const u64 toc_len = be(h + 12, 4), count = be(h + 20, 4), size = fs::file_size(path); block_size = (u32)be(h + 24, 4); if (be(h + 16, 4) != 30) die("unexpected size of the table's entries in " + shown(path)); if (be(h + 28, 4) & 4) die("the table is encrypted in " + shown(path));
        if (toc_len > size || toc_len < 32 || 32 + 30 * count > toc_len || !count || !block_size) die("the table is larger than the file: " + shown(path));
        Bytes t(toc_len - 32); if (!f.read((char*)t.data(), (std::streamsize)t.size())) die("cannot read the table of " + shown(path));
        for (u64 i = 0; i < count; i++) { const u8* e = &t[i * 30]; entries.push_back({ (u32)be(e + 16, 4), be(e + 20, 5), be(e + 25, 5), {} }); }
        int w = 1; for (u64 n = 256; n < block_size; n *= 256) w++; for (size_t i = count * 30; i + w <= t.size(); i += w) blocks.push_back((u32)be(&t[i], w)); // width of a block's packed size: the smallest that holds block_size - 1
        const Bytes m = read(entries[0], f); std::vector<std::string> names(1); for (u8 c : m) if (c == '\n') names.emplace_back(); else names.back() += (char)c;
        for (auto& n : names) while (!n.empty() && (n.back() == '\r' || !n.back())) n.pop_back(); while (!names.empty() && names.back().empty()) names.pop_back();
        if (names.size() != count - 1) die(shown(path) + " has " + std::to_string(names.size()) + " names for " + std::to_string(count - 1) + " files"); for (u64 i = 1; i < count; i++) entries[i].name = names[i - 1];
    }
    Bytes read(const Entry& e, std::ifstream& f) const {
        u64 packed = 0, n = 0; for (u64 left = e.size; left; n++) { if (e.block + n >= blocks.size()) die("a file of " + shown(path) + " has more blocks than there are: " + e.name); packed += blocks[e.block + n] ? blocks[e.block + n] : block_size; left -= std::min<u64>(left, block_size); }
        if (e.offset + packed > fs::file_size(path)) die(shown(path) + " is cut off at " + e.name); Bytes in(packed), out(e.size); f.clear(); f.seekg((std::streamoff)e.offset); if (packed && !f.read((char*)in.data(), (std::streamsize)packed)) die("cannot read " + e.name + " in " + shown(path));
        thread_local std::unique_ptr<kz::InflateFast> z; if (!z) z = std::make_unique<kz::InflateFast>(); const u8* p = in.data(); u8* o = out.data();
        for (u64 b = 0, left = e.size; b < n; b++) { // A block is stored as it is when it did not shrink; then its size is exactly the plain size.
            const u64 want = std::min<u64>(left, block_size), size = blocks[e.block + b] ? blocks[e.block + b] : block_size;
            if (!((size != want || *p == 0x78) && unpack(*z, p, size, o, want))) { if (size != want) die("a damaged block in " + e.name + " (" + shown(path) + ")"); memcpy(o, p, want); }
            p += size; o += want; left -= want;
        }
        return out;
    }
    static bool unpack(kz::InflateFast& z, const u8* in, u64 n, u8* out, u64 size) { // RFC 1950
        if (n < 6 || (in[0] & 15) != 8 || (in[0] << 8 | in[1]) % 31 || in[1] & 32 || !z.run(in + 2, n - 6, out, size)) return false;
        u32 a = 1, b = 0; for (u64 k = 0; k < size;) { for (const u64 e = std::min<u64>(size, k + 5552); k < e; k++) { a += out[k]; b += a; } a %= 65521; b %= 65521; } return (b << 16 | a) == be(in + n - 4, 4);
    }
};

// ---- update 1.29's patches: files named by the MD5 of the entry's path in capitals. {name: file}
using Patches = std::map<std::string, fs::path>;
char upper(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }
Patches patches_in(const fs::path& dir) {
    Patches o; if (dir.empty()) return o;
    for (auto& e : fs::directory_iterator(dir)) { std::string n = shown(e.path().filename()); for (char& c : n) c = upper(c); if (n.size() == 40 && n.ends_with(".PSPATCH")) o[n.substr(0, 32)] = e.path(); } return o;
}
// Big-endian: u32 head (the new bytes start at 8 + head), u32 count of them, u32 size of the patched file; then runs {u32 at, u32 from}: the patched file from (at & 0x7FFFFFFF) until the next run, taken from
// the original where bit 31 is set, else from the new bytes. An empty patch: the update leaves the entry as it is. One that cannot be read is left out, as the game does.
Bytes patched(Bytes old, const Bytes& p) {
    if (p.size() < 12) return old; const u64 data = 8 + be(&p[0], 4), count = be(&p[4], 4), size = be(&p[8], 4); if (data + count != p.size() || data < 12 || (data - 12) % 8) return old; Bytes out(size);
    for (u64 k = 12; k < data; k += 8) {
        const u32 at = (u32)be(&p[k], 4); const u64 from = be(&p[k + 4], 4), start = at & 0x7FFFFFFF, end = k + 8 < data ? be(&p[k + 8], 4) & 0x7FFFFFFF : size; if (start > end || end > size) return old; const u64 n = end - start;
        if (from + n > (at >> 31 ? old.size() : count)) return old; if (n) memcpy(&out[start], at >> 31 ? &old[from] : &p[data + from], n);
    }
    return out;
}

// ---- SHO: the game's wrapper around one RSX vertex or fragment program. The layout is described in tools/shaders/sho.py.
struct Sho {
    u32 kind = 0, control = 0; u64 size = 0; Bytes code; std::vector<u16> quads; // quads: the 16-byte pieces of a fragment program that hold parameters, in ascending order
    Sho(const u8* b, u64 n) {
        auto at = [&](u64 o, u64 k) { if (o > n || k > n - o) die("a shader program that is cut off"); return b + o; }; auto h = [&](u64 o) { return (u32)be(at(o, 2), 2); }; auto w = [&](u64 o) { return (u32)be(at(o, 4), 4); };
        if (memcmp(at(0, 4), "SHO\x08", 4)) die("not a shader program"); kind = w(4); if (kind > 1) die("a shader program of an unknown kind"); const u64 na = h(10), np = h(12), ns = h(14), oa = h(16), op = h(18), os = h(20), pr = h(22); if (na) at(oa, 8 * na); if (ns) at(os, 8 * ns);
        struct Param { u32 name, regs, list; }; std::vector<Param> params; for (u64 i = 0; i < np; i++) { const u8* p = at(op + 12 * i, 12); const Param q{ (u32)be(p, 4), (u32)be(p + 6, 2), (u32)be(p + 10, 2) }; if (q.list != 0xFFFF) at(q.list, 2 * q.regs); params.push_back(q); }
        if (!kind) {
            const u64 ninst = h(pr), end = h(pr + 16), start = h(pr + 18), nlit = w(pr + 20); if (end < start || end - start != 16 * ninst) die("a vertex program of the wrong size"); append(code, std::span(at(pr + start, 16 * ninst), 16 * ninst));
            at(pr + 24, 4 * nlit); if (nlit) { if (pr + start < 16 * nlit) die("a vertex program of the wrong size"); at(pr + start - 16 * nlit, 16 * nlit); } size = pr + end; return;
        }
        const u64 len = w(pr); control = w(pr + 8); const u64 start = w(pr + 16), ng = w(pr + 20); at(pr + 24, 4 * ng); std::vector<std::vector<u16>> groups;
        for (u64 i = 0; i < ng; i++) { const u64 o = pr + w(pr + 24 + 4 * i), k = h(o); at(o + 2, 2 * k); std::vector<u16> g; for (u64 q = 0; q < k; q++) g.push_back((u16)h(o + 2 + 2 * q)); groups.push_back(std::move(g)); }
        if (len & 15) die("a fragment program of the wrong size"); append(code, std::span(at(pr + start, len), len)); size = pr + start + len;
        std::map<u16, std::pair<u32, u32>> by; for (auto& p : params) if (p.list != 0xFFFF) for (u32 row = 0; row < p.regs; row++) { const u32 g = h(p.list + 2 * row); if (g == 0xFFFF) continue; if (g >= groups.size()) { bad = true; continue; } for (u16 q : groups[g]) if (by.insert({ q, { p.name, row } }).first->second != std::pair{ p.name, row }) bad = true; } // FFFF: a row the program does not use
        for (auto& [q, x] : by) quads.push_back(q);
    }
    bool bad = false;                                                  // two parameters in one place, or in one that is not there
};

using Hash = std::array<u8, 20>; using Blobs = std::map<Hash, Bytes>;
// Every program in one file of an archive: a size, then "SHO" 8 and the kind
void programs_in(const Bytes& d, Blobs& out) {
    for (size_t p = 0; p + 8 <= d.size();) {
        const u8* at = (const u8*)memchr(&d[p], 'S', d.size() - p); if (!at) return; p = at - d.data(); if (p + 8 > d.size()) return; if (memcmp(at, "SHO\x08\0\0\0", 7) || at[7] > 1 || p < 4) { p++; continue; }
        const u64 size = be(at - 4, 4); if (size < 0x18 || size > d.size() - p) { p++; continue; } out.try_emplace(digest::sha1(at, size), at, at + size); p += size;
    }
}
// Of every core file in an archive
Blobs cores(const fs::path& archive, unsigned jobs, const Patches& patches) {
    const Archive a(archive); std::set<u64> seen; std::vector<const Entry*> todo; for (size_t i = 1; i < a.entries.size(); i++) { std::string e = a.entries[i].name; for (char& c : e) c = upper(c); if (e.ends_with(".CORE") && seen.insert(a.entries[i].offset).second) todo.push_back(&a.entries[i]); }
    std::stable_sort(todo.begin(), todo.end(), [](auto* x, auto* y) { return x->size > y->size; }); Blobs all; std::mutex m; std::string error; std::atomic<size_t> next{ 0 }; size_t ready = 0;
    const auto work = [&] {
        try {
            std::ifstream f(a.path, std::ios::binary); if (!f) die("cannot open " + shown(a.path));
            for (size_t i; (i = next++) < todo.size();) {
                Bytes d = a.read(*todo[i], f);
                if (!patches.empty()) { std::string n = "/DATA_PS3/" + todo[i]->name; for (char& c : n) c = upper(c); std::string x; char b[3]; for (u8 c : digest::md5(n.data(), n.size())) { snprintf(b, 3, "%02X", c); x += b; } if (auto p = patches.find(x); p != patches.end()) d = patched(std::move(d), whole(p->second)); }
                Blobs found; programs_in(d, found); std::lock_guard g(m); all.merge(found); if (ready++ % 64 == 0) { printf("reading %zu of %zu\n", ready - 1, todo.size()); fflush(stdout); }
            }
        } catch (const std::bad_alloc&) { std::lock_guard g(m); if (error.empty()) error = "there is not enough free memory: close other programs, or choose fewer threads"; next = todo.size(); }
        catch (const std::exception& e) { std::lock_guard g(m); if (error.empty()) error = e.what(); next = todo.size(); }
    };
    std::vector<std::thread> pool; for (unsigned k = 1; k < std::min<size_t>(jobs, todo.size()); k++) pool.emplace_back(work); work(); for (auto& t : pool) t.join(); if (!error.empty()) die(error); return all;
}
}

int collect_shaders(const fs::path& archive, const fs::path& eboot, const fs::path& listing, const fs::path& programs_out, const fs::path& gpu, unsigned jobs, const fs::path& patch_dir, const std::vector<std::pair<int, fs::path>>& packs) {
    const Patches patches = patches_in(patch_dir); Blobs blobs = cores(archive, jobs, patches);
    { const Bytes exe = whole(eboot); for (size_t p = 0; p + 4 <= exe.size(); p++) if (!memcmp(&exe[p], "SHO\x08", 4)) try { const Sho s(&exe[p], std::min<u64>(0x10000, exe.size() - p)); const u64 n = std::min<u64>(s.size, exe.size() - p); blobs.try_emplace(digest::sha1(&exe[p], n), &exe[p], &exe[p] + n); } catch (const std::runtime_error&) {} } // something else that looks like one
    std::string in;
    for (auto& [n, f] : packs) { // optional: the game is prepared all the same
        const size_t have = blobs.size(); const char* mark = ""; try { Blobs more = cores(f, jobs, patches); blobs.merge(more); } catch (const std::exception& e) { mark = "!"; printf("map pack %d cannot be read: %s\n", n, e.what()); }
        in += (in.empty() ? "" : " ") + std::to_string(n) + ":" + std::to_string(fs::file_size(f)) + mark; printf("map pack %d: %zu more programs\n", n, blobs.size() - have); fflush(stdout);
    }

    // the program pack, as tools/shaders/pack.py writes it
    struct Fragment { Bytes code; std::vector<u16> quads; }; using Key = std::array<u8, 16>; std::map<Key, Bytes> vp; std::map<Key, Fragment> fp; auto key16 = [](const u8* d, size_t n) { const auto h = digest::sha256(d, n); Key k; memcpy(k.data(), h.data(), 16); return k; };
    Bytes out{ 'K', 'Z', 'P', '1' }; put32(out, (u32)blobs.size());
    for (auto& [h, b] : blobs) {
        Sho s(b.data(), b.size()); if (s.bad) die("a fragment program with two parameters in one place"); put32(out, s.kind); put32(out, s.control); put32(out, (u32)s.code.size()); put32(out, (u32)s.quads.size()); out.insert(out.end(), h.begin(), h.begin() + 8); for (u16 q : s.quads) put16(out, q); if (s.quads.size() & 1) put16(out, 0); append(out, s.code);
        if (!s.kind) { const Key k = key16(s.code.data(), s.code.size()); vp[k] = std::move(s.code); continue; }
        for (u16 q : s.quads) { if ((q + 1u) * 16 > s.code.size()) die("a fragment program with a parameter behind its end"); memset(&s.code[q * 16], 0, 16); } const Key k = key16(s.code.data(), s.code.size()); fp[k] = { std::move(s.code), std::move(s.quads) };
    }
    fs::create_directories(programs_out.parent_path()); replace(programs_out, out); { std::ofstream t(programs_out.parent_path() / "packs.txt"); t << in << "\n"; } printf("programs %zu (vertex %zu, fragment %zu)\n", blobs.size(), vp.size(), fp.size());

    // the pipelines, with the code of this copy
    const Bytes d = whole(listing); if (d.size() < 12 || memcmp(d.data(), "K2PL", 4)) die("not a pipeline list: " + shown(listing)); constexpr u32 RECORD = 0x324B505A;
    const u32 version = le32(&d[4]), n = le32(&d[8]), ks = version & 0xFFFF; if (d.size() < 12 + (u64)n * (36 + ks)) die("the pipeline list is cut off: " + shown(listing)); size_t at = 12, missing = 0; std::vector<std::pair<std::string, Bytes>> records; auto name = [&](const u8* p) { return std::string((const char*)p, ks); };
    for (u32 i = 0; i < n; i++, at += 36 + ks) {
        const u32 flags = le32(&d[at]); Key a, b; memcpy(a.data(), &d[at + 4], 16); memcpy(b.data(), &d[at + 20], 16); const u8* key = &d[at + 36]; const auto v = vp.find(a); const auto f = fp.find(b); if (v == vp.end() || f == fp.end() || (flags & 0xFFFF) != f->second.quads.size()) { missing++; continue; }
        Bytes body(key, key + ks); append(body, v->second); append(body, f->second.code); for (u16 q : f->second.quads) put16(body, q); u32 sum = 0x811C9DC5; for (u8 c : body) sum = (sum ^ c) * 0x01000193; const u32 vn = (u32)v->second.size(), fn = (u32)f->second.code.size();
        Bytes r; for (u32 x : { RECORD, vn, fn, flags, sum ^ vn ^ fn << 8 ^ flags }) put32(r, x); append(r, body); records.push_back({ name(key), std::move(r) });
    }
    // added to what the renderer already has: a file of another key version is replaced
    fs::create_directories(gpu); const fs::path path = gpu / "pipelines.bin"; Bytes all; if (fs::exists(path)) all = whole(path); std::set<std::string> have;
    if (all.size() >= 4 && le32(all.data()) == version) for (size_t p = 4; p + 20 + ks <= all.size();) { const u8* h = &all[p]; if (le32(h) != RECORD) { p++; continue; } have.insert(name(h + 20)); p += 20 + ks + (u64)le32(h + 4) + le32(h + 8) + (le32(h + 12) & 0xFFFF) * 2; }
    else { all.clear(); put32(all, version); }
    size_t added = 0; for (auto& [k, r] : records) if (!have.count(k)) { append(all, r); added++; } replace(path, all); printf("pipelines %u listed, %zu added, %zu already there, %zu not in this copy\n", n, added, records.size() - added, missing); return 0;
}
}
