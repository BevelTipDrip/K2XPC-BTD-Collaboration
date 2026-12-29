// K2XPC's setup screen on Linux (runtime/src/launcher.h): finds the player's copy, builds the game code and the shaders once, and starts the game. The same knowledge as the Windows launcher
// (launcher_data.inc), on a page that is steered with the Deck's own controls, also in Game Mode. English only, as on Windows.
#include "../../runtime/src/launcher.h"
#include "../../runtime/src/launcher_online.h"
#include "../../runtime/src/by_system.h"
#include "../../runtime/src/game_build.h"
#include "../../runtime/src/iso.h"
#include "../../runtime/src/runtime.h"
#include "../../runtime/src/port_text.h"
#include "../../runtime/src/updater.h"
#include "deck_clock.h"
#include "sdl_start.h"
#include "steam_library.h"
#include "ui.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
namespace fs = std::filesystem;

namespace {
int _wcsicmp(const char* a, const wchar_t* b) { for (;; a++, b++) { const int x = tolower((unsigned char)*a), y = (int)towlower(*b); if (x != y) return x - y; if (!x) return 0; } }
constexpr char SYSTEM[] = "K2XPC"; // what opens the .iso
#include "../../runtime/src/launcher_data.inc"

const bool game_mode = Ui::game_mode(); // Steam's Game Mode: no file manager to open a folder with
std::string home() { const char* h = getenv("HOME"); return h ? h : "/"; }
std::wstring shown(const fs::path& p) { std::string s = utf8(p); const std::string h = home(); if (h.size() > 1 && !s.compare(0, h.size(), h) && (s.size() == h.size() || s[h.size()] == '/')) s = "~" + s.substr(h.size()); return wide(s); }
void open_folder(const fs::path& f) { const std::string p = f.string(); const pid_t c = fork(); if (!c) { if (fork()) _exit(0); execlp("xdg-open", "xdg-open", p.c_str(), (char*)nullptr); _exit(127); } if (c > 0) { int st; waitpid(c, &st, 0); } }

// ---- choosing a folder: with a controller as before; with mouse and keyboard a page with BACK, the way here to click on, the wheel and a scroll bar
// kinds: a file is wanted, with one of these endings ("*.pem;*.der"), and those are shown as well
bool browse(Ui& u, fs::path& chosen, const std::wstring& title = L"CHOOSE THE FOLDER WITH YOUR GAME", const std::string& kinds = "", const fs::path& start = {}) {
    const bool files = !kinds.empty(); auto wanted = [&](const fs::path& f) { std::string e = utf8(f.extension()); for (char& c : e) c = (char)tolower((unsigned char)c); return !e.empty() && (";" + kinds + ";").find(";*" + e + ";") != std::string::npos; };
    std::error_code ec; fs::path at = fs::is_directory(data_folder, ec) && !subdirs(data_folder).empty() ? data_folder : fs::path(home()); if (!start.empty()) at = fs::is_directory(start, ec) ? start : fs::path(home()); /* an empty folder is no place to start from */ int sel = 0, top = 0; const int fit = 12; const float list = 146, row = 46, bar = row * fit; std::vector<std::pair<std::wstring, fs::path>> rows; std::wstring from; bool drag = false; std::vector<fs::path> way; int shows = 0; // way: the folders of the path line, `shows` rows before them in the areas
    struct Once { Ui& u; Once(Ui& u) : u(u) { u.once = u.changed = true; } ~Once() { u.once = false; u.changed = true; } } once(u);
    auto fill = [&] { // "/": where games can be, the home folder and the drives (an SD card is below /run/media)
        rows.clear(); sel = top = 0; if (at.empty()) { rows.push_back({ L"Home", home() }); for (const char* m : { "/run/media", "/media", "/mnt" }) for (const fs::path& a : subdirs(m)) { const auto in = subdirs(a); std::error_code e; if (fs::space(a, e).capacity && a.filename() != "deck") rows.push_back({ shown(a), a }); for (auto& b : in) if (std::string(m) != "/mnt") rows.push_back({ L"Drive or SD card: " + wide(utf8(b.filename())), b }); } rows.push_back({ L"The whole system", "/" }); return; }
        for (const fs::path& d : subdirs(at)) if (utf8(d.filename())[0] != '.') rows.push_back({ wide(utf8(d.filename())), d });
        if (files) { std::error_code e; std::vector<fs::path> f; for (fs::directory_iterator i(at, fs::directory_options::skip_permission_denied, e), end; !e && i != end; i.increment(e)) if (std::error_code n; wanted(i->path()) && i->is_regular_file(n)) f.push_back(i->path()); std::sort(f.begin(), f.end()); for (auto& p : f) rows.push_back({ L"\x25A0  " + wide(utf8(p.filename())), p }); } };
    const auto place = [](const fs::path& p) { return p == "/" || p == fs::path(home()) || p.parent_path().parent_path() == "/run/media"; }; // one of the list of places: above it is that list
    fill(); auto up = [&] { from = at.filename().wstring(); at = place(at) ? fs::path() : at.parent_path(); fill(); for (size_t i = 0; i < rows.size(); i++) if (rows[i].first == from) sel = (int)i; top = std::max(0, sel - fit + 1); };
    auto draw = [&] {
        const int n = (int)rows.size(); way.clear(); u.page(); if (u.pad) { u.box(64, 44, 70, 84, UI_RED); u.text(Face::bold, 30, 84, 42, title, UI_WHITE); u.text(Face::regular, 20, 64, 100, at.empty() ? L"Places" : shown(at), UI_AMBER); }
        else { float x = 64; u.key(x, 50, Nav::back, L"\x2190  BACK"); u.text(Face::bold, 30, x + 14, 42, title, UI_WHITE); }
        top = std::clamp(top, std::max(0, sel - fit + 1), std::max(sel, 0)); if (!n) u.text(Face::regular, 22, 84, 160, files ? L"Nothing to open in here." : u.pad ? L"No folders in here." : L"No more folders in here. Is this the one? Then USE THIS FOLDER.", UI_GREY); shows = std::min(n - top, fit);
        for (int i = top; i < top + shows; i++) { const float y = list + (i - top) * row; if (i == sel) { u.box(64, y, 1200, y + 44, 0x55554F, .9f); u.box(64, y, 70, y + 44, UI_RED); } u.text(Face::regular, 22, 90, y + 7, rows[i].first, i == sel ? UI_WHITE : UI_GREY); if (!u.pad) u.text(Face::regular, 22, 1168, y + 7, L"\x203A", i == sel ? UI_WHITE : UI_DIM); u.spots.push_back({ 64, y, 1136, 44 }); }
        if (!u.pad) { // the path, each part to click on
            std::vector<std::pair<std::wstring, fs::path>> part; for (fs::path p = at; !p.empty(); p = place(p) ? fs::path() : p.parent_path()) part.push_back({ p == "/" ? L"The whole system" : p == fs::path(home()) ? L"Home" : wide(utf8(p.filename())), p }); part.push_back({ L"Places", {} }); std::reverse(part.begin(), part.end());
            const std::wstring sep = L"   \x203A   "; const float sw = u.wide(Face::regular, 20, sep); float all = 0; for (auto& q : part) all += u.wide(Face::regular, 20, q.first) + sw; size_t k = 0; while (all > 1110 && k + 1 < part.size()) all -= u.wide(Face::regular, 20, part[k++].first) + sw; // too long: without its beginning
            float x = 64; if (k) { u.text(Face::regular, 20, x, 104, L"\x2026" + sep, UI_DIM); x += u.wide(Face::regular, 20, L"\x2026" + sep); }
            for (; k < part.size(); k++) { const bool last = k + 1 == part.size(); const float w = u.wide(Face::regular, 20, part[k].first); const bool lit = !last && u.on(x - 6, 100, x + w + 6, 134); u.text(Face::regular, 20, x, 104, part[k].first, last ? UI_AMBER : lit ? UI_WHITE : UI_GREY); if (!last) { if (lit) u.box(x, 131, x + w, 132, UI_WHITE); u.spots.push_back({ x - 6, 100, w + 12, 34 }); way.push_back(part[k].second); u.text(Face::regular, 20, x + w, 104, sep, UI_DIM); } x += w + sw; }
        }
        if (n > fit) { const float a = list + bar * top / n, b = list + bar * std::min(n, top + fit) / n; if (u.pad) u.box(1222, a, 1226, b, UI_GREY); else { u.box(1206, list, 1218, list + bar - 2, 0x000000, .45f); u.box(1206, a, 1218, b - 2, drag || u.on(1200, list, 1224, list + bar) ? UI_WHITE : UI_GREY); u.spots.push_back({ 1200, list, 24, bar }); } }
        float x = 64; if (u.pad) { u.key(x, 744, Nav::ok, L"Open"); if (!at.empty() && !files) u.key(x, 744, Nav::extra, L"Use this folder"); u.key(x, 744, Nav::back, at.empty() ? L"Cancel" : L"Up"); }
        else if (!at.empty()) { if (!files) u.key(x, 744, Nav::extra, L"USE THIS FOLDER", true); u.key(x, 744, Nav::parent, L"UP ONE FOLDER"); } else u.text(Face::regular, 18, 64, 746, files || !start.empty() ? L"Open the place." : L"Open the place where your game is.", UI_GREY);
        u.show(); };
    for (;;) {
        if (u.changed) draw(); const Nav k = u.next(); const int n = (int)rows.size(); if (!u.down) drag = false;
        const auto scroll = [&](int to) { to = std::clamp(to, 0, std::max(0, n - fit)); if (to == top) return; top = to; sel = u.over >= 0 && u.over < shows ? top + u.over : std::clamp(sel, top, top + fit - 1); u.changed = true; }; const auto pulled = [&] { scroll((int)std::lround((u.py - list) / bar * n - fit / 2.f)); };
        if (u.wheel) scroll(top - (int)std::lround(u.wheel * 3)); if (u.moved && drag) pulled(); else if (u.moved && u.over >= 0 && u.over < shows && sel != top + u.over) { sel = top + u.over; u.changed = true; }
        if (k == Nav::none) continue; u.changed = true; if (k == Nav::quit) return false; if ((k == Nav::up || k == Nav::down) && n) sel = (sel + (k == Nav::up ? n - 1 : 1)) % n; if ((k == Nav::left || k == Nav::right) && n) sel = std::clamp(sel + (k == Nav::left ? -fit : fit), 0, n - 1); if (k == Nav::first) sel = 0; if (k == Nav::last) sel = std::max(0, n - 1);
        if (k == Nav::ok && u.hit >= shows) { const size_t w = (size_t)(u.hit - shows); if (w < way.size()) { const fs::path to = way[w]; at = to; fill(); } else { drag = true; pulled(); } continue; }
        if (k == Nav::ok && u.hit >= 0) sel = top + u.hit; if (k == Nav::ok && n) { if (files && !fs::is_directory(rows[sel].second, ec)) { chosen = rows[sel].second; return true; } at = rows[sel].second; fill(); } else if (k == Nav::extra && !at.empty() && !files) { chosen = at; return true; } else if (k == Nav::parent && !at.empty()) up(); else if (k == Nav::back) { if (at.empty() || !u.pad) return false; up(); }
    }
}

// ---- updates (runtime/src/updater.h), as on Windows: the newest release is looked up when the page opens and with CHECK FOR UPDATES; downloading it is the player's decision. Only as an AppImage, which is what gets replaced
Updater updater; std::thread update_thread; const bool can_update = getenv("APPIMAGE") != nullptr; std::string updated_to; // updated_to: just updated and started anew, to this version
void look_for_update(bool asked = false) { if (const char* e = getenv("KZ_NO_UPDATE"); !can_update || (!asked && ((e && *e == '1') || !look_up)) || updater.busy()) return; updater.state = UpdateState::checking; if (update_thread.joinable()) update_thread.join(); update_thread = std::thread([] { updater.look(root); }); }
void start_update() { if (updater.busy()) return; if (update_thread.joinable()) update_thread.join(); updater.cancel = false; updater.state = UpdateState::downloading; update_thread = std::thread([] { updater.install(root); }); }
void restart_updated() { // the new AppImage in this process' place, so that Steam still sees the game it started. What is open here goes, and with it the old one's files
    const char* image = getenv("APPIMAGE"); if (!image) return; const std::string at = image; kz_log("update: starting the new version"); fflush(nullptr); unsetenv("KZ_UPDATE_AS"); setenv("KZ_UPDATED", updater.version.c_str(), 1);
    syscall(436 /* close_range */, 3u, ~0u, 4u /* when the new one starts */); char* const a[] = { (char*)at.c_str(), nullptr }; execv(at.c_str(), a); kz_log("update: the new version does not start (%d): start K2XPC again", errno);
}

// ---- a text to read: what changed
void read_text(Ui& u, const std::wstring& title, const fs::path& file) {
    std::ifstream f(file, std::ios::binary); std::vector<std::wstring> l; std::string s; const float room = 1100;
    while (std::getline(f, s)) { while (!s.empty() && (s.back() == '\r' || s.back() == ' ')) s.pop_back(); if (s.find_first_not_of('=') == s.npos && !s.empty()) continue; const std::wstring w = wide(s); std::wstring line; size_t i = 0; if (w.empty()) { l.push_back(L""); continue; }
        while (i < w.size()) { size_t j = w.find(L' ', i + 1); if (j == w.npos) j = w.size(); const std::wstring part = w.substr(i, j - i); if (!line.empty() && u.wide(Face::regular, 20, line + part) > room) { l.push_back(line); line = part.substr(part[0] == L' '); } else line += part; i = j; } l.push_back(line); }
    const int fit = 22, n = (int)l.size(); int top = 0; u.changed = true;
    for (;;) {
        if (u.changed) { u.page(); if (u.pad) { u.box(64, 44, 70, 84, UI_RED); u.text(Face::bold, 30, 84, 42, title, UI_WHITE); } else { float x = 64; u.key(x, 50, Nav::back, L"\x2190  BACK"); u.text(Face::bold, 30, x + 14, 42, title, UI_WHITE); }
            for (int i = top; i < std::min(n, top + fit); i++) u.text(Face::regular, 20, 64, 112 + (i - top) * 28.f, l[i], UI_WHITE); if (n > fit) { const float bar = fit * 28.f; u.box(1212, 112 + bar * top / n, 1218, 112 + bar * std::min(n, top + fit) / n, UI_GREY); } float x = 64; if (u.pad) u.key(x, 744, Nav::back, L"Back"); u.show(); }
        const Nav k = u.next(); int to = top; if (u.wheel) to -= (int)std::lround(u.wheel * 3); if (k == Nav::up) to--; if (k == Nav::down) to++; if (k == Nav::left) to -= fit - 2; if (k == Nav::right) to += fit - 2; if (k == Nav::first) to = 0; if (k == Nav::last) to = n;
        to = std::clamp(to, 0, std::max(0, n - fit)); if (to != top) { top = to; u.changed = true; } if (k == Nav::back || k == Nav::quit || k == Nav::parent || (k == Nav::ok && u.hit < 0)) { u.changed = true; return; }
    }
}

// ---- the page
struct Page {
    Ui& u; bool direct; struct Action { std::wstring name; std::function<void()> f; }; std::vector<Action> actions; int at = 0; bool quit = false, updated = false, asked = false; UpdateState up_was = UpdateState::idle; LaunchChoice choice; std::vector<uint8_t> art; fs::path art_of; Status was = (Status)-1; std::wstring drawn; std::wstring steam_say; uint32_t steam_rgb = UI_WHITE; uint64_t steam_until = 0, steam_look = 0; bool tools = false, on_list = false, touched = false; std::wstring online_was, title_was; /* touched: the player has moved on this page */ // ADD TO STEAM: what became of it, and until when Steam may take
    void start_build(bool shaders_only) {
        Info i; { std::lock_guard g(info_lock); i = info; } if (i.eboot.empty()) return; if (build_thread.joinable()) build_thread.join();
        build = std::make_unique<GameBuild>(); build->root = root; build->eboot = i.eboot; build->disc = i.folder; build->out = root / "game"; build->gpu = root / "userdata/gpu"; build->shaders_only = shaders_only; build->jobs = build_threads; std::copy(std::begin(i.dlc.file), std::end(i.dlc.file), build->dlc); std::error_code ec; fs::create_directories(build->out, ec);
        build_started = GetTickCount64(); { std::lock_guard g(info_lock); info.status = Status::building; } SDL_DisableScreenSaver();
        build_thread = std::thread([b = build.get()] { const bool ok = game_build_run(*b); std::lock_guard g(info_lock); if (ok) info.status = Status::ready; else { info.status = b->stage == BuildStage::cancelled ? (b->shaders_only ? Status::needs_shaders : Status::needs_build) : Status::build_failed; info.detail = b->stage == BuildStage::cancelled ? "" : b->message(); } });
    }
    void fill(Status s, const std::wstring& keep = L"") { // keep: the row that was chosen
        actions.clear(); at = 0; auto add = [&](const std::wstring& n, std::function<void()> f) { actions.push_back({ n, std::move(f) }); };
        if (!updater.busy()) if (const int k = online::buttons(add, keep); k != -1) { at = k < 0 ? -1 : k; if (entry::on() && game_mode) add(L"STEAM'S KEYBOARD", [] { steam::keyboard(); }); if (!online::list()) on_list = false; return; } // one of the ONLINE pages; -1: a key of the drawn keyboard is chosen
        on_list = false; if (s != Status::ready) tools = false;
        const UpdateState us = updater.state; if (updater.busy()) { if (us == UpdateState::downloading) add(L"CANCEL", [] { updater.cancel = true; }); return; } // nothing else meanwhile
        if (s == Status::building) { add(L"CANCEL", [] { if (build) build->cancel = true; }); return; }
        if (s == Status::ready && !tools) { add(L"PLAY", [] { online::play(); }); online::main_buttons(add); }
        if (s == Status::needs_build) add(L"BUILD GAME CODE", [this] { start_build(false); }); if (s == Status::build_failed) add(L"TRY AGAIN", [this] { start_build(false); }); if (s == Status::needs_shaders) add(L"PREPARE SHADERS", [this] { start_build(true); });
        if (!updated_to.empty() && !tools) add(L"WHAT CHANGED", [this] { read_text(u, L"WHAT CHANGED", root / "what changed.txt"); });
        if (!tools && (us == UpdateState::available || us == UpdateState::failed)) add(us == UpdateState::failed ? L"TRY THE UPDATE AGAIN" : L"UPDATE TO " + wide(updater.version), [] { start_update(); });
        if (s != Status::checking && s != Status::combining && (s != Status::ready || tools)) {
            if (s == Status::needs_build || s == Status::build_failed || s == Status::needs_shaders) add(threads_label(), [this] { next_threads(); save_folder(); actions[at].name = threads_label(); });
            else if (s != Status::ready) add(L"SCAN AGAIN", [] { check(); });
            add(L"CHOOSE FOLDER", [this] { fs::path p; if (browse(u, p)) { std::error_code ec; chosen_scan = fs::equivalent(p, default_data_folder(), ec) ? fs::path() : p; data_folder = chosen_scan.empty() ? default_data_folder() : chosen_scan; save_folder(); check(); } u.changed = true; }); if (!game_mode) add(L"OPEN DATA FOLDER", [] { ensure_data_folder(); open_folder(data_folder); });
            if (s == Status::ready) { add(L"REBUILD GAME CODE", [this] { start_build(false); }); add(L"PREPARE SHADERS AGAIN", [this] { game_shaders_clear(root / "game", root / "userdata/gpu"); start_build(true); }); }
        }
        if (deck_clock_possible() && (s != Status::ready || tools)) { const auto name = [] { return deck_clock_on() ? L"STEADY GRAPHICS CLOCK: ON" : L"STEADY GRAPHICS CLOCK: OFF"; }; add(name(), [this, name] { deck_clock_set(!deck_clock_on()); actions[at].name = name(); }); }
        if (!steam_until && !tools && steam::can_add()) add(L"ADD TO STEAM", [this] {
            if (steam::add()) { steam_until = GetTickCount64() + 60000; steam_look = 0; steam_rgb = UI_AMBER; steam_say = L"Asking Steam to add K2XPC to your library\x2026"; } else { steam_rgb = UI_BAD; steam_say = L"Steam cannot be asked. In Steam: Games, then Add a Non-Steam Game to My Library."; } refill(); });
        if (can_update && (s != Status::ready || tools) && us != UpdateState::available && us != UpdateState::failed) add(us == UpdateState::checking ? L"CHECKING FOR UPDATES\x2026" : L"CHECK FOR UPDATES", [this] { if (updater.state != UpdateState::checking) { asked = true; look_for_update(true); } });
        if (tools) add(L"BACK", [this] { tools = false; refill(L"TOOLS"); }); else { if (s == Status::ready) add(L"TOOLS", [this] { tools = true; at = 0; fill(was); u.changed = true; }); add(L"QUIT", [this] { quit = true; }); }
    }
    void refill(const std::wstring& choose = L"") {
        if (const std::wstring t = online::open() ? online::title() : L""; t != title_was) { title_was = t; touched = false; } const std::wstring was_on = at < 0 || at >= (int)actions.size() || (online::open() && !touched) ? L"" : actions[at].name; fill(was, was_on); const std::wstring& to = choose.empty() && !online::open() ? was_on : choose; if (!to.empty()) for (size_t k = 0; k < actions.size(); k++) if (actions[k].name == to) at = (int)k; u.changed = true; } // the rows anew, on the same one if it is still there
    void steam_poll() { // Steam adds it in its own time; its list tells when
        const uint64_t t = GetTickCount64(); if (!steam_until || t < steam_look) return; steam_look = t + 500; const bool in = steam::in_library(); if (!in && t < steam_until) return; steam_until = 0;
        steam_rgb = in ? UI_GREEN : UI_BAD; steam_say = in ? L"K2XPC is in your Steam library now, under Non-Steam. From there it also starts in Game Mode." : L"Steam did not add it. In Steam: Games, then Add a Non-Steam Game to My Library."; refill();
    }
    std::wstring say(const Info& i, uint32_t& rgb) { // what to do now, in words
        rgb = UI_AMBER; const auto bad = [&](std::wstring s) { rgb = UI_BAD; return s; };
        switch (i.status) {
        case Status::checking: return L"Looking through the data folder\x2026"; case Status::combining: return L"Putting update 1.29 and 1.28's data together\x2026";
        case Status::no_folder: case Status::no_game: return L"Put your own copy of Killzone 2 in the data folder: the game (the folder that holds PS3_GAME), update 1.29 with its decrypted EBOOT.elf, and update 1.28's data. Then SCAN AGAIN. If they are somewhere else, on an SD card for example, CHOOSE FOLDER.";
        case Status::iso_problem: return bad(L".iso files cannot be opened on Linux yet. Copy the files out of \"" + wide(utf8(i.iso.filename())) + L"\" into a folder in the data folder, then SCAN AGAIN."); case Status::bad_archive: return bad(wide(i.detail));
        case Status::other_disc: return bad(L"This disc is " + wide(i.sfo.title_id) + L". K2XPC is made for the European (BCES00081), USA (BCUS98116) and Asian (BCAS20066) discs of Killzone 2.");
        case Status::no_update: return !i.detail.empty() ? bad(L"The game is there, but not update 1.29: " + wide(i.detail) + L".") : L"The game is there. Update 1.29 is missing: put it (a folder with USRDIR and its decrypted EBOOT.elf) in the data folder, then SCAN AGAIN.";
        case Status::no_eboot: return L"Update 1.29 is there, but its USRDIR/EBOOT.elf is missing: decrypt its EBOOT.BIN with your own tools and save it as USRDIR/EBOOT.elf.";
        case Status::no_update_data: return !i.detail.empty() ? bad(L"Putting 1.29 and 1.28 together failed: " + wide(i.detail)) : L"The game and update 1.29 are there. Update 1.28's data is missing: put the extracted 1.28 update in the data folder, then SCAN AGAIN.";
        case Status::encrypted: return bad(L"The update's EBOOT is still encrypted. Decrypt it with your own tools and save it as USRDIR/EBOOT.elf. K2XPC does not decrypt anything."); case Status::not_elf: return bad(L"EBOOT.elf is not a PS3 executable."); case Status::other_copy: return bad(L"This EBOOT is not the one K2XPC is made for: it needs the decrypted EBOOT of update 1.29 (Europe, USA or Asia).");
        case Status::needs_build: return std::wstring(built_before() ? L"The game code has to be built once more for this version of K2XPC. " : L"") + L"Everything is there. The game's code is now built from your copy, once: about ten minutes on a Steam Deck. Keep it plugged in and awake. Nothing is downloaded, and nothing of the game leaves this machine.";
        case Status::build_failed: return bad(L"Building failed: " + wide(i.detail)); case Status::needs_shaders: return L"The game code is built. The shaders have to be prepared again: about a minute, then nothing waits for them while you play.";
        case Status::ready: rgb = UI_GREEN; return i.note.empty() ? L"Ready to play." : L"Ready to play. " + wide(i.note); default: return L"";
        }
    }
    // ---- the ONLINE pages (runtime/src/launcher_online.cpp): what they say and do is shared with Windows. The buttons stand on the left as on the first page, texts, lists and the drawn keyboard on the right.
    // A controller goes between the two with left and right; nothing needs the mouse or a keyboard
    static constexpr float RX = 544, RW = 672;
    float words(float y, const std::wstring& label, const std::wstring& t, uint32_t rgb, int most = 5) { u.text(Face::bold, 16, RX, y + 3, label, 0x85857D); return std::max(u.lines(Face::regular, 19, RX + 150, y, RW - 150, most, t, rgb), y + 26) + 5; }
    void rows_left(float room) { const size_t c = actions.size(); const float step = std::clamp((728 - room) / (float)std::max<size_t>(1, c), 34.f, 46.f), h = step - 2, y0 = 728 - step * (float)c; for (size_t k = 0; k < c; k++) { const float ay = y0 + step * (float)k; const bool on = (int)k == at && !on_list; u.box(64, ay, 520, ay + h, on ? 0x55554F : 0x000000, on ? .95f : .35f); if (on) u.box(64, ay, 70, ay + h, UI_RED); u.text(Face::bold, 21, 90, ay + (h - 30) / 2, actions[k].name, on ? UI_WHITE : UI_GREY); u.spots.push_back({ 64, ay, 456, h }); } }
    void draw_online() {
        u.page(); u.box(64, 44, 70, 84, UI_RED); u.text(Face::bold, 30, 84, 42, online::title(), UI_WHITE); float y = 116;
        auto cell = [&](const std::wstring& t, float x0, float y0, float x1, float y1, int look) { // 0 a key, 1 the chosen one, 2 the line being typed, 3 a row of a list, 4 the chosen one
            const bool lit = look == 1 || (look == 4 && on_list); u.box(x0, y0, x1, y1, lit || look == 4 ? 0x55554F : 0x000000, look == 2 ? .6f : lit ? .95f : look == 4 ? .55f : .35f); if (lit) { if (look == 4) u.box(x0, y0, x0 + 6, y1, UI_RED); else u.box(x0, y1 - 3, x1, y1, UI_RED); } if (look == 2) u.box(x0, y1 - 2, x1, y1, UI_GREY);
            const float size = look == 2 ? 22.f : look >= 3 ? 18.f : 19.f, top = y0 + (y1 - y0 - size * 1.36f) / 2; std::wstring s = t; while (s.size() > 2 && u.wide(Face::regular, size, s) > x1 - x0 - 24) { s.pop_back(); s.back() = L'\x2026'; } u.text(look < 2 ? Face::bold : Face::regular, size, look < 2 ? (x0 + x1 - u.wide(Face::bold, size, s)) / 2 : x0 + 16, top, s, lit || look == 2 || look == 4 ? UI_WHITE : UI_GREY); };
        online::texts([&](const wchar_t* label, const std::wstring& v, uint32_t c) { y = words(y, label, v, c); }, [&](const std::wstring& t, uint32_t c) { y = u.lines(Face::regular, 19, RX, y, RW, 9, t, c) + 9; }, cell, y);
        rows_left(200); float x = 64;
        if (u.pad) { if (entry::on()) { u.key(x, 750, Nav::ok, entry::keys_chosen() ? L"Letter" : L"Select"); u.key(x, 750, Nav::extra, L"Delete"); u.key(x, 750, Nav::back, L"Cancel"); u.text(Face::regular, 18, x, 752, game_mode ? L"START  Done        STEAM + X  Steam's keyboard" : L"START  Done", UI_GREY); }
            else { u.key(x, 750, Nav::ok, on_list ? L"Choose" : L"Select"); std::wstring b = online::back_word(); b[0] = towupper(b[0]); u.key(x, 750, Nav::back, b); if (online::list()) u.text(Face::regular, 18, x, 752, on_list ? L"\x25C0  Buttons" : L"\x25B6  List", UI_GREY); } }
        else { std::wstring b = online::back_word(); for (wchar_t& c : b) c = towupper(c); u.key(x, 750, Nav::back, b); if (entry::on()) u.text(Face::regular, 18, x + 6, 752, L"Type it, then ENTER", UI_GREY); }
        u.show();
    }
    bool in_online(Nav n) { // what the player did, on one of these pages
        if (!u.dropped.empty()) online::drop(fs::path(u.dropped)); if (u.front) online::focus(); if (u.pressed && online::click(u.cx, u.cy, true) && entry::on()) at = -1; if (u.released) online::click(u.cx, u.cy, false); if (u.paste && !online::paste() && entry::on()) entry::letter(0x16);
        if (entry::on()) { for (const wchar_t c : wide(u.typed)) entry::letter(c); if (u.erase) entry::erase(); } if (u.wheel && online::list()) online::steer(0, u.wheel > 0 ? -1 : 1);
        const int c = (int)actions.size(); auto keys = [&] { if (entry::keys_chosen()) at = -1; else if (at < 0) at = 0; };
        if (u.start && entry::on()) { entry::accept(); return true; } if (n == Nav::up || n == Nav::down || n == Nav::left || n == Nav::right || u.moved) touched = true;
        switch (n) {
        case Nav::up: case Nav::down: { const int d = n == Nav::up ? -1 : 1; if (on_list) online::steer(0, d); else if (entry::on() && (at < 0 || (at == 0 && d < 0))) { online::steer(0, d); keys(); } else if (c) at = std::clamp((at + d + c) % c, 0, c - 1); break; }
        case Nav::left: case Nav::right: if (entry::on()) { if (at < 0) online::steer(n == Nav::left ? -1 : 1, 0); else if (n == Nav::right) { online::steer(0, -1); keys(); } } else if (n == Nav::right && online::list()) on_list = true; else if (n == Nav::left) on_list = false; break;
        case Nav::ok: if (u.hit >= 0) { at = u.hit; on_list = false; } else if (on_list) { on_list = false; break; } else if (entry::keys_chosen() && at < 0) { if (u.pad) entry::press(); else entry::accept(); break; } if (at >= 0 && at < c) { const auto f = actions[at].f; f(); } break;
        case Nav::extra: if (entry::on()) entry::erase(); else if (!game_mode) u.full(!u.full()); break;
        case Nav::back: online::back(); break; case Nav::quit: quit = true; break; default: break;
        }
        return true;
    }
    void draw(const Info& i) {
        if (online::open() && !updater.busy()) { draw_online(); return; }
        u.page(); if (art_of != i.ps3_game) { art_of = i.ps3_game; std::ifstream f(i.ps3_game / "ICON0.PNG", std::ios::binary); art.assign(std::istreambuf_iterator<char>(f), {}); }
        u.box(64, 44, 72, 128, UI_RED); u.text(Face::bold, 54, 92, 34, L"K2XPC", UI_WHITE); u.text(Face::regular, 20, 94, 100, L"Killzone 2 on Steam Deck, from your own copy", UI_GREY); if (!art.empty()) u.picture(art, 1000, 40, 216, 119);
        float y = 176; auto row = [&](const wchar_t* name, int mark, const std::wstring& v) { u.text(Face::bold, 18, 64, y + 2, name, 0x85857D); if (mark) u.text(Face::bold, 20, 236, y, mark > 0 ? L"\x2713" : L"\x2717", mark > 0 ? UI_GREEN : UI_BAD); u.lines(Face::regular, 20, 264, y, 950, 1, v, mark < 0 ? UI_GREY : UI_WHITE); y += 34; };
        if (i.status != Status::checking) {
            const bool game = !i.ps3_game.empty() && i.status != Status::bad_archive && i.status != Status::other_disc, data = i.have_update && i.status != Status::no_update_data; row(L"GAME", game ? 1 : -1, i.ps3_game.empty() ? L"not found" : shown(i.folder)); row(L"UPDATE 1.29", i.have_update ? 1 : -1, i.have_update ? shown(i.update) : L"not found");
            row(L"1.28 DATA", data ? 1 : -1, data ? shown(i.data.empty() ? i.update : i.data) : L"not found"); const std::string have = dlc_list(i.dlc, 0), locked = dlc_list(i.dlc, 1), odd = dlc_list(i.dlc, 2);
            row(L"MAP PACKS", have.empty() ? 0 : 1, have.empty() && locked.empty() && odd.empty() ? L"none (optional)" : wide((have.empty() ? "" : have) + (locked.empty() ? "" : (have.empty() ? "" : "; ") + ("still encrypted, not used: " + locked)) + (odd.empty() ? "" : ((have + locked).empty() ? "" : "; ") + ("damaged, not used: " + odd))));
        }
        row(L"DATA FOLDER", 0, shown(data_folder)); y += 14; uint32_t rgb = UI_WHITE;
        const UpdateState us = updater.state;
        if (updater.busy()) {
            const double g = (double)updater.got, n = (double)std::max<uint64_t>(updater.size, 1); u.box(64, y, 1216, y + 14, 0x000000, .6f); u.box(64, y, 64 + 1152 * (float)std::min(g / n, 1.0), y + 14, UI_RED); wchar_t b[200];
            if (us == UpdateState::downloading) swprintf(b, 200, L"Downloading K2XPC %ls from GitHub   %.0f of %.0f MB", wide(updater.version).c_str(), g / 1e6, n / 1e6); else swprintf(b, 200, L"%ls", us == UpdateState::checking_file ? L"Checking the download" : L"Putting it in place");
            u.text(Face::regular, 22, 64, y + 26, b, UI_WHITE); u.lines(Face::regular, 19, 64, y + 60, 1152, 2, L"Your saves, your settings and the built game stay as they are. K2XPC starts again by itself.", UI_GREY); y += 104;
        } else if (i.status == Status::building && build) {
            static const wchar_t* const names[] = { L"", L"Checking the EBOOT", L"Translating the game's PowerPC code", L"Translating the SPU programs", L"Compiling", L"Linking", L"Collecting the shaders from your copy", L"Preparing the shaders", L"Done", L"Failed", L"Cancelled" };
            const BuildStage s = build->stage; const uint32_t d = build->done, n = build->total; const double el = (GetTickCount64() - build_started) / 1000.0; const float part = s == BuildStage::compile && n ? .05f + .80f * d / n : s == BuildStage::link ? .86f : s == BuildStage::shaders ? .88f : s == BuildStage::pipelines ? .92f + (n ? .08f * d / n : 0) : s == BuildStage::spu ? .03f : s == BuildStage::ppu ? .02f : .01f;
            u.box(64, y, 1216, y + 14, 0x000000, .6f); u.box(64, y, 64 + 1152 * part, y + 14, UI_RED); wchar_t b[200]; swprintf(b, 200, L"%ls%ls   %d:%02d", names[(int)s], n && (s == BuildStage::compile || s == BuildStage::pipelines) ? (L"  " + std::to_wstring(d) + L" of " + std::to_wstring(n)).c_str() : L"", (int)el / 60, (int)el % 60);
            u.text(Face::regular, 22, 64, y + 26, b, UI_WHITE); u.lines(Face::regular, 19, 64, y + 60, 1152, 2, build->cancel ? L"Stopping\x2026" : L"This happens once. Keep the Deck plugged in and awake; it may get loud. Nothing is downloaded, and nothing of the game leaves this machine.", UI_GREY);
        y += 104; } else { const std::wstring s = say(i, rgb); y = u.lines(Face::regular, 21, 64, y, 1152, i.status == Status::build_failed ? 6 : 4, s, rgb); if (!steam_say.empty()) y = u.lines(Face::regular, 21, 64, y, 1152, 2, steam_say, steam_rgb);
            if (us == UpdateState::available) y = u.lines(Face::regular, 21, 64, y, 1152, 1, L"K2XPC " + wide(updater.version) + L" is available. You have " + wide(updater.own) + L".", UI_AMBER); else if (us == UpdateState::failed) y = u.lines(Face::regular, 21, 64, y, 1152, 2, L"The update was not installed: " + wide(updater.error()) + L". K2XPC still works as it is.", UI_BAD);
            else if (us == UpdateState::unknown && asked) y = u.lines(Face::regular, 21, 64, y, 1152, 1, L"The newest version could not be looked up. Is there an internet connection?", UI_AMBER); else if (!updated_to.empty()) y = u.lines(Face::regular, 21, 64, y, 1152, 1, L"K2XPC was updated to " + wide(updated_to) + L".", UI_GREEN); }
        const float under = y; // closer together when there are many
        rows_left(y + 4); if (!tools && !updater.busy() && i.status != Status::building) { // what online play has to say stands beside the buttons
            y = std::max(under + 14, 728 - 46.f * (float)actions.size()); online::main_texts([&](const wchar_t* label, const std::wstring& v, uint32_t c) { if (y < 690) y = words(y, label, v, c, 4); }, i.status == Status::ready ? 2 : i.status >= Status::needs_build ? 1 : 0); }
        float x = 64; if (u.pad) { u.key(x, 750, Nav::ok, L"Select"); u.key(x, 750, Nav::back, i.status == Status::building ? L"Cancel" : tools ? L"Back" : L"Quit"); if (!game_mode) u.key(x, 750, Nav::extra, u.full() ? L"Window" : L"Full screen"); } else if (!game_mode) u.key(x, 750, Nav::extra, u.full() ? L"WINDOW" : L"FULL SCREEN", false, L"F11"); /* the rows above are the mouse's buttons */ const bool newest = us == UpdateState::newest; const std::wstring v = L"version " + wide(K2XPC_VERSION) + (newest ? L"  \x2713  up to date" : L""); u.text(Face::regular, 18, 1216 - u.wide(Face::regular, 18, v), 752, v, newest ? UI_GREEN : UI_GREY); u.show();
    }
    bool types = false;
    void attach() {
        online::Host h; h.refresh = [this](const wchar_t* choose) { refill(choose); }; h.start = [this] { std::lock_guard g(info_lock); choice = ready_choice(); quit = true; }; h.save = [] { save_folder(); }; h.ready = [] { std::lock_guard g(info_lock); return info.status == Status::ready; }; h.call = [this] { u.call(); };
        h.pick = [this](const std::wstring& t, const wchar_t* kinds) { std::wstring up = t; for (wchar_t& c : up) c = towupper(c); fs::path p; const bool ok = browse(u, p, up, narrow(kinds), home()); u.changed = true; return ok ? p : fs::path(); };
        h.place = [this](const std::wstring& t, const fs::path& name) { fs::path p; const bool ok = browse(u, p, t, "", home()); u.changed = true; return ok ? p / (name.extension() == ".k2account" ? name : fs::path(name.string() + ".k2account")) : fs::path(); };
        if (!game_mode) h.show = [](const fs::path& f) { std::error_code ec; open_folder(fs::is_regular_file(f, ec) ? f.parent_path() : f); }; online::attach(std::move(h)); // Game Mode has nothing to show a folder with
    }
    void run() {
        if (data_folder.empty()) data_folder = chosen_scan.empty() ? default_data_folder() : chosen_scan; ensure_data_folder(); if (!direct) check(); attach(); Updater::tidy(root); look_for_update();
        while (!quit) {
            Info i; { std::lock_guard g(info_lock); i = info; } if (i.status != was) { was = i.status; if (online::open()) refill(); else fill(was); u.changed = true; } steam_poll();
            online::follow(); if (std::wstring k = online::key_of_page(); k != online_was) { online_was = k; u.changed = true; } if (const bool on = entry::on(); on != types) { types = on; u.typing(on); }
            if (const UpdateState us = updater.state; us != up_was) { up_was = us; if (us == UpdateState::done) { updated = quit = true; break; } refill(); } if (updater.busy()) { static uint64_t mb; if (const uint64_t m = updater.got / 500000; m != mb) { mb = m; u.changed = true; } }
            const uint64_t tick = i.status == Status::building ? GetTickCount64() / 250 : 0; static uint64_t told; if (tick != told) { told = tick; u.changed = true; } if (u.changed) draw(i);
            const Nav n = u.next(); if (u.moved && u.over >= 0 && u.over < (int)actions.size() && u.over != at) { at = u.over; on_list = false; u.changed = true; } if (online::open() && !updater.busy()) { if (n != Nav::none) u.changed = true; in_online(n); continue; }
            if (!u.dropped.empty()) online::drop(fs::path(u.dropped)); if (u.front) online::focus(); if (u.paste) online::paste(); if (n == Nav::none) continue; u.changed = true; const int c = (int)actions.size();
            if ((n == Nav::up || n == Nav::down) && c) at = (at + (n == Nav::up ? c - 1 : 1)) % c; if (n == Nav::first) at = 0; if (n == Nav::last) at = std::max(0, c - 1); if (!game_mode && n == Nav::extra) { u.full(!u.full()); continue; } if (n == Nav::ok && c) { if (u.hit >= 0) at = u.hit; const auto f = actions[at].f; f(); }
            if ((n == Nav::back || n == Nav::quit) && updater.busy()) { updater.cancel = true; if (n == Nav::quit) quit = true; continue; }
            if (n == Nav::back && tools) { tools = false; refill(L"TOOLS"); continue; } if (n == Nav::back || n == Nav::quit) { if (i.status == Status::building) { if (build) build->cancel = true; if (n == Nav::quit) quit = true; } else quit = true; }
        }
        online::detach(); if (types) u.typing(false); updater.cancel = true; if (update_thread.joinable()) update_thread.join(); if (updater.state == UpdateState::done) updated = true;
        if (build && build_thread.joinable()) { build->cancel = true; build_thread.join(); } // the compilers that run finish their file
    }
};
}

LaunchChoice launcher_run(bool direct) {
    root = game_install_root(); std::error_code ec; fs::create_directories(root, ec); config_file = root / "k2xpc.cfg"; load_folder(); online::load(); data_folder = chosen_scan.empty() ? default_data_folder() : chosen_scan;
    if (const char* e = getenv("KZ_UPDATED")) { updated_to = e; unsetenv("KZ_UPDATED"); }
    if (direct) { // --play: the same checks without a page; when all is ready the game starts at once, else the page shows what is missing
        ensure_data_folder(); check(); for (;;) { { std::lock_guard g(info_lock); if (info.status != Status::checking && info.status != Status::combining) { if (info.status == Status::ready && online::direct()) return online::finish(ready_choice()); break; } } Sleep(10); }
        kz_log("launcher: --play, but not ready: the setup screen shows why");
    }
    LaunchChoice out; bool updated = false; if (!sdl_window_thread([&] { Ui u("K2XPC", true); if (!u.ok()) return; Page p{ u, direct }; p.run(); out = p.choice; updated = p.updated; })) fprintf(stderr, "K2XPC: there is no display to open the setup screen on\n"); if (updated) { out = {}; restart_updated(); } return online::finish(out);
}
