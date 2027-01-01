// What the keys of voice chat are called on a US, a Swiss German and a French keyboard (kbm.cpp): a key is a place, its name is what is printed there.
#include "../../runtime/src/kbm.h"
#include <atomic>
#include <cstdio>
#include <fstream>
std::filesystem::path fs_user_root();
#ifndef _WIN32
int _putenv_s(const char*, const char*); void Sleep(unsigned);
#endif
namespace fs = std::filesystem;
#ifdef _WIN32
#include <windows.h>
struct Keyboard { // for this thread only, and taken away again when the player does not have it
    HKL had = GetKeyboardLayout(0), now = nullptr; bool mine = true; explicit Keyboard(const wchar_t* id) { HKL all[64]; const int n = GetKeyboardLayoutList(64, all); now = LoadKeyboardLayoutW(id, KLF_NOTELLSHELL); for (int i = 0; i < n; i++) mine &= all[i] != now; if (now) ActivateKeyboardLayout(now, 0); }
    ~Keyboard() { ActivateKeyboardLayout(had, 0); if (now && mine) UnloadKeyboardLayout(now); } explicit operator bool() const { return now && GetKeyboardLayout(0) == now; } };
constexpr const wchar_t* US = L"00000409", * SWISS = L"00000807", * FRENCH = L"0000040C";
#else
#include <SDL3/SDL.h>
constexpr int US = 0, SWISS = 1, FRENCH = 2; static int pretended = 0;
extern "C" SDL_Keycode SDL_GetKeyFromScancode(SDL_Scancode s, SDL_Keymod, bool) { // in place of SDL's: what it says with these layouts
    if (pretended == SWISS) { if (s == SDL_SCANCODE_Y) return 'z'; if (s == SDL_SCANCODE_Z) return 'y'; if (s == SDL_SCANCODE_SEMICOLON) return 0xF6; }
    if (pretended == FRENCH) { if (s == SDL_SCANCODE_Q) return 'a'; if (s == SDL_SCANCODE_A) return 'q'; if (s == SDL_SCANCODE_W) return 'z'; if (s == SDL_SCANCODE_Z) return 'w'; if (s == SDL_SCANCODE_SEMICOLON) return 'm'; }
    return s >= SDL_SCANCODE_A && s <= SDL_SCANCODE_Z ? (SDL_Keycode)('a' + s - SDL_SCANCODE_A) : s == SDL_SCANCODE_SEMICOLON ? ';' : 0; }
struct Keyboard { explicit Keyboard(int l) { pretended = l; } ~Keyboard() { pretended = 0; } explicit operator bool() const { return true; } };
#endif
void test_keys(std::atomic<int>& checks, std::atomic<int>& failures, const fs::path& base) {
#define CHECK(c, ...) do { ++checks; if (!(c)) { ++failures; printf("FAIL test_keys.cpp line %d: %s  ", __LINE__, #c); printf("" __VA_ARGS__); printf("\n"); } } while (0)
    const fs::path user = base / "keys"; std::error_code ec; fs::remove_all(user, ec); fs::create_directories(user, ec); auto kept = [&](const char* t) { std::ofstream(user / "controls.txt", std::ios::trunc) << t; }; auto name = [&](int act) { const VoiceKeys v = kbm_kept_voice(user); const int k = act == A_TALK ? v.talk : v.radio; return k ? kbm_key_name(k) : std::string("none"); };
    auto all = [&](auto id, const char* what, const char* t, const char* y, const char* z, const char* semicolon) { const Keyboard k(id); CHECK((bool)k, "%s: not there", what); if (!k) return;
        fs::remove(user / "controls.txt", ec); CHECK(name(A_TALK) == t && name(A_RADIO) == y, "%s: talk %s, radio %s", what, name(A_TALK).c_str(), name(A_RADIO).c_str());
        kept("sensitivity 10\ntalk ;\nradio z\n"); CHECK(name(A_TALK) == semicolon && name(A_RADIO) == z, "%s, changed: talk %s, radio %s", what, name(A_TALK).c_str(), name(A_RADIO).c_str());
        kept("radio none\ntalk mouse4\n"); CHECK(name(A_TALK) == "MOUSE 4" && name(A_RADIO) == "none"); CHECK(kbm_key_name(0x41) == "F7");
        kept("radio nonsense\n"); CHECK(name(A_RADIO) == y, "%s: a word that is no key leaves the first one", what); printf("  %s: talk %s, radio %s; on other places %s, %s\n", what, t, y, z, semicolon); };
    // a controls.txt from before voice chat: a key the player has on something else is not voice's
    kept("reload y\n"); { const VoiceKeys v = kbm_kept_voice(user); CHECK(v.talk == 0x14 && !v.radio && v.f7, "Y reloads: no radio"); } kept("v_fire2 t\n"); { const VoiceKeys v = kbm_kept_voice(user); CHECK(!v.talk && v.radio == 0x15, "T in a vehicle: no talking, as voice is there too"); } kept("knife f7\n"); { const VoiceKeys v = kbm_kept_voice(user); CHECK(v.talk && v.radio && !v.f7, "F7 is a knife: it does not switch voice"); }
    kept("talk g\nradio g\nmelee v\n"); { const VoiceKeys v = kbm_kept_voice(user); CHECK(!v.talk, "chosen, but another one has it too: the other one wins"); }
    all(US, "US", "T", "Y", "Z", ";"); all(SWISS, "Swiss German", "T", "Z", "Y", "\xC3\x96"); all(FRENCH, "French", "T", "Y", "W", "M"); all(US, "US again", "T", "Y", "Z", ";");
    { std::ofstream(fs_user_root() / "controls.txt", std::ios::trunc) << "reload y\nv_fire2 t\nknife f7\n"; const fs::path live = user / "keys"; std::ofstream(live) << ""; _putenv_s("KZ_KBM_LIVE", live.string().c_str()); kbm_init(); // the game itself reads it, and rows are given keys as a player does
      CHECK(!kbm_binding(A_TALK) && !kbm_binding(A_RADIO) && !kbm_voice_f7() && kbm_binding(A_RELOAD) == 0x15, "talk %d, radio %d", kbm_binding(A_TALK), kbm_binding(A_RADIO));
      auto press = [&](int act, const char* key) { kbm_row_press(ROW_ACTIONS + act); std::ofstream(live, std::ios::trunc) << key; Sleep(120); std::ofstream(live, std::ios::trunc) << ""; Sleep(120); };
      press(A_KNIFE, "k"); CHECK(kbm_voice_f7() && kbm_binding(A_KNIFE) == 0x25, "the knife has another key: F7 is voice's again"); press(A_KNIFE, "f7"); CHECK(!kbm_voice_f7() && kbm_binding(A_KNIFE) == 0x41 && !kbm_kept_voice(fs_user_root()).f7, "F7 can be chosen, and then it is not voice's: %X", kbm_binding(A_KNIFE)); press(A_KNIFE, "k"); CHECK(kbm_voice_f7(), "and given back");
      press(A_TALK, "t"); CHECK(kbm_binding(A_TALK) == 0x14 && !kbm_binding(A_VFIRE2), "T chosen for talking: the vehicle loses it"); press(A_RELOAD, "t"); CHECK(!kbm_binding(A_TALK) && kbm_binding(A_RELOAD) == 0x14, "T chosen for reloading: talking loses it"); std::error_code e; fs::remove(fs_user_root() / "controls.txt", e); } }
