// See launcher_online.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "launcher_online.h"
#include "by_system.h"
#include "account.h"
#include "friends.h"
#include "game_build.h"
#include "invite.h"
#include "join.h"
#include "local_server.h"
#include "kbm.h"
#include "mic_check.h"
#include "net_settings.h"
#include "ranks.h"
#include "public_news.h"
#include "runtime.h"
#include "server_browse.h"
#include "sysutil.h"
#include "tunnel.h"
#include "updater.h"
#include <winsock2.h>
#include <windows.h>
#include <shlobj_core.h>
#ifdef _WIN32
#include <shellapi.h>
#include <shobjidl.h>
#else
#include "clip.h"
#endif
#include <algorithm>
#include <atomic>
#include <cstring>
#include <optional>
#include <ctime>
#include <fstream>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#ifndef _WIN32
#define access host_access // unistd.h, which others bring along, has a function of that name
#endif
namespace fs = std::filesystem;
#ifdef _WIN32
void pad_two_copies(); // input.cpp
#endif

static int launcher_player = 1; // whose settings and saves: 1, or 2 for the second player
static fs::path invite_file; // K2XPC.exe <player>.k2invite, or an account (account.h), also by dropping it there
static bool is_invite(const fs::path& f) { return !_wcsicmp(f.extension().wstring().c_str(), L".k2invite"); }
#ifdef _WIN32
void launcher_args(int& argc, char** argv) {
    for (int i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "--player")) { if (!strcmp(argv[i + 1], "2")) launcher_player = 2; for (int k = i; k + 2 <= argc; k++) argv[k] = argv[k + 2]; argc -= 2; break; }
    if (argc != 2 || launcher_player != 1) return; int n = 0; LPWSTR* w = CommandLineToArgvW(GetCommandLineW(), &n); // Windows' own words: argv loses letters outside the code page
    if (w && n == 2 && (is_invite(w[1]) || account_is(w[1]))) { std::error_code ec; invite_file = fs::absolute(w[1], ec); argc = 1; argv[1] = nullptr; } if (w) LocalFree(w);
}
#else
void launcher_args(int& argc, char** argv) {
    if (argc == 2 && (is_invite(argv[1]) || account_is(argv[1]))) { std::error_code ec; invite_file = fs::absolute(argv[1], ec); } else return; argc = 1; argv[1] = nullptr;
}
#endif
fs::path launcher_user_folder() { const fs::path u = game_install_root() / "userdata"; return launcher_player == 2 ? u / "player2" : u; }

namespace {
constexpr uint32_t WHITE = 0xF4F0EB, WARN = 0xFFD56A, GOOD = 0x8FE6A4, BAD = 0xFF9484, SOFT = 0xDDD5CD;
fs::path root;
std::wstring wide(const std::string& s) { std::wstring w((size_t)MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size()); return w; }
bool there(const fs::path& p) { std::error_code ec; return fs::exists(p, ec); }
bool same_name(const std::string& a, const std::string& b) { return !_stricmp(a.c_str(), b.c_str()); }

// The second player: the built game, the update and the player's files are shared; settings, saves, log and the driver's cache are in userdata/player2, which starts with the first player's settings, in a window.
void second_player_setup() {
    const fs::path from = root / "userdata", to = launcher_user_folder(); std::error_code ec; fs::create_directories(to, ec);
    auto once = [&](const char* name) { std::error_code e; if (!fs::exists(to / name, e)) fs::copy_file(from / name, to / name, e); };
    once("controls.txt"); once("controller.txt");
    if (!fs::exists(to / "port_settings.txt", ec)) {
        std::ifstream in(from / "port_settings.txt"); std::ofstream out(to / "port_settings.txt"); out << "display 0\n"; for (std::string l; std::getline(in, l);) if (l.rfind("display ", 0)) out << l << "\n";
    }
    if (!fs::exists(to / "gpu/driver_cache.bin", ec)) { // the shaders prepared for the first player
        fs::create_directories(to / "gpu", ec); for (fs::directory_iterator i(from / "gpu", ec), end; !ec && i != end; i.increment(ec)) { std::error_code e; if (i->is_regular_file(e)) fs::copy_file(i->path(), to / "gpu" / i->path().filename(), fs::copy_options::overwrite_existing, e); }
    }
}

// ---- what is chosen. Which server the game plays on is in k2xpc.cfg (online_server): one from the list of added servers (userdata/servers.json), the one that K2XPC runs on this PC (local_server.h; only
// where it is installed, and never started unless it was chosen here), or one whose address and certificate were entered by hand (userdata/online.cfg). Each has settings of its own for the game,
// so that changing between them loses nothing.
enum class Where { none, list, here, address }; Where where = Where::none; bool online_on = false, can_host = false;
Player me; std::string me_wrong; ServerList added; std::string added_wrong; NetSettings by_hand; std::string by_hand_wrong; bool has_by_hand = false;
std::map<std::string, std::string> names; // the player's name at a server, when it is not the usual one: by the server's id
std::vector<HostPlayer> players; HostSettings reach; HostAccess access; std::string host_wrong; // the files of the server on this PC (invite.h)
fs::path user_folder(int player) { return player == 2 ? root / "userdata/player2" : root / "userdata"; }
fs::path servers_file() { return root / "userdata/servers.json"; }
fs::path by_hand_file() { return root / "userdata/online.cfg"; }
fs::path game_file() { return where == Where::address && launcher_player == 1 ? by_hand_file() : user_folder(launcher_player) / (where == Where::here ? "online_here.cfg" : where == Where::list ? "online_list.cfg" : "online.cfg"); }
fs::path players_file() { return root / "server/Horizon/static/players.json"; }
fs::path access_file() { return root / "server/access.json"; }
fs::path reach_file() { return root / "server/host.json"; }
bool for_others() { return reach.tunnel != 0; }
bool hosted_before() { return can_host && there(access_file()); }
std::string second_name() { return me.name.substr(0, 14) + "-2"; }
const ServerEntry* chosen() { return server_list_find(added, added.use); }
std::string name_at(const std::string& id) { const auto i = names.find(id); return i == names.end() ? me.name : i->second; }

void host_load() {
    host_wrong = host_players_read(players_file(), players); auto also = [&](const std::string& w) { if (host_wrong.empty()) host_wrong = w; }; also(host_settings_read(reach_file(), reach)); also(host_access_read(access_file(), access));
    if (host_wrong.empty() && !reach.tunnel && reach.listen != "127.0.0.1") { HostSettings h; h.tunnel = kTunnelPort; h.outside = reach.address; also(host_settings_write(reach_file(), h)); reach = h; } // from before there was the encrypted way in
}
// The player's name and key are those of the settings from before there was player.cfg, if there are any: the server on this PC knows them already
void player_first() {
    if (there(root / "userdata/player.cfg")) { me_wrong = player_load(root / "userdata", me, false); return; } me = {}; me_wrong.clear();
    for (const char* f : { "userdata/online_here.cfg", "userdata/online.cfg" }) if (NetSettings s; there(root / f)) { net_settings_read(root / f, s); if (me.key.empty() && player_key_valid(s.player_key)) { me.key = s.player_key; me.name = s.name; } else if (me.name.empty() && s.name != "Player1") me.name = s.name; }
    if (!me.key.empty()) me_wrong = player_save(root / "userdata", me);
}
std::string player_named(const std::string& name) { // first use: the key is made
    const std::string old = me.name; if (me.key.empty()) if (const std::string w = player_load(root / "userdata", me); !w.empty()) return w;
    me.name = name; const std::string w = player_save(root / "userdata", me); if (!w.empty()) { me.name = old; return w; } me_wrong = player_load(root / "userdata", me, false); return me_wrong;
}
std::string save_access(bool open);
void online_load() {
    can_host = local_server_installed(root); player_first(); added_wrong = server_list_read(servers_file(), added); has_by_hand = there(by_hand_file()); by_hand = {}; by_hand_wrong = has_by_hand ? net_settings_read(by_hand_file(), by_hand) : "No server is set.";
    has_by_hand = has_by_hand && !net_server_text(by_hand).empty(); if (by_hand_wrong.empty() && by_hand.ca.empty()) by_hand_wrong = "The server's certificate is not chosen."; if (can_host) host_load();
    if (can_host && where == Where::here && !there(access_file()) && host_wrong.empty() && !me.name.empty()) { host_wrong = save_access(false); if (host_wrong.empty()) host_load(); } // hosted here before a server had a name
    if (where == Where::here && !can_host) where = Where::none; if (where == Where::none && has_by_hand) where = Where::address; // set up before there was a choice
}
// What keeps the chosen server from being played on, in a sentence; empty: nothing
std::string problem() {
    if (where == Where::none) return "No server is chosen yet."; if (where == Where::address) return launcher_player == 2 && (!by_hand.rpcn.host.empty() || !by_hand.player_key.empty()) ? "The second player cannot use the first one's account." : by_hand_wrong;
    if (!me_wrong.empty()) return me_wrong; if (me.name.empty()) return "Choose your name first."; if (where == Where::here) return host_wrong;
    return !added_wrong.empty() ? added_wrong : launcher_player == 2 ? "The second player can only join the server on this PC." : "";
}
// Who plays on this PC is in its server's list as well
std::string enter_here(Player& p) {
    if (!host_wrong.empty()) return host_wrong; const std::string own = player_key_public(p.key); HostPlayer h; h.name = p.name; h.key = own; h.added = time(nullptr);
    for (auto& o : players) { if (o.key != own) { if (same_name(o.name, p.name)) return "Somebody on this server has the name \"" + p.name + "\" already. Choose another one (MORE, MY ACCOUNT), or remove that player (HOST ON THIS PC, PLAYERS)."; continue; }
        if (o.name == p.name && o.enabled && !o.banned) return {}; h.added = o.added; if (const std::string w = host_player_remove(players_file(), o.name); !w.empty()) return w; }
    if (const std::string w = host_player_put(players_file(), h); !w.empty()) return w; return host_players_read(players_file(), players);
}
fs::path all_file() { return root / "userdata/online_list.cfg"; } // for WARZONE over all servers (warzone.cpp): who the player is, and the player's own servers. The server to start with is in game_file, which may be the same
bool all_servers() {
    if (launcher_player != 1 || me.key.empty() || me.name.empty()) return true; NetSettings n; if (NetSettings old; there(all_file())) { net_settings_read(all_file(), old); n.log = old.log; n.region = old.region; } n.name = me.name; n.player_key = me.key; n.servers_file = servers_file(); return net_settings_write(all_file(), n); }
// Before the game starts: the file it reads. Empty: done
std::string online_prepare() {
    if (const std::string w = problem(); !w.empty()) return w; const fs::path f = game_file(); NetSettings n; { NetSettings old; for (const fs::path& o : { by_hand_file(), f }) if (there(o)) { old = {}; net_settings_read(o, old); n.log = old.log; n.region = old.region; } }
    Player p = me; if (launcher_player == 2) { if (const std::string w = player_load(user_folder(2), p); !w.empty()) return w; p.name = second_name(); player_save(user_folder(2), p); }
    if (where == Where::address) { if (launcher_player == 1) return all_servers() ? "" : "The online settings cannot be saved in K2XPC's userdata folder."; n = by_hand; n.name = p.name; }
    else { n.name = p.name; n.player_key = p.key;
        if (where == Where::list) n.servers_file = servers_file(); else { if (const std::string w = enter_here(p); !w.empty()) return w; net_server_set(n, "127.0.0.1"); n.ca_file = local_server_certificate(root); if (const std::string w = net_root_read(n.ca_file, n.ca); !w.empty()) return w; } }
    std::error_code ec; fs::create_directories(f.parent_path(), ec); return net_settings_write(f, n) && (where == Where::list || all_servers()) ? "" : "The online settings cannot be saved in K2XPC's userdata folder.";
}

// ---- things that take a while, away from the window; what comes of them is told in follow(). One at a time; leaving the page forgets it, but not one that changes something at a server: once it is out, only its answer tells what is true now, and there is no CANCEL
struct Work { std::atomic<bool> over{ false }; bool sure = false; std::function<void()> then; }; std::shared_ptr<Work> work; std::wstring work_words;
template <class T> void begin(const std::wstring& words, std::function<T()> f, std::function<void(T)> then, bool sure = false) {
    auto w = std::make_shared<Work>(); w->sure = sure; auto r = std::make_shared<T>(); w->then = [r, then = std::move(then)] { then(std::move(*r)); }; work = w; work_words = words; std::thread([w, r, f = std::move(f)] { *r = f(); w->over = true; }).detach();
}
ServerRoute server_route(const ServerEntry& e) { return e.tunnel.empty() ? ServerRoute() : tunnel_route(e.address, e.tunnel); }
// All servers, those added and the public ones (server_browse.h): asked when K2XPC opens, so that the game knows them already when it starts, and every 15 seconds while the page with them is open
std::vector<ServerSeen> seen; int seen_news = -1;
bool see() { if (browse_news() == seen_news) return false; seen_news = browse_news(); seen = browse_seen(); return true; }
void look_around() { if (launcher_player != 1) return; std::vector<ServerSeen> own; for (auto& e : added.servers) { ServerSeen s; s.e = e; s.own = true; own.push_back(s); } browse_start(own, me.key, root / "userdata", true); see(); }
bool main_there() { return std::any_of(seen.begin(), seen.end(), [](auto& s) { return s.main; }); } // online/server.txt marks one as the main server; without it none is spoken of
const ServerSeen* seen_at(const std::string& id) { for (auto& s : seen) if (s.e.id == id) return &s; return nullptr; }

std::atomic<bool> public_there{ true }; // there is one on the list
PublicNews news() { static PublicNews n; static int of = -1; if (of != seen_news || of < 0) { of = seen_news; n = public_news(root / "userdata"); } return n; } // the file is kept again whenever it was read
bool is_public(const ServerEntry& e) { const auto all = news().keys; return e.tunnel.size() >= 64 && std::find(all.begin(), all.end(), e.tunnel.substr(0, 64)) != all.end(); } // one of the public servers

// ---- the pages
enum class Page { none, home, files, invitation, here, who, invite, made, players, friends, more, account, accounts, saved, address, question, voice, mic }; Page page = Page::none; // none: the game's own
online::Host host; std::wstring message; bool message_good = false; // message: what came of the last button, until the next one
struct Line { std::string id; std::wstring text; int kind = 0; }; std::vector<Line> lines; size_t line_at = 0, line_from = 0, line_shown = 0; float line_top = 0; int line_held = -1; // the list on a page; kind: what it is, for the buttons
constexpr float LINE = 38, LINE_X0 = 544, LINE_X1 = 1194;
struct Question { std::wstring text, yes; std::function<void()> act; Page from; } question;
Invitation invitation; std::optional<Invitation> offer; /* waits until the game is ready (follow) */ bool at_start = false; /* it came by itself: BACK leads to the launcher's own page */ std::string checked_id; /* of a server found by its address, to compare with what its host sees */ std::vector<fs::path> files; fs::path made; std::string made_link; int uses = 1, days = 7;
bool starting = false, offline_now = false; std::string server_wrong; // PLAY waits for the server on this PC; PLAY OFFLINE; why the server did not start
std::function<void()> when_made; bool made_on = false; // something waits for the server's first run, which makes its certificate and the key of the encrypted way in; it ran already
bool runs_elsewhere = false, reach_late = false; // the server on this PC, for another K2XPC; WHO CAN JOIN was changed, but another K2XPC keeps the server running as it was
ULONGLONG second_at = 0; // when SECOND PLAYER was pressed: the page says for a while that it is coming
void tell(const std::string& t, bool good = false) { message = wide(t); message_good = good; }
// WAIT FOR PLAYERS: a player who comes and finds nobody leaves after a minute, and the next one does the same. The launcher stays open instead, says so to the servers, and calls when somebody is there
bool waits = false, called = false; int rings = 0; ULONGLONG ring_at = 0;
int others(const Company& c) { return c.people + std::max(c.waiting - (int)waits, 0); }
#ifdef _WIN32
void ring() { if (!rings || GetTickCount64() < ring_at) return; rings--; ring_at = GetTickCount64() + 8000; HWND w = (HWND)host.window; if (getenv("KZ_LAUNCHER_SHOTS") || (rings < 2 && GetForegroundWindow() == w)) return; FLASHWINFO f{ sizeof f, w, FLASHW_ALL | FLASHW_TIMERNOFG, 0, 0 }; FlashWindowEx(&f); MessageBeep(MB_ICONEXCLAMATION); }
#else
void ring() { if (!rings || GetTickCount64() < ring_at) return; rings--; ring_at = GetTickCount64() + 8000; if (host.call) host.call(); }
#endif
void wait_for_players() {
    waits = !waits; called = false; rings = 0; message.clear(); browse_wait(waits); host.refresh(waits ? L"STOP WAITING" : L"WAIT FOR PLAYERS"); }
void stop_waiting() { waits = called = false; rings = 0; browse_wait(false); } // the game that starts now goes on asking the servers, and nobody waits in the launcher any more
void look_who_came() { if (!waits) return; if (!others(company(seen))) { called = false; return; } if (std::exchange(called, true)) return; rings = 3; ring_at = 0; kz_log("launcher: somebody is there"); tell("Somebody is there. Press PLAY, then choose WARZONE and JOIN GAME.", true); }
std::wstring ago(int64_t t) { const int64_t m = std::max<int64_t>((int64_t)time(nullptr) - t, 0) / 60; return m < 2 ? L"last player a moment ago" : m < 120 ? L"last player " + std::to_wstring(m) + L" minutes ago" : m < 2880 ? L"last player " + std::to_wstring(m / 60) + L" hours ago" : L"last player " + std::to_wstring(m / 1440) + L" days ago"; }
std::wstring clock_of(int64_t t) { const time_t v = (time_t)t; tm x{}; localtime_s(&x, &v); wchar_t s[8]; swprintf(s, 8, L"%02d:%02d", x.tm_hour, x.tm_min); return s; } // in this PC's own time
bool told(const std::string& w) { if (!w.empty()) tell(w); return !w.empty(); }
const Line* line() { return line_at < lines.size() ? &lines[line_at] : nullptr; }

std::wstring when(int64_t t) { const time_t v = (time_t)t; tm x{}; if (localtime_s(&x, &v)) return L"?"; wchar_t b[64]; wcsftime(b, 64, L"%Y-%m-%d %H:%M", &x); return b; }
std::vector<Account> found; std::function<void()> go_on; fs::path saved_to; bool asks_account = false; std::function<void()> asked_for; // the accounts to choose from; what comes when there is one; the file of SAVE MY ACCOUNT; the first name is being typed, and what comes after it
bool unreadable() { return !me_wrong.empty() && there(root / "userdata/player.cfg"); }
void find_accounts() { // those this PC keeps, and the files of others. Not the one in use
    found = accounts_kept(); for (Account& a : accounts_saved()) if (std::none_of(found.begin(), found.end(), [&](const Account& b) { return b.p.key == a.p.key; })) found.push_back(std::move(a)); std::erase_if(found, [](const Account& a) { return a.p.key == me.key; });
}
std::wstring matches(int n) { return n == 1 ? L"1 match" : std::to_wstring(n) + L" matches"; }
void fill_lines() {
    const std::string keep = line() ? line()->id : ""; const int kind = line() ? line()->kind : 0; lines.clear();
    switch (page) {
    case Page::home: {
        if (hosted_before() && launcher_player == 1) { const ServerState s = local_server_state(); lines.push_back({ "here", L"This PC   \x00B7   " + std::wstring(s == ServerState::on || runs_elsewhere ? L"running" : s == ServerState::starting ? L"starting\x2026" : L"starts when you play"), 1 }); }
        if (launcher_player == 1 && !(added.servers.empty() && seen.empty())) lines.insert(lines.begin(), { "all", main_there() ? L"Automatic: the main server first" : L"Automatic: all servers", 4 });
        std::vector<std::pair<ServerSeen, Line>> all; // people first, then the shorter way
        auto put = [&](const ServerEntry& e, bool own) { const ServerSeen none, * s = seen_at(e.id); const ServerSeen& k = s ? *s : none; std::wstring t = wide(k.name.empty() ? e.name : k.name); if (t.size() > 24) t = t.substr(0, 23) + L"\x2026"; /* what follows has to fit into the line */ if (k.hidden) { all.push_back({ k, { e.id, t + L"   \x00B7   hidden", own ? 2 : 5 } }); return; } const Ranks r = ranks_at(root / "userdata", e.tunnel); /* there is room for one word: which points count says more */
            t += r == Ranks::official ? L"   \x00B7   official ranks" : r != Ranks::unknown ? L"   \x00B7   own ranks" : k.main ? L"   \x00B7   main server" : !own ? L"   \x00B7   public" : e.open ? L"   \x00B7   open to everybody" : L"   \x00B7   by invitation";
            if (!k.asked) t += L"   \x00B7   looking\x2026"; else if (!k.wrong.empty()) t += L"   \x00B7   no answer"; else if (k.info.version != kServerVersion) t += k.info.version > kServerVersion ? L"   \x00B7   newer than this K2XPC" : L"   \x00B7   older than this K2XPC"; else { if (k.info.players >= 0) t += L"   \x00B7   " + std::to_wstring(k.info.players) + L" online"; if (k.info.matches > 0) t += L"   \x00B7   " + matches(k.info.matches); if (k.delay >= 0) t += L"   \x00B7   " + std::to_wstring(k.delay) + L" ms"; } all.push_back({ k, { e.id, t, own ? 2 : 5 } }); };
        for (auto& e : added.servers) put(e, true); for (auto& s : seen) if (!s.own && !server_list_find(added, s.e.id)) put(s.e, false);
        std::stable_sort(all.begin(), all.end(), [](auto& a, auto& b) { return browse_before(a.first, b.first); }); for (auto& a : all) lines.push_back(a.second);
        if (has_by_hand) lines.push_back({ "address", wide(net_server_text(by_hand)) + L"   \x00B7   entered by hand", 3 }); break; }
    case Page::files: for (auto& f : files) lines.push_back({ std::to_string(lines.size()), f.filename().wstring() + L"   \x00B7   " + f.parent_path().filename().wstring() }); break;
    case Page::accounts: find_accounts(); for (auto& a : found) lines.push_back({ a.p.mark, wide(a.p.name) + L"   \x00B7   " + (a.file.empty() ? L"used on this PC until " : L"saved ") + when(a.time) + L"   \x00B7   " + wide(a.p.mark) }); break;
    case Page::players: for (auto& p : players) lines.push_back({ p.name, wide(p.name) + (!me.key.empty() && p.key == player_key_public(me.key) ? L"   \x00B7   you" : L"") + (p.banned ? L"   \x00B7   banned" : p.enabled ? L"" : L"   \x00B7   switched off") + L"   \x00B7   " + wide(player_key_mark(p.key)), p.key == (me.key.empty() ? "" : player_key_public(me.key)) ? 1 : p.banned ? 3 : 2 }); break;
    case Page::invite: for (auto& c : access.codes) lines.push_back({ c.id, wide(c.note.empty() ? c.id : c.note) + L"   \x00B7   " + std::to_wstring(c.left) + (c.left == 1 ? L" can still join" : L" can still join") + (c.until ? c.until < time(nullptr) ? L"   \x00B7   over" : L"   \x00B7   until " + when(c.until) : L"") }); break;
    case Page::friends: { const Friends f = friends_read(root / "userdata"); auto put = [&](const std::string& n, const std::string& mark, const wchar_t* what, int k) { lines.push_back({ n, wide(n) + L"   \x00B7   " + what + (mark.empty() ? L"" : L"   \x00B7   " + wide(mark)), k }); };
        for (auto& p : f.friends) put(p.name, p.mark, L"friend", 1); for (auto& p : f.met) put(p.name, p.mark, L"played with you", 2); for (auto& p : f.blocked) put(p.name, p.mark, L"blocked", 3); break; }
    default: break;
    }
    line_at = 0; for (size_t k = 0; k < lines.size(); k++) if (lines[k].id == keep && lines[k].kind == kind) line_at = k;
}
void select(const std::string& id) { for (size_t k = 0; k < lines.size(); k++) if (lines[k].id == id) line_at = k; }
// Voice chat (voice.cpp). A microphone is open only while CHECK YOUR MIC is shown, and only when the player has switched voice on
std::unique_ptr<MicCheck> mic; bool mic_before_play = false, mic_done = false, mic_hold = false, mic_free = true; // mic_before_play: PLAY led here
VoiceSettings voice_now() { return voice_settings_read(launcher_user_folder()); }
void voice_set(const std::function<void(VoiceSettings&)>& f) { if (!voice_settings_change(launcher_user_folder(), f)) tell("The settings of voice chat cannot be saved in K2XPC's userdata folder."); }
std::wstring voice_key(int k, const wchar_t* does) { return k ? wide(kbm_key_name(k)) + does : L"no key: yours is on something else. Choose one in the game: PC SETTINGS, MOUSE AND KEYBOARD"; } // as it is printed on this keyboard
#ifdef _WIN32
void windows_page(const wchar_t* first, const wchar_t* second) { if (getenv("KZ_LAUNCHER_SHOTS")) { kz_log("launcher: would open %ls", first); return; } if ((INT_PTR)ShellExecuteW(nullptr, L"open", first, nullptr, nullptr, SW_SHOWNORMAL) <= 32 && second) ShellExecuteW(nullptr, L"open", second, nullptr, nullptr, SW_SHOWNORMAL); }
#endif
const wchar_t* speak_word() { return host.held ? L"HOLD AND SPEAK" : L"SPEAK"; } // where a held button cannot be told it listens for five seconds
void speak_now(bool helmet) { if (!mic || !mic_free) return; mic_free = false; mic_hold = true; mic->record(helmet); }
bool newcomer(); void look_for_server();
void go(Page p, const wchar_t* choose = L"") { const bool other = p != page; page = p; if (p != Page::mic) mic.reset(); else if (!mic && voice_now().state == VoiceSettings::ON) mic = std::make_unique<MicCheck>(launcher_user_folder(), mic_before_play); /* a page that PLAY led to opens no microphone by itself */ if (p != Page::accounts) go_on = nullptr; if (other) { lines.clear(); line_at = 0; } if (p != Page::none) { online_load(); fill_lines(); } if (p == Page::home && other) select(where == Where::here ? "here" : where == Where::address ? "address" : added.use.empty() ? "all" : added.use); if (p == Page::home) look_around(); if (p == Page::home && other && !offer && newcomer()) look_for_server(); host.refresh(choose); }
void ask_first(const std::wstring& text, const std::wstring& yes, std::function<void()> act) { question = { text, yes, std::move(act), page }; page = Page::question; host.refresh(L"NO"); }
void type(entry::Ask a, bool first_name = false) { asks_account = first_name; if (!a.cancel) a.cancel = [] { host.refresh(L""); }; auto d = std::move(a.done); a.done = [d](const std::string& s) { d(s); if (!entry::on()) host.refresh(L""); }; entry::open(std::move(a)); host.refresh(L""); }
void name_here(const std::string& name) { // at the servers that know the player already the old name goes on
    const std::string was = me.name; if (told(player_named(name))) return; account_keep(me); if (!was.empty() && was != name) { for (auto& e : added.servers) names.emplace(e.id, was); host.save(); }
}
void ask_name(std::function<void()> then, const std::string& why = "") {
    asked_for = then; static const std::string some = "Player-" + std::to_string(1000 + GetTickCount64() % 9000); const bool first = me.name.empty(); // not the name in Windows: the others see it
    type({ .prompt = L"YOUR NAME ONLINE", .hint = first ? BY_SYSTEM(L"Take this one or type your own: 3 to 16 letters, digits, - or _. The other players see it. There is no password: this PC keeps your account.", L"Take this one or type your own: 3 to 16 letters, digits, - or _. The other players see it. There is no password: this device keeps your account.") : L"3 to 16 letters, digits, - or _. The other players see it.", .value = wide(first ? some : me.name), .limit = 16, .why = why, .suggested = first, .problem = net_name_problem, .done = [then](const std::string& s) { message.clear(); name_here(s); if (message.empty() && then) then(); } }, first);
}
void before_accounts() { if (!invitation.entry.id.empty()) go(Page::invitation, L"PLAY"); else go(Page::home); } // where the player was when an account was needed
void choose_account(std::function<void()> then) { if (then) go_on = [then] { before_accounts(); then(); }; else go_on = nullptr; go(Page::accounts); }
void named(std::function<void()> then) { // whoever has an account that can be used here is not made a new player without a word
    if (me_wrong.empty() && !me.name.empty() && !me.key.empty()) then(); else if (unreadable() || (me_wrong.empty() && !accounts_kept().empty())) choose_account(then); else if (!told(me_wrong)) ask_name(then); else host.refresh(L"");
}

void choose(Where w, bool on = true) { if (where == Where::here && w != Where::here) local_server_stop(); where = w; online_on = on; if (!on) stop_waiting(); server_wrong.clear(); host.save(); }
bool stays() { if (!getenv("KZ_LAUNCHER_STAY")) return false; kz_log("launcher: would start the game"); return true; } // tests
void start_game(bool with_online) {
    if (stays()) return;
    starting = false; if (with_online) if (server_wrong = online_prepare(); !server_wrong.empty()) { host.refresh(L""); return; }
    offline_now = !with_online; host.start();
}
bool server_up() { const ServerState s = local_server_state(); return s == ServerState::on || s == ServerState::starting; }
std::wstring server_words(uint32_t& c) { // the server on this PC, for the player
    std::string why; const ServerState st = local_server_state(&why); c = WHITE; if (!server_wrong.empty() || st == ServerState::failed) { c = BAD; return wide(!server_wrong.empty() ? server_wrong : why.empty() ? "The server on this PC did not start." : why); }
    if (when_made) { c = WARN; return L"Preparing the server\x2026"; }
    if (starting || st == ServerState::starting) { c = WARN; return L"Starting the server\x2026"; } if (st == ServerState::on) { c = GOOD; return L"\x2713  The server is running."; } if (runs_elsewhere) { c = GOOD; return L"\x2713  The server is running, for another K2XPC."; } return L"The server is not running. PLAY starts it.";
}
bool second_possible() { if (!BY_SYSTEM(true, false)) return false; return launcher_player == 1 && online_on && problem().empty() && (where == Where::here || (where == Where::address && by_hand.rpcn.host.empty() && by_hand.player_key.empty())) && host.ready(); }
bool second_coming() { return second_at && GetTickCount64() - second_at < 15000; }
#ifdef _WIN32
void second_player() { // the game once more on this PC, with a name, settings and saves of its own
    wchar_t exe[1024] = L""; GetModuleFileNameW(nullptr, exe, 1024); std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --player 2 --play"; STARTUPINFOW si{ sizeof si }; PROCESS_INFORMATION pi{};
    if (CreateProcessW(exe, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, root.c_str(), &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); second_at = GetTickCount64(); } else tell("The game for the second player could not be started.");
}
#else
void second_player() {}
#endif

// ---- invitations, for the one who gets one
std::vector<fs::path> invites_in(const std::vector<fs::path>& folders) { // the newest first
    std::vector<std::pair<fs::file_time_type, fs::path>> v; for (const fs::path& p : folders) { std::error_code ec; for (fs::directory_iterator i(p, ec), end; !ec && i != end; i.increment(ec)) if (std::error_code e; is_invite(i->path()) && i->is_regular_file(e)) v.push_back({ i->last_write_time(e), i->path() }); }
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first > b.first; }); std::vector<fs::path> r; for (auto& [t, f] : v) if (r.size() < 20) r.push_back(f); return r;
}
std::vector<fs::path> handed() { return hosted_before() ? std::vector<fs::path>() : invites_in({ root / "invitations" }); } // those beside K2XPC.exe. A host's own are put there too, and those are for others
void find_files() { // and where a browser or a chat program puts them
    std::vector<fs::path> in; for (const KNOWNFOLDERID& id : { FOLDERID_Downloads, FOLDERID_Desktop }) { wchar_t* p = nullptr; if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) in.push_back(p); CoTaskMemFree(p); }
#ifndef _WIN32
    for (const fs::path& d : removable_drives()) in.push_back(d);
#endif
    files = handed(); const auto f = invites_in(in); files.insert(files.end(), f.begin(), f.end());
}
// Who has no server yet, and never had one, is offered the invitation that lies beside K2XPC.exe. Only when none of them counts any more is it said why
void offer_invite() {
    if (launcher_player != 1 || where != Where::none || there(servers_file())) return; std::string wrong; Invitation i;
    for (const fs::path& f : handed()) { const std::string w = invite_read(f, i); if (w.empty()) { offer = i; return; } if (wrong.empty()) wrong = w; } if (!wrong.empty()) tell(wrong);
}
bool off_screen() { return getenv("KZ_LAUNCHER_SHOTS") != nullptr; } // a test: nothing of it opens on the desktop
#ifdef _WIN32
void show_file(const fs::path& f) { if (!off_screen()) ShellExecuteW(nullptr, L"open", L"explorer.exe", (L"/select,\"" + f.wstring() + L"\"").c_str(), nullptr, SW_SHOWNORMAL); }
fs::path pick_file(const wchar_t* title, const wchar_t* what, const wchar_t* kinds) { // Windows' own dialog
    if (off_screen()) return {}; IFileOpenDialog* d = nullptr; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return {}; const COMDLG_FILTERSPEC k[] = { { what, kinds }, { L"All files", L"*.*" } }; d->SetFileTypes(2, k); d->SetTitle(title);
    fs::path f; IShellItem* r = nullptr; wchar_t* p = nullptr; if (SUCCEEDED(d->Show((HWND)host.window)) && SUCCEEDED(d->GetResult(&r)) && SUCCEEDED(r->GetDisplayName(SIGDN_FILESYSPATH, &p))) f = p; if (p) CoTaskMemFree(p); if (r) r->Release(); d->Release(); return f;
}
#else
void show_file(const fs::path& f) { if (host.show) host.show(f); }
fs::path pick_file(const wchar_t* title, const wchar_t*, const wchar_t* kinds) { return host.pick ? host.pick(title, kinds) : fs::path(); }
#endif
void not_that(const std::string& w) { if (page == Page::none) host.refresh(L""); else go(Page::home); tell(w); } // a file taken by mistake opens no page: ONLINE asks the servers
void open_invite(const fs::path& f) { if (f.empty()) return; checked_id.clear(); if (const std::string w = invite_read(f, invitation); !w.empty()) not_that(w); else { go(Page::invitation); message.clear(); } }
// ---- the same as a link (invite.h), copied from a chat
#ifdef _WIN32
std::string copied() { // KZ_LAUNCHER_CLIP=<file> stands for the clipboard in tests; a launcher that draws off screen leaves the real one alone
    std::string s; if (const wchar_t* f = _wgetenv(L"KZ_LAUNCHER_CLIP")) { std::ifstream i(f, std::ios::binary); s.resize(16384); i.read(s.data(), (std::streamsize)s.size()); s.resize((size_t)i.gcount()); return s; } if (getenv("KZ_LAUNCHER_SHOTS") || !OpenClipboard((HWND)host.window)) return s;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) if (auto* t = (const wchar_t*)GlobalLock(h)) { const size_t most = std::min<size_t>(GlobalSize(h) / sizeof(wchar_t), 16384); for (size_t n = 0; n < most && t[n]; n++) s += t[n] < 128 ? (char)t[n] : '?'; GlobalUnlock(h); } CloseClipboard(); return s;
}
bool copy_text(const std::string& s) {
    if (const wchar_t* f = _wgetenv(L"KZ_LAUNCHER_CLIP")) { std::ofstream o(f, std::ios::binary | std::ios::trunc); o << s; return (bool)o.flush(); } if (getenv("KZ_LAUNCHER_SHOTS")) return false; const std::wstring w = wide(s);
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t)); if (!g) return false; memcpy(GlobalLock(g), w.c_str(), (w.size() + 1) * sizeof(wchar_t)); GlobalUnlock(g);
    if (!OpenClipboard((HWND)host.window)) { GlobalFree(g); return false; } EmptyClipboard(); const bool ok = SetClipboardData(CF_UNICODETEXT, g); CloseClipboard(); if (!ok) GlobalFree(g); return ok;
}
#else
std::string copied() { // KZ_LAUNCHER_CLIP=<file> stands for the clipboard in tests
    std::string s; if (const char* f = getenv("KZ_LAUNCHER_CLIP")) { std::ifstream i(f, std::ios::binary); s.resize(16384); i.read(s.data(), (std::streamsize)s.size()); s.resize((size_t)i.gcount()); return s; } s = clip_read(); if (s.size() > 16384) s.resize(16384); return s;
}
bool copy_text(const std::string& s) { if (const char* f = getenv("KZ_LAUNCHER_CLIP")) { std::ofstream o(f, std::ios::binary | std::ios::trunc); o << s; return (bool)o.flush(); } return clip_write(s); }
#endif
std::wstring shown_folder(const fs::path& f) {
#ifndef _WIN32 // the home folder as ~
    if (const char* h = getenv("HOME"); h && *h) if (const fs::path r = f.lexically_relative(h); !r.empty() && *r.begin() != "..") return r == "." ? L"~" : L"~/" + r.wstring();
#endif
    return f.wstring(); }
struct Found { std::string wrong; Invitation i; };
Found ask_link(const InviteLink& l) { // who is there? Only the one with the link's key gets an answer through
    Found g; ServerInfo i; g.wrong = server_look(l.address, g.i.entry, i, tunnel_route(l.address, l.tunnel)); if (g.wrong.empty() && g.i.entry.tunnel != l.tunnel) g.wrong = "What answers at this address is not the server it says it is.";
    if (g.wrong.empty() && l.code.empty() && !g.i.entry.open) g.wrong = "This server lets in only invited players. Ask its host for an invitation."; g.i.code = l.code; return g;
}
InviteLink link_seen; // the last one that was opened, offered or made here: it does not come up by itself again
void open_link(const InviteLink& l) {
    link_seen = l; go(Page::home); begin<Found>(L"Looking for the server\x2026", [l] { return ask_link(l); }, [](Found g) { if (told(g.wrong)) { host.refresh(L""); return; } checked_id.clear(); invitation = g.i; go(Page::invitation); }); host.refresh(L"");
}
// Who has no server yet need not look for one: a link that lies copied is offered, or else the first public server that answers (server_browse.h)
Found ask_public() { // all at once, so that one that is off holds up nobody: the first in the list of those that answer soon, or whoever answers later
    std::vector<std::future<Found>> all; for (const InviteLink& l : public_links(root / "userdata")) all.push_back(std::async(std::launch::async, ask_link, l)); if (all.empty()) { public_there = false; return {}; } /* the page says calmly what to do, whether the list is empty or could not be read */ public_there = true; std::vector<Found> got(all.size()); const ULONGLONG from = GetTickCount64();
    for (size_t left = all.size(); left; Sleep(20)) { const Found* best = nullptr; for (size_t i = 0; i < all.size(); i++) { if (all[i].valid() && all[i].wait_for(std::chrono::seconds(0)) == std::future_status::ready) { got[i] = all[i].get(); left--; } if (!best && !all[i].valid() && got[i].wrong.empty()) best = &got[i]; }
        if (best && (!left || GetTickCount64() - from > 1500)) { const Found f = *best; std::thread([rest = std::move(all)] {}).detach(); return f; } }
    return { "No public server answers now. Try again later. The campaign and Skirmish work without it." }; }
struct Look { std::atomic<bool> over{ false }; Found f; }; std::shared_ptr<Look> look; // away from the window, and told in follow()
bool newcomer() { return launcher_player == 1 && where == Where::none && !there(servers_file()); }
void look_for_server() {
    if (InviteLink l; invite_link_find(copied(), l) && !(l == link_seen)) { // whatever lies copied may come from anywhere: its server hears of this PC only when the player says so
        link_seen = l; ask_first(L"You have copied an invitation to " + wide(l.address) + L". Look at that server? It then sees your internet address.", L"LOOK", [l] { open_link(l); }); return; }
    if (look) return; look = std::make_shared<Look>(); std::thread([k = look] { k->f = ask_public(); k->over = true; }).detach();
}
void joined(Where w) { // on to the game, when it is ready to start
    invitation = {}; online_load(); choose(w); go(Page::none, L"PLAY"); if (host.ready()) online::play(); else tell("You are in. When the game is ready, press PLAY and choose WARZONE in the game.", true);
}
bool keep_other(const NetSettings& s) { // an account that only online.cfg has is about to make room there: it goes where the player can choose it again (USE ANOTHER ACCOUNT)
    if (s.player_key.empty() || s.player_key == me.key) return true; Player p; p.key = s.player_key; p.name = s.name; p.mark = player_key_mark(p.key); account_keep(p); for (auto& a : accounts_kept()) if (a.p.key == p.key) return true;
    tell("This PC has another account, " + s.name + ", in userdata\\online.cfg and cannot keep it elsewhere. Nothing was changed."); return false; }
void accept_invite() {
    if (invitation.version == 1) { NetSettings n; if (there(by_hand_file())) net_settings_read(by_hand_file(), n); if (n.player_key != invitation.key && !keep_other(n)) { host.refresh(L""); return; } const std::string w = invite_accept(invitation, by_hand_file(), n); if (w.empty()) joined(Where::address); else { go(Page::home); tell(w); } return; }
    named([] {
        struct Got { std::string wrong; JoinAnswer a; }; const Invitation i = invitation; const std::string name = me.name, key = me.key;
        tell(""); begin<Got>(L"Asking the server\x2026", [i, name, key] { Got g; g.wrong = server_join(i.entry, i.code, name, key, &g.a, server_route(i.entry)); return g; }, [i](Got g) {
            if (g.a.why == Join::name_taken || g.a.why == Join::bad_name) { tell(g.wrong); ask_name([] { accept_invite(); }, g.wrong); return; } if (!g.wrong.empty() && g.a.why != Join::has_name) { tell(g.wrong); host.refresh(L""); return; }
            if (g.a.why == Join::has_name && added.servers.empty() && player_named(g.a.name).empty()) account_keep(me); // an account from an older file: this is its name now
            if (g.a.why == Join::has_name && !g.a.name.empty() && g.a.name != me.name) names[i.entry.id] = g.a.name; else names.erase(i.entry.id); ServerList l; std::string w = server_list_read(servers_file(), l); if (w.empty()) w = server_list_put(l, i.entry); l.use = i.entry.id; browse_hide(i.entry, false); // who joins it wants to see it
             if (w.empty()) w = server_list_write(servers_file(), l);
            if (w.empty()) joined(Where::list); else { invitation = {}; go(Page::home); tell(w); } }, true); });
}

void find_server(const std::string& address) { // its one open port first; on the home network it may also answer without the tunnel
    struct Got { std::string wrong; ServerEntry e; }; begin<Got>(L"Looking for the server\x2026", [address] {
        Got g; ServerInfo i; std::string text; g.wrong = tunnel_look(address, kTunnelPort, text); if (g.wrong.empty()) { g.wrong = server_look(address, g.e, i, tunnel_route(address, text)); if (g.wrong.empty() && g.e.tunnel != text) g.wrong = "What answers at this address is not the server it says it is."; return g; }
        uint32_t ip; if (net_ip(address, ip) && net_local(ip)) g.wrong = server_look(address, g.e, i); return g; }, [](Got g) {
        if (told(g.wrong)) { host.refresh(L""); return; } invitation = {}; invitation.entry = g.e; checked_id = g.e.id; page = Page::invitation; host.refresh(L""); });
}

// ---- the player's account (docs/ONLINE.md, "Keeping your account")
void have_account() { if (const auto f = std::exchange(go_on, nullptr)) f(); else go(Page::account); }
void forget_key() { std::error_code ec; for (const char* f : { "player.cfg", "online_here.cfg", "online_list.cfg" }) fs::remove(root / "userdata" / f, ec); } // it is in each of them
void take_account(const Player& p) {
    const fs::path u = root / "userdata"; if (me_wrong.empty()) account_keep(me); const auto kept = accounts_kept(); if (there(u / "player.cfg") && std::none_of(kept.begin(), kept.end(), [](const Account& a) { return a.p.key == me.key; })) if (told(player_aside(u))) return;
    if (told(player_save(u, p))) return; names.clear(); host.save(); online_load(); account_keep(me); look_around(); tell("You are " + me.name + " now.", true); have_account();
}
void use_account(const Player& p, bool file) { // file: it may be from somebody else, who then has the account too
    const std::wstring to = wide(p.name), who = L"? Use only a file that you saved yourself: whoever gave it to you plays with this account too."; if (me.name.empty() && !file) { take_account(p); return; }
    ask_first(me.name.empty() ? L"Go on as " + to + who : L"You are " + wide(me.name) + L" now. Go on as " + to + (file ? who : L"? The other account stays on this PC, and you can choose it here again."), L"USE THIS ACCOUNT", [p] { take_account(p); });
}
void leave_account(const Player& p) { // after a visit: the only other way out would be to delete it at the servers
    ask_first(L"Take the account " + wide(p.name) + L" off this PC? Nothing changes at servers. Without a saved file nobody can bring it back.", L"TAKE IT OFF", [p] { account_forget(p); go(Page::accounts); });
}
void open_account(const fs::path& f) {
    if (f.empty()) return; Player p; const std::string w = account_read(f, p); if (!w.empty()) { go(Page::accounts); tell(w); return; } if (page == Page::question) page = Page::accounts;
    if (p.key != me.key) { use_account(p, true); return; } go_on = nullptr; go(Page::account); tell("This is the account you have already.", true);
}
void new_player() {
    auto name = [] { ask_name([] { have_account(); }); }; if (!unreadable()) { name(); return; } ask_first(L"Start as a new player? The file of the other account stays here, as player.old.cfg. Its name, points and clan at servers do not come to the new player.", L"NEW PLAYER", [name] { if (told(player_aside(root / "userdata"))) return; forget_key(); online_load(); me = {}; name(); });
}
#ifdef _WIN32
fs::path pick_place(const fs::path& name) { // Windows' own dialog
    if (off_screen()) return {}; IFileSaveDialog* d = nullptr; if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return {}; const COMDLG_FILTERSPEC k[] = { { L"K2XPC", L"*.k2account" } }; d->SetFileTypes(1, k); d->SetDefaultExtension(L"k2account"); d->SetFileName(name.c_str()); d->SetTitle(L"SAVE MY ACCOUNT");
    fs::path f; IShellItem* r = nullptr; wchar_t* p = nullptr; if (SUCCEEDED(d->Show((HWND)host.window)) && SUCCEEDED(d->GetResult(&r)) && SUCCEEDED(r->GetDisplayName(SIGDN_FILESYSPATH, &p))) f = p; if (p) CoTaskMemFree(p); if (r) r->Release(); d->Release(); return f;
}
#else
fs::path pick_place(const fs::path& name) { const fs::path f = host.place ? host.place(L"SAVE MY ACCOUNT", name) : fs::path(); return f.empty() ? f : account_free(f, me); } // only the folder is chosen, so nobody is asked about a file that is there
#endif
void save_account(fs::path f) {
    if (told(me_wrong) || f.empty()) return; std::error_code ec; const fs::path in = fs::weakly_canonical(f, ec), own = fs::weakly_canonical(root, ec); if (std::mismatch(own.begin(), own.end(), in.begin(), in.end()).first == own.end()) { tell("Choose a place outside K2XPC's folder. That folder is passed on to others, and your account would go with it."); return; }
    if (told(account_write(f, me))) return; me.saved = time(nullptr); if (told(player_save(root / "userdata", me))) return; account_keep(me); saved_to = f; go(Page::saved); tell(BY_SYSTEM(false, account_open_to_others(f)) ? "Your account is saved. This drive cannot keep it from others: whoever gets hold of the drive can play as you." : "Your account is saved.", true);
}
// The player's entry at every server is asked for at once. own: the server is on the player's list. The others are the public ones that answer now, where WARZONE may have led: a new name counts there only if they know the player
struct Told { ServerEntry e; bool own = false; std::string wrong; JoinAnswer a; bool done() const { return a.why == Join::ok || a.why == Join::unknown; } };
std::vector<Told> known_servers(std::vector<std::wstring>* left = nullptr) { // left: the public ones that are not asked, because they are hidden or do not answer now
    see(); std::vector<Told> all; for (auto& e : added.servers) { Told t; t.e = e; t.own = true; all.push_back(t); }
    for (auto& s : seen) if (!s.own && !server_list_find(added, s.e.id)) { if (s.asked && s.wrong.empty() && !s.hidden) { Told t; t.e = s.e; all.push_back(t); } else if (left) left->push_back(wide(s.name.empty() ? s.e.name : s.name) + (s.hidden ? L" (hidden)" : L" (no answer)")); } return all;
}
void ask_servers(std::vector<Told> all, bool remove, const std::string& name, const std::string& key, std::function<void(std::vector<Told>)> then) {
    begin<std::vector<Told>>(L"Asking your servers\x2026", [all = std::move(all), remove, name, key]() mutable { std::vector<std::future<void>> f; for (Told& t : all) f.push_back(std::async(std::launch::async, [&t, remove, name, key] { t.wrong = server_account(t.e, remove, remove && !t.own ? "Player-0000" : name, key, &t.a, server_route(t.e)); })); for (auto& x : f) x.wait(); if (!remove) std::erase_if(all, [](const Told& t) { return !t.own && t.a.why != Join::ok && t.a.why != Join::name_taken && t.a.why != Join::wait; }); return all; }, std::move(then), true); host.refresh(L"");
}
bool all_known() { online_load(); if (!told(me_wrong) && !told(added_wrong)) return true; host.refresh(L""); return false; } // read just now: without the list nobody knows where the account is, and what is not asked there stays as it was
bool still(const Player& who) { if (me.key == who.key) return true; tell("This PC plays with another account by now" + (me.name.empty() ? std::string() : ", " + me.name) + ". Nothing was changed."); host.refresh(L""); return false; } // a second K2XPC may have changed it while this one waited for an answer
void change_name(const std::string& why = "") {
    type({ .prompt = L"YOUR NAME ONLINE", .hint = L"3 to 16 letters, digits, - or _. The other players see it. Your points and your clan stay with you. You can change it once in 30 days.", .value = wide(me.name), .limit = 16, .why = why, .problem = net_name_problem, .done = [who = me](const std::string& s) {
        if (s == who.name || !all_known() || !still(who)) return; ask_servers(known_servers(), false, s, who.key, [s, who](std::vector<Told> all) {
            const Told* no = nullptr; bool yes = false; for (auto& t : all) if (t.a.why == Join::ok) yes = true; else if (!t.done() && !no) no = &t; if (no && !yes) { if (no->a.why == Join::name_taken || no->a.why == Join::bad_name) change_name(no->wrong); else tell(no->wrong); return; } // nothing has changed anywhere
            Player now = who; now.name = s; const std::string w = player_rename(root / "userdata", who.key, s); if (!w.empty()) { account_keep(now); online_load(); tell(who.name + " is " + s + " now. " + w); go(Page::account); return; }
            me_wrong = player_load(root / "userdata", me, false); account_keep(me); for (auto& t : all) if (t.done()) names.erase(t.e.id); else names[t.e.id] = t.a.name.empty() ? who.name : t.a.name; host.save(); go(Page::account);
            if (no) tell("You are " + s + " now. At " + no->e.name + " you are still " + name_at(no->e.id) + ": " + no->wrong); else tell("You are " + s + " now.", true); }); } });
}
// Which servers are asked, and for which account, is settled before the question, and the question says it. This PC forgets the account only when every one of them has said that it is not there any more
void delete_account() {
    if (!all_known()) return; std::vector<std::wstring> left; const std::vector<Told> at = known_servers(&left); auto list = [](auto& all, auto name) { std::wstring r; for (auto& x : all) r += (r.empty() ? L"" : L", ") + name(x); return r; };
    if (!added.skipped.empty()) left.push_back(L"a server in your list that cannot be used"); const std::wstring asked = list(at, [](const Told& t) { return wide(t.e.name); }), other = list(left, [](const std::wstring& n) { return n; });
    ask_first(L"Delete your account" + (me.name.empty() ? std::wstring() : L" " + wide(me.name)) + L"? " + (asked.empty() ? L"This PC forgets it." : L"Your name, points, matches and clan are deleted at " + asked + L", and this PC forgets the account.") + (other.empty() ? L"" : L" Not asked: " + other + L". If you played there, it stays there.") + L" Nobody can bring it back.", L"DELETE", [at, who = me] {
        if (!all_known() || !still(who)) return; const auto own = known_servers(); auto listed = [](const std::vector<Told>& in, const Told& t) { return std::any_of(in.begin(), in.end(), [&](const Told& o) { return o.own && o.e.id == t.e.id && o.e.address == t.e.address && o.e.tunnel == t.e.tunnel; }); };
        if (std::any_of(at.begin(), at.end(), [&](const Told& t) { return t.own && !listed(own, t); }) || std::any_of(own.begin(), own.end(), [&](const Told& t) { return t.own && !listed(at, t); })) { tell("Your list of servers has changed meanwhile. Nothing was deleted. Press DELETE MY ACCOUNT again."); host.refresh(L""); return; }
        ask_servers(at, true, who.name, who.key, [who](std::vector<Told> all) {
            for (auto& t : all) if (!t.done()) { tell("Your account is still at " + t.e.name + ": " + t.wrong + (t.own ? " This PC keeps it until it is deleted there too, or until you remove that server from your list." : " This PC keeps it until it is deleted there too, or until you hide that server.")); return; }
            online_load(); const std::string w = player_forget(root / "userdata", who.key); if (!w.empty()) { if (me.key != who.key) account_forget(who); go(Page::account); tell("The account " + who.name + " is deleted at your servers. " + w); return; }
            bool gone = !by_hand.unread; if (by_hand.player_key == who.key) { by_hand.player_key.clear(); gone = net_settings_write(by_hand_file(), by_hand); } // an invitation from before there were lists has an account of its own there: that one stays
            account_forget(who); names.clear(); host.save(); go(Page::account); const std::string other = me.name.empty() || me.key == who.key ? "" : " This PC also has the account " + me.name + ", from an older invitation. You play with that one now.";
            if (gone) tell("Your account is deleted. If you saved it as a file, delete that too." + other, true); else tell("Your account is deleted at your servers, but its files in K2XPC's userdata folder could not be removed. Is another program using them?"); }); });
}

// ---- the server on this PC, for its host
std::string own_address() { // this PC's on its network: the one Windows would send from. Nothing is sent
    WSADATA w; std::string r; if (WSAStartup(MAKEWORD(2, 2), &w)) return r; const SOCKET s = socket(AF_INET, SOCK_DGRAM, 0); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(9); a.sin_addr.s_addr = htonl(0xC0000201); int n = sizeof a; // 192.0.2.1, nobody's
    if (s != INVALID_SOCKET && !connect(s, (sockaddr*)&a, sizeof a) && !getsockname(s, (sockaddr*)&a, &n)) r = net_ip_text(ntohl(a.sin_addr.s_addr)); if (s != INVALID_SOCKET) closesocket(s); WSACleanup(); return r;
}
std::string server_title() { return access.name.empty() ? me.name + "'s server" : access.name; }
std::string save_access(bool open) { return host_access_set(access_file(), open, server_title(), me.name, access.rules); }
void restart_server() { if (server_up()) { local_server_stop(); local_server_start(root); } } // it reads host.json when it starts
void set_reach(int who, const std::string& address) { // 0: only this PC, 1: invited, 2: anybody
    HostSettings h; if (who) { h.tunnel = kTunnelPort; h.outside = address; } const bool other = h.tunnel != reach.tunnel; std::error_code ec; const auto was = fs::last_write_time(reach_file(), ec); std::string w = host_settings_write(reach_file(), h);
    if (!other && !ec) fs::last_write_time(reach_file(), was, ec); // the outside address is only for invitations: a running server has nothing to read again
    if (w.empty()) w = save_access(who == 2); if (other && w.empty()) restart_server(); go(Page::here, who ? L"INVITE" : L"WHO CAN JOIN"); if (!told(w) && who) tell(who == 2 ? "Anybody can join now. INVITE makes a link that you can give to everybody." : "Players you invite can join now. Press INVITE.", true);
}
void change_reach(int who) {
    if (!who) { set_reach(0, ""); return; } const std::string mine = reach.outside.empty() ? own_address() : reach.outside; const std::wstring here = wide(own_address());
    auto ask = [who, mine, here] { type({ .prompt = L"THE ADDRESS OTHERS USE TO REACH THIS PC", .hint = L"In your home: " + (here.empty() ? L"the address of this PC" : here) + L". Over the internet: the public address of your connection, or a name for it.", .value = wide(mine), .limit = 253, .problem = [](const std::string& s) { uint32_t ip; return net_ip(s, ip) && ip >> 24 == 127 && !getenv("KZ_TUNNEL_HERE") ? std::string("That address is only for this PC itself.") : net_server_problem(s); }, .done = [who](const std::string& s) { set_reach(who, s); } }); };
    if (who == 2) ask_first(L"Anybody who gets the link can come in, also people you do not know. They learn the address of this PC. You can remove and ban players (PLAYERS), and nobody else does that for you. Let anybody in?", L"YES, ANYBODY", [ask] { page = Page::here; ask(); }); else ask();
}
ULONGLONG made_late = 0; // the tunnel opens, and writes its key, a moment after the server answers
bool server_made() { return there(local_server_certificate(root)) && (!reach.tunnel || !tunnel_own(root / "server").empty()); }
void with_server_made(std::function<void()> then) { // the certificate and the tunnel's key exist from the server's first run on
    if (server_made()) { then(); return; } made_late = 0; made_on = server_up(); server_wrong.clear(); when_made = std::move(then); local_server_start(root); host.refresh(L"");
}
void copy_link() { invite_link_find(made_link, link_seen); if (copy_text(made_link)) tell(access.open ? "The link is copied. Paste it (Ctrl+V) where you like." : "The link is copied. Paste it (Ctrl+V) into a private message to your friend.", true); else tell("Windows did not take the copy. Use SHOW FILE."); }
void make_invitation() {
    if (told(host_wrong)) return; with_server_made([] {
        Invitation i; ServerEntry& e = i.entry; if (told(net_root_read(local_server_certificate(root), e.root))) return; e.id = server_id(e.root); e.name = server_title(); e.address = reach.outside; e.open = access.open; e.who = me.name; e.rules = access.rules; e.tunnel = tunnel_own(root / "server"); if (told(server_entry_check(e))) return;
        const int64_t until = (int64_t)time(nullptr) + days * 86400ll; std::string id; const std::string note = uses == 1 ? "1 player" : std::to_string(uses) + " players"; if (!access.open) { if (told(host_code_make(access_file(), uses, until, note, i.code, &id))) return; i.until = until; }
        std::wstring t = wide(e.name); for (wchar_t& c : t) if (c < 32 || wcschr(L"<>:\"/\\|?*.", c)) c = L'-'; std::error_code ec; const fs::path to = root / "invitations"; fs::create_directories(to, ec); t += access.open ? L"" : L" - " + wide(note); fs::path f = to / (t + L".k2invite"); for (int n = 2; there(f); n++) f = to / (t + L" (" + std::to_wstring(n) + L").k2invite");
        if (const std::string w = invite_write(f, i); !w.empty()) { if (!id.empty()) host_code_remove(access_file(), id); tell(w); return; } made = f; made_link = invite_link(e, i.code); go(Page::made); copy_link(); });
}
// INVITE A FRIEND: the whole message for a chat, in one press. On the public servers nobody needs an invitation: WARZONE shows everybody the same list of matches
void invite_friend() {
    message.clear(); if (where == Where::here) { go(for_others() ? Page::invite : Page::here); if (!for_others()) tell("Only this PC can join your server now. Press WHO CAN JOIN first."); return; }
    const ServerEntry* e = chosen(); std::string link; if (e && !is_public(*e)) { if (!e->open) { tell("\"" + e->name + "\" lets in only invited players. Ask its host for a link for your friend."); host.refresh(L"INVITE A FRIEND"); return; } link = invite_link(*e, ""); }
    const std::string name = e ? name_at(e->id) : me.name; std::string s = "Want to play Killzone 2 online on PC? Get K2XPC: https://github.com/dodoflump/K2XPC (you need your own copy of the game). In the game choose WARZONE, then JOIN GAME. I play there as " + name + "."; if (!link.empty()) s += " Copy this whole message, then open K2XPC and press ONLINE: " + link;
    if (!link.empty()) invite_link_find(link, link_seen); if (copy_text(s)) tell("The message for your friend is copied. Paste it (Ctrl+V) into your chat.", true); else tell(BY_SYSTEM("Windows did not take the copy. Try again.", "The message could not be copied. Try again.")); host.refresh(L"INVITE A FRIEND");
}
#ifdef _WIN32
bool copy_file(const fs::path& f) { // as Explorer does with Ctrl+C: it can be pasted into a chat or a mail
    const std::wstring s = f.wstring() + std::wstring(2, 0); HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(DROPFILES) + s.size() * sizeof(wchar_t)); if (!g) return false; auto* d = (DROPFILES*)GlobalLock(g); d->pFiles = sizeof(DROPFILES); d->fWide = TRUE; memcpy(d + 1, s.data(), s.size() * sizeof(wchar_t)); GlobalUnlock(g);
    if (!OpenClipboard((HWND)host.window)) { GlobalFree(g); return false; } EmptyClipboard(); const bool ok = SetClipboardData(CF_HDROP, g); CloseClipboard(); if (!ok) GlobalFree(g); return ok;
}
#else
bool copy_file(const fs::path&) { return false; }
#endif

// ---- a server set up by hand: its address, its certificate and, if it wants one, the account at its RPCN server
void save_by_hand() { if (by_hand.rpcn.host.empty() && !me.name.empty()) by_hand.name = me.name; if (!net_settings_write(by_hand_file(), by_hand)) tell("The online settings cannot be saved in K2XPC's userdata folder."); go(Page::address); }
void pick_certificate() { // checked and copied, so that the settings do not depend on where it was
    const fs::path p = pick_file(L"Choose the server's root certificate", L"Certificates", L"*.pem;*.der;*.crt;*.cer"); if (p.empty()) return; std::string der; if (told(net_root_read(p, der))) return; const fs::path to = root / "userdata/online_root.der";
    std::ofstream f(to, std::ios::binary | std::ios::trunc); f << der; if (!f.flush()) { tell("The certificate cannot be saved in K2XPC's userdata folder."); return; } f.close(); by_hand.ca_file = to; by_hand.ca = der; save_by_hand();
}
RpcnAccount account; // being entered
void try_sign_in() { // the account is tried at once; with a server that was not used before only its certificate is asked for first, and nothing of the account is sent
    struct Got { std::string wrong; RpcnAccount a; }; const RpcnAccount a = account; const bool first = a.pin.empty();
    begin<Got>(L"Signing in\x2026", [a, first] { Got g; g.a = a; if (first) g.wrong = rpcn_look(a.host, g.a.seen); else { std::string ticket; g.wrong = rpcn_ticket(g.a, "EP9000-BCES00081_00", "", ticket); } return g; }, [first](Got g) {
        account = g.a; auto trust = [] { account.pin = account.seen; go(Page::address); try_sign_in(); };
        if (first && g.wrong.empty()) { ask_first(L"This is the first sign-in at \"" + wide(g.a.host) + L"\". Its certificate has this fingerprint:\n" + wide(rpcn_pin_text(g.a.seen)) + L"\nCompare it with what the people who run the server say. If it is another one, somebody may be posing as the server to get your account. Sign in there?", L"SIGN IN", trust); return; }
        if (!g.wrong.empty() && !g.a.pin.empty() && !g.a.seen.empty() && g.a.seen != g.a.pin) { ask_first(L"\"" + wide(g.a.host) + L"\" shows another certificate than before. Somebody may be posing as it to get your account.\nBefore: " + wide(rpcn_pin_text(g.a.pin)) + L"\nNow: " + wide(rpcn_pin_text(g.a.seen)) + L"\nContinue only if its owner has announced a new certificate.", L"USE THE NEW ONE", trust); return; }
        if (!told(g.wrong)) if (online_load(); keep_other(by_hand)) { by_hand.rpcn = g.a; by_hand.name = g.a.user; by_hand.player_key.clear(); save_by_hand(); tell("Signed in.", true); } host.refresh(L""); });
}
void sign_in() {
    account = by_hand.rpcn; type({ .prompt = L"SIGN-IN SERVER (RPCN)", .hint = L"Its name. Empty: no sign-in, for a server of your own.", .value = wide(account.host), .limit = 128, .done = [](const std::string& s) {
        if (s.empty()) { if (!by_hand.rpcn.host.empty()) { by_hand.rpcn = {}; save_by_hand(); } return; } if (s != account.host) account.pin.clear(); account.host = s; // the same server must show the same certificate
        type({ .prompt = L"NAME OF YOUR ACCOUNT THERE", .value = wide(account.user), .limit = 16, .problem = net_name_problem, .done = [](const std::string& u) { account.user = u;
            type({ .prompt = L"PASSWORD OF YOUR ACCOUNT THERE", .limit = 128, .secret = true, .spaces = true, .symbols = true, .problem = [](const std::string& p) { return p.empty() ? std::string("The password is missing.") : ""; }, .done = [](const std::string& p) { account.secret = rpcn_secret(p);
                type({ .prompt = L"TOKEN FROM THE SERVER'S MAIL", .hint = L"Empty if it sent none.", .value = wide(account.token), .limit = 64, .done = [](const std::string& t) { account.token = t; account.seen.clear(); try_sign_in(); } }); } }); } }); } });
}
}

namespace online {
bool key(const std::string& k, const std::string& v) {
    if (k == "online") online_on = v == "1"; else if (k == "online_server") where = v == "host" ? Where::here : v == "list" ? Where::list : v == "address" ? Where::address : Where::none;
    else if (k == "online_name") { if (const size_t s = v.find(' '); s == 16 && net_name_problem(v.substr(17)).empty()) names[v.substr(0, 16)] = v.substr(17); } else return false; return true;
}
void keys(std::ostream& f) { if (online_on) f << "online 1\n"; if (where != Where::none) f << "online_server " << (where == Where::here ? "host" : where == Where::list ? "list" : "address") << "\n"; for (auto& [id, n] : names) f << "online_name " << id << " " << n << "\n"; }
void load() {
    root = game_install_root(); if (launcher_player == 2) second_player_setup(); if (online_on || launcher_player == 2) BY_SYSTEM(pad_two_copies(), (void)0); /* else a second K2XPC reads controllers as it always did */ online_load();
    if (account_is(invite_file)) page = Page::accounts; else if (!invite_file.empty()) { if (const std::string w = invite_read(invite_file, invitation); w.empty()) page = Page::invitation; else { tell(w); page = Page::home; } } else { offer_invite(); if (online_on) look_around(); /* off: nobody is asked before the player opens ONLINE (go) */ }
    at_start = page == Page::invitation;
}
bool direct() {
    if (offer || page == Page::invitation) return false; if (!online_on) return true; if (!problem().empty()) { if (launcher_player == 1) page = unreadable() ? Page::accounts : Page::home; return false; }
    if (where == Where::here && server_wrong.empty()) { local_server_start(root); ServerState st; while ((st = local_server_state(&server_wrong)) == ServerState::starting || st == ServerState::off) Sleep(20); if (st == ServerState::on) server_wrong.clear(); else if (server_wrong.empty()) server_wrong = "The server on this PC did not start."; }
    if (server_wrong.empty()) server_wrong = online_prepare(); return server_wrong.empty();
}
LaunchChoice finish(LaunchChoice c) { c.user = launcher_user_folder(); if (c.play && online_on && !offline_now) BY_SYSTEM(pad_two_copies(), (void)0); if (c.play && online_on && !offline_now && !getenv("KZ_NET")) { _wputenv_s(L"KZ_NET", game_file().c_str()); if (launcher_player == 1 && !me.key.empty() && there(all_file())) _wputenv_s(L"KZ_NET_ALL", all_file().c_str()); } return c; }

void attach(Host h) { host = std::move(h);
#ifdef _WIN32
    if (launcher_player == 2) SetWindowTextW((HWND)host.window, L"K2XPC - second player"); else
#endif
    if (me_wrong.empty()) account_keep(me); if (account_is(invite_file)) open_account(std::exchange(invite_file, {})); fill_lines(); if (page == Page::home) look_around(); }
void detach() { stop_waiting(); mic.reset(); work.reset(); entry::close(); }
bool open() { return page != Page::none || entry::on(); }
void play() {
    if (online_on && !problem().empty()) { if (launcher_player == 1) { if (where != Where::address && where != Where::none && (me.name.empty() || unreadable())) named([] { play(); }); else { const std::string w = problem(); go(Page::home); tell(w); } } return; }
    if (online_on && !mic_done) if (const VoiceSettings s = voice_now(); s.state == VoiceSettings::ON) { // once: never checked on this PC, or it is another microphone now. It never blocks: PLAY is on that page too
        const auto all = mic_all(); const std::string id = !s.mic.empty() ? s.mic : all.empty() ? "none" : all[0].id; const bool gone = !s.mic.empty() && std::none_of(all.begin(), all.end(), [&](const MicInfo& m) { return m.id == s.mic; }); if ((gone || id != s.checked) && id != s.asked) { kz_log("launcher: the microphone was not checked yet: its page first, with the microphone closed"); mic_before_play = true; go(Page::mic, L"PLAY WITHOUT TESTING"); return; } } // that one is chosen: who presses PLAY twice plays
    if (stays()) return; server_wrong.clear(); if (online_on && where == Where::here) { local_server_start(root); starting = true; host.refresh(L""); } else start_game(online_on);
}
bool trouble() { return !server_wrong.empty(); }
void main_buttons(const Add& add) { if (!server_wrong.empty()) add(L"PLAY OFFLINE", [] { start_game(false); }); if (launcher_player == 1) add(L"ONLINE", [] { message.clear(); if (BY_SYSTEM(false, true) && unreadable()) choose_account(nullptr); else go(Page::home); }); }
bool can_meet() { return launcher_player == 1 && online_on && problem().empty() && !me.name.empty() && where != Where::address; }
int buttons(const Add& add, const std::wstring& keep) {
    if (page == Page::none && !starting && !entry::on()) return -1; int n = 0, focus = -1; static int pressed = 0; static Page of = Page::none; if (page != of) pressed = 0; of = page; // a button that changed its label keeps the focus by its place
    auto put = [&](const std::wstring& l, std::function<void()> f) { if (l == keep) focus = n; add(l, [f = std::move(f), at = n] { pressed = at; message.clear(); f(); }); n++; };
    auto again = [&](const std::wstring& l, std::function<void()> f) { put(l, [f = std::move(f)] { const Page was = page; f(); if (page == was && !entry::on() && !work && !when_made) go(page); }); }; auto leave = [&] { put(L"BACK", [] { back(); }); }; const Line* l = line(); const std::string id = l ? l->id : ""; const int kind = l ? l->kind : 0;
    if (entry::on()) { add(L"DONE", [] { entry::accept(); }); add(L"CANCEL", [] { entry::cancel(); }); if (asks_account) add(L"I HAVE AN ACCOUNT", [] { entry::close(); if (page == Page::accounts) host.refresh(L""); else choose_account(std::exchange(asked_for, nullptr)); }); return entry::keys_chosen() ? -2 : keep == L"CANCEL" ? 1 : asks_account && keep == L"I HAVE AN ACCOUNT" ? 2 : 0; }
    if (work && work->sure) { put(L"PLEASE WAIT", [] {}); return 0; } if (starting || when_made || work) { put(L"CANCEL", [] { back(); }); return 0; }
    switch (page) {
    case Page::question: put(L"NO", [] { go(question.from); }); put(question.yes, [] { const auto f = question.act; page = question.from; f(); }); break;
    case Page::home: {
        const ServerSeen* about = l && (kind == 2 || kind == 5) ? seen_at(id) : nullptr; auto hide = [id](bool on) { return [id, on] { if (const ServerSeen* s = seen_at(id)) browse_hide(s->e, on); see(); go(Page::home, on ? L"SHOW" : L"HIDE"); }; };
        if (about && about->hidden) put(L"SHOW", hide(false)); else if (l && kind == 5) put(L"JOIN", [id] { if (const ServerSeen* s = seen_at(id)) { invitation = {}; invitation.entry = s->e; checked_id.clear(); go(Page::invitation, L"PLAY"); } }); // its rules and the warning come first
        else if (l) put(kind == 4 && newcomer() && offer ? L"JOIN" : L"PLAY", [id, kind] { if (kind == 4 && newcomer() && offer) { invitation = *offer; checked_id.clear(); go(Page::invitation, L"PLAY"); return; } /* its page says first who sees what */ if (kind == 1) choose(Where::here); else if (kind == 3) choose(Where::address); else { added.use = kind == 4 ? "" : id; if (told(server_list_write(servers_file(), added))) return; choose(Where::list); } if (!host.ready()) { go(Page::none); return; } named([] { online::play(); }); });
        if (!l && offer && newcomer()) put(L"JOIN", [] { if (!offer) return; invitation = *offer; checked_id.clear(); go(Page::invitation, L"PLAY"); });
        put(L"OPEN INVITATION", [] { if (InviteLink c; invite_link_find(copied(), c) && !(c == link_seen)) { open_link(c); return; } find_files(); go(Page::files); }); if (can_host) put(L"HOST ON THIS PC", [] { named([] { go(Page::here); }); }); put(L"FRIENDS", [] { go(Page::friends); }); if (about && kind == 5 && !about->hidden) put(L"HIDE", hide(true));
        if (kind == 2 || kind == 3) put(L"REMOVE", [id, kind] { ask_first(kind == 3 ? L"Forget the server entered by hand?" : L"Take this server off your list? To come back you need an invitation again, or its link if it is open to everybody.", L"REMOVE", [id, kind] {
            std::string w; if (kind == 3) { if (!keep_other(by_hand)) { host.refresh(L""); return; } std::error_code ec; fs::remove(by_hand_file(), ec); if (where == Where::address) choose(Where::none, false); } else { ServerList s; w = server_list_read(servers_file(), s); if (w.empty()) { server_list_remove(s, id); w = server_list_write(servers_file(), s); } } names.erase(id); host.save(); go(Page::home); told(w); }); });
        if (can_meet()) again(waits ? L"STOP WAITING" : L"WAIT FOR PLAYERS", [] { wait_for_players(); }); put(L"MORE", [] { go(Page::more); }); if (host.howto) put(L"HOW TO PLAY ONLINE", [] { host.howto(); }); leave(); break; }
    case Page::files: put(L"PASTE LINK", [] { online::paste(); }); if (l) put(L"OPEN FILE", [] { open_invite(files[line_at]); }); put(L"OTHER FILE\x2026", [] { open_invite(pick_file(L"Open an invitation", L"K2XPC invitations", L"*.k2invite")); }); leave(); break;
    case Page::invitation: { const bool ready = host.ready(); put(ready ? L"PLAY" : L"JOIN", [] { accept_invite(); }); if (ready && at_start) put(L"PLAY OFFLINE", [] { start_game(false); }); if (invitation.version != 1 && !me.name.empty()) put(L"CHANGE MY NAME", [] { ask_name(nullptr); }); put(L"NOT NOW", [] { back(); }); break; }
    case Page::here: {
        const bool up = server_up(); if (!hosted_before()) { put(L"HOST HERE", [] { if (!told(save_access(false))) choose(Where::here); go(Page::here); }); leave(); break; }
        if (!runs_elsewhere) again(up ? L"STOP SERVER" : L"START SERVER", [up] { server_wrong.clear(); if (up) local_server_stop(); else { if (where != Where::here) choose(Where::here); local_server_start(root); } });
        put(L"WHO CAN JOIN", [] { go(Page::who, !for_others() ? L"ONLY THIS PC" : access.open ? L"ANYBODY" : L"PLAYERS I INVITE"); }); if (for_others()) put(L"INVITE", [] { go(Page::invite); }); put(L"PLAYERS", [] { go(Page::players); });
        put(L"SERVER NAME", [] { type({ .prompt = L"NAME OF YOUR SERVER", .hint = L"The players see it in their list.", .value = wide(server_title()), .limit = 40, .spaces = true, .symbols = true, .problem = [](const std::string& s) { return s.empty() ? std::string("The name is missing.") : s.size() > 40 ? "That name is too long." : ""; }, .done = [](const std::string& s) { access.name = s;
            type({ .prompt = L"RULES, SHOWN BEFORE SOMEBODY JOINS", .hint = L"A sentence or two. May stay empty.", .value = wide(access.rules), .limit = 300, .spaces = true, .symbols = true, .problem = [](const std::string& r) { return r.size() > 300 ? std::string("That is too long.") : ""; }, .done = [](const std::string& r) { access.rules = r; const std::string w = save_access(access.open); go(Page::here); told(w); } }); } }); });
        leave(); break; }
    case Page::who: put(L"ONLY THIS PC", [] { change_reach(0); }); put(L"PLAYERS I INVITE", [] { change_reach(1); }); put(L"ANYBODY", [] { change_reach(2); }); leave(); break;
    case Page::invite: {
        if (!access.open) { put(uses == 1 ? L"FOR 1 PLAYER" : L"FOR " + std::to_wstring(uses) + L" PLAYERS", [] { static const int all[] = { 1, 4, 8, 16, 32, 100 }; for (int k = 0; k < 6; k++) if (all[k] == uses) { uses = all[(k + 1) % 6]; break; } go(page); }); put(days == 1 ? L"GOOD FOR 1 DAY" : L"GOOD FOR " + std::to_wstring(days) + L" DAYS", [] { days = days == 1 ? 7 : days == 7 ? 30 : 1; go(page); }); }
        again(L"MAKE THE LINK", [] { make_invitation(); }); if (l) again(L"TAKE BACK", [id] { if (!told(host_code_remove(access_file(), id))) tell("That invitation no longer lets anybody in. Who joined with it stays.", true); }); leave(); break; }
    case Page::made: put(L"COPY LINK", [] { copy_link(); host.refresh(L"COPY LINK"); }); put(L"COPY FILE", [] { if (copy_file(made)) tell("Copied. Paste it (Ctrl+V) into a private message to your friend.", true); else tell("Windows did not take the copy. Use SHOW FILE."); host.refresh(L"COPY FILE"); }); put(L"SHOW FILE", [] { show_file(made); }); leave(); break;
    case Page::players: if (l && kind != 1) {
            put(L"REMOVE", [id] { ask_first(L"Remove " + wide(id) + L"? The player is out at once, but can come in again with a new invitation.", L"REMOVE", [id] { const std::string w = host_player_remove(players_file(), id); go(Page::players); if (!told(w)) tell(id + " was removed.", true); }); });
            put(kind == 3 ? L"LIFT THE BAN" : L"BAN", [id, kind] { auto act = [id, kind] { const std::string w = host_player_ban(players_file(), id, kind != 3); go(Page::players); if (!told(w)) tell(id + (kind == 3 ? " can join again." : " is banned."), true); }; if (kind == 3) act(); else ask_first(L"Ban " + wide(id) + L"? The player is out at once, and neither this name nor this player's key gets in again until you lift the ban.", L"BAN", act); }); }
        leave(); break;
    case Page::friends: { const fs::path u = root / "userdata"; if (can_meet()) put(L"INVITE A FRIEND", [] { invite_friend(); }); if (kind == 2) again(L"ADD FRIEND", [id, u] { told(friends_add(u, id)); });
        put(L"ADD BY NAME", [u] { type({ .prompt = L"YOUR FRIEND'S NAME ONLINE", .hint = L"As it is shown in the game.", .limit = 16, .problem = net_name_problem, .done = [u](const std::string& s) { const std::string w = friends_add(u, s); go(Page::friends); if (!told(w)) { select(s); tell(s + " is on your list of friends.", true); } } }); });
        if (kind == 1) again(L"REMOVE", [id, u] { told(friends_remove(u, id)); }); if (kind == 1 || kind == 2) again(L"BLOCK", [id, u] { told(friends_block(u, id)); }); if (kind == 3) again(L"UNBLOCK", [id, u] { told(friends_unblock(u, id)); }); leave(); break; }
    case Page::account: if (me.name.empty()) { put(L"CHOOSE A NAME", [] { ask_name([] { go(Page::account); }); }); put(L"I HAVE AN ACCOUNT", [] { choose_account(nullptr); }); leave(); break; }
        put(L"SAVE MY ACCOUNT", [] { const fs::path f = account_file(me); save_account(f.empty() ? pick_place(account_name(me)) : f); }); put(L"CHANGE NAME", [] { change_name(); }); put(L"USE ANOTHER ACCOUNT", [] { choose_account(nullptr); }); put(L"DELETE MY ACCOUNT", [] { delete_account(); }); leave(); break;
    case Page::accounts: if (l) put(L"USE THIS ACCOUNT", [] { if (line_at < found.size()) use_account(Player(found[line_at].p), !found[line_at].file.empty()); }); if (l && line_at < found.size() && found[line_at].file.empty()) put(L"TAKE IT OFF", [] { if (line_at < found.size()) leave_account(Player(found[line_at].p)); }); put(L"OTHER FILE\x2026", [] { open_account(pick_file(L"Open your account", L"K2XPC", L"*.k2account")); }); if (me.name.empty()) put(L"NEW PLAYER", [] { new_player(); }); leave(); break;
    case Page::saved: if (BY_SYSTEM(true, (bool)host.show)) put(L"SHOW FILE", [] { show_file(saved_to); }); put(L"SAVE ELSEWHERE\x2026", [] { save_account(pick_place(saved_to.filename())); }); leave(); break;
    case Page::more:
        put(L"MY ACCOUNT", [] { if (unreadable()) choose_account(nullptr); else go(Page::account); }); if (where != Where::none) again(online_on ? L"ONLINE PLAY: ON" : L"ONLINE PLAY: OFF", [] { online_on = !online_on; if (!online_on) { local_server_stop(); stop_waiting(); } server_wrong.clear(); host.save(); });
        put(L"VOICE CHAT", [] { go(Page::voice); }); if (second_possible()) again(L"SECOND PLAYER", [] { second_player(); }); put(L"ADD BY ADDRESS", [] { type({ .prompt = L"THE SERVER'S ADDRESS", .hint = L"Like 192.168.0.10 or game.example.com. For a server that is open to everybody; the others need an invitation.", .limit = 253, .problem = net_server_problem, .done = find_server }); });
        put(L"ADVANCED", [] { go(Page::address); }); leave(); break;
    case Page::address:
        put(L"ADDRESS", [] { if (by_hand.unread) { tell("The online settings (userdata\\online.cfg) cannot be opened: another program uses them. Try again in a moment."); return; } type({ .prompt = L"THE SERVER'S ADDRESS", .hint = L"Like 192.168.0.10 or game.example.com", .value = wide(net_server_text(by_hand)), .limit = 253, .problem = net_server_problem, .done = [](const std::string& s) { net_server_set(by_hand, s); save_by_hand(); if (where == Where::none) choose(Where::address); } }); });
        put(L"CERTIFICATE", [] { pick_certificate(); host.refresh(L""); }); if (static const bool rpcn = getenv("KZ_RPCN") != nullptr; rpcn || !by_hand.rpcn.host.empty()) put(L"RPCN SIGN-IN", [] { sign_in(); }); /* nobody has asked the people of RPCN yet: only for tests, and for who has set it up already */ leave(); break;
    case Page::voice: { const VoiceSettings s = voice_now(); again(s.state == VoiceSettings::ON ? L"VOICE CHAT: ON" : s.state == VoiceSettings::OFF ? L"VOICE CHAT: OFF" : L"VOICE CHAT: ONLY HEAR", [] { voice_set([](VoiceSettings& v) { v.state = v.state == VoiceSettings::OFF ? VoiceSettings::ON : v.state == VoiceSettings::ON ? VoiceSettings::HEAR : VoiceSettings::OFF; }); }); put(L"CHECK YOUR MIC", [] { go(Page::mic); });
        again(L"LOUDNESS: " + std::to_wstring(s.volume) + L" %", [] { voice_set([](VoiceSettings& v) { v.volume = v.volume >= 200 ? 50 : v.volume >= 150 ? 200 : v.volume >= 100 ? 150 : v.volume >= 50 ? 100 : 50; }); }); again(s.masks ? L"HELMET SOUND: ON" : L"HELMET SOUND: OFF", [] { voice_set([](VoiceSettings& v) { v.masks = !v.masks; }); }); again(s.radio ? L"RADIO SOUND: ON" : L"RADIO SOUND: OFF", [] { voice_set([](VoiceSettings& v) { v.radio = !v.radio; }); }); leave(); break; }
    case Page::mic: { const auto s = mic ? mic->state() : MicCheck::State(); const auto go_on_playing = [] { if (mic) { const std::string id = mic->state().id; voice_set([&](VoiceSettings& v) { v.asked = id.empty() ? "none" : id; }); } mic_before_play = false; mic_done = true; go(Page::none, L"PLAY"); online::play(); };
        if (mic && mic_before_play && s.shut) { put(L"TEST MY MIC", [] { mic = std::make_unique<MicCheck>(launcher_user_folder()); host.refresh(speak_word()); }); put(L"PLAY WITHOUT TESTING", go_on_playing); leave(); break; } // the player did not choose this page: nothing on it opens the microphone but the button that says so
        if (!mic) put(L"SWITCH VOICE ON", [] { voice_set([](VoiceSettings& v) { v.state = VoiceSettings::ON; }); go(Page::mic, speak_word()); }); else { put(speak_word(), [] { speak_now(false); }); put(host.held ? L"HOLD: AS A HELGHAST" : L"SPEAK AS A HELGHAST", [] { speak_now(true); }); put(L"NEXT MICROPHONE", [] { mic->next(); });
#ifdef _WIN32
            put(L"WINDOWS SETTINGS", [no = s.refused] { if (no) windows_page(L"ms-settings:privacy-microphone", nullptr); else windows_page(L"ms-settings:sound-defaultinputproperties", L"ms-settings:sound"); });
#endif
            }
        if (mic_before_play) put(L"PLAY", go_on_playing); leave(); break; }
    default: break;
    }
    return focus >= 0 ? focus : std::min(pressed, n - 1);
}
bool back() {
    if (entry::on()) { entry::cancel(); return true; } if (work) { if (!work->sure) { work.reset(); host.refresh(L""); } return true; }
    if (when_made) { when_made = nullptr; if (!made_on) local_server_stop(); go(page); return true; }
    if (starting) { starting = false; local_server_stop(); host.refresh(L""); return true; } // CANCEL while the server starts
    message.clear(); switch (page) { case Page::none: return false; case Page::home: go(Page::none, L"ONLINE"); break; case Page::question: go(question.from); break; case Page::who: go(Page::here, L"WHO CAN JOIN"); break; case Page::invite: go(Page::here, L"INVITE"); break; case Page::made: go(Page::invite); break; case Page::players: go(Page::here, L"PLAYERS"); break;
    case Page::address: go(Page::more, L"ADVANCED"); break; case Page::voice: go(Page::more, L"VOICE CHAT"); break; case Page::mic: if (std::exchange(mic_before_play, false)) go(Page::none, L"PLAY"); else go(Page::voice, L"CHECK YOUR MIC"); break; case Page::account: go(Page::more, L"MY ACCOUNT"); break; case Page::saved: go(Page::account, L"SAVE MY ACCOUNT"); break;
    case Page::accounts: if (std::exchange(go_on, nullptr)) before_accounts(); else if (unreadable()) { if (BY_SYSTEM(false, true)) go(Page::home); else go(Page::more, L"MY ACCOUNT"); } else go(Page::account, me.name.empty() ? L"I HAVE AN ACCOUNT" : L"USE ANOTHER ACCOUNT"); break;
    case Page::invitation: { invitation = {}; const bool first = std::exchange(at_start, false); go(first ? Page::none : Page::home, first ? L"PLAY" : L"OPEN INVITATION"); break; } default: { const Page was = page; invitation = {}; go(Page::home, was == Page::here ? L"HOST ON THIS PC" : was == Page::friends ? L"FRIENDS" : was == Page::more ? L"MORE" : L"OPEN INVITATION"); } } return true;
}
bool list() { return !entry::on() && !lines.empty() && page != Page::none && page != Page::question && !starting && !when_made && !work; }
const wchar_t* title() {
    if (entry::on() && page == Page::none) return L"ONLINE"; switch (page) { case Page::files: return L"OPEN AN INVITATION"; case Page::invitation: return L"JOIN THIS SERVER?"; case Page::friends: return L"FRIENDS"; case Page::more: return L"MORE"; case Page::account: return L"MY ACCOUNT"; case Page::accounts: return L"CHOOSE YOUR ACCOUNT"; case Page::saved: return L"YOUR ACCOUNT IS SAVED"; case Page::address: return L"ADVANCED"; case Page::voice: return L"VOICE CHAT"; case Page::mic: return L"CHECK YOUR MIC"; case Page::question: return L"ARE YOU SURE?"; default: return L"ONLINE"; }
}
const wchar_t* back_word() { return work && work->sure ? L"wait" : starting || when_made || work ? L"cancel" : open() ? L"back" : L"quit"; }
bool steer(int dx, int dy) {
    if (entry::on()) return entry::steer(dx, dy); if (!dy || lines.empty() || page == Page::none || page == Page::question || starting || when_made || work) return false;
    const size_t to = std::min(lines.size() - 1, dy < 0 ? line_at - (line_at > 0) : line_at + 1); if (to != line_at) { line_at = to; host.refresh(L""); } return true;
}
bool press(const std::wstring& l) { if (page != Page::mic || !mic || entry::on() || (l != L"HOLD AND SPEAK" && l != L"HOLD: AS A HELGHAST")) return false; message.clear(); speak_now(l != L"HOLD AND SPEAK"); return true; }
bool click(float x, float y, bool down) {
    if (entry::on()) return entry::click(x, y, down); if (lines.empty() || page == Page::none || page == Page::question || x < LINE_X0 || x >= LINE_X1 || y < line_top || y >= line_top + line_shown * LINE) { line_held = -1; return false; }
    const int k = (int)(line_from + (size_t)((y - line_top) / LINE)); if (down) line_held = k; else if (std::exchange(line_held, -1) == k && k < (int)lines.size()) { line_at = (size_t)k; host.refresh(L""); } return true;
}
void drop(const fs::path& f) { if (launcher_player == 1 && !starting && !when_made && !work) { if (entry::on()) entry::close(); if (is_invite(f)) open_invite(f); else if (account_is(f)) open_account(f); else not_that("That is not an invitation (.k2invite)."); } }
bool paste() {
    if (launcher_player != 1 || starting || when_made || work) return true; InviteLink l; if (invite_link_find(copied(), l)) { if (entry::on()) entry::close(); open_link(l); return true; } if (entry::on()) return false;
    if (page == Page::none) { host.refresh(L""); tell("What you copied is not an invitation link."); return true; } find_files(); go(Page::files); tell("What you copied is not an invitation link."); return true;
}
void focus() { if (page == Page::home && newcomer() && !offer && !work && !starting && !when_made && !entry::on()) if (InviteLink l; invite_link_find(copied(), l) && !(l == link_seen)) look_for_server(); }
void follow() {
    if (mic && page != Page::mic) mic.reset(); if (mic) { const bool held = host.held && host.held(); if (!held) mic_free = true; if (mic_hold && !held) { mic_hold = false; if (host.held) mic->release(); } } // where a held button can be told, letting go always ends it
    if (look && look->over) { const auto l = std::exchange(look, nullptr); if (newcomer()) { if (!l->f.wrong.empty()) { if (message.empty()) tell(l->f.wrong); } else if (!l->f.i.entry.id.empty()) offer = l->f.i; } if (!entry::on()) host.refresh(L""); }
    if (offer && where != Where::none) offer.reset();
    std::string why; const ServerState st = local_server_state(&why); static ServerState shown_as = ServerState::off; if (st != shown_as) { shown_as = st; if (open() && !entry::on()) { fill_lines(); host.refresh(L""); } } // START and STOP SERVER
    if (starting && st == ServerState::on) start_game(true);
    else if (starting && (st == ServerState::failed || st == ServerState::missing)) { starting = false; server_wrong = why.empty() ? "The server on this PC did not start." : why; kz_log("launcher: the server on this PC: %s", server_wrong.c_str()); host.refresh(L""); }
    if (when_made && st == ServerState::on && !made_late) made_late = GetTickCount64() + 15000;
    if (when_made && (st == ServerState::on ? server_made() || GetTickCount64() > made_late : st != ServerState::starting)) { // the server is not kept running for this
        const bool ok = st == ServerState::on && server_made(); auto f = std::move(when_made); when_made = nullptr; if (!made_on || !ok) local_server_stop();
        if (ok) f(); else tell(why.empty() ? "The server did not make its certificate." : why); if (!entry::on()) go(page); }
    if (work && work->over) { const auto w = std::exchange(work, nullptr); w->then(); if (!entry::on()) host.refresh(L""); }
    if (static ULONGLONG at = 0; launcher_player == 1 && online_on && (page == Page::home || waits || (page == Page::none && host.ready())) && GetTickCount64() - at >= (page == Page::home ? 15000 : waits ? 20000 : 60000)) { at = GetTickCount64(); browse_ask(); } if (see()) { if (page == Page::home) { const bool none = lines.empty(); fill_lines(); if (none && !lines.empty() && !newcomer() && !entry::on() && !work) host.refresh(L""); /* the first server has answered, so there is something to press PLAY for. A new player gets JOIN (look_for_server) */ } look_who_came(); } ring();
    if (static ULONGLONG next = 0; GetTickCount64() >= next) { next = GetTickCount64() + 500;
        const bool here = can_host && (where == Where::here || page == Page::here || page == Page::home), other = here && local_server_elsewhere(root); reach_late = here && st != ServerState::starting && local_server_older(root, reach_file());
        if (other != runs_elsewhere) { runs_elsewhere = other; if (open() && !entry::on()) { fill_lines(); host.refresh(L""); } } }
}
std::wstring key_of_page() {
    uint32_t c; std::wstring k = entry::state() + message + work_words + wide(me.name + '|' + server_wrong + '|' + reach.outside + '|' + access.name + '|' + access.rules + '|' + net_server_text(by_hand) + '|' + by_hand.rpcn.host + '|' + by_hand_wrong + '|' + added.use) + L'|';
    for (int v : { (int)page, (int)where, (int)online_on, (int)starting, (int)!!when_made, (int)!!work, (int)reach_late, (int)second_coming(), (int)!!look, (int)players.size(), (int)line_at, (int)by_hand.ca.size(), (int)access.open, reach.tunnel }) k += std::to_wstring(v) + L' ';
    if (page == Page::voice) k += wide(voice_now().checked); if (mic) { const auto s = mic->state(); k += wide(s.name) + std::to_wstring((int)(s.level * 24)) + L' ' + std::to_wstring((int)(s.seconds * 10)) + L' ' + std::to_wstring((int)s.phase * 100 + (int)s.verdict * 10 + s.any * 4 + s.refused * 2 + s.gone + s.shut * 1000); }
    k += std::to_wstring(seen_news) + L' '; for (auto& l : lines) k += l.text + L'|'; return can_host ? k + server_words(c) + L'|' : k;
}
static void draw_lines(const entry::Cell& cell, float& y, size_t most) {
    line_shown = std::min(most, lines.size()); if (line_at < line_from) line_from = line_at; if (line_at >= line_from + line_shown) line_from = line_at + 1 - line_shown; line_from = std::min(line_from, lines.size() - line_shown); line_top = y;
    for (size_t k = 0; k < line_shown; k++) cell(lines[line_from + k].text, LINE_X0, y + k * LINE, LINE_X1, y + (k + 1) * LINE - 5, line_from + k == line_at ? 4 : 3); y += line_shown * LINE + 6;
}
static void say_no_host([[maybe_unused]] const Say& say) { BY_SYSTEM((void)0, say(L"K2XPC on Linux joins servers, it does not run one. Whoever wants to host needs a Windows PC or a Linux server of their own.", SOFT)); }
void texts(const Row& row, const Say& say, const entry::Cell& cell, float& y) {
    if (entry::on()) { entry::draw(say, cell, y); return; } line_shown = 0; auto note = [&] { if (!message.empty()) row(message_good ? L"DONE" : L"NOTE", message, message_good ? GOOD : BAD); else if (work) row(L"WAIT", work_words, WARN); }; auto server = [&] { uint32_t c = WHITE; const std::wstring t = server_words(c); row(L"SERVER", t, c); };
    switch (page) {
    case Page::question: say(question.text, WARN); break;
    case Page::voice: { const VoiceSettings s = voice_now(); note(); row(L"VOICE CHAT", s.state == VoiceSettings::ON ? L"on: people near you hear you while you hold the key" : s.state == VoiceSettings::OFF ? L"off: you hear nobody and nobody hears you" : L"you hear the others; your microphone is closed", s.state == VoiceSettings::ON ? GOOD : SOFT); const VoiceKeys keys = kbm_kept_voice(launcher_user_folder()); row(L"TALK", voice_key(keys.talk, L", held: everybody near you, enemies too"), WHITE); row(L"RADIO", voice_key(keys.radio, L", held: your own side, wherever it is"), WHITE); BY_SYSTEM((void)0, row(L"STEAM DECK", L"R4, held: talk. L4, held: radio. Both for a second: on or off", WHITE)); row(L"CONTROLLER", L"d-pad up, held: talk. A short press does what it always did", WHITE);
        say(!keys.f7 ? L"You have F7 on something else, so voice chat is switched on and off only here. The keys can be changed in the game: PC SETTINGS, MOUSE AND KEYBOARD." : BY_SYSTEM(L"In the game F7 switches voice chat on and off. The keys can be changed in the game: PC SETTINGS, MOUSE AND KEYBOARD.", L"With a keyboard F7 switches voice chat on and off in the game. The Steam Deck's back buttons do nothing until it was on once."), SOFT); break; }
    case Page::mic: {
        if (!mic) { say(L"Your microphone is closed. Switch voice on to check your microphone and to talk to the players near you.", WHITE); break; } const auto s = mic->state();
        row(L"MICROPHONE", s.refused ? BY_SYSTEM(L"Windows does not let K2XPC use it. WINDOWS SETTINGS: Let desktop apps access your microphone.", L"This system does not let K2XPC use it, or nothing comes from it. Try NEXT MICROPHONE.") : s.gone ? L"The one you chose is not there, so the microphone is closed. Plug it in, or take NEXT MICROPHONE." : !s.any ? L"No microphone found. You still hear the others." : wide(s.name), s.any ? WHITE : BAD);
        if (s.any && !s.shut) { y += 6; const int lit = (int)(s.level * 24 + .5f); for (int k = 0; k < 24; k++) cell(L"", LINE_X0 + (float)k * 26, y, LINE_X0 + (float)k * 26 + 20, y + 20, k < lit ? 1 : 0); y += 34; }
        if (s.phase == MicCheck::RECORDING) row(L"NOW", L"Speak\x2026   " + std::to_wstring((int)(5 - s.seconds + .99f)), WARN); else if (s.phase == MicCheck::PLAYING) row(L"NOW", L"This is how the others hear you.", GOOD);
        if (s.verdict == MicCheck::GOOD) row(L"RESULT", L"\x2713  We hear you.", GOOD); if (s.verdict == MicCheck::QUIET) row(L"RESULT", BY_SYSTEM(L"Very quiet: turn the microphone up in Windows.", L"Very quiet: turn the microphone up in the settings of the system."), WARN); if (s.verdict == MicCheck::SILENT) row(L"RESULT", L"Nothing arrives from this microphone. Try NEXT MICROPHONE.", BAD); if (s.verdict == MicCheck::NOISE) row(L"RESULT", BY_SYSTEM(L"There is noise, but no voice. Speak while you hold the button.", L"There is noise, but no voice. Press SPEAK and talk."), WARN);
        if (s.shut) { say(L"Voice chat is on, and this microphone was not tested here yet. TEST MY MIC: speak, and hear yourself as the others do.", WHITE); say(L"The microphone is closed. It opens only when you press TEST MY MIC, and in a match with other players.", SOFT); break; }
        if (s.any && s.verdict == MicCheck::NOTHING_YET && s.phase == MicCheck::LISTENING) say(BY_SYSTEM(L"Hold the button, speak, and let go: you hear yourself as the others do. The bar should move while you speak.", L"Press SPEAK and talk for five seconds: then you hear yourself as the others do. The bar should move while you speak."), WHITE); say(BY_SYSTEM(L"Wrong microphone? Take the next one here, or change the default input device in Windows. What you say here is not saved.", L"Wrong microphone? Take the next one here, or choose another one in the settings of the system. What you say here is not saved."), SOFT); break; }
    case Page::home:
        note(); if (!added_wrong.empty()) row(L"NOTE", wide(added_wrong), BAD); if (!added.skipped.empty()) row(L"NOTE", wide(added.skipped), WARN); if (starting || !server_wrong.empty()) server(); if (lines.empty()) { say(L"You have no server yet.", WHITE); y += 4; if (look) say(L"Looking for a public server\x2026", SOFT); else if (!offer && !public_there) say(L"No public server was found. Ask for a link where you heard of online play, or let a friend send you one.", SOFT); if (offer) say(L"JOIN: the server " + wide(offer->version == 1 ? offer->server_name : offer->entry.name) + L", which was found for you.", WHITE); say(BY_SYSTEM(L"OPEN INVITATION: copy the link that a friend sent you, then press this. A file (.k2invite) can also be dropped on this window.", L"OPEN INVITATION: for the link that a friend sent you, when you have copied it, or for a file (.k2invite) in Downloads, on the desktop or on an SD card."), SOFT); say_no_host(say); if (can_host) say(L"HOST ON THIS PC: you run the server here, for yourself and for those you let in.", SOFT); break; }
        draw_lines(cell, y, 7); if (const Line* l = line(); l && l->kind == 2) if (const ServerEntry* e = server_list_find(added, l->id)) { const ServerSeen none, * s = seen_at(e->id); const ServerSeen& k = s ? *s : none;
            say((e->who.empty() ? L"" : L"Run by " + wide(e->who) + L". ") + (name_at(e->id).empty() ? L"" : L"You play there as " + wide(name_at(e->id)) + L".") + (k.asked && k.wrong.empty() && k.info.matches >= 0 ? L" Matches now: " + std::to_wstring(k.info.matches) + L"." : L""), SOFT); if (k.asked && !k.wrong.empty()) say(wide(k.wrong), WARN);
            if (k.asked && k.wrong.empty() && k.info.version != kServerVersion) say(k.info.version > kServerVersion ? L"This server is newer than your K2XPC: get the newer K2XPC to play there." : L"This server is older than your K2XPC: its host has to update.", WARN); }
        say(seen_at(line()->id) && seen_at(line()->id)->hidden ? L"You left this server out: the game does not show its matches and does not go there. SHOW takes it back." : line()->kind == 5 ? L"A public server: the game goes there by itself when you choose one of its matches. JOIN makes it one of yours, HIDE leaves it out." : line()->kind == 4 ? main_there() ? L"PLAY starts the game. WARZONE begins at the main server, and JOIN GAME shows the matches of all servers." : newcomer() && offer ? L"Press JOIN and choose a name. In the game, WARZONE shows the matches of all servers." : L"PLAY starts the game. WARZONE shows the matches of all servers."
            : main_there() ? L"PLAY starts the game. WARZONE begins at the server chosen here, or at the main one if it is off. JOIN GAME shows the matches of all servers." : L"PLAY starts the game. WARZONE begins at the server chosen here, or at another one if it is off. JOIN GAME shows the matches of all servers.", SOFT); break;
    case Page::files: note(); say(BY_SYSTEM(L"Copy the link in your friend's message, then press PASTE LINK or Ctrl+V.", L"Copy the link in your friend's message, then press PASTE LINK."), WHITE); y += 4; if (lines.empty()) say(BY_SYSTEM(L"If you got a file instead (.k2invite): OTHER FILE\x2026, or drop it on this window.", L"If you got a file instead (.k2invite), OTHER FILE\x2026 finds it, in any folder or on an SD card."), SOFT); else { say(BY_SYSTEM(L"Invitation files on this PC:", L"Invitation files found here:"), SOFT); draw_lines(cell, y, 7); } break;
    case Page::invitation: { const bool old = invitation.version == 1; const ServerEntry& e = invitation.entry; const std::string& n = old ? invitation.server_name : e.name;
        note(); const bool open = !old && is_public(e); /* found by itself: its address says nothing to a player */ row(L"SERVER", n.empty() ? L"without a name" : wide(n), WHITE); if (!open) row(L"ADDRESS", wide(old ? invitation.server : e.address), WHITE); if (!old && !e.who.empty()) row(L"RUN BY", wide(e.who), WHITE); if (!old) row(L"OPEN TO", e.open ? L"everybody" : L"those who have an invitation", WHITE); if (!old && !e.rules.empty()) row(L"RULES", wide(e.rules), WHITE); if (old || !me.name.empty()) row(L"YOUR NAME", wide(old ? invitation.player : me.name), WHITE);
        if (!checked_id.empty()) row(L"SERVER CODE", wide(checked_id), WHITE); if (invitation.until) row(L"GOOD UNTIL", when(invitation.until), WHITE); y += 4; if (!checked_id.empty()) say(L"You found this server by its address. Compare the server code with the one its host sees (HOST ON THIS PC): another code means that it is another server.", WARN); say(host.ready() ? at_start && !message.empty() && !message_good ? L"PLAY tries again. PLAY OFFLINE starts the game without WARZONE." : L"PLAY starts the game on this server. In the game, choose WARZONE." : L"JOIN puts this server on your list. Then comes the game: it is not ready to start yet.", WHITE); break; }
    case Page::here:
        note(); if (!hosted_before()) { row(L"HOST", L"K2XPC runs a server program on this PC. It starts when you press PLAY or START SERVER, and ends when K2XPC closes.", WHITE); y += 4; say(L"Only this PC can join until you choose otherwise. Nothing is installed in Windows.", SOFT); break; }
        row(L"SERVER NAME", wide(server_title()), WHITE); row(L"WHO CAN JOIN", !for_others() ? L"only this PC" : (access.open ? L"anybody, at " : L"players you invite, at ") + wide(reach.outside), WHITE); row(L"PLAYERS", players.empty() ? L"nobody yet; you are added when you play" : std::to_wstring(players.size()) + L" on the list", WHITE); if (std::string der; for_others() && net_root_read(local_server_certificate(root), der).empty()) row(L"SERVER CODE", wide(server_id(der)), WHITE); server(); y += 4; if (!host_wrong.empty()) say(wide(host_wrong), BAD);
        if (reach_late) say(L"The change applies when all K2XPC windows are closed: another one keeps the server running as it was.", WARN);
        if (for_others()) { say(L"For others to reach you, Windows has to let SVO use the network (it may ask), and for friends over the internet your router has to pass port " + std::to_wstring(kTunnelPort) + L" (TCP and UDP) on to this PC. K2XPC changes neither: the server's HOSTING.txt says how.", WARN); say(L"If your address changes, the invitations have to be made again.", SOFT); } else say(L"To play with others, press WHO CAN JOIN.", SOFT); break;
    case Page::who: row(L"NOW", !for_others() ? L"only this PC" : access.open ? L"anybody" : L"players you invite", WHITE); y += 4; say(L"ONLY THIS PC: you, and a second player on this PC. Nothing is open to the network.", SOFT); say(L"PLAYERS I INVITE: those who have a link from you. One link can be for one friend or for a group.", SOFT); say(L"ANYBODY: everybody who gets your server's link, which you can post where you like. For one match among friends on such a server, give the match a password in the game (CREATE GAME, OPTIONS).", SOFT); break;
    case Page::invite: note(); if (when_made) server(); if (access.open) say(L"Your server is open to everybody: one link does for all, as often as you like. Post it or send it.", SOFT); else say(L"The link lets as many players in as you choose, until its time is over. Each picks a name. Send it only to those you mean: whoever has it can use it.", SOFT); if (!lines.empty()) { y += 4; say(L"Invitations you have made:", SOFT); draw_lines(cell, y, 6); } break;
    case Page::made: note(); say(L"Your friend copies the link, opens K2XPC and presses ONLINE. If the invitation does not come up by itself there: Ctrl+V.", WHITE); y += 4; say(L"The same as a file, to drop on K2XPC's window:", SOFT); row(L"FILE", made.filename().wstring(), SOFT); break;
    case Page::players: note(); if (!host_wrong.empty()) row(L"NOTE", wide(host_wrong), BAD); if (lines.empty()) say(L"Nobody has joined yet.", WHITE); else draw_lines(cell, y, 7); say(L"The short code after a name is the player's own and stays the same. While you play you can open K2XPC again and come back to this page.", SOFT); break;
    case Page::friends: note(); if (lines.empty()) say(L"Nobody is here yet. Players you met in matches appear by themselves.", WHITE); else draw_lines(cell, y, 7); say(L"Both of you have to add each other. Then WARZONE, JOIN GAME, JOIN FRIEND in the game shows the matches they are in. A block hides you from each other in these lists; it does not keep anybody out of a match. The host of a server can do that.", SOFT); break;
    case Page::account: note(); row(L"YOUR NAME", me.name.empty() ? L"not chosen yet" : wide(me.name), WHITE); if (!me.mark.empty()) row(L"YOUR CODE", wide(me.mark), WHITE); if (me.name.empty()) break; row(L"SAVED", me.saved ? L"\x2713  " + when(me.saved) : L"\x2717  not yet", me.saved ? WHITE : WARN); y += 4;
        say(me.saved ? BY_SYSTEM(L"With the file that you saved you are the same player on another PC, or after Windows was installed again.", L"With the file that you saved you are the same player on another device, or after this one was reset.") : BY_SYSTEM(L"Servers know you by a key on this PC, not by a password. With a new PC or a new Windows it is gone, and with it your name, points and clan. SAVE MY ACCOUNT writes it into a file.", L"Servers know you by a key on this device, not by a password. When it is reset or replaced the key is gone, and with it your name, points and clan. SAVE MY ACCOUNT writes it into a file."), me.saved ? SOFT : WARN); say(L"A friend can compare your code to be sure that it is you. The code is no secret.", SOFT); break;
    case Page::accounts: note(); if (unreadable()) say(BY_SYSTEM(L"The account in this folder cannot be opened. It is from another PC or another Windows user, or Windows was installed again. An account does not come along when the folder is copied.", L"Your account cannot be opened. What it was sealed with (~/.local/share/K2XPC/online-secret) is missing, or this folder comes from another device or user.\nDid you save your account as a file? Open that file, and you are the same player again, with your name and points. NEW PLAYER starts without them."), WARN); else if (me.name.empty() && !found.empty() && found[0].file.empty()) say(L"You have played on this PC before. Go on with that account?", WHITE); y += 4;
        if (lines.empty()) say(BY_SYSTEM(L"No saved account was found in Documents, Downloads, on the desktop or on a USB drive.", L"No saved account was found in Documents, Downloads, on the desktop, on a USB drive or an SD card. OTHER FILE\x2026 looks anywhere else."), WHITE); else draw_lines(cell, y, 6); say(BY_SYSTEM(L"A saved account is a file that ends in .k2account. You can also drop it on this window.", L"A saved account is a file that ends in .k2account."), SOFT); break;
    case Page::saved: note(); row(L"FILE", saved_to.filename().wstring(), WHITE); row(L"FOLDER", shown_folder(saved_to.parent_path()), WHITE); y += 4; say(L"Whoever has this file plays as you. Never send it to anybody, no matter who asks for it.", WARN); say(BY_SYSTEM(L"Keep a second copy away from this PC, for example on a USB drive. On a new PC, choose I HAVE AN ACCOUNT when K2XPC asks for your name.", L"Keep a second copy somewhere else, for example on a USB drive. On a new device, choose I HAVE AN ACCOUNT when K2XPC asks for your name."), SOFT); break;
    case Page::more: note(); row(L"YOUR NAME", me.name.empty() ? L"not chosen yet" : wide(me.name), WHITE); if (!me_wrong.empty()) row(L"NOTE", wide(me_wrong), BAD); if (where != Where::none) row(L"ONLINE", online_on ? L"on" : L"off: the game plays offline, as always", WHITE); y += 4;
        say(L"MY ACCOUNT: your name, and a file that keeps it with your points and your clan when you change the PC.", SOFT); if (second_possible()) say(second_coming() ? L"The game opens again for the second player\x2026" : L"SECOND PLAYER: the game a second time on this PC, as " + wide(second_name()) + L", with saves of its own.", second_coming() ? GOOD : SOFT);
        say(L"ADVANCED: a server of another kind. To play with friends you do not need it.", SOFT); say_no_host(say); break;
    case Page::address: note(); say(L"Only for a server of another kind, with an address and a certificate you were given.", WARN); row(L"ADDRESS", !has_by_hand ? L"\x2717  not set" : wide(net_server_text(by_hand)), !has_by_hand ? WARN : WHITE); row(L"CERTIFICATE", !by_hand.ca.empty() ? L"\x2713  chosen" : L"\x2717  not chosen", !by_hand.ca.empty() ? WHITE : WARN); row(L"SIGN-IN", by_hand.rpcn.host.empty() ? L"none" : L"\x2713  " + wide(by_hand.rpcn.host), WHITE); if (has_by_hand && !by_hand_wrong.empty()) row(L"STATUS", wide(by_hand_wrong), WARN); y += 4;
        say(L"A server on your own network needs no sign-in, if it takes players without one. Any other needs an account at its sign-in server (RPCN), and the consent of the people who run it.", SOFT); say(L"The certificate is a file of that server. For MultiServer3: MultiServer_rootca.pem, in its static\\SSL folder.", SOFT); break;
    default: break;
    }
}
void main_texts(const Row& row, int stage) {
    if (!message.empty()) row(message_good ? L"DONE" : L"NOTE", message, message_good ? GOOD : BAD);
    if (!stage) return;
    if (!online_on) return; /* off: the first page is as it is without online play */ if (const std::string w = problem(); !w.empty()) { row(L"ONLINE", wide(w) + (BY_SYSTEM(false, true) && unreadable() ? L" Press ONLINE to open the account file that you saved." : L""), WARN); return; }
    const ServerEntry* e = chosen(); const std::wstring as = wide(launcher_player == 2 ? second_name() : where == Where::list && e ? name_at(e->id) : where == Where::address ? by_hand.name : me.name);
    if (launcher_player == 2) row(L"ONLINE", L"on: WARZONE leads to " + (where == Where::here ? L"this PC's server" : where == Where::list && e ? wide(e->name) : wide(net_server_text(by_hand))) + L", as " + as, WHITE);
    else row(L"ONLINE", where == Where::here ? L"You play as " + as + L". WARZONE begins at this PC's server and shows the matches of all servers." : L"You play as " + as + L". WARZONE shows the matches of all servers.", WHITE);
    if (launcher_player == 1 && !seen.empty()) { const Company c = company(seen); const int wait = std::max(c.waiting - (int)waits, 0); const std::wstring dot = L"   \x00B7   "; const auto n = [](int k) { return std::to_wstring(k); };
        const std::wstring called_too = wait ? n(wait) + (wait == 1 ? L" player waits for others and is called when you play" : L" players wait for others and are called when you play") : L"";
        if (c.people) row(L"NOW", n(c.people) + (c.people == 1 ? L" player online, " : L" players online, ") + n(c.matches) + (c.matches == 1 ? L" match open" : L" matches open") + (wait ? dot + called_too : L""), GOOD);
        else if (wait) row(L"NOW", called_too, GOOD);
        else if (c.up) { const int64_t day = (int64_t)time(nullptr) / 86400 * 86400 + c.from * 3600ll; row(L"NOW", L"Nobody is online now" + (c.last ? dot + ago(c.last) : L"") + (c.from >= 0 ? dot + L"most come from " + clock_of(day) + L" to " + clock_of(day + 3 * 3600) : L""), WHITE); }
        else if (!browse_waits()) row(L"NOW", L"No server answers. The campaign and Skirmish work without one.", WARN);
        if (c.up && !c.people && stage == 2) { if (waits && !wait) row(L"WAITING", L"This window calls you with a sound when somebody comes. Leave it open and do something else.", GOOD); else if (!wait) row(L"TIP", L"WARZONE, JOIN GAME, START WITH BOTS gives you a match at once, and others can join it. Or press ONLINE, then WAIT FOR PLAYERS.", WHITE); } }
    if (stage == 2 && launcher_player == 1 && where != Where::address && me_wrong.empty() && !me.name.empty() && !me.saved && message.empty()) row(L"ACCOUNT", BY_SYSTEM(L"not saved yet: a new PC or a new Windows would end it. ONLINE, MORE, MY ACCOUNT saves it.", L"not saved yet: a reset or another device would end it. ONLINE, MORE, MY ACCOUNT saves it."), SOFT);
    if (const int64_t t = next_meeting(news(), time(nullptr))) { if (t <= time(nullptr)) row(L"MEETING", L"Everybody meets in WARZONE now.", GOOD); else { const time_t v = (time_t)t; tm x{}; localtime_s(&x, &v); static const wchar_t* const days[] = { L"Sunday", L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday" }; 
        row(L"MEETING", L"Everybody meets in WARZONE on " + std::wstring(days[x.tm_wday]) + L" at " + clock_of(t) + L", your time.", WHITE); } }
     if (where == Where::here || !server_wrong.empty()) { uint32_t c; const std::wstring w = server_words(c); row(L"SERVER", w, c); }
}
}
