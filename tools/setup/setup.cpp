// See setup.h
#include "setup.h"
#include "../spurecomp/spu_recomp.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <new>
#include <thread>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#endif

namespace fs = std::filesystem;
namespace setup {
std::string shown(const fs::path& p) { const auto u = p.u8string(); return std::string(u.begin(), u.end()); }
bool wanted(int argc, char** argv) { return argc >= 2 && (!strcmp(argv[1], "--recompile-spu") || !strcmp(argv[1], "--collect-shaders")); }

int main(int argc, char** argv) {
    std::vector<fs::path> a; unsigned jobs = std::max(1u, std::thread::hardware_concurrency()); fs::path patches; std::vector<std::pair<int, fs::path>> packs;
#ifdef _WIN32 // as they were given: argv has lost the letters that this PC's code page lacks
    int n = 0; wchar_t** w = CommandLineToArgvW(GetCommandLineW(), &n); if (!w) return 1; std::vector<fs::path> all(w + 1, w + n); LocalFree(w); (void)argc;
#else
    std::vector<fs::path> all(argv + 1, argv + argc);
#endif
    try {
        for (size_t i = 1; i < all.size(); i++) {
            const bool one = i + 1 < all.size(); if (all[i] == "--jobs" && one) jobs = (unsigned)std::max(1, atoi(all[++i].string().c_str())); else if (all[i] == "--patches" && one) patches = all[++i];
            else if (all[i] == "--pack" && i + 2 < all.size()) { packs.push_back({ atoi(all[i + 1].string().c_str()), all[i + 2] }); i += 2; } else a.push_back(all[i]);
        }
        if (!strcmp(argv[1], "--collect-shaders")) { if (a.size() != 5) { fprintf(stderr, "--collect-shaders ARCHIVE EBOOT.elf LIST.k2x PROGRAMS_OUT GPU_DIR [--jobs N] [--patches DIR] [--pack N FILE ...]\n"); return 2; } return collect_shaders(a[0], a[1], a[2], a[3], a[4], jobs, patches, packs); }
        if (a.size() != 2) { fprintf(stderr, "--recompile-spu EBOOT.elf OUT_DIR [--jobs N]\n"); return 2; }
        std::ifstream f(a[0], std::ios::binary); if (!f) throw std::runtime_error("cannot open " + shown(a[0])); const std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), {}); fs::create_directories(a[1]);
        return spurecomp::run(d, [&](const std::string& name, const std::string& text) { std::ofstream o(a[1] / name, std::ios::binary); o << text; o.close(); if (!o) throw std::runtime_error("cannot write " + name + ": is the drive full?"); }, jobs);
    } catch (const std::bad_alloc&) { fprintf(stderr, "there is not enough free memory: close other programs, or choose fewer threads\n"); } catch (const std::exception& e) { fprintf(stderr, "%s\n", e.what()); } return 1;
}
}
