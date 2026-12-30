// The parts of the first start that K2XPC.exe does in a program run of its own, below the launcher's priority and with its own log (game_build.cpp):
//   K2XPC.exe --recompile-spu EBOOT.elf OUT_DIR [--jobs N]                                                                         the SPU programs -> C++ (tools/spurecomp)
//   K2XPC.exe --collect-shaders ARCHIVE EBOOT.elf LIST.k2x PROGRAMS_OUT GPU_DIR [--jobs N] [--patches DIR] [--pack N FILE ...]     the shaders of the player's copy (collect.cpp)
#pragma once
#include <filesystem>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace setup {
bool wanted(int argc, char** argv);    // is this one of those runs?
int main(int argc, char** argv);       // the program's exit code; what went wrong is printed
std::string shown(const std::filesystem::path& p); // as UTF-8, for messages
int collect_shaders(const std::filesystem::path& archive, const std::filesystem::path& eboot, const std::filesystem::path& listing, const std::filesystem::path& programs_out, const std::filesystem::path& gpu, unsigned jobs, const std::filesystem::path& patches, const std::vector<std::pair<int, std::filesystem::path>>& packs);
}
