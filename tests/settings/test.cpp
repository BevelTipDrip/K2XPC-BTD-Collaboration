// FRAME RATE: the player's own number (CUSTOM), its place in port_settings.txt, and the order in which the menu goes through the rates.
#include "../../runtime/src/port_settings.h"
#include "../../runtime/src/runtime.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>
extern double test_hz; extern std::filesystem::path test_root; static int wrong, checks;
static void is(bool ok, const char* what) { checks++; if (!ok) { wrong++; printf("WRONG: %s\n", what); } }
static std::string order() { std::string o; const std::string first = gfx_value(GFX_FPS); std::string v = first; do { o += (o.empty() ? "" : " | ") + v; gfx_step(GFX_FPS, 1); v = gfx_value(GFX_FPS); } while (v != first && o.size() < 600); return o; }
int main() {
    const struct { const wchar_t* text; int want; } P[] = { { L"59.997", 59997 }, { L"59,997", 59997 }, { L" 60 fps", 60000 }, { L"60", 60000 }, { L"30", 30000 }, { L"29.999", 0 }, { L"1000", 1000000 }, { L"1000.001", 0 }, { L"", 0 }, { L".", 0 }, { L"abc", 0 }, { L"60.0.1", 0 }, { L"-60", 0 }, { L"143.8564", 143856 }, { L"99999999999999999999", 0 }, { L"237.", 237000 } };
    for (auto& p : P) { const int v = cap_parse(p.text); is(v == p.want, "cap_parse"); if (v != p.want) printf("  \"%ls\": %d, not %d\n", p.text, v, p.want); }
    is(cap_text(59.997) == "59.997", "text 59.997"); is(cap_text(60) == "60", "text 60"); is(cap_text(100) == "100", "text 100"); is(cap_text(59.94) == "59.94", "text 59.94"); is(cap_text(239.9966) == "239.997", "text 239.997");
    for (int v = CAP_LEAST; v <= CAP_MOST; v += 7) { const std::string s = cap_text(v / 1000.); if (cap_parse(std::wstring(s.begin(), s.end())) != v) { is(false, "a number does not come back as it was written"); break; } } checks++;
    const auto f = test_root / "port_settings.txt"; std::filesystem::create_directories(test_root); std::error_code ec; std::filesystem::remove(f, ec);
    is(cap_read(f) == 60000, "60 without a file"); is(cap_write(f, 59997) && cap_read(f) == 59997, "written without a file");
    { std::ofstream o(f); o << "display 1\nfps 60\nmsaa 2\ncustom_fps 50000\ngyro 1\n"; } is(cap_write(f, 143856), "written"); { std::ifstream i(f); std::stringstream s; s << i.rdbuf(); is(s.str() == "display 1\nfps 60\nmsaa 2\ngyro 1\ncustom_fps 143856\n", "the rest of the file stays"); }
    port_settings_load(); is(custom_fps() == 143.856 && port_settings().fps == 60, "loaded");
    for (double hz : { 240., 60., 59.94006, 90., 144., 0. }) { test_hz = hz; const std::string o = order(); printf("%8.3f Hz: %s\n", hz, o.c_str()); is(o.find("143.856") != o.npos, "CUSTOM is there"); }
    test_hz = 240; for (int n = 0; n < 40 && gfx_now(GFX_FPS) != FPS_CUSTOM; n++) gfx_step(GFX_FPS, 1); is(gfx_now(GFX_FPS) == FPS_CUSTOM, "CUSTOM can be chosen"); is(cap_read(f) == 143856, "the game keeps the number when it saves"); is(frames_ahead() == 1, "AUTO is 1 at CUSTOM");
    { std::ifstream i(f); std::stringstream s; s << i.rdbuf(); is(s.str().find("fps -4\n") != std::string::npos, "saved as -4"); } gfx_step(GFX_FPS, 1); is(gfx_now(GFX_FPS) == -1, "UNCAPPED is the last"); gfx_step(GFX_FPS, 1); is(gfx_now(GFX_FPS) == 30, "then 30 again");
 { const auto fps = [](int v) { for (int n = 0; n < 40 && gfx_now(GFX_FPS) != v; n++) gfx_step(GFX_FPS, 1); }; is(gfx_now(GFX_PRESENT) == 0, "PRESENT MODE begins at AUTO"); fps(60); is(gfx_value(GFX_PRESENT).find("(MAILBOX)") != std::string::npos, "AUTO is MAILBOX at a rate of ours"); fps(FPS_VRR); is(gfx_value(GFX_PRESENT).find("(IMMEDIATE)") != std::string::npos, "AUTO shows each at once at VRR");
      gfx_step(GFX_PRESENT, 1); is(gfx_value(GFX_PRESENT) == "MAILBOX", "then MAILBOX"); gfx_step(GFX_PRESENT, 1); is(gfx_value(GFX_PRESENT) == "FIFO", "then FIFO"); { std::ifstream i(f); std::stringstream t; t << i.rdbuf(); is(t.str().find("present_mode 2\n") != std::string::npos, "saved as 2"); } gfx_step(GFX_PRESENT, 1); is(gfx_now(GFX_PRESENT) == 0, "and round again"); }
 test_hz = 240; { for (int n = 0; n < 40 && gfx_now(GFX_RESERVE) != 0; n++) gfx_step(GFX_RESERVE, 1); const struct { int fps; const char* text; } A[] = { { 60, "(4.0 MS)" }, { 120, "(2.1 MS)" }, { 30, "(4.0 MS)" }, { 0, "(1.0 MS)" }, { -1, "(OFF)" }, { FPS_VRR, "(OFF)" } };
      for (auto& a : A) { for (int n = 0; n < 40 && gfx_now(GFX_FPS) != a.fps; n++) gfx_step(GFX_FPS, 1); const std::string t = gfx_value(GFX_RESERVE); is(t.find(a.text) != t.npos, "FRAME RESERVE AUTO says its length"); if (t.find(a.text) == t.npos) printf("  at %d: %s\n", a.fps, t.c_str()); } }
    is(reserve_auto(1e9 / 237, 1e6) > 1.05e6 && reserve_auto(1e9 / 237, 1e6) < 1.06e6 && reserve_auto(2e6, 1e6) == 1e6 && reserve_auto(1e9 / 60, 5e6) == 5e6, "the length of AUTO");
    { std::string o; const int v[] = { 0, 2, 4, 6, 8, 10, -1 }; for (int x : v) { is(gfx_now(GFX_WAIT) == x && input_spare() == x, "INPUT WAIT goes through its values"); o += (o.empty() ? "" : " | ") + gfx_value(GFX_WAIT); gfx_step(GFX_WAIT, 1); } printf("INPUT WAIT: %s\n", o.c_str()); is(o == "AUTO | 2 MS TO SPARE | 4 MS TO SPARE | 6 MS TO SPARE | 8 MS TO SPARE | 10 MS TO SPARE | OFF" && gfx_now(GFX_WAIT) == 0, "INPUT WAIT's texts, and round again");
      gfx_step(GFX_WAIT, 1); gfx_step(GFX_WAIT, 1); std::ifstream i(f); std::stringstream t; t << i.rdbuf(); is(t.str().find("input_wait 4\n") != t.str().npos, "INPUT WAIT is saved"); port_settings_load(); is(input_spare() == 4, "and loaded"); }
    { const struct { int fps; double hz, custom; int most, want; } M[] = { { -1, 240, 60, 60, 60 }, { FPS_VRR, 240, 60, 60, 60 }, { 240, 240, 60, 60, 60 }, { 120, 0, 60, 60, 60 }, { 75, 60, 60, 60, 60 }, { 60, 240, 60, 60, 60 }, { 45, 90, 60, 60, 45 }, { 30, 240, 60, 60, 30 }, { 0, 240, 60, 60, 60 }, { 0, 89.99, 60, 60, 60 },
          { 0, 60.1, 60, 60, 0 }, { 0, 59.94, 60, 60, 0 }, { 0, 0, 60, 60, 0 }, { -2, 240, 60, 60, 60 }, { -2, 120, 60, 60, -2 }, { -2, 90, 60, 60, -2 }, { FPS_CUSTOM, 240, 237, 60, 60 }, { FPS_CUSTOM, 240, 59.997, 60, FPS_CUSTOM }, { FPS_CUSTOM, 240, 40, 60, FPS_CUSTOM }, { -1, 240, 60, 0, -1 }, { FPS_VRR, 240, 60, 0, FPS_VRR } };
      for (auto& m : M) { const int v = menu_rate(m.fps, m.hz, m.custom, m.most); is(v == m.want, "the rate in menus"); if (v != m.want) printf("  %d at %.2f Hz, custom %.3f, most %d: %d, not %d\n", m.fps, m.hz, m.custom, m.most, v, m.want); } }
    printf("settings: %d checks, %d wrong\n", checks, wrong); return wrong != 0;
}
