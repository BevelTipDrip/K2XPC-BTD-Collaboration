// The Steam Deck's back buttons beside Steam (linux/src/steam_hid.cpp). `back_tests pipe`: a pretended Deck in a pipe. `back_tests deck`: on a Deck with Steam running, only listens; nobody has to press anything.
#include "../src/steam_hid.cpp"
#include <cstdarg>
#include <sys/stat.h>
static int bad; static std::atomic<int> gyro{ 0 }; static std::atomic<bool> asked_for_motion{ false }; static void check(bool c, const char* w) { printf("%s  %s\n", c ? "ok  " : "BAD ", w); bad += !c; }
void kz_log(const char* f, ...) { char b[600]; va_list v; va_start(v, f); vsnprintf(b, sizeof b, f, v); va_end(v); printf("      %s\n", b); asked_for_motion = asked_for_motion || strstr(b, "asked for them"); } bool steam_deck_pad() { return true; } int gfx_now(int i) { return i == GFX_GYRO ? gyro.load() : 0; }
static unsigned held() { return pad_back.ask(voice_pad_ms()); }
static void nap(int ms) { usleep((useconds_t)ms * 1000); }
int main(int argc, char** v) {
    if (argc > 1 && !strcmp(v[1], "pipe")) {
        char p[] = "/tmp/backXXXXXX"; if (!mkdtemp(p)) return 2; const std::string f = std::string(p) + "/deck"; mkfifo(f.c_str(), 0600); setenv("KZ_HIDRAW", f.c_str(), 1); const int w = open(f.c_str(), O_RDWR); auto say = [&](uint32_t lo, uint32_t hi, int n) { uint8_t b[64]{ 1, 0, 9, 60 }; memcpy(b + 8, &lo, 4); memcpy(b + 12, &hi, 4); for (int i = 0; i < n; i++) { if (write(w, b, 64) != 64) bad++; nap(4); } };
        steam_hid_start(); nap(300); check(!steam_hid_live(), "neither aiming by motion nor voice: not read"); pad_back_wanted = true; nap(300); say(0, 0, 20); check(steam_hid_live() && !held(), "voice wants them: read"); say(0, 0x400, 10); nap(20); check(held() == 1, "R4"); say(0, 0x200, 10); nap(20); check(held() == 2, "L4"); say(0, 0x600, 10); nap(20); check(held() == 3, "both"); say(0x18000 | 0x80, 0, 10); nap(20); check(held() == 0, "L5, R5 and A: neither");
        say(0, 0x400, 10); nap(20); pad_back_wanted = false; say(0, 0x400, 40); nap(300); check(held() == 0, "no longer wanted while held: let go"); check(!asked_for_motion, "the motion sensors are left alone"); }
    else { steam_hid_start(); nap(500); check(!steam_hid_live(), "not wanted: not opened"); pad_back_wanted = true; nap(3000); check(steam_hid_live(), "the Deck is read beside Steam"); check(!held(), "nobody presses, nothing is pressed"); check(!asked_for_motion, "the motion sensors are left as Steam has them"); pad_back_wanted = false; nap(1500); check(!steam_hid_live(), "closed again"); }
    printf("%s\n", bad ? "FAILED" : "all right"); fflush(stdout); _exit(bad != 0); }
