// Compares the post effects on the GPU (runtime/src/gpu/post.cpp) with what the engine's SPU programs computed.
//   post_tests FILE.. : captures written by KZ_POST_CAPTURE (memory before and after every node of the graph). They hold game data: not part of the source.
#include "../rsx/host.h"
#include "../../runtime/src/gpu/post.h"
#include "../../runtime/src/gcm.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
using namespace rsx;
static const char* const NAMES[] = { "blur amount", "blur across", "blur down", "scale", "clear", "enlarge", "motion blur", "depth of field", "halve", "bloom capture", "bloom sum", "vignette", "lens reflections", "grain weight" };
static int module(u32 ea) {
    static const std::map<u32, int> m = { { 0xD7FE00, 21 }, { 0xD69D00, 13 }, { 0xD6CE80, 14 }, { 0xD66000, 11 }, { 0xD5C580, 6 }, { 0xD61F00, 9 }, { 0xD7AA80, 19 }, { 0xD7D100, 20 }, { 0xD60280, 8 }, { 0xD6FC00, 15 }, { 0xD72E80, 16 }, { 0xD78F00, 18 }, { 0xD75780, 17 }, { 0xD5DF80, 7 } };
    auto i = m.find(ea); return i == m.end() ? -1 : i->second;
}
static void commit(u32 a, u32 n) { static std::map<u32, bool> have; for (u32 p = a & ~0xFFFFu; p < a + n; p += 0x10000) if (!have[p]) { have[p] = true; mem_commit(p, 0x10000); } }
struct Stat { u64 parts = 0, off = 0, far = 0, high = 0; u32 worst = 0; };
static std::map<std::string, Stat> stats; static bool verbose, rounds, on_images; static std::string shots; static float shape_of = 1; // --shape 1.344: 21:9
static void picture_file(const std::string& name, const std::vector<u8>& bgra, u32 w, u32 h, int channel = -1) { // channel: that one alone
    std::vector<u8> d = bgra; if (channel >= 0) for (size_t k = 0; k < d.size(); k += 4) d[k] = d[k + 1] = d[k + 2] = d[k + channel]; u32 n = (u32)d.size(), head[13] = { 54 + n, 0, 54, 40, w, (u32)-(s32)h, 1 | 32 << 16, 0, n, 2835, 2835, 0, 0 }; for (u32 k = 3; k < n; k += 4) d[k] = 255;
    FILE* f = fopen(name.c_str(), "wb"); if (!f) return; fwrite("BM", 1, 2, f); fwrite(head, 4, 13, f); fwrite(d.data(), 1, n, f); fclose(f);
}
static void compare(const std::string& name, const std::vector<u8>& got, const u8* want, bool wide, u32 w, int file, int index) {
    Stat& s = stats[name]; Stat one; u32 at = 0; auto part = [&](u32 k, u32 a, u32 b) { const u32 d = a > b ? a - b : b - a; one.parts++; one.off += d != 0; one.high += a > b; one.far += d > 1; if (d > one.worst) { one.worst = d; at = k; } };
    if (wide) for (u32 k = 0; k < got.size(); k += 2) part(k, got[k] << 8 | got[k + 1], want[k] << 8 | want[k + 1]); else for (u32 k = 0; k < got.size(); k++) part(k, got[k], want[k]);
    if (verbose || one.far) printf("  %d.%02d %-18s off %6.3f%%  by more than 1: %llu  worst %u at x %u y %u channel %u: %u, should be %u\n", file, index, name.c_str(), 100.0 * one.off / one.parts, one.far, one.worst, at / (wide ? 8 : 4) % w, at / (wide ? 8 : 4) / w, wide ? at % 8 / 2 : at % 4, wide ? got[at] << 8 | got[at + 1] : got[at], wide ? want[at] << 8 | want[at + 1] : want[at]);
    s.parts += one.parts; s.off += one.off; s.far += one.far; s.high += one.high; s.worst = std::max(s.worst, one.worst);
}
int main(int argc, char** argv) {
    host_init(); VulkanOptions o; o.window = false; o.load_programs = false; o.validate = true; backend_start(o); int files = 0, refused = 0;
    for (int a = 1; a < argc; a++) {
        if (!strcmp(argv[a], "-v")) { verbose = true; continue; } if (!strcmp(argv[a], "--round")) { rounds = true; continue; } if (!strcmp(argv[a], "--hd")) { on_images = true; continue; } if (!strcmp(argv[a], "--smooth")) { post_test_smooth = true; continue; } if (!strcmp(argv[a], "--shots")) { shots = argv[++a]; continue; } if (!strcmp(argv[a], "--shape")) { shape_of = (float)atof(argv[++a]); continue; }
        FILE* f = fopen(argv[a], "rb"); if (!f) { printf("cannot open %s\n", argv[a]); return 1; } std::vector<u8> d; _fseeki64(f, 0, SEEK_END); d.resize((size_t)_ftelli64(f)); rewind(f); if (fread(d.data(), 1, d.size(), f) != d.size()) return 1; fclose(f);
        size_t p = 0; auto w = [&] { u32 v; memcpy(&v, &d[p], 4); p += 4; return v; }; std::vector<u8> mem, after; u32 lo = 0, node = 0, jobs = 0; int index = 0; PostPlan all; std::vector<u8> first;
        auto check = [&] { // the node whose description and result have been read
            if (!node) return; st16(g_mem + node, 0); PostPlan one; memcpy(g_mem + lo, mem.data(), mem.size()); if (!post_parse(one, node, module)) { printf("  %d.%02d refused: %s\n", files, index, one.why.c_str()); refused++; } else {
                post_parse(all, node, module); const PostNode& n = one.nodes[0]; post_run(one, true); std::string name = NAMES[n.op]; if (n.op <= 2) name += n.wide ? " 64" : n.kind == 2 ? " x2" : n.kind == 1 ? " x1" : ""; else if (n.op == 5) name += n.wide ? " 64" : n.kind == 4 ? " add" : n.kind == 2 ? " over" : ""; else if (n.wide) name += " 64";
                compare(name, post_read(n.dst, n.ds * n.h), &after[n.dst - lo], n.wide, n.w, files, index); }
            mem = after; index++; node = 0; };
        for (bool end = false; !end;) switch (w()) {
        case 'M': { u32 ea = w(), n = w(); commit(ea, n); if (mem.empty()) { lo = ea; mem.assign(&d[p], &d[p] + n); after = mem; first = mem; } else memcpy(&after[ea - lo], &d[p], n); p += n; break; }
        case 'H': w(); w(); w(); break;
        case 'N': check(); node = w(); commit(node, 64); memcpy(g_mem + node, &d[p], 64); p += 64; jobs = 0; break;
        case 'J': { u32 n = w(), ea = w(), hi = w(), list = ld32(g_mem + node + 32); commit(ea, n); memcpy(g_mem + ea, &d[p], n); p += n; commit(list + jobs * 8, 8); st32(g_mem + list + jobs * 8, hi); st32(g_mem + list + jobs * 8 + 4, ea); jobs++; break; }
        case 'B': { u32 ea = w(), n = w(); if (n && ea > 0x10000 - 16) { commit(ea, n); memcpy(g_mem + ea, &d[p], n); p += n; } else p += 4; break; }
        case 'E': check(); end = true; break;
        default: printf("%s is damaged\n", argv[a]); return 1; }
        // the whole graph in one go, as in the game: only the two pictures the RSX uses count
        memcpy(g_mem + lo, first.data(), first.size()); post_run(all, true); for (auto it = all.nodes.rbegin(); it != all.nodes.rend(); ++it) { if (it->wide) continue; if (it->op == 13) compare("RESULT reflections and grain", post_read(it->dst, it->ds * it->h), &mem[it->dst - lo], false, it->w, files, 99); if (it->w == 640 && it->dst == all.nodes.back().dst + 0 ) {} if (it->op == 5 && it->kind == 2) { compare("RESULT picture", post_read(it->dst, it->ds * it->h), &mem[it->dst - lo], false, it->w, files, 98); break; } }
        // Above the console's size: post_hd.cpp against post.cpp. The picture as the player sees it: the graph's own input with the result laid over it.
        if (on_images) for (u32 S : { 2u, 3u, 4u, 6u }) for (int off : { 0, (int)(FX_MOTION | FX_DOF | FX_BLOOM | FX_LENS | FX_GRAIN), (int)FX_MOTION, (int)FX_DOF, (int)FX_BLOOM, (int)FX_LENS, (int)FX_GRAIN }) {
            if (off && S != 6) continue; memcpy(g_mem + lo, first.data(), first.size()); PostPlan plan = all; post_switch(plan, (u32)off); std::vector<u8> got[2]; std::string why; u32 result = 0; if (!post_hd_test(plan, S, shape_of, got[0], got[1], result, why)) { printf("  %d: S %u, off %d: not on images: %s\n", files, S, off, why.c_str()); refused++; continue; }
            { std::vector<u8> real[2]; u32 r = 0; memcpy(g_mem + lo, first.data(), first.size()); if (!post_hd_test(plan, S, shape_of, real[0], real[1], r, why, true) || real[0] != got[0] || real[1] != got[1]) { printf("  %d: S %u, off %d: another picture with the depth as a float\n", files, S, off); refused++; } }
            memcpy(g_mem + lo, first.data(), first.size()); post_run(plan, true, shape_of, S); const PostNode* g = nullptr; for (auto& n : plan.nodes) if (n.op == 13) g = &n; const u32 T = S == 6 ? 3 : S == 4 ? 2 : S; std::vector<u8> old[2] = { post_read_scaled(result, 640 * 360 * 4, S), post_read_scaled(g->dst, g->ds * g->h, S) }; for (auto& v : old) for (size_t k = 0; k < v.size(); k += 4) std::swap(v[k], v[k + 3]), std::swap(v[k + 1], v[k + 2]);
            if (T != S) { std::vector<u8> s(160 * 90 * T * T * 4); const u32 m = S / T, w = 160 * T; for (u32 y = 0; y < 90 * T; y++) for (u32 x = 0; x < w; x++) for (u32 c = 0; c < 4; c++) { u32 a = 0; for (u32 j = 0; j < m; j++) for (u32 i = 0; i < m; i++) a += old[1][((y * m + j) * 160 * S + x * m + i) * 4 + c]; s[(y * w + x) * 4 + c] = (u8)((a + m * m / 2) / (m * m)); } old[1] = std::move(s); }
            for (int r = 0; r < 2; r++) for (int c = 0; c < 4; c++) { u64 sum = 0, by[5] = {}; s64 net = 0; u32 worst = 0, at = 0; const size_t n = old[r].size() / 4; for (size_t k = 0; k < n; k++) { const int x = got[r][k * 4 + c], y = old[r][k * 4 + c]; const u32 e = (u32)abs(x - y); sum += e; net += x - y; by[e > 16 ? 4 : e > 4 ? 3 : e > 2 ? 2 : e > 0 ? 1 : 0]++; if (e > worst) worst = e, at = (u32)k; }
                const u32 w = (r ? 160 * T : 640 * S); printf("  %d S %u off %-2d %-8s %c mean %.3f net %+.3f  same %5.1f%%  1-2 %5.2f%%  3-4 %5.2f%%  5-16 %5.2f%%  more %6.3f%%  worst %u at %u,%u: %u, was %u\n", files, S, off, r ? "lens" : "picture", "bgra"[c], (double)sum / n, (double)net / n, 100.0 * by[0] / n, 100.0 * by[1] / n, 100.0 * by[2] / n, 100.0 * by[3] / n, 100.0 * by[4] / n, worst, at % w, at / w, got[r][at * 4 + c], old[r][at * 4 + c]); }
            if (!shots.empty() && (S == 6 || S == 4) && !off) for (int r = 0; r < 2; r++) { const u32 w = r ? 160 * T : 640 * S, h = r ? 90 * T : 360 * S; const std::string b = shots + "_" + std::to_string(files) + "_S" + std::to_string(S) + (r ? "_lens" : "_picture"); picture_file(b + "_new.bmp", got[r], w, h); picture_file(b + "_old.bmp", old[r], w, h); picture_file(b + "_new_a.bmp", got[r], w, h, 3); picture_file(b + "_old_a.bmp", old[r], w, h, 3); } }
        // ASPECT RATIO: a bright disc that is round on the screen has to glow round: across it covers fewer of the wider pixels (or down, of the higher ones). "before": blurred as if the pixels were square
        if (rounds) for (float shape : { 1.f, 43 / 32.f, 2.f, .9f }) for (u32 S : { 1u, 2u, 3u, 6u }) for (int fixed = 0; fixed < (shape == 1 ? 1 : 2); fixed++) {
            memcpy(g_mem + lo, first.data(), first.size()); std::vector<std::pair<u32, u32>> made; auto ours = [&](u32 ea) { for (auto& [x, y] : made) if (x <= ea && ea < y) return true; return false; }; const float rx = 20 / std::max(shape, 1.f), ry = 20 * std::min(shape, 1.f);
            for (auto& n : all.nodes) { if (n.src && !ours(n.src) && n.op != 0 && n.ss == 2560) for (int y = 0; y < 360; y++) for (int x = 0; x < 640; x++) { const float a = (x - 319.5f) / rx, b = (y - 179.5f) / ry; st32(g_mem + n.src + y * n.ss + x * 4, a * a + b * b < 1 ? 0xFFFFFFFF : 0); } made.push_back({ n.dst, n.dst + n.ds * n.h }); }
            post_run(all, true, fixed ? shape : 1, S); for (auto& n : all.nodes) if (n.op == 10) { // how far the glow reaches from the middle until it has fallen to a sixteenth, a quarter, half of white
                const u32 W = n.w * S, H = n.h * S; const auto r = post_read_scaled(n.dst, n.ds * n.h, S); auto v = [&](float x, float y) { const int a = (int)x, b = (int)y; const float e = x - a, f = y - b; auto at = [&](int c, int d) { return (float)r[d * n.ds * S + c * 4 + 2]; }; return (at(a, b) * (1 - e) + at(a + 1, b) * e) * (1 - f) + (at(a, b + 1) * (1 - e) + at(a + 1, b + 1) * e) * f; };
                const float mx = W / 2 - .5f, my = H / 2 - .5f, top = v(mx, my); printf("  shape %.3f %s: glow %ux%u, middle %3.0f, wide against high on the screen at 1/2, 1/4, 1/16:", shape, fixed || shape == 1 ? "        " : "(before)", W, H, top);
                for (float part : { 2.f, 4.f, 16.f }) { float a = 0, b = 0; while (a < 150 * S && v(mx + a, my) > top / part) a += .05f; while (b < 88 * S && v(mx, my + b) > top / part) b += .05f; printf("  %.1f/%.1f = %.2f", a, b, a * shape / b); } printf("\n"); } }
        files++;
    }
    for (auto& [n, s] : stats) printf("%-30s %10llu values, %7.4f%% off by one, %llu further off, worst %u, too high %.0f%%\n", n.c_str(), s.parts, 100.0 * (s.off - s.far) / s.parts, s.far, s.worst, s.off ? 100.0 * s.high / s.off : 0.0);
    backend_wait(); vk_shutdown(); printf("%d captures, %d nodes refused, %u validation errors\n", files, refused, vk_errors.load()); return refused || vk_errors ? 1 : 0;
}
