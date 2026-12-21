// See launcher.h. Drawn with Direct2D and DirectWrite, in a design of K2XPC's own: a dark field with slowly drifting ribbons of
// warm light, the player's own game art (ICON0 and PIC1 from their PS3_GAME folder, read at run time, never shipped) and a row of
// actions for keyboard, mouse or controller. Everything is laid out on a 1280x720 page and scaled to the window.
#include "launcher.h"
#include "game_build.h"
#include "runtime.h"
#include "updater.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <xinput.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "xinput.lib")

namespace fs = std::filesystem;

namespace {
template <class T> struct Com { T* p = nullptr; Com() = default; Com(const Com&) = delete; Com(Com&& o) noexcept : p(o.p) { o.p = nullptr; }
    Com& operator=(Com&& o) noexcept { if (this != &o) { if (p) p->Release(); p = o.p; o.p = nullptr; } return *this; } ~Com() { if (p) p->Release(); } T* operator->() const { return p; } T** put() { if (p) { p->Release(); p = nullptr; } return &p; } operator T*() const { return p; } };

std::wstring wide(const std::string& s) { if (s.empty()) return {}; int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n); return w; }

// ---- the game folder
// A chosen folder may be any folder on the PC (CHOOSE FOLDER): what cannot be read is passed over, never thrown. The range-for of a
// directory_iterator throws when a step fails, even with an error_code given to the constructor, so the steps are taken here.
bool there(const fs::path& p) { std::error_code ec; return fs::exists(p, ec); }
std::vector<fs::path> subdirs(const fs::path& d) {
    std::vector<fs::path> out; std::error_code ec; fs::directory_iterator it(d, fs::directory_options::skip_permission_denied, ec);
    for (int n = 0; !ec && it != fs::directory_iterator() && n < 100000; it.increment(ec), n++) { std::error_code e2; if (it->is_directory(e2)) out.push_back(it->path()); }
    std::sort(out.begin(), out.end()); return out;
}
struct Sfo { std::string title, title_id, app_ver, version; };
bool read_sfo(const fs::path& p, Sfo& o) {
    std::ifstream f(p, std::ios::binary); std::string d((std::istreambuf_iterator<char>(f)), {}); if (d.size() < 20 || d.compare(0, 4, "\0PSF", 4)) return false;
    auto u32 = [&](size_t a) { return a + 4 <= d.size() ? (uint32_t)(uint8_t)d[a] | (uint8_t)d[a + 1] << 8 | (uint8_t)d[a + 2] << 16 | (uint32_t)(uint8_t)d[a + 3] << 24 : 0u; };
    const uint32_t keys = u32(8), data = u32(12), n = u32(16);
    for (uint32_t i = 0; i < n && 20 + i * 16 + 16 <= d.size(); i++) {
        const size_t e = 20 + i * 16; const uint32_t ko = (uint8_t)d[e] | (uint8_t)d[e + 1] << 8, fmt = (uint8_t)d[e + 2] | (uint8_t)d[e + 3] << 8, len = u32(e + 4), dof = u32(e + 12);
        if (keys + ko >= d.size() || data + dof + len > d.size() || fmt == 0x0404) continue;
        const std::string k = d.c_str() + keys + ko; std::string v = d.substr(data + dof, len); v = v.substr(0, v.find('\0'));
        for (char& c : v) if (c == '\n' || c == '\r') c = ' ';
        if (k == "TITLE") o.title = v; else if (k == "TITLE_ID") o.title_id = v; else if (k == "APP_VER") o.app_ver = v; else if (k == "VERSION") o.version = v;
    }
    return !o.title_id.empty();
}
// The disc's PS3_GAME folder for whatever the player picked: the game's folder, PS3_GAME itself or its USRDIR
fs::path find_ps3_game(const fs::path& picked) {
    for (const fs::path& c : { picked / "PS3_GAME", picked, picked.parent_path() }) if (c.filename() == "PS3_GAME" && there(c / "PARAM.SFO") && there(c / "USRDIR")) return c;
    return {};
}
// A folder that may be an update of the game: a USRDIR (not a disc's) with an EBOOT or the updates' data. What it is, is told by what is in it (look_at): its PARAM.SFO, which has version and region in
// writing, is missing or another update's when players extract one package over the other, and an update for the other region has the same files (GitHub issues 28 and 31).
bool may_be_update(const fs::path& f) { const fs::path u = f / "USRDIR"; return !f.empty() && f.filename() != "PS3_GAME" && there(u) && !there(u / "data_ps3.psarc") && (there(u / "EBOOT.elf") || there(u / "EBOOT.BIN") || there(u / "added_data_ps3.psarc") || there(u / "patch_data_ps3")); }
struct Update { fs::path folder, elf; Sfo sfo; EbootState eboot = EbootState::missing; bool data = false; }; // elf: the decrypted EBOOT; sfo: empty without a PARAM.SFO; data: 1.28's, of this game
Update look_at(const fs::path& f, const std::string& disc_id) {
    Update u; u.folder = f; read_sfo(f / "PARAM.SFO", u.sfo); const fs::path d = f / "USRDIR"; std::error_code ec; const bool ours = u.sfo.title_id.empty() || u.sfo.title_id == disc_id || game_version(u.sfo.title_id);
    u.data = update_has_data(f) && (ours && !u.sfo.title_id.empty() ? true : there(d / "patch_data_ps3/4BED44A9CA1A7BE25E6EBA1AC9FF5928.pspatch")); // without a title: one of this game's patches
    for (const char* n : { "EBOOT.elf", "EBOOT.BIN" }) { const fs::path e = d / n; const auto size = fs::file_size(e, ec); if (ec || (!ours && (size < 15u << 20 || size > 18u << 20))) { ec.clear(); continue; } // another game's EBOOT is not read
        const EbootState st = eboot_check(e); if (st == EbootState::ok) { u.eboot = st; u.elf = e; return u; } if (u.eboot == EbootState::missing || (u.eboot == EbootState::encrypted && st != EbootState::encrypted)) { u.eboot = st; u.elf = e; } } // EBOOT.BIN too: decrypted, but not renamed
    return u;
}
fs::path chosen_data; // k2xpc.cfg: data_folder
unsigned build_threads = 0; // k2xpc.cfg: build_threads; THREADS in the launcher, 0 = AUTO
std::wstring threads_label() { const std::wstring n = std::to_wstring(game_build_threads()); return build_threads ? L"THREADS: " + std::to_wstring(build_threads) + L" OF " + n : L"THREADS: AUTO (" + std::to_wstring(game_build_auto_jobs()) + L" OF " + n + L")"; }
void next_threads() { unsigned& v = build_threads; const unsigned n = game_build_threads(); v = v == 0 ? n : v == 1 ? 0 : v == 2 ? 1 : v % 2 ? v - 1 : v - 2; } // AUTO, all, then fewer down to 1
// 1.29 and 1.28 put together where the game can use them, without changing the player's folders: <install>/userdata/update/<TITLE_ID> holds 1.29's PARAM.SFO and the
// rest of its top level, 1.29's USRDIR (EBOOT.elf and anything else) and 1.28's data under it. Files are hard links where the drive allows (no space, no time), else copies.
// combined.txt records the sources; it is made again when they change. With `sfo` the PARAM.SFO there is written anew, as update 1.29 of the disc's region: the player's says something else, or there is none.
std::string utf8(const fs::path& p) { const auto u = p.u8string(); return std::string(reinterpret_cast<const char*>(u.data()), u.size()); }
std::string update_sfo_for(const std::string& title_id) { // PARAM.SFO: header, index, sorted keys, values
    const std::pair<const char*, std::string> v[] = { { "APP_VER", kGameRequired.app_ver }, { "CATEGORY", "GD" }, { "TITLE", "Killzone\xC2\xAE" "2" }, { "TITLE_ID", title_id }, { "VERSION", "01.00" } }; const size_t n = std::size(v); std::string index, keys, data; auto le = [](std::string& o, uint32_t x, int b) { while (b--) { o += (char)x; x >>= 8; } };
    for (auto& [k, x] : v) { le(index, (uint32_t)keys.size(), 2); le(index, 0x0204, 2); le(index, (uint32_t)x.size() + 1, 4); const uint32_t room = (uint32_t)(x.size() + 4) & ~3u; le(index, room, 4); le(index, (uint32_t)data.size(), 4); keys += k; keys += '\0'; data += x; data.append(room - x.size(), '\0'); } while (keys.size() % 4) keys += '\0';
    std::string f("\0PSF\1\1\0\0", 8); le(f, (uint32_t)(20 + n * 16), 4); le(f, (uint32_t)(20 + n * 16 + keys.size()), 4); le(f, (uint32_t)n, 4); return f + index + keys + data; }
bool combine(const fs::path& upd, const fs::path& elf, const fs::path& data, const fs::path& out, const std::string& sfo, std::string& why) {
    std::error_code ec; std::string sig; auto note = [&](const fs::path& f) { sig += utf8(f) + " " + std::to_string(fs::file_size(f, ec)) + " " + std::to_string(fs::last_write_time(f, ec).time_since_epoch().count()) + "\n"; };
    std::vector<std::pair<fs::path, fs::path>> files; // from, to: 1.28's data first, so that 1.29's own files of the same name win
    if (data != upd) for (auto& f : fs::recursive_directory_iterator(data / "USRDIR", ec)) if (f.is_regular_file(ec)) { const fs::path rel = fs::relative(f.path(), data / "USRDIR", ec); const std::string top = rel.begin()->string(); if (top == "added_data_ps3.psarc" || top == "patch_data_ps3") files.push_back({ f.path(), out / "USRDIR" / rel }); }
    for (auto& f : fs::recursive_directory_iterator(upd, ec)) if (f.is_regular_file(ec)) { const fs::path rel = fs::relative(f.path(), upd, ec); if (rel.filename() != "EBOOT.BIN" && rel != "USRDIR/EBOOT.elf" && !(rel == "PARAM.SFO" && !sfo.empty())) files.push_back({ f.path(), out / rel }); } files.push_back({ elf, out / "USRDIR/EBOOT.elf" });
    for (auto& [a, b] : files) note(a); if (!sfo.empty()) sig += "PARAM.SFO written for " + out.filename().string() + "\n"; const fs::path mark = out / "combined.txt";
    { std::ifstream m(mark, std::ios::binary); std::string old((std::istreambuf_iterator<char>(m)), {}); if (old == sig && update_has_data(out) && fs::exists(out / "USRDIR/EBOOT.elf")) return true; }
    fs::remove_all(out, ec); if (ec) { why = "cannot clear " + utf8(out); return false; } // K2XPC's own folder
    for (auto& [a, b] : files) { fs::create_directories(b.parent_path(), ec); fs::remove(b, ec); ec.clear(); fs::create_hard_link(a, b, ec); if (ec) { ec.clear(); fs::copy_file(a, b, fs::copy_options::overwrite_existing, ec); if (ec) { why = "cannot copy " + utf8(a) + ": " + ec.message(); return false; } } }
    if (!sfo.empty()) { fs::remove(out / "PARAM.SFO", ec); std::ofstream f(out / "PARAM.SFO", std::ios::binary); f << sfo; if (!f.flush()) { why = "cannot write " + utf8(out / "PARAM.SFO"); return false; } } // a new file, never through a link into the player's folder
    std::ofstream(mark, std::ios::binary) << sig; return true;
}

// ---- the folder the player puts everything in: <install>/UPDATE AND GAME DATA HERE
// The disc (a folder holding PS3_GAME), update 1.29 (PARAM.SFO and USRDIR with the decrypted EBOOT.elf) and update 1.28's data are looked for anywhere in it,
// four folders deep, whatever the folders are called: a PS3_GAME or an update folder is not looked into, nor is any USRDIR. Links to folders elsewhere count.
const wchar_t* const kDataFolderName = L"UPDATE AND GAME DATA HERE";
struct Scan { std::vector<fs::path> discs, updates; };
void scan(const fs::path& d, int depth, Scan& out) {
    for (const fs::path& x : subdirs(d)) {
        const std::wstring n = x.filename().wstring();
        if (n == L"PS3_GAME") { if (there(x / "PARAM.SFO") && there(x / "USRDIR")) out.discs.push_back(d); continue; }
        if (n == L"USRDIR") continue;
        if (may_be_update(x)) { out.updates.push_back(x); continue; }
        if (depth < 4) scan(x, depth + 1, out);
    }
}
struct Found { fs::path disc; Sfo sfo; std::vector<fs::path> updates; };
Found find_in(const fs::path& folder) {
    Scan sc; if (may_be_update(folder)) sc.updates.push_back(folder); scan(folder, 1, sc); Found f; f.updates = sc.updates;
    for (const fs::path& d : sc.discs) { Sfo s; if (!read_sfo(d / "PS3_GAME/PARAM.SFO", s)) continue; if (f.disc.empty() || (game_version(s.title_id) && !game_version(f.sfo.title_id))) { f.disc = d; f.sfo = s; } } // a disc K2XPC knows first
    return f;
}
fs::path chosen_update; // update_folder: the update, when it is not next to the game
// For a game chosen with an earlier launcher: the folders chosen for its updates (themselves, or up to two levels in), and those beside the disc
std::vector<fs::path> updates_near(const fs::path& disc) {
    std::vector<fs::path> r; auto add = [&](const fs::path& f) { if (may_be_update(f) && std::find(r.begin(), r.end(), f) == r.end()) { r.push_back(f); return true; } return false; };
    for (const fs::path& c : { chosen_update, chosen_data }) if (!c.empty() && !add(c)) for (const fs::path& a : subdirs(c)) if (!add(a)) for (const fs::path& b : subdirs(a)) add(b);
    for (const fs::path& d : subdirs(disc.parent_path())) if (d != disc) add(d); return r;
}
// Which of the folders is 1.29, which has 1.28's data, and when something does not fit, what
struct Picked { Update update, data; bool found = false; };
Picked pick(const std::vector<fs::path>& folders, const std::string& disc_id) {
    std::vector<Update> all; for (const fs::path& f : folders) all.push_back(look_at(f, disc_id)); Picked p; auto best = [&](auto&& points) { const Update* b = nullptr; int most = 0; for (auto& u : all) if (const int n = points(u); n > most) { most = n; b = &u; } return b; };
    auto own = [&](const Update& u) { return u.sfo.title_id == disc_id; }; auto ours = [&](const Update& u) { return own(u) || game_version(u.sfo.title_id) || (u.sfo.title_id.empty() && u.eboot != EbootState::missing); }; auto is129 = [&](const Update& u) { return u.sfo.app_ver == kGameRequired.app_ver; };
    // the right EBOOT decides; without one, the folder that comes closest is what the messages are about
    const Update* u = best([&](const Update& u) { return !ours(u) && u.eboot != EbootState::ok ? 0 : (u.eboot == EbootState::ok ? 100 : 0) + (is129(u) ? 40 : 0) + (own(u) ? 8 : 0) + (u.data ? 4 : 0) + (u.eboot != EbootState::missing ? 2 : 0) + 1; }); if (!u) return p; p.found = true; p.update = *u;
    if (u->data) p.data = *u; else if (const Update* d = best([&](const Update& u) { return !u.data ? 0 : (own(u) ? 4 : 0) + (u.sfo.app_ver == "01.28" ? 2 : 0) + 1; })) p.data = *d; return p;
}
const char* const kDataFolderNote =
    "Put your own copy of Killzone 2 in this folder, in folders of any name:\r\n"
    "\r\n"
    "  1. The game: the disc copied to your PC, the folder that holds PS3_GAME (BCES00081 from Europe, or BCUS98116 from the USA).\r\n"
    "  2. Update 1.29, extracted (a folder with PARAM.SFO and USRDIR), with its EBOOT decrypted and saved as USRDIR\\EBOOT.elf.\r\n"
    "     K2XPC does not decrypt anything.\r\n"
    "  3. Update 1.28's data, extracted (a folder with PARAM.SFO and USRDIR holding added_data_ps3.psarc and patch_data_ps3).\r\n"
    "     If 1.28 and 1.29 are already in one folder, as a PS3 leaves them, that one folder is enough.\r\n"
    "\r\n"
    "For example:\r\n"
    "  UPDATE AND GAME DATA HERE\\Killzone 2\\PS3_GAME\r\n"
    "  UPDATE AND GAME DATA HERE\\Update 1.29\\USRDIR\\EBOOT.elf\r\n"
    "  UPDATE AND GAME DATA HERE\\Update 1.28\\USRDIR\\added_data_ps3.psarc\r\n"
    "\r\n"
    "Then press SCAN AGAIN in K2XPC (or start it again). K2XPC only reads these files: it never changes them.\r\n";
void make_data_folder(const fs::path& f) {
    std::error_code ec; fs::create_directories(f, ec); const fs::path note = f / "READ ME - WHAT GOES HERE.txt";
    if (!fs::exists(note, ec)) std::ofstream(note, std::ios::binary) << kDataFolderNote;
}

// ---- what the launcher knows about the copy
enum class Status { checking, combining, no_folder, no_game, other_disc, no_update, no_update_data, no_eboot, encrypted, not_elf, other_copy, needs_build, needs_shaders, building, build_failed, ready };
struct Info {
    bool from_data_folder = false; // found in UPDATE AND GAME DATA HERE (else in the folders k2xpc.cfg names, from before)
    Status status = Status::checking; fs::path folder, ps3_game, update, eboot, data, combined; Sfo sfo, update_sfo; std::string detail; bool have_update = false; std::string note; // have_update: 1.29 is there, by its EBOOT or by its papers; note: what is odd about it, though it works. folder: the disc's (holding PS3_GAME); update: update 1.29's; data: 1.28's, when the update lacks it; combined: both together, what the game runs
};
std::mutex info_lock; Info info; std::atomic<int> check_serial{ 0 };
std::unique_ptr<GameBuild> build; std::thread build_thread; ULONGLONG build_started = 0;
fs::path root, config_file, data_folder; // data_folder: where the launcher looks, root / kDataFolderName unless the player chose another (k2xpc.cfg: scan_folder)
fs::path chosen_scan; // k2xpc.cfg: scan_folder; empty: the default one
fs::path default_data_folder() { return root / kDataFolderName; }
// The note goes only into K2XPC's own folder: a folder the player chose is theirs, and K2XPC only reads it.
void ensure_data_folder() { if (data_folder == default_data_folder()) make_data_folder(data_folder); }

// Folders chosen with launchers before the data folder (k2xpc.cfg): used when the data folder holds no game, so that an existing install keeps working.
fs::path chosen_game;   // game_folder
bool look_up = true;    // update_check 0 in k2xpc.cfg: the launcher does not ask GitHub for a newer version
fs::path load_folder() { std::ifstream f(config_file); std::string k, v; fs::path game; while (f >> k && std::getline(f >> std::ws, v)) { if (k == "game_folder") chosen_game = game = fs::u8path(v); else if (k == "update_folder") chosen_update = fs::u8path(v); else if (k == "data_folder") chosen_data = fs::u8path(v); else if (k == "scan_folder") chosen_scan = fs::u8path(v); else if (k == "update_check") look_up = v != "0"; else if (k == "build_threads") build_threads = std::min((unsigned)atoi(v.c_str()), game_build_threads()); } data_folder = chosen_scan.empty() ? default_data_folder() : chosen_scan; return game; }
void save_folder(const fs::path& p = chosen_game) {
    std::ofstream f(config_file, std::ios::trunc); auto put = [&](const char* k, const fs::path& v) { const auto u = v.u8string(); if (!u.empty()) f << k << " " << std::string(reinterpret_cast<const char*>(u.data()), u.size()) << "\n"; };
    put("game_folder", p); put("update_folder", chosen_update); put("data_folder", chosen_data); put("scan_folder", chosen_scan); if (build_threads) f << "build_threads " << build_threads << "\n"; if (!look_up) f << "update_check 0\n";
}

void check() {
    const int serial = ++check_serial; { std::lock_guard g(info_lock); info = {}; info.status = Status::checking; }
    std::thread([serial] { try {
        Info r; ensure_data_folder(); const Found f = find_in(data_folder); std::vector<fs::path> folders;
        if (!f.disc.empty()) { r.folder = f.disc; r.ps3_game = f.disc / "PS3_GAME"; r.sfo = f.sfo; folders = f.updates; r.from_data_folder = true; }
        else if (!chosen_game.empty() && !find_ps3_game(chosen_game).empty()) { r.ps3_game = find_ps3_game(chosen_game); r.folder = r.ps3_game.parent_path(); read_sfo(r.ps3_game / "PARAM.SFO", r.sfo); folders = updates_near(r.folder); }
        const bool known = game_version(r.sfo.title_id) != nullptr; Picked p; if (known) p = pick(folders, r.sfo.title_id); const Update& u = p.update;
        r.update = u.folder; r.update_sfo = u.sfo; r.have_update = p.found && (u.eboot == EbootState::ok || u.sfo.app_ver == kGameRequired.app_ver); if (p.found && p.data.folder != u.folder) r.data = p.data.folder;
        for (const fs::path& x : folders) { Sfo s; read_sfo(x / "PARAM.SFO", s); kz_log("launcher: update folder %s: %s %s%s", utf8(x).c_str(), s.title_id.empty() ? "no PARAM.SFO" : s.title_id.c_str(), s.app_ver.c_str(), x == u.folder ? u.eboot == EbootState::ok ? ", its EBOOT is 1.29's" : u.eboot == EbootState::encrypted ? ", its EBOOT is encrypted" : u.eboot == EbootState::missing ? ", no EBOOT" : ", its EBOOT is another one" : ""); }
        const bool papers = u.sfo.title_id == r.sfo.title_id && u.sfo.app_ver == kGameRequired.app_ver; const std::string called = u.sfo.title_id.empty() ? "has no PARAM.SFO" : "says it is version " + (u.sfo.app_ver.empty() ? std::string("?") : u.sfo.app_ver) + (u.sfo.title_id != r.sfo.title_id ? " of " + u.sfo.title_id : ""), name = "\"" + utf8(u.folder.filename()) + "\"";
        if (r.ps3_game.empty() || r.sfo.title_id.empty()) r.status = Status::no_game;
        else if (!known) r.status = Status::other_disc;
        else if (!p.found) r.status = Status::no_update;
        else if (u.eboot != EbootState::ok && !r.have_update) { r.status = Status::no_update; r.detail = name + " " + called + ", and " + (u.eboot == EbootState::missing ? "it has no EBOOT" : u.eboot == EbootState::encrypted ? "its EBOOT is still encrypted" : "its EBOOT is not update 1.29's"); }
        else if (u.eboot == EbootState::missing) r.status = Status::no_eboot;
        else if (u.eboot == EbootState::encrypted) r.status = Status::encrypted;
        else if (u.eboot == EbootState::other_copy) r.status = Status::other_copy;
        else if (u.eboot != EbootState::ok) r.status = Status::not_elf;
        else if (p.data.folder.empty()) r.status = Status::no_update_data;
        else {
            if (!papers) r.note = name + " " + called + ", but its EBOOT is update 1.29's, so K2XPC uses it.";
            r.eboot = u.elf; bool ok = true; // the update's EBOOT is the game; the disc keeps the data the update patches
            if (!r.data.empty() || !papers || _wcsicmp(u.elf.filename().c_str(), L"EBOOT.elf")) { // 1.28's data from another folder, other papers or another name: put together as the game wants it
                { std::lock_guard g(info_lock); if (serial == check_serial) { info = r; info.status = Status::combining; } }
                r.combined = root / "userdata/update" / r.sfo.title_id; const ULONGLONG t0 = GetTickCount64(); ok = combine(u.folder, u.elf, p.data.folder, r.combined, papers ? "" : update_sfo_for(r.sfo.title_id), r.detail); kz_log("launcher: combined in %.1f s%s%s", (GetTickCount64() - t0) / 1000.0, ok ? "" : ": ", ok ? "" : r.detail.c_str()); if (!ok) r.status = Status::no_update_data; r.eboot = r.combined / "USRDIR/EBOOT.elf"; }
            if (ok) r.status = !game_build_current(root, r.eboot, root / "game") ? Status::needs_build : game_shaders_ready(root / "game", root / "userdata/gpu") ? Status::ready : Status::needs_shaders;
        }
        std::lock_guard g(info_lock); if (serial == check_serial) info = r;
    } catch (const std::exception& e) { kz_log("launcher: looking through %ls failed: %s", data_folder.c_str(), e.what()); Info r; r.status = Status::no_game; std::lock_guard g(info_lock); if (serial == check_serial) info = r; } }).detach();
}

// CHOOSE FOLDER: another folder to look in for the game and the updates, kept in k2xpc.cfg. Choosing K2XPC's own folder goes back to it.
bool pick_data_folder(HWND owner) {
    IFileOpenDialog* d = nullptr; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return false;
    DWORD o = 0; d->GetOptions(&o); d->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST); d->SetTitle(L"Choose the folder with the game, update 1.29 and update 1.28's data");
    IShellItem* start = nullptr; std::error_code ec; if (fs::is_directory(data_folder, ec) && SUCCEEDED(SHCreateItemFromParsingName(data_folder.c_str(), nullptr, IID_PPV_ARGS(&start)))) { d->SetFolder(start); start->Release(); }
    bool ok = false; IShellItem* r = nullptr; wchar_t* p = nullptr;
    if (SUCCEEDED(d->Show(owner)) && SUCCEEDED(d->GetResult(&r)) && SUCCEEDED(r->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
        const fs::path f = fs::path(p).lexically_normal(); chosen_scan = fs::equivalent(f, default_data_folder(), ec) ? fs::path() : f; data_folder = chosen_scan.empty() ? default_data_folder() : chosen_scan; save_folder(); ok = true; }
    if (p) CoTaskMemFree(p); if (r) r->Release(); d->Release(); return ok;
}

// ---- the page
constexpr float W = 1280, H = 720;
struct Button { std::wstring label; std::function<void()> act; D2D1_RECT_F r{}; bool top = false; }; // top: UPDATE, beside the clock

// UPDATE (updater.h). The launcher looks up the newest release when it opens and when CHECK FOR UPDATES is pressed; downloading and installing it is the player's decision.
Updater updater; std::thread update_thread;
void look_for_update(bool asked = false) { if (const char* e = getenv("KZ_NO_UPDATE"); !asked && ((e && *e == '1') || !look_up)) return; updater.state = UpdateState::checking; if (update_thread.joinable()) update_thread.join(); update_thread = std::thread([] { updater.look(root); }); }
void start_update() { if (updater.busy()) return; if (update_thread.joinable()) update_thread.join(); updater.state = UpdateState::downloading; update_thread = std::thread([] { updater.install(root); }); }

struct Ui {
    HWND hwnd = nullptr; Com<ID2D1Factory> d2d; Com<ID2D1RenderTarget> rt; Com<ID2D1HwndRenderTarget> hrt; Com<IWICBitmap> offscreen; Com<IDWriteFactory> dw; Com<IWICImagingFactory> wic; // offscreen: KZ_LAUNCHER_SHOTS, for tests
    Com<IDWriteTextFormat> f_brand, f_sub, f_title, f_label, f_value, f_button, f_small, f_clock;
    Com<ID2D1Bitmap> icon, pic; fs::path art_from;
    std::vector<Button> buttons; int focus = 0; float scale = 1, ox = 0, oy = 0; double t0 = 0; bool quit = false, updated = false, asked = false; LaunchChoice choice;
    WORD pad_last = 0; float stick_last = 0; std::wstring own_version = wide(updater_own_version());

    void font(Com<IDWriteTextFormat>& f, const wchar_t* family, float size, DWRITE_FONT_WEIGHT w, DWRITE_TEXT_ALIGNMENT a = DWRITE_TEXT_ALIGNMENT_LEADING) {
        dw->CreateTextFormat(family, nullptr, w, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", f.put()); f->SetTextAlignment(a); f->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    }
    void init_fonts() {
        font(f_brand, L"Bahnschrift", 36, DWRITE_FONT_WEIGHT_BOLD); font(f_sub, L"Bahnschrift", 15, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        font(f_title, L"Bahnschrift", 32, DWRITE_FONT_WEIGHT_SEMI_BOLD); font(f_label, L"Bahnschrift", 14.5f, DWRITE_FONT_WEIGHT_BOLD);
        font(f_value, L"Segoe UI", 17, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        font(f_button, L"Bahnschrift", 17.5f, DWRITE_FONT_WEIGHT_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER); font(f_small, L"Segoe UI", 15, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        font(f_clock, L"Bahnschrift", 26, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
    Com<ID2D1Bitmap> image(const fs::path& p) {
        Com<ID2D1Bitmap> out; Com<IWICBitmapDecoder> dec; Com<IWICBitmapFrameDecode> fr; Com<IWICFormatConverter> cv;
        if (FAILED(wic->CreateDecoderFromFilename(p.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, dec.put())) || FAILED(dec->GetFrame(0, fr.put())) || FAILED(wic->CreateFormatConverter(cv.put()))) return out;
        if (FAILED(cv->Initialize(fr, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return out;
        rt->CreateBitmapFromWicBitmap(cv, nullptr, out.put()); return out;
    }
    D2D1_COLOR_F rgb(uint32_t c, float a = 1) { return D2D1::ColorF(((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f, a); }
    // Every text stands on its own dark shadow, so that nothing that moves behind it can swallow it
    void text(const std::wstring& s, IDWriteTextFormat* f, D2D1_RECT_F r, uint32_t c, float a = 1) {
        Com<ID2D1SolidColorBrush> b, d; rt->CreateSolidColorBrush(rgb(c, a), b.put()); rt->CreateSolidColorBrush(rgb(0x000000, 0.55f * a), d.put());
        for (const auto [dx, dy] : { std::pair{ 0.f, 1.5f }, std::pair{ 1.2f, 1.2f }, std::pair{ -1.f, .8f } }) rt->DrawText(s.c_str(), (UINT32)s.size(), f, { r.left + dx, r.top + dy, r.right + dx, r.bottom + dy }, d, D2D1_DRAW_TEXT_OPTIONS_CLIP);
        rt->DrawText(s.c_str(), (UINT32)s.size(), f, r, b, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    D2D1_SIZE_F measure(const std::wstring& s, IDWriteTextFormat* f, float width) { Com<IDWriteTextLayout> l; DWRITE_TEXT_METRICS m{}; if (SUCCEEDED(dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, width, 1000, l.put()))) l->GetMetrics(&m); return { m.widthIncludingTrailingWhitespace, m.height }; }
    std::wstring fit(const std::wstring& s, IDWriteTextFormat* f, float width) { // one line: a long path loses its middle, its beginning and its end say more
        if (measure(s, f, 5000).width <= width) return s; for (size_t cut = 1; cut + 8 < s.size(); cut++) { const size_t keep = s.size() - cut, head = keep * 2 / 5; const std::wstring t = s.substr(0, head) + L"\x2026" + s.substr(s.size() - (keep - head)); if (measure(t, f, 5000).width <= width) return t; } return s;
    }
    void panel(D2D1_RECT_F r) { fill(r, 0x090B10, 0.88f, 10); Com<ID2D1SolidColorBrush> b; rt->CreateSolidColorBrush(rgb(0xFFFFFF, 0.13f), b.put()); rt->DrawRoundedRectangle(D2D1::RoundedRect(r, 10, 10), b, 1); }
    void fill(D2D1_RECT_F r, uint32_t c, float a, float radius = 0) { Com<ID2D1SolidColorBrush> b; rt->CreateSolidColorBrush(rgb(c, a), b.put()); if (radius > 0) rt->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), b); else rt->FillRectangle(r, b); }
    void line(D2D1_POINT_2F a, D2D1_POINT_2F b, uint32_t c, float al, float w = 1) { Com<ID2D1SolidColorBrush> br; rt->CreateSolidColorBrush(rgb(c, al), br.put()); rt->DrawLine(a, b, br, w); }

    // Ribbons of light: bands between two moving curves, filled with a warm gradient that fades at both ends. Each is drawn as a few layers from the outside in, which blurs its edges. The colours are mixed
    // with the dark field beforehand: on a player's PC (issue 25) the transparency of gradients does nothing, and the ribbons were solid orange over the texts. So they look the same there, but for the fading at the ends.
    void ribbons(double t) {
        struct R { float y, amp, k, speed, phase, thick; uint32_t c; float a; };
        static const R rs[] = { { 462, 58, 0.0035f, 0.06f, 3.1f, 64, 0xC2361E, 0.20f }, { 488, 46, 0.0046f, 0.11f, 0.0f, 38, 0xFF6A2B, 0.26f }, { 520, 34, 0.0061f, -0.08f, 1.7f, 22, 0xFF9A4A, 0.24f }, { 545, 22, 0.0080f, 0.14f, 4.4f, 10, 0xFFD2A0, 0.24f } };
        static const bool solid = getenv("KZ_LAUNCHER_SOLID") != nullptr; /* tests: as on a PC without transparent gradients */ static constexpr int LAYERS = 6; auto mixed = [&](uint32_t c, float a) { const D2D1_COLOR_F f = rgb(0x120D10), q = rgb(c); return D2D1::ColorF(f.r + (q.r - f.r) * a, f.g + (q.g - f.g) * a, f.b + (q.b - f.b) * a); };
        for (const R& r : rs) for (int layer = 0; layer < LAYERS; layer++) { const float wide_by = (LAYERS - 1 - layer) * 4.f; const D2D1_COLOR_F c = mixed(r.c, r.a * (layer + 1) / LAYERS);
            Com<ID2D1PathGeometry> g; d2d->CreatePathGeometry(g.put()); Com<ID2D1GeometrySink> s; g->Open(s.put());
            auto top = [&](float x) { return r.y + r.amp * sinf(r.k * x + (float)(t * r.speed * 6.283) + r.phase) + 10 * sinf(0.013f * x - (float)t * 0.3f + r.phase) - wide_by; };
            auto bot = [&](float x) { return top(x) + 2 * wide_by + r.thick * (0.55f + 0.45f * sinf(0.004f * x + (float)t * 0.21f + r.phase * 2)); };
            s->BeginFigure({ -20, top(-20) }, D2D1_FIGURE_BEGIN_FILLED);
            for (float x = 0; x <= W + 20; x += 20) s->AddLine({ x, top(x) });
            for (float x = W + 20; x >= -20; x -= 20) s->AddLine({ x, bot(x) });
            s->EndFigure(D2D1_FIGURE_END_CLOSED); s->Close();
            D2D1_GRADIENT_STOP st[3] = { { 0, D2D1::ColorF(c.r, c.g, c.b, solid ? 1.f : 0) }, { 0.5f, D2D1::ColorF(c.r, c.g, c.b, solid ? 1.f : 0.8f) }, { 1, D2D1::ColorF(c.r, c.g, c.b, solid ? 1.f : 0) } };
            Com<ID2D1GradientStopCollection> sc; rt->CreateGradientStopCollection(st, 3, sc.put()); Com<ID2D1LinearGradientBrush> b;
            rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({ 0, 0 }, { W, 0 }), sc, b.put()); rt->FillGeometry(g, b);
        }
    }

    std::wstring status_line(const Info& i, uint32_t& color) {
        color = 0xFFD56A;
        switch (i.status) {
        case Status::checking: return L"Checking\x2026";
        case Status::combining: return L"Putting update 1.29 and 1.28's data together\x2026";
        case Status::no_folder: case Status::no_game: return L"Put the game, update 1.29 (with its decrypted EBOOT.elf) and update 1.28's data in the DATA FOLDER above, then SCAN AGAIN.";
        case Status::other_disc: color = 0xFF9484; return L"This disc is " + wide(i.sfo.title_id) + L", a version K2XPC does not support. It needs the European disc (BCES00081) or the USA disc (BCUS98116); updates for this disc do not help.";
        case Status::no_update: return !i.detail.empty() ? L"The game is there, but not update 1.29: " + wide(i.detail) + L". Extract update 1.29 again into an empty folder of its own, with its decrypted EBOOT.elf in USRDIR, then SCAN AGAIN." : L"The game is there. Update 1.29 is missing: put it (a folder with USRDIR and its decrypted EBOOT.elf) in the DATA FOLDER, then SCAN AGAIN.";
        case Status::no_eboot: return L"Update 1.29 is there, but its USRDIR\\EBOOT.elf is missing: decrypt its EBOOT.BIN with your own tools and save it as USRDIR\\EBOOT.elf.";
        case Status::no_update_data: color = 0xFF9484; return !i.detail.empty() ? L"Putting 1.29 and 1.28 together failed: " + wide(i.detail) : L"The game and update 1.29 are there. Update 1.28's data is missing: put the extracted 1.28 update in the DATA FOLDER, then SCAN AGAIN.";
        case Status::encrypted: color = 0xFF9484; return L"The update's EBOOT is still encrypted. Decrypt it with your own tools and save it as USRDIR\\EBOOT.elf.";
        case Status::not_elf: color = 0xFF9484; return L"EBOOT.elf is not a PS3 executable.";
        case Status::other_copy: color = 0xFF9484; return L"This EBOOT is not the one K2XPC is made for: it needs the decrypted EBOOT of update 1.29 (Europe or USA).";
        case Status::needs_build: return L"Decrypted and matching \x2713   The game code is built from it on this PC, once.";
        case Status::building: return L"Decrypted and matching \x2713";
        case Status::build_failed: color = 0xFF9484; return L"Decrypted and matching \x2713   Building the game code failed.";
        case Status::needs_shaders: return L"Decrypted and matching \x2713   Game code built \x2713   The shaders are to be prepared again.";
        case Status::ready: color = 0x8FE6A4; return L"Decrypted and matching \x2713   Game code built \x2713   Shaders ready \x2713";
        }
        return {};
    }

    void rebuild_buttons(Status s) {
        if (updater.busy()) { buttons.clear(); if (updater.state == UpdateState::downloading) buttons.push_back({ L"CANCEL", [] { updater.cancel = true; } }); focus = 0; return; } // nothing else while files are being replaced
        const std::wstring keep = focus >= 0 && focus < (int)buttons.size() ? buttons[focus].label : L""; buttons.clear();
        auto add = [&](const std::wstring& l, std::function<void()> f) { buttons.push_back({ l, std::move(f) }); };
        auto threads = [&] { const size_t at = buttons.size(); add(threads_label(), [this, at] { next_threads(); save_folder(); if (at < buttons.size()) buttons[at].label = threads_label(); }); };
        auto bye = [this] { quit = true; }; auto open_data = [] { ensure_data_folder(); ShellExecuteW(nullptr, L"open", data_folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL); };
        auto rescan = [] { check(); }; auto choose = [&] { add(L"CHOOSE FOLDER", [this] { if (pick_data_folder(hwnd)) check(); }); }; auto data_buttons = [&] { add(L"OPEN DATA FOLDER", open_data); choose(); add(L"SCAN AGAIN", rescan); };
        switch (s) {
        case Status::ready: add(L"PLAY", [this] { std::lock_guard g(info_lock); choice = { true, info.eboot, root / "userdata", info.folder }; quit = true; }); add(L"OPEN DATA FOLDER", open_data); choose(); add(L"SAVES", [] { fs::create_directories(root / "userdata"); ShellExecuteW(nullptr, L"open", (root / "userdata").c_str(), nullptr, nullptr, SW_SHOWNORMAL); }); add(L"REBUILD", [this] { start_build(); }); add(L"CLEAR SHADER CACHE", [this] { game_shaders_clear(root / "game", root / "userdata/gpu"); std::lock_guard g(info_lock); info.status = Status::needs_shaders; }); add(L"QUIT", bye); break;
        case Status::needs_build: add(L"BUILD GAME CODE", [this] { start_build(); }); threads(); add(L"OPEN DATA FOLDER", open_data); choose(); add(L"QUIT", bye); break;
        case Status::needs_shaders: add(L"PREPARE SHADERS", [this] { start_build(true); }); threads(); add(L"OPEN DATA FOLDER", open_data); choose(); add(L"QUIT", bye); break;
        case Status::build_failed: add(L"TRY AGAIN", [this] { start_build(); }); threads(); add(L"OPEN DATA FOLDER", open_data); choose(); add(L"QUIT", bye); break;
        case Status::building: add(L"CANCEL", [] { if (build) build->cancel = true; }); break;
        case Status::checking: case Status::combining: add(L"QUIT", bye); break;
        default: data_buttons(); add(L"QUIT", bye); break;
        }
        if (const UpdateState u = updater.state; s != Status::building) { // beside the clock: UPDATE TO .. when there is one, else CHECK FOR UPDATES
            if (u == UpdateState::available || u == UpdateState::failed) buttons.push_back({ u == UpdateState::failed ? L"TRY THE UPDATE AGAIN" : L"UPDATE TO " + wide(updater.version), [] { start_update(); } });
            else buttons.push_back({ u == UpdateState::checking ? L"CHECKING\x2026" : L"CHECK FOR UPDATES", [this] { if (updater.state != UpdateState::checking) { asked = true; look_for_update(true); } } });
            buttons.back().top = true; }
        focus = 0; (void)keep;                                       // a new state: its main action first
    }
    void start_build(bool shaders_only = false) {
        Info i; { std::lock_guard g(info_lock); i = info; } if (i.eboot.empty() || (build && build->stage != BuildStage::done && build->stage != BuildStage::failed && build->stage != BuildStage::cancelled && build->stage != BuildStage::idle)) return;
        if (build_thread.joinable()) build_thread.join();
        build = std::make_unique<GameBuild>(); build->root = root; build->eboot = i.eboot; build->disc = i.folder; build->out = root / "game"; build->gpu = root / "userdata/gpu"; build->shaders_only = shaders_only; build->jobs = build_threads; std::error_code ec; fs::create_directories(build->out, ec);
        build_started = GetTickCount64(); { std::lock_guard g(info_lock); info.status = Status::building; }
        build_thread = std::thread([b = build.get()] {
            const bool ok = game_build_run(*b); std::lock_guard g(info_lock);
            if (ok) info.status = Status::ready; else { info.status = b->stage == BuildStage::cancelled ? (b->shaders_only ? Status::needs_shaders : Status::needs_build) : Status::build_failed; info.detail = b->stage == BuildStage::cancelled ? "" : b->message(); }
        });
    }
    void draw() {
        const double t = GetTickCount64() / 1000.0 - t0; Info i; Status bs; { std::lock_guard g(info_lock); i = info; } bs = i.status;
        static Status last = (Status)-1; static UpdateState ulast = UpdateState::idle; const UpdateState us = updater.state; if (bs != last || us != ulast) { const int at = focus; const bool same = bs == last && !updater.busy() && ulast < UpdateState::downloading; rebuild_buttons(bs); if (same && at < (int)buttons.size()) focus = at; last = bs; ulast = us; }
        if (us == UpdateState::done) { updated = true; quit = true; }
        if (i.ps3_game != art_from) { art_from = i.ps3_game; icon = {}; pic = {}; if (!i.ps3_game.empty()) { icon = image(i.ps3_game / "ICON0.PNG"); pic = image(i.ps3_game / "PIC1.PNG"); } }
        RECT cr; GetClientRect(hwnd, &cr); const D2D1_SIZE_F sz = rt->GetSize(); scale = std::min(sz.width / W, sz.height / H); ox = (sz.width - W * scale) / 2; oy = (sz.height - H * scale) / 2;
        rt->BeginDraw(); rt->SetTransform(D2D1::Matrix3x2F::Identity()); rt->Clear(rgb(0x07080B));
        rt->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale) * D2D1::Matrix3x2F::Translation(ox, oy));
        { // the field: the player's background art, very dim, over a dark gradient
            D2D1_GRADIENT_STOP st[2] = { { 0, rgb(0x0A0C11) }, { 1, rgb(0x1A0E0F) } }; Com<ID2D1GradientStopCollection> sc; rt->CreateGradientStopCollection(st, 2, sc.put()); Com<ID2D1LinearGradientBrush> b;
            rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({ 0, 0 }, { 0, H }), sc, b.put()); rt->FillRectangle({ 0, 0, W, H }, b);
            if (pic) rt->DrawBitmap(pic, { 0, 0, W, H }, 0.12f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            ribbons(t);
        }
        // the brand and the clock
        text(L"K2XPC", f_brand, { 64, 28, 400, 76 }, 0xFFFFFF); text(L"RUNS YOUR OWN COPY ON THIS PC", f_sub, { 66, 76, 600, 98 }, 0xD9D0C7);
        if (!own_version.empty()) { uint32_t vc = 0xD9D0C7; std::wstring v = L"version " + own_version; if (us == UpdateState::newest) { v += L"  \x2713 up to date"; vc = 0x8FE6A4; } else if (us == UpdateState::unknown && asked) { v += L"  \x00B7  GitHub could not be reached"; vc = 0xFFD56A; } text(v, f_sub, { 186, 45, 640, 68 }, vc); }
        SYSTEMTIME st; GetLocalTime(&st); wchar_t clk[16]; swprintf(clk, 16, L"%02d:%02d", st.wHour, st.wMinute); text(clk, f_clock, { W - 200, 44, W - 64, 84 }, 0xFFFFFF);
        line({ 64, 112 }, { W - 64, 112 }, 0xFFFFFF, 0.22f);
        // the game: art and name, from the player's files
        const D2D1_RECT_F art{ 64, 134, 64 + 432, 134 + 238 };
        panel({ art.left - 1, art.top - 1, art.right + 1, i.sfo.title_id.empty() ? 454.f : 482.f });
        if (icon) rt->DrawBitmap(icon, art, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR); else { fill(art, 0x000000, 0.35f, 6); text(L"Your game's art appears here", f_small, { art.left + 20, art.top + 106, art.right, art.bottom }, 0xD0C9C2); }
        const std::wstring title = i.sfo.title.empty() ? L"No game found" : wide(i.sfo.title); text(title, f_title, { art.left + 20, 392, art.right - 10, 440 }, 0xFFFFFF);
        if (!i.sfo.title_id.empty()) text(wide(i.sfo.title_id) + L"   \x00B7   version " + wide(i.have_update ? std::string(kGameRequired.app_ver) : !i.update_sfo.app_ver.empty() ? i.update_sfo.app_ver : i.sfo.app_ver.empty() ? i.sfo.version : i.sfo.app_ver), f_sub, { art.left + 21, 442, art.right - 10, 466 }, 0xE3DAD1);
        // what was found and what is still required, on a panel of its own
        static float ends = 536; const D2D1_RECT_F box{ 520, 133, W - 64, 536 }; panel({ box.left, box.top, box.right, std::min(ends, box.bottom) }); // as high as its texts need (found while drawing the frame before)
        float y = box.top + 18; const float lx = box.left + 24, vx = lx + 134, rx = box.right - 22;
        auto row = [&](const wchar_t* label, const std::wstring& v, uint32_t c = 0xF4F0EB, bool one_line = false) { const std::wstring t = one_line ? fit(v, f_value, rx - vx) : v; const float h = std::max(measure(t, f_value, rx - vx).height, 22.f); text(label, f_label, { lx, y + 3, vx - 8, y + 24 }, 0xFFB98A); text(t, f_value, { vx, y, rx, y + h + 2 }, c); y += h + 11; };
        auto where = [&](const fs::path& p) { if (p.empty()) return std::wstring(L"\x2717  not found"); const fs::path r = p.lexically_relative(data_folder); fs::path s = !r.empty() && *r.begin() != L".." ? r : p; if (s == L".") return std::wstring(L"\x2713  right in the DATA FOLDER"); return L"\x2713  " + s.make_preferred().wstring(); };
        const bool have_data = !i.data.empty() || (!i.update.empty() && update_has_data(i.update)), have_update = i.have_update; constexpr uint32_t WHITE = 0xF4F0EB, WARN = 0xFFD56A;
        row(L"DATA FOLDER", fs::path(data_folder).make_preferred().wstring() + (chosen_scan.empty() ? L"" : L"   (chosen)"), WHITE, true);
        const GameVersion* gv = game_version(i.sfo.title_id);
        if (i.status != Status::checking) { row(L"GAME", where(i.ps3_game.empty() ? fs::path() : i.folder), i.ps3_game.empty() ? WARN : WHITE, true); if (i.status != Status::other_disc) { row(L"UPDATE 1.29", where(have_update ? i.update : fs::path()), have_update ? WHITE : WARN, true); row(L"1.28 DATA", have_data ? where(!i.data.empty() ? i.data : i.update) : where({}), have_data ? WHITE : WARN, true); }
            if (i.status != Status::other_disc && (!gv || !have_update || !have_data)) row(L"REQUIRED", L"BCES00081 or BCUS98116 disc, update " + wide(kGameRequired.app_ver) + L" with a decrypted EBOOT, update 1.28's data", WARN); } // once all of it is there, STATUS says so
        if (!i.note.empty()) row(L"NOTE", wide(i.note), WHITE);
        if (gv && !gv->tested) row(L"NOTE", std::wstring(L"The ") + gv->region + L" version is the same game, but less tested than the European one. Please report anything that looks wrong.", WARN); // the European copy is what K2XPC was played through on
        uint32_t sc; const std::wstring sl = status_line(i, sc); row(L"STATUS", sl, sc);
        auto say = [&](const std::wstring& t, uint32_t c = 0xDDD5CD) { const float h = measure(t, f_small, rx - lx).height; text(t, f_small, { lx, y, rx, y + h + 2 }, c); y += h + 7; };
        auto bar = [&](float part) { const D2D1_RECT_F b{ lx, y + 3, rx, y + 15 }; fill(b, 0xFFFFFF, 0.16f, 6); if (part > .01f) fill({ b.left, b.top, b.left + (b.right - b.left) * std::min(part, 1.f), b.bottom }, 0xFF7A35, 1, 6); y += 24; };
        // an update, the build while it runs, or its error when it failed
        if (updater.busy() || (us == UpdateState::failed && i.status != Status::building)) {
            const double g = (double)updater.got, n = (double)std::max<uint64_t>(updater.size, 1), f = std::min(g / n, 1.0); wchar_t b[200];
            if (us == UpdateState::failed) say(L"The update was not installed: " + wide(updater.error()) + L". K2XPC still works as it is.", 0xFFB3A6);
            else { bar((float)(us == UpdateState::downloading ? .8 * f : us == UpdateState::checking_file ? .8 : us == UpdateState::unpacking ? .8 + .15 * f : .95 + .05 * f));
                if (us == UpdateState::downloading) swprintf(b, 200, L"Downloading K2XPC %ls from GitHub   %.0f of %.0f MB", wide(updater.version).c_str(), g / 1e6, n / 1e6); else swprintf(b, 200, L"%ls", us == UpdateState::checking_file ? L"Checking the download" : us == UpdateState::unpacking ? L"Unpacking" : L"Installing");
                say(b, 0xFFFFFF); say(L"Your saves, settings and game files stay as they are. K2XPC restarts by itself and shows what changed."); }
        } else if (i.status == Status::building && build) {
            static const wchar_t* names[] = { L"", L"Checking the EBOOT", L"Translating the PPU code", L"Translating the SPU programs", L"Compiling", L"Linking", L"Collecting the shaders from your copy", L"Preparing the shaders", L"Done", L"Failed", L"Cancelled" };
            const BuildStage s = build->stage; const uint32_t d = build->done, n = build->total; const double el = (GetTickCount64() - build_started) / 1000.0;
            bar(s == BuildStage::compile && n ? 0.10f + 0.70f * d / n : s == BuildStage::link ? 0.81f : s == BuildStage::shaders ? 0.84f : s == BuildStage::pipelines ? 0.90f + (n ? 0.10f * d / n : 0) : s == BuildStage::spu ? 0.06f : s == BuildStage::ppu ? 0.03f : 0.01f);
            wchar_t b[160]; swprintf(b, 160, L"%ls%ls   %.0f s", names[(int)s], s == BuildStage::compile ? (L"  " + std::to_wstring(d) + L" of " + std::to_wstring(n) + L" files").c_str() : s == BuildStage::pipelines && n ? (L"  " + std::to_wstring(d) + L" of " + std::to_wstring(n)).c_str() : L"", el);
            say(b, 0xFFFFFF); say(L"This happens once: the game's code and shaders are made from your copy and compiled on this PC.");
        } else if (i.status == Status::build_failed) {
            text(wide(i.detail), f_small, { lx, y, rx, box.bottom - 12 }, 0xFFB3A6); y = box.bottom;
        } else if (i.status == Status::needs_shaders) {
            say(L"The shader cache was cleared. PREPARE SHADERS makes it again from your copy: about ten seconds, then nothing waits for shaders while you play.");
        } else if (i.status == Status::needs_build) {
            say(L"First launch: about a minute on a fast PC, a few on a slower one. The build downloads nothing, and nothing of the game leaves this PC.");
            if (y < box.bottom - 54) say(L"THREADS: more is faster. Each compiler can use up to 1.5 GB of memory; AUTO uses as many as the free memory allows.");
        }
        ends = y + 8;
        // the actions
        float bx = 64; const float by = 560, bh = 56; float pad = 26, gap = 14, least = 120; // narrower buttons when there are many
        auto wide_as = [&](const Button& b) { return std::max(least, measure(b.label, f_button, 2000).width + 2 * pad); };
        for (int pass = 0; pass < 3; pass++) { float sum = 0; for (auto& b : buttons) if (!b.top) sum += wide_as(b) + gap; if (64 + sum - gap <= W - 64) break; least = pass ? 0 : 90; pad = pass ? 12.f : 18.f; gap = 10; }
        for (size_t k = 0; k < buttons.size(); k++) {
            Button& b = buttons[k]; if (b.top) { const float bw = measure(b.label, f_button, 2000).width + 44; b.r = { W - 164 - bw, 38, W - 164, 38 + 48 }; } else { const float bw = wide_as(b); b.r = { bx, by, bx + bw, by + bh }; bx += bw + gap; }
            const bool on = (int)k == focus, news = b.top && (us == UpdateState::available || us == UpdateState::failed); const float pulse = on ? 0.5f + 0.5f * sinf((float)t * 3.2f) : 0;
            fill(b.r, 0x12151C, 0.94f, 7); fill(b.r, on || news ? 0xFF6A2B : 0xFFFFFF, on ? 0.42f + 0.10f * pulse : news ? 0.30f : 0.07f, 7);
            { Com<ID2D1SolidColorBrush> e; rt->CreateSolidColorBrush(on ? rgb(0xFFA36B, 0.95f) : news ? rgb(0xFF8A45, 0.8f) : rgb(0xFFFFFF, 0.26f), e.put()); rt->DrawRoundedRectangle(D2D1::RoundedRect(b.r, 7, 7), e, on ? 2.f : 1.f); }
            text(b.label, f_button, { b.r.left, (b.r.top + b.r.bottom) / 2 - 12, b.r.right, b.r.bottom }, 0xFFFFFF);
        }
        text(L"\x2190 \x2192  choose     ENTER / \x24B6  select     ESC / \x24B7  quit", f_small, { 64, H - 58, 640, H - 34 }, 0xD9D0C7);
        { const std::wstring own = L"K2XPC needs your own copy of the game. It ships nothing of it."; text(own, f_small, { W - 64 - measure(own, f_small, 2000).width - 2, H - 58, W - 60, H - 34 }, 0xC4BBB2); }
        rt->SetTransform(D2D1::Matrix3x2F::Identity());
        if (rt->EndDraw() == D2DERR_RECREATE_TARGET) { icon = {}; pic = {}; art_from.clear(); if (!make_target()) quit = true; }
    }
    bool make_target() {
        rt = {}; hrt = {};
        if (offscreen) { d2d->CreateWicBitmapRenderTarget(offscreen, D2D1::RenderTargetProperties(), rt.put()); return rt != nullptr; }
        RECT r; GetClientRect(hwnd, &r); const D2D1_SIZE_U px = D2D1::SizeU(std::max<LONG>(1, r.right), std::max<LONG>(1, r.bottom));
        HRESULT h = d2d->CreateHwndRenderTarget(D2D1::RenderTargetProperties(), D2D1::HwndRenderTargetProperties(hwnd, px), hrt.put());
        if (FAILED(h)) { // the graphics driver would not: Direct2D's own software renderer then
            kz_log("launcher: no hardware render target (%08lX), drawing in software", (unsigned long)h);
            h = d2d->CreateHwndRenderTarget(D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE), D2D1::HwndRenderTargetProperties(hwnd, px), hrt.put());
        }
        if (FAILED(h) || !hrt) { kz_log("launcher: cannot draw its window (%08lX)", (unsigned long)h); return false; }
        const UINT dpi = GetDpiForWindow(hwnd); hrt->SetDpi((float)dpi, (float)dpi); hrt->QueryInterface(rt.put()); return rt != nullptr;
    }
    void save_shot(const fs::path& p) { // the offscreen page as PNG
        Com<IWICStream> st; Com<IWICBitmapEncoder> e; Com<IWICBitmapFrameEncode> fr;
        if (FAILED(wic->CreateStream(st.put())) || FAILED(st->InitializeFromFilename(p.c_str(), GENERIC_WRITE)) || FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, e.put()))) return;
        e->Initialize(st, WICBitmapEncoderNoCache); e->CreateNewFrame(fr.put(), nullptr); fr->Initialize(nullptr); fr->WriteSource(offscreen, nullptr); fr->Commit(); e->Commit();
    }
    void activate() { if (focus >= 0 && focus < (int)buttons.size()) { auto f = buttons[focus].act; f(); } }
    void move(int d) { if (!buttons.empty()) focus = (focus + d + (int)buttons.size()) % (int)buttons.size(); }
    D2D1_POINT_2F page(LPARAM lp) { const float dpi = (float)GetDpiForWindow(hwnd) / 96.f; return { (GET_X_LPARAM(lp) / dpi - ox) / scale, (GET_Y_LPARAM(lp) / dpi - oy) / scale }; }
    int hit(D2D1_POINT_2F p) { for (size_t k = 0; k < buttons.size(); k++) { auto& r = buttons[k].r; if (p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom) return (int)k; } return -1; }
    void pad() {
        XINPUT_STATE s; WORD now = 0; float sx = 0;
        for (DWORD u = 0; u < 4; u++) if (XInputGetState(u, &s) == ERROR_SUCCESS) { now |= s.Gamepad.wButtons; if (std::abs(s.Gamepad.sThumbLX) > std::abs(sx)) sx = s.Gamepad.sThumbLX; }
        const WORD down = now & ~pad_last; pad_last = now;
        if (down & (XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_UP)) move(-1); if (down & (XINPUT_GAMEPAD_DPAD_RIGHT | XINPUT_GAMEPAD_DPAD_DOWN)) move(1);
        const float st = sx > 16000 ? 1.f : sx < -16000 ? -1.f : 0.f; if (st != stick_last && st) move((int)st); stick_last = st;
        if (down & XINPUT_GAMEPAD_A) activate(); if (down & XINPUT_GAMEPAD_B) quit = true;
    }
};
Ui* ui;

LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_SIZE: if (ui && ui->hrt) ui->hrt->Resize(D2D1::SizeU(LOWORD(l), HIWORD(l))); return 0;
    case WM_DPICHANGED: { const RECT* r = (const RECT*)l; SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); if (ui && ui->hrt) ui->hrt->SetDpi((float)HIWORD(w), (float)HIWORD(w)); return 0; }
    case WM_MOUSEMOVE: if (ui) { const int k = ui->hit(ui->page(l)); if (k >= 0) ui->focus = k; } return 0;
    case WM_LBUTTONUP: if (ui) { const int k = ui->hit(ui->page(l)); if (k >= 0) { ui->focus = k; ui->activate(); } } return 0;
    case WM_KEYDOWN:
        if (!ui) break;
        if (w == VK_LEFT || w == VK_UP || (w == VK_TAB && GetKeyState(VK_SHIFT) < 0)) ui->move(-1); else if (w == VK_RIGHT || w == VK_DOWN || w == VK_TAB) ui->move(1);
        else if (w == VK_RETURN || w == VK_SPACE) ui->activate(); else if (w == VK_ESCAPE) ui->quit = true;
        return 0;
    case WM_CLOSE: if (ui) ui->quit = true; return 0;
    case WM_ACTIVATE: if (ui && LOWORD(w) != WA_INACTIVE) { Status st; { std::lock_guard g(info_lock); st = info.status; } // back from Explorer: look at the data folder again
        if (st == Status::no_folder || st == Status::no_game || st == Status::other_disc || st == Status::no_update || st == Status::no_update_data || st == Status::no_eboot || st == Status::encrypted || st == Status::other_copy || st == Status::not_elf) check(); } break;
    }
    return DefWindowProcW(h, m, w, l);
}
}

// The new version starts in a process of its own, with the notes beside it
static void restart_updated() {
    const fs::path exe = root / "K2XPC.exe", notes = root / "what changed.txt"; STARTUPINFOW si{ sizeof si }; PROCESS_INFORMATION pi{}; std::wstring cmd = L"\"" + exe.wstring() + L"\"";
    if (!getenv("KZ_LAUNCHER_SHOTS")) ShellExecuteW(nullptr, L"open", notes.c_str(), nullptr, root.c_str(), SW_SHOWNORMAL);
    SetEnvironmentVariableW(L"KZ_UPDATE_AS", nullptr); kz_log("update: starting the new version"); FILE* x; _wfreopen_s(&x, L"NUL", L"w", stderr); _wfreopen_s(&x, L"NUL", L"w", stdout); // lets go of k2xpc.log, which the new one keeps as the log before
    if (CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, root.c_str(), &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); } else MessageBoxW(nullptr, L"The update is installed. Start K2XPC.exe again.", L"K2XPC", MB_OK | MB_ICONINFORMATION);
}
static LaunchChoice run_page(bool checked = false) {
    Ui u; ui = &u; u.t0 = GetTickCount64() / 1000.0;
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, u.d2d.put());
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(u.dw.put()));
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(u.wic.put()));
    u.init_fonts();
    WNDCLASSEXW c{ sizeof c }; c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"k2xpc_launcher";
    c.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));   /* the arrow */
    c.hIcon = LoadIconW(c.hInstance, MAKEINTRESOURCEW(1));        /* K2XPC's (runtime/res/k2xpc.rc) */
    if (!RegisterClassExW(&c)) kz_log("launcher: RegisterClassExW failed (%lu)", GetLastError());
    const UINT dpi = GetDpiForSystem(); RECT work{ 0, 0, 1920, 1080 }; SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0); const int ww = work.right - work.left, wh = work.bottom - work.top;
    // The page grows with its window: on a large screen the window takes 72 % of its height, so that the texts are not tiny on 1440 or 2160 lines without Windows' scaling
    const int ph = std::min({ std::max(MulDiv(720, dpi, 96), wh * 72 / 100), wh * 92 / 100, ww * 92 / 100 * 9 / 16 }), pw = ph * 16 / 9; RECT r{ 0, 0, pw, ph }; AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
    u.hwnd = CreateWindowExW(0, c.lpszClassName, L"K2XPC", WS_OVERLAPPEDWINDOW, work.left + (ww - (r.right - r.left)) / 2, work.top + std::max(0L, (wh - (r.bottom - r.top)) / 2), r.right - r.left, r.bottom - r.top, nullptr, nullptr, c.hInstance, nullptr);
    if (!u.hwnd) kz_log("launcher: CreateWindowExW failed (%lu)", GetLastError());
    // Tests: KZ_LAUNCHER_SHOTS=folder draws off screen (no window shown) and saves the page every 2 s; KZ_LAUNCHER_KEYS="2:right,3:enter" presses keys
    fs::path shots; if (const wchar_t* e = _wgetenv(L"KZ_LAUNCHER_SHOTS")) { shots = e; fs::create_directories(shots); u.wic->CreateBitmap(1280, 720, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, u.offscreen.put()); }
    struct Key { double at; WPARAM vk; }; std::vector<Key> keys;
    if (const char* e = getenv("KZ_LAUNCHER_KEYS")) for (std::string k : [&] { std::vector<std::string> v; std::string x = e; size_t a = 0; for (size_t b; (b = x.find(',', a)) != std::string::npos; a = b + 1) v.push_back(x.substr(a, b - a)); v.push_back(x.substr(a)); return v; }()) {
        const size_t c = k.find(':'); if (c == std::string::npos) continue; const std::string n = k.substr(c + 1);
        keys.push_back({ atof(k.c_str()), (WPARAM)(n == "left" ? VK_LEFT : n == "right" ? VK_RIGHT : n == "enter" ? VK_RETURN : n == "esc" ? VK_ESCAPE : 0) });
    }
    if (!u.make_target()) {
        MessageBoxW(nullptr, L"K2XPC cannot draw its window on this PC (Direct2D). Updating the graphics driver may help; userdata\\k2xpc.log has the details.", L"K2XPC", MB_OK | MB_ICONERROR);
        DestroyWindow(u.hwnd); UnregisterClassW(c.lpszClassName, c.hInstance); ui = nullptr; return {};
    }
    if (shots.empty()) ShowWindow(u.hwnd, SW_SHOWNORMAL);
    double next_shot = 1.0; int shot_n = 0;
    Updater::tidy(root); look_for_update(); ensure_data_folder(); if (!checked) check(); // checked: the skip-launcher start already looked, and found something to show
    while (!u.quit) {
        MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        if (u.quit || !u.rt) break; u.pad(); u.draw(); // EndDraw waits for the display's refresh
        { const double t = GetTickCount64() / 1000.0 - u.t0; for (auto& k : keys) if (k.vk && t >= k.at) { proc(u.hwnd, WM_KEYDOWN, k.vk, 0); k.vk = 0; } }
        if (!shots.empty()) {
            const double t = GetTickCount64() / 1000.0 - u.t0; Sleep(16);
            if (t >= next_shot) { wchar_t n[32]; swprintf(n, 32, L"launcher_%03d.png", shot_n++); u.save_shot(shots / n); next_shot += 2; }
            if (shot_n > 120) u.quit = true;
        }
    }
    if (build) build->cancel = true; if (build_thread.joinable()) build_thread.join(); updater.cancel = true; if (update_thread.joinable()) update_thread.join();
    if (u.updated) { u.choice = {}; restart_updated(); }
    DestroyWindow(u.hwnd); UnregisterClassW(c.lpszClassName, c.hInstance); ui = nullptr;
    return u.choice;                                                // u and its COM objects go here, before CoUninitialize
}

LaunchChoice launcher_run(bool direct) {
    root = game_install_root(); config_file = root / "k2xpc.cfg"; load_folder();
    if (direct) { // the skip-launcher exe: the same checks without a window; when all is ready the game starts at once, else the launcher shows what is missing
        ensure_data_folder(); check();
        for (;;) { { std::lock_guard g(info_lock); if (info.status != Status::checking && info.status != Status::combining) { if (info.status == Status::ready) return { true, info.eboot, root / "userdata", info.folder }; break; } } Sleep(10); }
        kz_log("launcher: skip-launcher start, but not ready: the launcher shows why");
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    LaunchChoice out = run_page(direct);
    CoUninitialize(); return out;
}
