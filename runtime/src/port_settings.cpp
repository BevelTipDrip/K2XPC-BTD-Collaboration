#include "port_settings.h"
#include "gpu/hdr.h"
#include "port_text.h"
#include "runtime.h"
#include "services.h"
#include "display_sync.h"
#include <algorithm>
#include <cmath>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <vector>

std::atomic<unsigned> msaa_unsafe{ 0 }; static bool msaa_blocked(int v) { return v != 1 && msaa_unsafe & (v ? v : 2); }
struct Setting { const char* id, * label; int first, least, most; std::vector<int> list; std::atomic<int> now{ 0 }; bool fixed = false; // first: until the player chooses. 0: see picture()
    bool valid(int v) const { if (list.empty()) return v >= least && v <= most; for (int x : list) if (x == v) return true; return false; } };
#define ZONE_VALUES { 2, 4, 6, 8, 10, 12, 15, 20, 25, 0, 30, 35, 40, 45, 50 } // 0, the console's 29, stands at its place among them
#define SATURATION_VALUES [] { std::vector<int> l; for (int v = 0; v <= 200; v += 5) l.push_back(v); return l; }()
#define LOD_VALUES { 50, 60, 70, 80, 90, 100, 125, 150, 175, 200, 250, 300 }
#define CHARACTER_VALUES { 100, 125, 150, 175, 200, 225, 250, 275, 300 } // nothing below: the console's own are coarse from 5 m on. Above 300 it costs without being seen
#define SHADOW_VALUES { 50, 60, 70, 80, 90, 100, 125, 150, 175, 200, 250, 300 } // 400 cost 23 % of the frame rate where the processor is the limit
#ifdef _WIN32
#define LEAD_ROW
#define FPS_VALUES { 30, 45, 60, 75, 90, 120, -2, FPS_VRR, 0, FPS_CUSTOM, -1 } // the menu goes through them by what they come to on this screen (fps_order)
#else
#define FPS_VALUES { 30, 45, 60, 75, 90, 120, -2, 0, FPS_CUSTOM, -1 }
#define LEAD_ROW { "refresh_lead", "LEAD BEFORE REFRESH", 0, 0, 0, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20 } },
#endif
#define STRENGTH_VALUES [] { std::vector<int> l; for (int v = 0; v <= 100; v += 5) l.push_back(v); return l; }()
static Setting settings[GFX_ROWS] = { { "display", "DISPLAY MODE", 1, 0, 0, { 0, 1, 2 } }, { "aspect", "ASPECT RATIO", 0, 0, 0, { 0, 1, 2, 3, 4 } }, { "resolution", "RESOLUTION", 0, 0, 4320 }, { "fps", "FRAME RATE", 0, 0, 0, FPS_VALUES }, { "cut_fps", "CUTSCENE FRAME RATE", 1, 0, 0, { 30, 1 } }, { "frames_ahead", "FRAMES AHEAD", 0, 0, 0, { 0, -1, 1, 2 } }, { "input_wait", "INPUT WAIT", 0, 0, 0, { 0, 2, 4, 6, 8, 10, -1 } }, { "frame_reserve", "FRAME RESERVE", 0, 0, 0, { 0, -1, 25, 50, 75, 100 } }, { "present_mode", "PRESENT MODE", 0, 0, 0, { 0, 1, 2 } }, LEAD_ROW { "counter", "FPS COUNTER", 0, 0, 0, { 0, 1, 2 } }, { "saturation", "SATURATION", 100, 0, 0, SATURATION_VALUES }, { "hdr", "HDR", 0, 0, 0, { 0, 1 } }, { "hdr_white", "HDR BRIGHTNESS", 0, 0, 0, { 0, 80, 100, 120, 140, 160, 180, 200, 220, 240, 260, 280, 300, 350, 400, 450, 500 } }, { "hdr_peak", "HDR HIGHLIGHTS", 0, 0, 0, { 0, 400, 500, 600, 700, 800, 900, 1000, 1200, 1500, 2000, 3000, 4000 } }, { "fov", "FIELD OF VIEW", 80, 60, 110 }, { "weapon_fov", "WEAPON FOV", 60, 40, 90 }, { "aim_fov", "AIMING FOV", 70, 40, 100 }, { "msaa", "MSAA", 0, 0, 0, { 0, 1, 2, 4, 8 } }, { "shadows", "SHADOW QUALITY", 0, 0, 0, { 0, 1024, 2048, 3072, 4096 } }, { "shadow_distance", "SHADOW DISTANCE", 100, 0, 0, SHADOW_VALUES }, { "shadow_steady", "STEADY SHADOWS", 0, 0, 0, { 0, 1 } }, { "shadow_edges", "SHADOW EDGES", 0, 0, 0, { 0, 1 } }, { "shadow_soft_distance", "SHADOW SOFTENING DISTANCE", 1, 0, 0, { 1, 2, 3 } }, { "lod", "LEVEL OF DETAIL", 100, 0, 0, LOD_VALUES }, { "character_detail", "CHARACTER DETAIL", 100, 0, 0, CHARACTER_VALUES }, { "post_resolution", "POST EFFECTS RESOLUTION", 1080, 0, 0, { 0, 720, 1080, 1440, 2160 } }, { "motion_blur", "MOTION BLUR", 1, 0, 0, { 1, 0 } }, { "depth_of_field", "DEPTH OF FIELD", 1, 0, 0, { 1, 0 } }, { "bloom", "BLOOM", 1, 0, 0, { 1, 0 } }, { "lens_reflections", "LENS REFLECTIONS", 1, 0, 0, { 1, 0 } }, { "film_grain", "FILM GRAIN", 1, 0, 0, { 1, 0 } }, { "color_grading", "COLOR GRADING", 1, 0, 0, { 1, 0 } }, { "vignette", "VIGNETTE", 1, 0, 0, { 1, 0 } }, { "vibration", "VIBRATION", 1, 0, 0, { 1, 0 } }, { "input_delay", "INPUT DELAY", 0, 0, 0, { 0, 1 } }, { "gyro_aiming", "GYRO AIMING", 0, 0, 0, { 0, 1, 2 } }, { "gyro_type", "GYRO TYPE", 0, 0, 0, { 0, 1 } }, { "gyro_sensitivity", "GYRO SENSITIVITY", 200, 0, 0, { 25, 50, 75, 100, 125, 150, 175, 200, 250, 300, 350, 400, 500, 600 } }, { "left_deadzone", "LEFT STICK DEADZONE", 0, 0, 0, ZONE_VALUES }, { "right_deadzone", "RIGHT STICK DEADZONE", 0, 0, 0, ZONE_VALUES }, { "head_bob", "HEAD BOB", 1, 0, 0, { 1, 0 } }, { "vibration_strength", "VIBRATION STRENGTH", 100, 0, 0, STRENGTH_VALUES }, { "cheat_ammo", "INFINITE AMMO", 0, 0, 0, { 0, 1, 2 } }, { "cheat_grenades", "INFINITE GRENADES", 0, 0, 0, { 0, 1 } }, { "cheat_god", "GOD MODE", 0, 0, 0, { 0, 1, 2 } }, { "cheat_crosshair", "CROSSHAIR ON ELITE", 0, 0, 0, { 0, 1 } }, { "cheat_levels", "UNLOCK ALL LEVELS", 0, 0, 0, { 0, 1 } }, { "cheat_elite", "UNLOCK ELITE DIFFICULTY", 0, 0, 0, { 0, 1 } }, { "trophies", "TROPHIES", 1, 0, 0, { 1, 0 } } };
// ASPECT RATIO: 0 AUTO (the shape of the screen), 1 16:9, 2 16:10, 3 21:9, 4 32:9; each has resolutions of its own. RESOLUTION is kept as the number of lines, so it stays what the player
// chose when the shape changes and changes back: with another shape the nearest one is used. 0: not chosen yet, then the screen's own. With AUTO the screen's own
// is one of the sizes even if it is none of the usual ones (a laptop's 3840x2400); with a shape that is not the screen's the largest that fits is taken.
struct Size { int w, h; }; static const std::vector<Size> shapes[5] = { {}, { { 640, 360 }, { 854, 480 }, { 960, 540 }, { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 } }, { { 960, 600 }, { 1152, 720 }, { 1280, 800 }, { 1440, 900 }, { 1680, 1050 }, { 1920, 1200 }, { 2560, 1600 } }, { { 2560, 1080 }, { 2880, 1200 }, { 3440, 1440 }, { 3840, 1600 } }, { { 3840, 1080 }, { 5120, 1440 } } };
static int shape_auto(Size s) { static const double of[5] = { 0, 16 / 9., 16 / 10., 43 / 18., 32 / 9. }; int best = 1; if (s.h > 0) for (int i = 1; i < 5; i++) if (std::fabs(std::log((double)s.w / s.h / of[i])) < std::fabs(std::log((double)s.w / s.h / of[best])) - 1e-9) best = i; return best; }
static std::atomic<bool> weak{ false }; // graphics built into the processor, and the player has not chosen a resolution: at most 1080 lines (port_settings_load)
static Size screen() { Size s{ 0, 0 }; display_size(s.w, s.h); return s; }
static int shape_now() { const int a = settings[GFX_ASPECT].now; return a ? a : shape_auto(screen()); }
static std::vector<Size> sizes(int shape) {
    std::vector<Size> l = shapes[shape]; const Size s = screen(); if (settings[GFX_ASPECT].now || s.w < 1280 || s.h < 720 || s.w > 16384 || s.h > 4320 || s.w * 5 < s.h * 6 || s.w > s.h * 4) return l;
    std::erase_if(l, [&](Size x) { return x.h == s.h; }); l.insert(std::find_if(l.begin(), l.end(), [&](Size x) { return x.h > s.h; }), s); return l;
}
static size_t size_index(const std::vector<Size>& l) { // which of the shape's resolutions
    const int h = settings[GFX_RESOLUTION].now; size_t best = 0;
    if (!h) { const Size s = screen(); if (!s.h) { for (size_t i = 0; i < l.size(); i++) if (l[i].h <= 1080) best = i; return best; } const int top = weak ? std::min(s.h, 1080) : s.h; for (size_t i = 0; i < l.size(); i++) if (l[i].h <= top && l[i].w <= s.w) best = i; return best; }
    for (size_t i = 0; i < l.size(); i++) if (std::abs(l[i].h - h) < std::abs(l[best].h - h)) best = i; return best;
}
static Size picture() { const auto l = sizes(shape_now()); return l[size_index(l)]; }
float picture_shape() { const Size s = picture(); const float f = (float)s.w / s.h; return std::fabs(f * 9 / 16 - 1) < .001f ? 16 / 9.f : f; } // 854x480 is 16:9, as res_shape in gpu/memory.h has it
static std::atomic<bool> cut_warn{ false }; // CUTSCENE FRAME RATE was set to UNLOCKED: the menu shows its warning (gfx_cut_warning)
static std::mutex file_lock; static std::filesystem::path file() { return fs_user_root() / "port_settings.txt"; }
int soldier_share(); namespace rsx { extern std::atomic<bool> kz_bug_key; } std::atomic<int> shot_live{ 0 }; // gpu/state.cpp: the picture live_N.bmp
#ifndef K2XPC_GUI // tests only, not in the package's exe. KZ_SET_LIVE=FILE: lines like "lod 50" put into FILE take effect at once and are not saved
static void live() {
    static const char* const path = getenv("KZ_SET_LIVE"); static std::atomic<u64> at{ 0 }; const u64 t = std::chrono::steady_clock::now().time_since_epoch().count() / 1000000; if (!path || t - at < 50) return; at = t; static std::mutex m; std::unique_lock l(m, std::try_to_lock); if (!l) return; static std::string was; std::ifstream f(path); std::string k, all; int v;
    while (f >> k >> v) all += k + " " + std::to_string(v) + "\n"; if (all == was || all.empty()) return; was = all; std::istringstream i(all); while (i >> k >> v) if (k == "shot") shot_live = v;  else if (k == "record") rsx::kz_bug_key = true; else for (auto& s : settings) if (k == s.id && (s.valid(v) || &s == &settings[GFX_LOD] || &s == &settings[GFX_SHADOW_RANGE] || &s == &settings[GFX_CHARACTERS]) && s.now != v) { s.now = v; kz_log("port settings: live: %s %d (characters: at least %d %% of it given)", k.c_str(), v, soldier_share()); }
}
#else
static void live() {}
#endif
// ---- FRAME RATE: CUSTOM
static std::atomic<int> custom_cap{ 60000 }; double custom_fps() { return custom_cap / 1000.; }
std::string cap_text(double fps) { char b[24]; snprintf(b, sizeof b, "%.3f", fps); std::string s = b; s.erase(s.find_last_not_of('0') + 1); if (s.back() == '.') s.pop_back(); return s; }
int cap_parse(const std::wstring& t) {
    std::string s; for (wchar_t c : t) { if (c == L',') c = L'.'; if (c == L' ' || c == L'\t') { if (s.empty()) continue; break; } if ((c < L'0' || c > L'9') && c != L'.') { if (s.empty()) return 0; break; } s += (char)c; }
    if (s.empty() || std::count(s.begin(), s.end(), '.') > 1) return 0; const double v = std::floor(strtod(s.c_str(), nullptr) * 1000 + .5); return v >= CAP_LEAST && v <= CAP_MOST ? (int)v : 0; }
int cap_read(const std::filesystem::path& p) { std::ifstream f(p); std::string k; int v; while (f >> k >> v) if (k == "custom_fps" && v >= CAP_LEAST && v <= CAP_MOST) return v; return 60000; }
bool cap_write(const std::filesystem::path& p, int v) {
    std::string all; { std::ifstream f(p); std::string l; while (std::getline(f, l)) if (l.compare(0, 11, "custom_fps ")) all += l + "\n"; } std::error_code ec; std::filesystem::create_directories(p.parent_path(), ec); auto t = p; t += ".tmp"; { std::ofstream o(t, std::ios::trunc); o << all << "custom_fps " << v << "\n"; if (!o.flush()) return false; } std::filesystem::rename(t, p, ec); return !ec; }
// The screen's own rate, followed refresh by refresh. On Linux it is called AUTO: there it comes with all that made the Steam Deck even (KZ_BEAT=3, LEAD BEFORE REFRESH), at whatever rate the Deck's menu or another display is set to
#ifdef _WIN32
constexpr bool AUTO_RATE = false;
#else
constexpr bool AUTO_RATE = true;
#endif
static std::string auto_name() { return AUTO_RATE ? tr("AUTO") : tr("MONITOR"); }
static std::vector<int> fps_order() { // the frame rates from the lowest to the highest on this screen; CUSTOM and UNCAPPED always last, where they are easy to find
    std::vector<int> l = settings[GFX_FPS].list; const double hz = display_hz(); const auto rate = [&](int v) { return v == -1 ? 1e9 : v == FPS_CUSTOM ? 1e8 : v > 0 ? (double)v : !hz ? 1e6 - v : std::round(v == FPS_VRR ? vrr_rate(hz) : v == -2 ? hz / 2 : hz); };
    std::stable_sort(l.begin(), l.end(), [&](int a, int b) { return rate(a) < rate(b); }); return l; }
PortSettings port_settings() { live(); static const bool ready = [] { for (auto& s : settings) if (!s.now) s.now = s.first; return true; }(); (void)ready; unsigned off = 0; for (int r = GFX_MOTION; r <= GFX_VIGNETTE; r++) if (!settings[r].now) off |= 1u << (r - GFX_MOTION); const Size size = picture(); return { size.w, size.h, settings[GFX_FPS].now, settings[GFX_FOV].now, settings[GFX_WEAPON_FOV].now, settings[GFX_AIM_FOV].now, settings[GFX_INPUT].now == 0, settings[GFX_DISPLAY].now, settings[GFX_VIBRATION].now != 0, settings[GFX_COUNTER].now, settings[GFX_MSAA].now, settings[GFX_POST_RES].now, off, settings[GFX_CUT_FPS].now, settings[GFX_TROPHIES].now != 0, settings[GFX_SHADOWS].now, settings[GFX_LOD].now }; }
void port_settings_load() {
    port_settings(); bool effects = false; { std::ifstream f(file()); std::string k; int v; while (f >> k >> v) { bool known = false; if (k == "custom_fps" && v >= CAP_LEAST && v <= CAP_MOST) { custom_cap = v; known = true; } for (auto& s : settings) if (k == s.id && s.valid(v)) { s.now = v; known = true; effects |= &s == &settings[GFX_POST_RES]; } if (!known) kz_log("port settings: \"%s %d\" is ignored", k.c_str(), v); } }
    if (const char* e = getenv("KZ_HEIGHT")) { int v = atoi(e); if (!v || !settings[GFX_RESOLUTION].valid(v)) kz_fatal(nullptr, "KZ_HEIGHT=%s: expected the lines of the picture, 360 to 4320", e); settings[GFX_RESOLUTION].now = v; settings[GFX_RESOLUTION].fixed = true; settings[GFX_ASPECT].now = 1; }
    // What was never chosen starts lighter on graphics built into the processor: post effects as large as the console's instead of 1080 lines, and at most 1080 lines for the picture
    // (a laptop's own 2880x1800 is far too much for them). All of it can be chosen in the menu as before, and what is saved stays.
    if ((!effects || !settings[GFX_RESOLUTION].now) && gpu_integrated()) { weak = true; if (!effects) settings[GFX_POST_RES].now = 0; kz_log("port settings: integrated graphics, so what was not chosen yet starts lighter"); }
    if (const char* e = getenv("KZ_ASPECT")) { int v = atoi(e); if (!settings[GFX_ASPECT].valid(v)) kz_fatal(nullptr, "KZ_ASPECT=%s: expected 0 (the screen's), 1 (16:9), 2 (16:10), 3 (21:9) or 4 (32:9)", e); settings[GFX_ASPECT].now = v; settings[GFX_ASPECT].fixed = true; }
    if (const char* e = getenv("KZ_FPS"); e && strchr(e, '.')) { const int v = cap_parse(std::wstring(e, e + strlen(e))); if (!v) kz_fatal(nullptr, "KZ_FPS=%s: with a point it is a rate of CUSTOM, 30.0 to 1000.0", e); custom_cap = v; settings[GFX_FPS].now = FPS_CUSTOM; settings[GFX_FPS].fixed = true; } else if (e) { int v = atoi(e); if (!settings[GFX_FPS].valid(v) && (v < 60 || v > 360)) kz_fatal(nullptr, "KZ_FPS=%s: expected 30, 45, 60, 75, 90, 120, 0 for the monitor's refresh, -2 for half of it, -3 for a little less than it (VRR), -1 for no limit (tests: 60 to 360)", e); settings[GFX_FPS].now = v; settings[GFX_FPS].fixed = true; }
    if (const char* e = getenv("KZ_FULLSCREEN"); e && *e == '1' && settings[GFX_DISPLAY].now == 0) settings[GFX_DISPLAY].now = 1; // older start scripts: never a window
    PortSettings p = port_settings(); if (p.fps == FPS_CUSTOM) kz_log("port settings: FRAME RATE CUSTOM, %s fps", cap_text(custom_fps()).c_str()); kz_log("port settings: %dx%d (%s), %d fps, MSAA %d, post effects %d, field of view %d, weapon %d, aiming %d, display %s, vibration %s", p.width, p.height, gfx_value(GFX_ASPECT).c_str(), p.fps, p.msaa, p.post_height, p.fov, p.weapon_fov, p.aim_fov, p.display == 0 ? "windowed" : p.display == 1 ? "borderless" : "fullscreen", p.vibration ? "on" : "off");
}
static void save() {
    for (auto& s : settings) if (s.fixed) return;                      // a run with values from outside does not change the file
    std::lock_guard g(file_lock); std::error_code ec; auto f = file(), t = f; t += ".tmp"; { std::ofstream o(t, std::ios::trunc); for (auto& s : settings) o << s.id << " " << s.now << "\n"; o << "custom_fps " << custom_cap << "\n"; if (!o.flush()) { kz_log("port settings: cannot write %s", t.string().c_str()); return; } }
    std::filesystem::rename(t, f, ec); if (ec) kz_log("port settings: cannot replace %s", f.string().c_str());
}
int gfx_now(int r) { return settings[r].now; }
static std::string reserve_text(int v) { // with its length where a frame's time is known
    const int f = settings[GFX_FPS].now; const bool free = f == -1 || f == FPS_VRR; const double hz = f == FPS_CUSTOM ? custom_fps() : f == 0 || f == -2 ? display_hz() / (f ? 2 : 1) : f, T = free ? kz_pace_us.load() / 1000. : hz > 1 ? 1000 / hz : 0; if (v < 0) return tr("OFF");
#ifdef _WIN32
    if (!v) { char a[32]; snprintf(a, sizeof a, " (%.1f MS)", reserve_auto((hz > 1 ? 1000 / hz : 1000 / 60.) * 1e6, 1e6) / 1e6); return std::string(tr("AUTO")) + (free ? " (" + std::string(tr("OFF")) + ")" : std::string(a)); }
#else
    if (!v) return std::string(tr("AUTO")) + " (" + (free ? std::string(tr("OFF")) : "5 MS") + ")";
#endif
    char b[32]; snprintf(b, sizeof b, T > 0 ? "%d%% (%.1f MS)" : "%d%%", v, T * v / 100); return b; }
// FRAMES AHEAD. 0: the game waits until the card is done with the frame before; the youngest picture, and no frame in hand when it has more to do than usual. 2: a frame in hand, for a frame of delay. 1: it waits only until the
// commands of the frame before are gone through; at a FRAME RATE of its own that is as good as 0, at UNCAPPED its steps come 3 and 9 ms apart, and what moves does so unevenly on an even picture. AUTO: 1, but with KZ_FRAMES_AHEAD=auto
// (our releases for Windows) 2 at UNCAPPED, and on the Steam Deck while the card needs most of a frame's time (KZ_AHEAD_TIGHT). Measured: kb, frames-ahead, ahead-auto
static const int ahead_given = [] { const char* e = getenv("KZ_FRAMES_AHEAD"); return !e ? -1 : *e == 'a' ? -2 : std::clamp(atoi(e), 0, 4); }();
static unsigned frames_auto() { const int f = settings[GFX_FPS].now; return (ahead_given == -2 && (f == -1 || f == FPS_VRR)) || kz_card_tight.load(std::memory_order_relaxed) ? 2 : 1; }
unsigned frames_ahead() { if (ahead_given >= 0) return (unsigned)ahead_given; const int v = settings[GFX_AHEAD].now; return !v ? frames_auto() : v < 0 ? 0u : (unsigned)v; }
unsigned shadow_soft() { return settings[GFX_SHADOW_EDGE].now ? (unsigned)settings[GFX_SHADOW_SOFT].now : 0; } bool shadow_steady() { return settings[GFX_SHADOW_STEADY].now != 0; } bool head_bob() { return settings[GFX_HEAD_BOB].now != 0; }
int vibration_percent() { const int v = settings[GFX_STRENGTH].now; return settings[GFX_VIBRATION].now ? v ? v : 100 : 0; }
const char* gfx_label(int r) { return r >= 0 && r < GFX_ROWS ? settings[r].label : " "; }
std::string gfx_value(int r) {
    if (r < 0 || r >= GFX_ROWS) return " "; const int v = settings[r].now; if (r == GFX_SHADOW_EDGE) return tr(v ? "SOFT" : "ORIGINAL"); if (r == GFX_SHADOW_SOFT) return tr(v == 1 ? "CLOSE" : v == 2 ? "MID" : "FAR"); static const char* const names[5] = { "", "16:9", "16:10", "21:9", "32:9" }; if (r == GFX_ASPECT) return v ? std::string(names[v]) : tr("AUTO") + (" (" + std::string(names[shape_now()]) + ")"); if (r == GFX_RESOLUTION) { const Size s = picture(); return std::to_string(s.w) + "X" + std::to_string(s.h); } if (r == GFX_MSAA) return msaa_blocked(v) ? tr("OFF") : v == 0 ? tr("ORIGINAL") : v == 1 ? tr("OFF") : std::to_string(v) + "X"; if (r == GFX_SHADOWS) { const int h = picture().h; return v == 1024 ? "1024 (" + std::string(tr("ORIGINAL")) + ")" : v ? std::to_string(v) : std::string(tr("AUTO")) + " (" + std::to_string(std::max(1024, (1024 * h + 719) / 720)) + ")"; } if (r == GFX_HDR) return tr(!v ? "OFF" : hdr_screen().can ? "ON" : "NOT AVAILABLE"); if (r == GFX_HDR_WHITE || r == GFX_HDR_PEAK) return v ? std::to_string(v) + " NITS" : tr("AUTO") + (hdr_screen().can && settings[GFX_HDR].now ? " (" + std::to_string(r == GFX_HDR_WHITE ? hdr_white() : hdr_peak()) + ")" : std::string()); if (r == GFX_LOD || r == GFX_CHARACTERS || r == GFX_SHADOW_RANGE || r == GFX_SATURATION) return std::to_string(v) + "%" + (v == 100 ? " " + std::string(tr("(ORIGINAL)")) : ""); if (r == GFX_POST_RES) { const int h = std::min(v, picture().h / 360 * 360); return v ? std::to_string(h * 16 / 9) + "X" + std::to_string(h) : std::string(tr("ORIGINAL")); } if (r >= GFX_MOTION && r <= GFX_VIGNETTE) return tr(v ? "ON" : "OFF"); if (r == GFX_SHADOW_STEADY) return tr(v ? "ON" : "OFF"); if (r == GFX_INPUT) return tr(v ? "ORIGINAL" : "REDUCED"); if (r == GFX_GYRO) return tr(v == 0 ? "OFF" : v == 1 ? "WHILE AIMING" : "ALWAYS"); if (r == GFX_GYRO_TYPE) return tr(v ? "WORLD SPACE" : "PLAYER SPACE"); if (r == GFX_ZONE_LEFT || r == GFX_ZONE_RIGHT) return v ? std::to_string(v) + "%" : "29% (" + std::string(tr("ORIGINAL")) + ")"; if (r == GFX_GYRO_SENS) return std::to_string(v) + "%"; if (r == GFX_GOD && v) return tr(v == 1 ? "WITH HIT EFFECTS" : "NO HIT EFFECTS"); if (r == GFX_AMMO && v) return tr(v == 1 ? "WITH RELOADING" : "NO RELOADING"); if (r == GFX_STRENGTH) { const int p = vibration_percent(); return std::to_string(p) + "%" + (p == 100 ? " " + std::string(tr("(ORIGINAL)")) : ""); } if (r == GFX_VIBRATION || r == GFX_HEAD_BOB || (r >= GFX_CHEATS && r <= GFX_TROPHIES)) return tr(v ? "ON" : "OFF"); if (r == GFX_COUNTER) return v == 1 ? "FPS" : tr(v ? "DETAILED" : "OFF"); if (r == GFX_FPS && v == -1) return tr("UNCAPPED"); if (r == GFX_RESERVE) return reserve_text(v);
#ifndef _WIN32
    if (r == GFX_LEAD) return v ? std::to_string(v) + " MS" : std::string(tr("AUTO")) + " (9 MS)";
#endif
    if (r == GFX_PRESENT) { const int f = settings[GFX_FPS].now; return v ? v == 1 ? "MAILBOX" : "FIFO" : std::string(tr("AUTO")) + (f == -1 || f == FPS_VRR ? " (IMMEDIATE)" : " (MAILBOX)"); } // names of Vulkan's, the same in every language
    if (r == GFX_WAIT) return !v ? std::string(tr("AUTO")) : v < 0 ? std::string(tr("OFF")) : std::to_string(v) + " MS " + tr("TO SPARE");
    if (r == GFX_AHEAD) return v ? std::to_string(std::max(v, 0)) : std::string(tr("AUTO")) + " (" + std::to_string(frames_auto()) + ")"; if (r == GFX_CUT_FPS) return tr(v == 30 ? "ORIGINAL" : "UNLOCKED"); if (r == GFX_DISPLAY) return tr(v == 0 ? "WINDOWED" : v == 1 ? "BORDERLESS" : "FULLSCREEN"); if (r == GFX_FPS && v == FPS_CUSTOM) return tr("CUSTOM") + (" " + cap_text(custom_fps())); if (r == GFX_FPS && v == FPS_VRR) return "VRR " + std::to_string((int)vrr_rate(display_hz())); if (r == GFX_FPS && v <= 0) { const double hz = display_hz() / (v ? 2 : 1); return !hz ? v ? std::string(tr("HALF MONITOR")) : auto_name() : v ? tr("HALF MONITOR") + (" " + std::to_string((int)std::lround(hz))) : auto_name() + (AUTO_RATE ? " (" + cap_text(std::fabs(hz - std::round(hz)) < .05 ? std::round(hz) : hz) + ")" : " " + cap_text(hz)); } return std::to_string(v) + (r == GFX_FPS ? " FPS" : "");
}
void gfx_step(int r, int way) {
    if (r < 0 || r >= GFX_ROWS || !way) return; auto& s = settings[r]; const int was = s.now; int v = was;
    if (gfx_is_slider(r)) return gfx_slider(r, gfx_slider(r) + (way > 0 ? 1.f : -1.f) / gfx_slider_steps(r));
    if (r == GFX_RESOLUTION) { const auto l = sizes(shape_now()); const int n = (int)l.size(); v = l[((int)size_index(l) + (way > 0 ? 1 : n - 1)) % n].h; } else if (s.list.empty()) v = std::min(std::max(was + (way > 0 ? 1 : -1), s.least), s.most); else if (r == GFX_FPS) { const auto l = fps_order(); const size_t n = l.size(), i = std::find(l.begin(), l.end(), was) - l.begin(); v = i == n ? s.first : l[(i + (way > 0 ? 1 : n - 1)) % n]; } else { int n = (int)s.list.size(), i = 0; while (i < n && s.list[i] != was) i++; v = i == n ? s.first : s.list[(i + (way > 0 ? 1 : n - 1)) % n]; if (r == GFX_MSAA) for (int k = 0; k < n && msaa_blocked(v); k++) { i = (i + (way > 0 ? 1 : n - 1)) % n; v = s.list[(i + (way > 0 ? 1 : n - 1)) % n]; }
        if (r == GFX_POST_RES) { const int top = picture().h; if (top < 720) return; /* only the console's size is left, and what was chosen is for larger pictures */ while (v > top) { i = (i + (way > 0 ? 1 : n - 1)) % n; v = s.list[(i + (way > 0 ? 1 : n - 1)) % n]; } } } // never larger than the picture itself
    if (v == was) return; s.now = v; if (r == GFX_GYRO && v) settings[GFX_INPUT].now = 0; if (r == GFX_INPUT && v) settings[GFX_GYRO].now = 0; /* the page shows both */ kz_log("port settings: %s set to %d", s.id, v); save(); if (r == GFX_HDR && v) hdr_look(); /* so that the page says at once whether the screen can */
    if (r == GFX_DISPLAY) display_mode_changed(); if (r == GFX_ASPECT || r == GFX_DISPLAY) picture_shape_changed(); if (r == GFX_VIBRATION && !v) pad_rumble_stop(); if (r == GFX_CUT_FPS && v != 30) cut_warn = true;
}
// SATURATION, SHADOW DISTANCE, LEVEL OF DETAIL, CHARACTER DETAIL and VIBRATION STRENGTH stand on sliders: the buttons move them by a step and stop at the ends, the mouse puts them anywhere
int gfx_slider_steps(int row) { return (int)settings[row].list.size() - 1; } int lod_percent() { const int v = settings[GFX_LOD].now; return v ? v : 100; } int shadow_percent() { const int v = settings[GFX_SHADOW_RANGE].now; return v ? v : 100; } int character_percent() { const int v = settings[GFX_CHARACTERS].now; return v ? v : 100; }
float gfx_slider(int row) { const auto& s = settings[row]; const int now = row == GFX_STRENGTH ? vibration_percent() : s.now.load(); for (size_t i = 0; i < s.list.size(); i++) if (s.list[i] == now) return (float)i / gfx_slider_steps(row); return 0; }
void gfx_slider(int row, float f) { auto& s = settings[row]; const int v = s.list[(size_t)std::lround(std::clamp(f, 0.f, 1.f) * gfx_slider_steps(row))]; if (row == GFX_STRENGTH) { if (v == vibration_percent()) return; settings[GFX_VIBRATION].now = v != 0; if (!v) pad_rumble_stop(); else s.now = v; } else if (v == s.now) return; else s.now = v; kz_log("port settings: %s set to %d", s.id, v); save(); }
bool gfx_cut_warning() { return cut_warn.exchange(false); }
void gfx_cut_original() { if (settings[GFX_CUT_FPS].now == 30) return; settings[GFX_CUT_FPS].now = 30; kz_log("port settings: cut_fps set to 30 (the warning was declined)"); save(); }
void gfx_default() { for (int r = GFX_FOV; r <= GFX_AIM_FOV; r++) settings[r].now = settings[r].first; kz_log("port settings: the field of view is the console's again"); save(); }
