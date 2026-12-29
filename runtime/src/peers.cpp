// What the other copies in a match can do, so that new things never disturb a copy that does not know them. Two steps:
//  1. The game tells every other copy whether a player has a headset (byte 188 of what it sends of a player, A4610 -> A4CA0). An old copy only asks whether it is 0. Its bit 1 (2 or 3) says "I understand such messages". It is set only once this copy has something to offer.
//  2. Only to those: a greeting with what this copy can do. {GREETING, flags (1: I do not know yet whether you have mine), u16 id of my list, u16 id of the list I have from you (0: none), count, count times {length, name, u16 version}}, high bytes first.
//     It is sent when somebody appears, and again after 0.5, 1, 2 s and then every 4 until the other names its id; at once when the other asks. A changed list has another id. Names we do not know are left out.
// WAY of all our messages: as the game's own datagrams of a match, from the same socket to the match server, as its message "for these players of my match" (RT_MSG_CLIENT_APP_LIST: 4, size as u16 low byte first, n, n bytes
// with a bit for each player, what is to be passed on). The server hands it to each as RT_MSG_CLIENT_APP_SINGLE (3, size, u16 sender, ..) and writes the sender itself. They are taken out again before the game sees them.
#include "peers.h"
#include "hle.h"
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <random>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
constexpr u32 WORLD = 0xEFCF3C, SEND_PLAYER = 0xA4610, CHANGED = 0x4AA958, HEADSET = 188; constexpr u8 OURS = 2; constexpr int LISTED = 24, NAME = 24;
static u64 ms() { return GetTickCount64(); }
static bool ok(u32 a) { return a >= 0x10000 && a < 0xE0000000 && !(a & 3); }
static PPUFunc*& code(u32 a) { return kz_func_table[(a - kz_text_begin) / 4]; }
using Features = std::map<std::string, std::vector<int>>;
struct Peer { std::string name; bool ours = false; Features can; u16 theirs = 0, has = 0; u64 due = 0, wait = 0, second = 0; int in_second = 0; }; // theirs: the id of the list we have from it; has: the id of ours it has
static std::mutex lock; static std::map<int, Peer> peers; static Features mine; static u16 my_id = 0; static int my_number = -1; static std::atomic<int> server_number{ -1 };
static std::atomic<bool> offers{ false }; // something has been offered since the program began: from then on the others are greeted, also to say that it is over
constexpr PeerMessage GREETING{ 'k', 'X', 'p', 1 }; static std::vector<std::pair<PeerMessage, void (*)(int, const unsigned char*, int)>> listeners;
void peers_listen(PeerMessage kind, void (*heard)(int, const unsigned char*, int)) { listeners.push_back({ kind, heard }); }
static u16 new_id() { static std::mt19937 r{ std::random_device{}() }; u16 n; do n = (u16)r(); while (!n || n == my_id); return n; }
void peers_offer(const char* f, int v, bool can) {
    std::lock_guard g(lock); auto& l = mine[f]; const auto i = std::find(l.begin(), l.end(), v); if ((i != l.end()) == can) { if (l.empty()) mine.erase(f); return; } if (can) l.push_back(v), offers = true; else l.erase(i); if (l.empty()) mine.erase(f); my_id = new_id(); for (auto& [n, p] : peers) p.due = 0, p.wait = 500; }
bool peers_can(int n, const char* f, int v) { std::lock_guard g(lock); const auto p = peers.find(n); if (p == peers.end() || !p->second.ours) return false; const auto i = p->second.can.find(f); return i != p->second.can.end() && std::find(i->second.begin(), i->second.end(), v) != i->second.end(); }
static int first() { const int s = server_number; std::lock_guard g(lock); return s < 0 || my_number < 0 ? 1 : my_number - s; } // the match server counts the players from 0, the game from 1; what this player is called there stands in the server's greeting
bool peers_pass(const std::vector<int>& to, const std::string& m) {
    if (to.empty() || m.size() > 400) return false; const int f = first(); int top = 0; for (int t : to) { if (t < f || t - f > 255) return false; top = std::max(top, t - f); } std::string in((size_t)top / 8 + 2, '\0'); in[0] = (char)(top / 8 + 1); for (int t : to) in[1 + (size_t)(t - f) / 8] |= (char)(1 << ((t - f) % 8));
    in += m; std::string b(1, (char)4); b += (char)in.size(); b += (char)(in.size() >> 8); return net_match_send(b + in); }
bool peers_own(const char* d, size_t n) { if (n < 5 || d[0] != 4) return false; const size_t at = 4 + (size_t)(u8)d[3]; if (n < at + 4) return false; bool own = !memcmp(d + at, GREETING.data(), 4); for (auto& [kind, heard] : listeners) own |= !memcmp(d + at, kind.data(), 4); return own; }
static void put16(std::string& s, u16 v) { s += (char)(v >> 8); s += (char)v; }
static std::string greeting(const Peer& p) { // under the lock
    std::string s(GREETING.data(), 4); s += (char)(p.has != my_id); put16(s, my_id); put16(s, p.theirs); size_t n = 0; std::string l; for (auto& [f, vs] : mine) for (int v : vs) if (n < LISTED) { n++; l += (char)f.size(); l += f; put16(l, (u16)v); } s += (char)n; return s + l; }
static void greeted(int from, const u8* d, int n) {
    if (n < 6) return; std::lock_guard g(lock); const auto i = peers.find(from); if (i == peers.end()) return; Peer& p = i->second; const u64 t = ms(); if (t - p.second >= 1000) { p.second = t; p.in_second = 0; } if (++p.in_second > 10) return;
    Features f; const int count = d[5]; int at = 6; if (count > LISTED) return; for (int k = 0; k < count; k++) { if (at >= n) return; const int l = d[at++]; if (!l || l > NAME || at + l + 2 > n) return; std::string s((const char*)d + at, (size_t)l); at += l; for (char c : s) if (c < 33 || c > 126) return; f[s].push_back(d[at] << 8 | d[at + 1]); at += 2; }
    const u16 id = (u16)(d[1] << 8 | d[2]); if (!id) return; if (id != p.theirs) { std::string s; for (auto& [k, vs] : f) for (int v : vs) s += " " + k + ":" + std::to_string(v); kz_log("peers: player %d can%s", from, s.empty() ? " do nothing of ours" : s.c_str()); }
    p.ours = true; p.can = std::move(f); p.theirs = id; p.has = (u16)(d[3] << 8 | d[4]); if (d[0] & 1) p.due = 0; } // it asks: an answer at the next tick
bool peers_took(char* b, int& size, bool look) {
    int at = 0, left = size; bool any = false; struct Found { int from; void (*to)(int, const u8*, int); std::string d; }; std::vector<Found> found; const int f = first();
    while (at + 3 <= left) { const u8* q = (const u8*)b + at; const int len = q[1] | q[2] << 8, all = 3 + (q[0] & 0x80 ? 4 : 0) + len; if (at + all > left) break;
        if (q[0] == 0x19 && len >= 14 && !look) { const int s = q[3] | q[4] << 8; if (server_number.exchange(s) != s) kz_log("peers: this player is number %d for the match server", s); } // RT_MSG_SERVER_CONNECT_ACCEPT_AUX_UDP
        void (*to)(int, const u8*, int) = nullptr; if (offers && q[0] == 3 && len >= 6) { if (!memcmp(q + 5, GREETING.data(), 4)) to = greeted; for (auto& [kind, heard] : listeners) if (!memcmp(q + 5, kind.data(), 4)) to = heard; }
        if (to) { found.push_back({ (q[3] | q[4] << 8) + f, to, std::string((const char*)q + 9, (size_t)len - 6) }); memmove(b + at, b + at + all, (size_t)(left - at - all)); left -= all; any = true; } else at += all; }
    if (!any) return false; if (!look || !left) for (auto& x : found) x.to(x.from, (const u8*)x.d.data(), (int)x.d.size()); size = left; return !left; } // only peeked at and something of the game in it too: it comes again
// Another match, or the same one entered again (another world): nobody knows us any more, and we start anew
void peers_tick() {
    if (!offers) return; // nothing of ours was ever switched on
    const u32 world = ld32(P(WORLD)); const u32 n = ok(world) ? ld32(P(world + 80)) : 0, list = n && n <= 64 ? ld32(P(world + 84)) : 0; std::map<int, std::pair<std::string, bool>> here; int me = -1;
    if (ok(list)) for (u32 i = 0; i < n; i++) { const u32 p = ld32(P(list + i * 4)); if (!ok(p) || P(p + 97)[0]) continue; const int number = (int)ld32(P(p + 84)); if (P(p + 96)[0]) { me = number; continue; } const u32 sent = ld32(P(p + 4)), s = ld32(P(p + 80)); here[number] = { ok(s) && readable(s) ? std::string((const char*)P(s + 16), strnlen((const char*)P(s + 16), 40)) : "", ok(sent) && P(sent + HEADSET)[0] & OURS }; }
    std::vector<std::pair<int, std::string>> out; {
        std::lock_guard g(lock); static u32 was_world; if (world != was_world) { was_world = world; peers.clear(); } my_number = me; if (!my_id) my_id = new_id(); const u64 t = ms();
        for (auto i = peers.begin(); i != peers.end();) { const auto h = here.find(i->first); if (h == here.end() || h->second.first != i->second.name || !h->second.second) i = peers.erase(i); else i++; } // gone, somebody else in its place, or no longer one of ours: what it could do is forgotten
        for (auto& [number, who] : here) { if (!who.second || !offers) continue; Peer& p = peers[number]; if (p.name.empty()) p.name = who.first, p.wait = 500; p.ours = true; if (t < p.due || (p.due && p.has == my_id)) continue; out.push_back({ number, greeting(p) }); p.due = t + p.wait; p.wait = std::min<u64>(p.wait * 2, 4000); } }
    for (auto& [number, m] : out) if (!peers_pass({ number }, m)) { std::lock_guard g(lock); if (const auto i = peers.find(number); i != peers.end()) i->second.due = ms() + 250, i->second.wait = 500; } } // there is no way yet: soon again
static PPUFunc* send_player;
static void sending(PPUContext& ctx, u8* base) { // (player): what of it has changed is marked for the others. Our bit is taken away first, so that the engine finds nothing changed there
    const u32 p = (u32)ctx.r[3], sent = ok(p) ? ld32(P(p + 4)) : 0; if (!offers || !ok(sent) || !P(p + 96)[0] || P(p + 97)[0]) { send_player(ctx, base); return; }
    const u8 was = P(sent + HEADSET)[0]; P(sent + HEADSET)[0] = (u8)(was & ~OURS); send_player(ctx, base); const u8 now = P(sent + HEADSET)[0] |= OURS; if (was & OURS) return;
    PPUContext c = ctx; c.r[1] -= 0x200; c.r[3] = p; c.r[4] = HEADSET; c.r[5] = 0; c.r[6] = now; code(CHANGED)(c, base); }
void peers_init() { if (!getenv("KZ_NET")) return; /* no online play (net.cpp) */ if (ld32(P(SEND_PLAYER)) >> 16 != 0xF821 || !code(SEND_PLAYER) || !code(CHANGED)) { kz_log("peers: %06X is not what it should be: the others are not told what this copy can do", SEND_PLAYER); return; } send_player = code(SEND_PLAYER); code(SEND_PLAYER) = sending; }
