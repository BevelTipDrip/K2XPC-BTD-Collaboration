// The engine has one place for both careers, +A54 to +ACF of the player's profile: the points and their three changes, two bytes of honor ranks, 24 ribbons, the matches won. After the sign-in the
// server's page puts its own numbers there and saves (SetMPScore, SetRibbonAmount, SetMatchesWon), and what SKIRMISH had given before was gone for good. So the place is lent out: while the game is
// online it has the server's career, before and after that SKIRMISH's, and the save has SKIRMISH's at any time. The server's is kept in userdata/career_online.bin as it was when the player left: the
// server sends nearly all of it at the next sign-in anyway. A player who was never online has no such file and begins there at nothing, whatever SKIRMISH says.
#include "career.h"
#include "files.h"
#include "runtime.h"
#include "services.h"
#include <cstring>
#include <mutex>
constexpr u32 PROFILE = 0x11B0780, BEGIN = 0xA54, MANY = 0xAD0 - BEGIN, SAVED = 0x24; // SAVED: PROFILE.DAT begins with this place of the profile
static std::mutex lock; static std::vector<u8> own; static bool away = false, lent = false; // own: SKIRMISH's while the game is online (away); lent: that was so since the start
static u32 place() { const u32 p = ld32(P(PROFILE)); return p >= 0x10000 && p < 0xE0000000 && !(p & 3) ? p + BEGIN : 0; }
static std::filesystem::path file() { return fs_user_root() / "career_online.bin"; }

void career_update(bool online) {
    if (online == away) return; const u32 at = place(); if (!at) return; std::lock_guard g(lock);
    if (online) { own.assign(P(at), P(at) + MANY); std::string s; if (files_json::slurp(file(), s, MANY) != files_json::Got::yes || s.size() != MANY) s.assign(MANY, '\0'); memcpy(P(at), s.data(), MANY); lent = true; }
    else { files_json::replace(file(), std::string((const char*)P(at), MANY)); memcpy(P(at), own.data(), MANY); }
    away = online; kz_log("career: %s, %u points", online ? "the server's" : "SKIRMISH's", ld32(P(at)));
}
bool career_clean(const std::string& name, unsigned at, const unsigned char* d, unsigned size, std::vector<unsigned char>& out) {
    constexpr unsigned from = BEGIN - SAVED; if (name != "PROFILE.DAT" || at > from || at + size < from + MANY) return false; std::lock_guard g(lock); const u32 p = place(); if (!lent || !p) return false;
    if (out.empty()) out.assign(d, d + size); memcpy(&out[from - at], away ? own.data() : P(p), MANY); return true; // the game may have made its copy just before the way back
}
