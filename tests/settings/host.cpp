// What port_settings.cpp asks of the rest of the port.
#include "../../runtime/src/display_sync.h"
#include "../../runtime/src/gpu/hdr.h"
#include "../../runtime/src/port_settings.h"
#include "../../runtime/src/runtime.h"
#include "../../runtime/src/services.h"
#include <cstdarg>
#include <cstdio>
double test_hz = 240; std::filesystem::path test_root = "build/tests/settings/user";
double display_hz() { return test_hz; } void display_size(int& w, int& h) { w = 3840; h = 2160; } std::filesystem::path fs_user_root() { return test_root; }
bool gpu_integrated() { return false; } int hdr_peak() { return 0; } int hdr_white() { return 0; } HdrScreen hdr_screen() { return {}; } void hdr_look() {}
void display_mode_changed() {} void picture_shape_changed() {} void pad_rumble_stop() {}
void kz_log(const char*, ...) {} void kz_fatal(PPUContext*, const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); exit(2); }
namespace rsx { extern std::atomic<bool> kz_bug_key; std::atomic<bool> kz_bug_key{ false }; } int soldier_share() { return 100; } // KZ_SET_LIVE, tests of the game
