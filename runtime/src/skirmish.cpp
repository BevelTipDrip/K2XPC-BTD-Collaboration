// SKIRMISH with up to 31 bots, sixteen on each side with the player (GitHub issue 191). The page's own script asks for sixteen when it opens, though its list ends at 15, and the game state takes any number; but the function that keeps the teams filled (2DAAB8, every tick of a match)
// stops at sixteen fighters in all, the player among them, and takes a bot out again when there are more. Everything else is made for the 32 of the online game.
// The two functions that call it (2DB4C0, and 2DB590 for the same object seen as its second base class) are only reached through tables, so ours stand in front. With sixteen bots or more wanted and room for a seventeenth fighter they do
// the same steps, except that the count of fighters ends at what the match has room for. Any other match goes the engine's own way.
//
// The rules of a match (WEAPONS, BADGES, BADGE COMBINATIONS). The engine keeps them for Skirmish too, but asks 7D678 first everywhere: "is this the offline match with bots?" (the kind of network, +20 of the network object, is 5), and
// then nothing is locked by rank and nothing is taken out by the match either. The first is right, the second made the choices on our page do nothing (GitHub issue 114). Those functions call each other directly, so we stand
// around them, where tables lead: the four questions of the character page, a fighter's tick (A3118: it equips him when he enters the field) and the match's tick (the bots get their badge there). While one of these asks,
// the kind of network is another one, and the engine's own code obeys the rules. Not for the player's own equipment: with the rules it would lock weapons by rank as well, so his choice is gone over before he gets it.
#include "runtime.h"
#include "services.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>
constexpr u32 GAME = 0x11B0540, BADGES = 0x11F14C0, OFFLINE_BOTS = 5, ONLINE = 4; // GAME: +572 what holds the rules, +576 the player's profile, +592 the network
constexpr u32 FIGHTER = 0xA3118, ASKS[] = { 0xA67700 /* IsWeaponDisabled */, 0xA67624 /* IsAbilityDisabled */, 0xA675E4 /* IsBadgeDisabled */, 0x9E158 /* IsBadgeCombosDisabled */ };
constexpr u32 TICK = 0x2DB4C0, TICK_2 = 0x2DB590, WORLD = 0xEFCF3C, RESOURCES = 0xF2A930, NET = 0xF3B84C, NAME_ISA = 0xBFDD4C, NAME_HGH = 0xBFDD54;
static PPUFunc *tick_orig, *tick_2_orig;
static PPUFunc*& code(u32 f) { return kz_func_table[(f - kz_text_begin) / 4]; }
static bool ok(u32 a) { return a >= 0x10000 && a < 0xE0000000 && !(a & 3); }
static u32 match() { const u32 world = ld32(P(WORLD)), session = ok(world) ? ld32(P(world + 76)) : 0, rules = ok(session) ? ld32(P(session + 60)) : 0; return ok(rules) ? rules : 0; } // +736 most fighters, +748 most bots, +752 the bots' faction: 0 either, 1 ISA, 2 Helghast

struct Calls { // calls functions of the engine; frame + 112 and on is room for what is handed over by its place
    PPUContext& ctx; u8* base; const u64 sp, lr; const u32 frame;
    Calls(PPUContext& c, u8* b) : ctx(c), base(b), sp(c.r[1]), lr(c.lr), frame((u32)c.r[1] - 192) { st64(P(frame), sp); ctx.r[1] = frame; }
    ~Calls() { ctx.r[1] = sp; ctx.lr = lr; }
    u32 operator()(u32 f, u64 a = 0, u64 b = 0, u64 c = 0, u64 d = 0) { ctx.r[3] = a; ctx.r[4] = b; ctx.r[5] = c; ctx.r[6] = d; code(f)(ctx, base); return (u32)ctx.r[3]; }
};
static bool heap(u32 a) { return a >= 0x20000000 && a < 0x40000000 && !(a & 3); } // where the engine's objects and the level's data lie
static u32 rules() { const u32 a = ld32(P(GAME + 572)), r = ok(a) ? ld32(P(a + 60)) : 0; return ok(r) ? r : 0; } // +66 a byte for each weapon, +104 badge combinations, +160 + 80 badge + 20 ability a byte for each ability (1, 2)
static u32 network() { const u32 n = ld32(P(GAME + 592)); return ok(n) ? n : 0; }
static bool offline_bots() { const u32 n = network(); return n && ld32(P(n + 20)) == OFFLINE_BOTS && match(); }
struct AsOnline { u32 kind = 0; AsOnline(bool on = true) { if (on && offline_bots()) { kind = network() + 20; st32(P(kind), ONLINE); } } ~AsOnline() { if (kind) st32(P(kind), OFFLINE_BOTS); } };
static bool ability(u32 badge, u32 which) { const u32 r = rules(); return !badge || badge > 6 || !r || P(r + 160 + badge * 80 + which * 20)[0]; }
// The engine's list of what each badge can carry: +12 how many, +16 {.., badge, .., +20 how many, +24 items}; an item's +12 is its place (1 main, 2 support, 3 always there). A weapon's number is its place among all of them, each counted once.
static u32 badge_list(PPUContext& ctx, u8* base) {
    static u32 list; if (list) return list; const PPUContext keep = ctx; Calls call(ctx, base); const u32 name = call.frame + 112;
    st32(P(name), 0xED83EC); st32(P(name + 8), 2); call(0x11A88, name + 4); const u32 l = call(0x44B118, ld32(P(BADGES)), name); call(0x10BC8, name + 4); ctx = keep; return list = ok(l) ? l : 0;
}
struct Armoury { std::vector<u32> all; std::vector<u32> of(u32 list, u32 badge, u32 place) { // the weapons a badge can choose from, and every weapon once, in the engine's order
        std::vector<u32> r; all.clear(); for (u32 i = 0, n = ld32(P(list + 12)); i < n && i < 64; i++) { const u32 e = ld32(P(list + 16)) + i * 32; for (u32 k = 0, m = ld32(P(e + 20)); k < m && k < 64; k++) { const u32 w = ld32(P(ld32(P(e + 24)) + k * 4)); if (!ok(w)) continue;
            bool had = false; for (u32 a : all) had |= a == w; if (!had) all.push_back(w); if (ld32(P(e + 4)) == badge && ld32(P(w + 12)) == place) r.push_back(w); } } return r; }
    bool on(u32 w) const { const u32 r = rules(); for (size_t i = 0; r && i < all.size(); i++) if (all[i] == w) return P(r + 66 + (u32)i)[0] != 0; return true; } };
static bool weapons_out(u32 list) { Armoury a; a.of(list, 0, 0); for (u32 w : a.all) if (!a.on(w)) return true; return false; }

// RANKS AND UNLOCKS (GitHub issue 144), a row of the setup page, off unless asked for: the ranks, ribbons, medals and unlocks of the online game, and its trophies. All of it is in the engine and only asks for a server or leaves the offline
// match out (7D678). With the option on
// - the three questions "is it locked" and the player's equipment count as online: weapons and badges ask for the rank and the ribbons in the player's profile, where the online game keeps them too;
// - a finished match is booked by the way the engine has for a player who is not signed in (2E0AA8): ribbons from the match's numbers, points with the bonus of the winners, wins, the trophies for wins. Then the game's own pages show it (edit_match_end);
// - the trophies of the map packs, given for the numbers of one round, are looked for once a second; the medals' after every match.
// Weekly honor rank (four trophies) came from the server's comparison with other players. Here it is our own rule: the points of one calendar week, kept in userdata/skirmish_week.txt.
int skirmish_rule(const char* id); // port_menu.cpp
static bool ranks() { return skirmish_rule("ranks") != 0 && offline_bots(); }
static bool on_field; // the player took part since the last booking
static constexpr u32 LOCKS[] = { 0xA67720 /* IsWeaponLocked */, 0xA67740 /* IsAbilityLocked */, 0xA67844 /* IsAbilityComboLocked */ };
static PPUFunc* lock_orig[3]; template <int I> static void lock(PPUContext& ctx, u8* base) { AsOnline rule(ranks()); lock_orig[I](ctx, base); }
static constexpr u32 PROFILE = GAME + 0x240, TROPHIES = GAME + 0x24C, SCORE = 0xA54, WEEK_POINTS[4] = { 500, 1000, 1750, 2500 };
static u32 me() { const u32 world = ld32(P(WORLD)), who = ok(world) ? ld32(P(world + 0x80)) : 0; return ok(who) ? who : 0; } // his numbers are at +AC
static void trophy(Calls& call, const char* name) { static const u32 at = svc_alloc(64, 16); snprintf((char*)P(at), 64, "%s", name); const u32 s = call.frame + 112; call(0x18708, s, at); call(0x9B450, ld32(P(TROPHIES)), s); call(0x10BC8, s); } // the engine leaves one that is there already alone
static u32 week_now() { SYSTEMTIME t; GetLocalTime(&t); FILETIME f; SystemTimeToFileTime(&t, &f); const u64 days = ((u64)f.dwHighDateTime << 32 | f.dwLowDateTime) / 864000000000ull; return (u32)(days / 7); } // 1 January 1601 was a Monday
static void week(Calls& call, u32 points) {
    const auto file = fs_user_root() / "skirmish_week.txt"; u32 w = 0, sum = 0; { std::ifstream f(file); f >> w >> sum; } const u32 now = week_now(); if (w != now) sum = 0; sum += points; { std::ofstream f(file, std::ios::trunc); f << now << " " << sum << "\n"; }
    u32 rank = 0; while (rank < 4 && sum >= WEEK_POINTS[rank]) rank++; const u32 p = ld32(P(PROFILE)); call(0xA61934, p, rank); if (rank > call(0xA61974, p)) call(0xA61958, p, rank);
    for (u32 i = 1; i <= rank; i++) trophy(call, ("OnlineHonorRank" + std::to_string(i)).c_str()); kz_log("skirmish: %u points this week, honor rank %u", sum, rank);
}
bool skirmish_booked(PPUContext& ctx, u8* base) { // the match is over, or the player leaves it; false: nothing to show
    if (!on_field || !ranks()) return false; const u32 who = me(), p = ld32(P(PROFILE)); if (!who || !ok(ld32(P(who + 0xAC))) || !ok(p)) return false; on_field = false;
    const PPUContext keep = ctx; { Calls call(ctx, base); const u32 proc = call(0x2BD520); if (ok(proc)) {
        const u32 table = ld32(P(proc + 0xB4)); if (!table) st32(P(proc + 0xB4), call(0x2C7E78)); // the ranks and their points; only a start with a server hands them to it
        if (ok(ld32(P(proc + 0xB4)))) {
            for (u32 i = 0; i < 24; i++) st32(P(proc + 0x54 + i * 4), 0); st32(P(proc + 0xBC), 0); const u32 before = ld32(P(p + SCORE)), wins = ld32(P(p + 0xACC)); st32(P(who + 0xE4), before); /* what it compares with for "a new rank": else the page of new ranks may come with none, and stay */ call(0x2E0AA8, proc, 0);
            std::string got; for (u32 i = 0; i < 24; i++) if (const u32 n = ld32(P(proc + 0x54 + i * 4)); n) got += " " + std::to_string(i) + ":" + std::to_string(ld32(P(p + 0xA6C + i * 4)));
            const u32 after = ld32(P(p + SCORE)); kz_log("skirmish: the match is booked: %u points, %u in all, %u wins (%+d), new rank %u, ribbons%s", after - before, after, ld32(P(p + 0xACC)), (int)(ld32(P(p + 0xACC)) - wins), ld32(P(proc + 0xBC)), got.empty() ? " none" : got.c_str());
            call(0x9C258); week(call, (s32)(after - before) > 0 ? after - before : 0); }
        else kz_log("skirmish: the ranks are not there, the match is not booked");
        if (!table) st32(P(proc + 0xB4), 0); } }
    ctx = keep; return true;
}
static void round_trophies(PPUContext& ctx, u8* base) { // the engine looks when one of the numbers changes, but not offline
    static u64 last; const u64 now = GetTickCount64(); if (now - last < 1000) return; last = now; if (!ranks()) return; const u32 who = me(), info = who ? ld32(P(who + 0xAC)) : 0, level = ld32(P(ld32(P(WORLD)) + 0x210)), sys = ld32(P(TROPHIES)); if (!ok(info) || !ok(level) || !ok(sys)) return;
#ifndef K2XPC_GUI
    if (static const char* const test = getenv("KZ_RANK_TEST"); test) for (const char* t = test; *t;) { char* e; const u32 id = strtoul(t, &e, 0); if (*e != '=') break; const u32 v = strtoul(e + 1, &e, 0); const u32 p = ld32(P(PROFILE)); if (id < 64) st32(P(info + 0x4C + id * 4), v); else if (static u32 done; id >= 100 ? id < 124 && !(done >> (id - 100) & 1) : id == 99 && !(done >> 31)) done |= id == 99 ? 1u << 31 : 1u << (id - 100), st32(P(p + (id == 99 ? SCORE : 0xA6C + (id - 100) * 4)), v); t = *e ? e + 1 : e; } // tests: "8=12,5=1" are twelve kills and a match won; 99 the points and 100 on the ribbons of the career so far
#endif
    AsOnline rule; Calls call(ctx, base); for (u32 n : { 0x1C, 0x22, 0x23, 0x25, 0x26, 0x27 }) call(0x9C438, who, n); call(0x9C928, who);
    const u32 map = ld32(P(level + 0x4C)), want = ld32(P(sys + 0x48)); if ((map != 5 && map != 6) || !ok(want)) return; static const u32 at = svc_alloc(64, 16); snprintf((char*)P(at), 64, "%s", map == 5 ? "HGH_VC1_FlameThrower" : "HGH_Boltgun");
    const u32 s = call.frame + 112; call(0x18708, s, at); const s32 kills = (s32)(call(0x9CAA8, info, 0, s) - call(0x9CAA8, info, 4, s)); call(0x10BC8, s); const u32 t = want + (map == 5 ? 0xE8 : 0xF8);
    if (kills >= (s32)ld32(P(t))) trophy(call, map == 5 ? "DLCMap5FlamethrowerKills1" : "DLCMap6BoltgunKills1"); if (kills >= (s32)ld32(P(t + 4))) trophy(call, map == 5 ? "DLCMap5FlamethrowerKills2" : "DLCMap6BoltgunKills2");
}

// A fighter enters the field: +180 / +184 are his badges, +188 / +192 the numbers of his two weapons; the player's come from his profile (+364 ..), which gets back what it had.
static PPUFunc* fighter_orig;
// The bots know how to use a gun by the name its bullets have for them (+6C of the ejector), and have a list of those they know (WP_ONLINE_MP_BOT_..). Every gun of a match is in it but the M224-A1: its name, gun_assault_rifle, is not, so that a bot
// put it away for the pistol within a second. It never showed on the console, whose bots only ever got the first weapon of their badge. Here it gets the name of the other machine gun, the StA-3, which they know from near and from far.
static void guns_known(PPUContext& ctx, u8* base) { // before anybody is given his weapons: a gun reads its name when it is made
    static const u32 text = svc_alloc(32, 16); const PPUContext keep = ctx; Calls call(ctx, base); const u32 name = call.frame + 112; memcpy(P(text), "ISA_M1_LMG", 11); call(0x18708, name, text);
    const u32 item = call(0x672BE8, 0xEEDF70, name) /* as A1D10 finds what a fighter is given */, gun = heap(item) && ld32(P(item)) == 0xF885D4 ? ld32(P(item + 0xB0)) : 0, bullets = heap(gun) ? ld32(P(gun + 0x1D8)) : 0; call(0x10BC8, name);
    if (heap(bullets) && ld32(P(bullets)) == 0xF9240C) if (const u32 had = ld32(P(bullets + 0x6C)); heap(had) && !strcmp((const char*)P(had + 16), "gun_assault_rifle")) {
        memcpy(P(text), "sta3_lmg", 9); call(0x18708, name, text); st32(P(bullets + 0x6C), ld32(P(name))); kz_log("skirmish: the bots know the M224-A1 now"); } // (the old text belongs to the level's data and is not given back)
    ctx = keep;
}
static void fighter(PPUContext& ctx, u8* base) {
    const u32 self = (u32)ctx.r[3]; const bool enters = ld32(P(self + 152)) == 1 && ld32(P(self + 268)) == 1 && offline_bots(); const u32 list = enters ? badge_list(ctx, base) : 0;
    if (!list) { fighter_orig(ctx, base); return; } guns_known(ctx, base);
    if (P(self + 97)[0]) { AsOnline rule(weapons_out(list)); fighter_orig(ctx, base);
#ifndef K2XPC_GUI
        kz_log("skirmish: a bot enters with badges %d %d, weapons %d %d", ld32(P(self + 180)), ld32(P(self + 184)), ld32(P(self + 188)), ld32(P(self + 192)));
#endif
        return; } // a bot: the first weapon of his badge that is left; none: the pistol
    const u32 mine = ld32(P(GAME + 576)) + 364; u32 had[4]; for (u32 i = 0; i < 4; i++) had[i] = ld32(P(mine + i * 4)); u32 got[4] = { had[0], had[1], had[2], had[3] };
    if (!ability(got[0], 1)) got[0] = 0, got[2] = got[3] = 0;
    if (got[1] != got[0] && (!P(rules() + 104)[0] || !ability(got[1], 2) || !got[0])) got[1] = got[0];
    if (!ability(got[1], 2)) got[1] = 0;
    Armoury a; for (u32 i = 0; i < 2; i++) { const auto w = a.of(list, got[0], i + 1); if (w.empty() || got[2 + i] >= w.size() || a.on(w[got[2 + i]])) continue; u32 k = 0; while (k < w.size() && !a.on(w[k])) k++; got[2 + i] = k < w.size() ? k : ~0u; }
    for (u32 i = 0; i < 4; i++) if (got[i] != had[i]) st32(P(mine + i * 4), got[i]);
    on_field = true; { AsOnline rule(ranks()); fighter_orig(ctx, base); }
    for (u32 i = 0; i < 4; i++) if (got[i] != had[i]) st32(P(mine + i * 4), had[i]);
#ifndef K2XPC_GUI
    kz_log("skirmish: the player enters with badges %d %d, weapons %d %d (chosen: %d %d, %d %d)", got[0], got[1], got[2], got[3], had[0], had[1], had[2], had[3]);
#endif
}
// The bots choose among all six badges when they join. One that the match takes out becomes one that is left, each in turn on both sides; with none left they are plain soldiers.
static void bots_badges(PPUContext& ctx, u8* base) {
    if (!offline_bots()) return; std::vector<u32> left; for (u32 b = 1; b <= 6; b++) if (ability(b, 1)) left.push_back(b); if (left.size() == 6) return;
    Calls call(ctx, base); const u32 list = call(0x2520B8, ld32(P(WORLD))); u32 k = 0;
    for (u32 i = 0, n = ld32(P(list)); i < n; i++) { const u32 who = ld32(P(ld32(P(list + 4)) + i * 4)); if (!ok(who) || !P(who + 97)[0]) continue; const u32 b = ld32(P(who + 180)), turn = k++; if (b - 1 >= 6 || ability(b, 1)) continue; const u32 to = left.empty() ? 0 : left[turn / 2 % left.size()]; st32(P(who + 180), to); st32(P(who + 184), to); }
}
#ifndef K2XPC_GUI
static void bots_hands(PPUContext& ctx, u8* base) { // tests, KZ_BOT_LOG=1: every second what the fighters carry (guns: the resource, in the gun/in reserve), * in the hands
    static const bool log = getenv("KZ_BOT_LOG") != nullptr; static u64 last; if (!log || !offline_bots() || GetTickCount64() - last < 1000) return; last = GetTickCount64(); const PPUContext keep = ctx; Calls call(ctx, base); const u32 list = call(0x2520B8, ld32(P(WORLD))); std::string s; char b[64];
    for (u32 i = 0, n = ld32(P(list)); i < n; i++) { const u32 who = ld32(P(ld32(P(list + 4)) + i * 4)), body = ok(who) ? ld32(P(who + 0x58)) : 0; if (!heap(body)) continue; s += P(who + 97)[0] ? " |" : " | me"; const u32 hand = ld32(P(body + 0x3FC)), its = ld32(P(body + 1012));
        for (u32 k = 0, m = ld32(P(body + 1008)); k < m && k < 16 && ok(its); k++) { const u32 it = ld32(P(its + k * 4)); if (!heap(it)) continue; const u32 f = ld32(P(ld32(P(ld32(P(it)) + 536)))), a = f == 0x19B5B0 ? ld32(P(it + 0x1A4)) : 0, am = ok(a) ? ld32(P(a + 0x118)) : 0; snprintf(b, 64, " %s%X", it == hand ? "*" : "", ld32(P(it + 0xC4)) & 0xFFFFFF); s += b; if (ok(am)) { snprintf(b, 64, ":%d/%d", (int)ld32(P(am + 0x10)), (int)ld32(P(am + 0xC))); s += b; } } }
    ctx = keep; kz_log("skirmish: carried%s", s.c_str());
}
#else
static void bots_hands(PPUContext&, u8*) {}
#endif
static PPUFunc* ask_orig[4]; template <int I> static void ask(PPUContext& ctx, u8* base) { AsOnline rule; ask_orig[I](ctx, base); }

static void ticked(PPUContext& ctx, u8* base, u32 self, PPUFunc* orig) {
    const u32 rules = match(); const int most = rules ? (int)ld32(P(rules + 748)) : 0, room = rules ? (int)ld32(P(rules + 736)) : 0; if (most < 16 || most > 31 || room < 17 || room > 32) { orig(ctx, base); return; }
    const u64 sp = ctx.r[1], lr = ctx.lr; const u32 frame = (u32)sp - 192; st64(P(frame), sp); ctx.r[1] = frame; // room for what is handed over by its place: +112 and on
    auto call = [&](u32 f, u64 a = 0, u64 b = 0, u64 c = 0, u64 d = 0) { ctx.r[3] = a; ctx.r[4] = b; ctx.r[5] = c; ctx.r[6] = d; code(f)(ctx, base); return (u32)ctx.r[3]; };
    auto method = [&](u32 of, u32 slot) { return call(ld32(P(ld32(P(ld32(P(of)) + slot)))), of); };
    call(0x2DB1D0, self);
    if (ld32(P(ld32(P(ld32(P(ld32(P(WORLD)) + 76)) + 20)) + 8)) == 2) {
        call(0x2DAF58, self);
        if ((s32)method(ld32(P(NET)), 12) >= (s32)ld32(P(self + 44))) { const u32 net = ld32(P(NET)); st16(P(frame + 112), 30); st16(P(frame + 114), 4); const u32 to = call(0x6719C0, net); call(0x67DB20, net, frame + 112, to, 0); }
        call(0x2DAE30, self);
    }
    if (call(0x68E4D8, ld32(P(NET)))) { // this machine runs the match
        u32 side[2]; const u32 names[2] = { NAME_ISA, NAME_HGH }; for (int i = 0; i < 2; i++) { call(0x18708, frame + 112, names[i]); side[i] = call(0x588688, ld32(P(RESOURCES)), frame + 112); call(0x10BC8, frame + 112); }
        const u32 list = call(0x2520B8, ld32(P(WORLD))); int all[2] = {}, bots[2] = {}; // {how many, who}
        auto count = [&] { all[0] = all[1] = bots[0] = bots[1] = 0; for (u32 i = 0, n = ld32(P(list)); i < n; i++) { const u32 who = ld32(P(ld32(P(list + 4)) + i * 4)), of = ok(who) ? ld32(P(who + 100)) : 0; if (!of) continue; const int s = call(0x571DA8, of, side[0]) ? 0 : call(0x571DA8, of, side[1]) ? 1 : -1; if (s >= 0) { all[s]++; bots[s] += P(who + 97)[0] != 0; } } };
        count(); const u32 want = ld32(P(rules + 752)); const bool even = want || std::abs(all[0] - all[1]) <= 1;
        const int b = bots[0] + bots[1], n = all[0] + all[1], big = all[0] > all[1] ? 0 : 1;
        if (n < 16) call(0x2DAAB8, self);                                                                                  // as ever: fills up, and takes one from the larger side
        else if (!even || b > most || n > room) { if (bots[big] || bots[!big]) call(0x2DA740, self, side[bots[big] ? big : !big]); } // one leaves; the smaller side gets another at the next tick
        else if (b < most && n < room) call(0x2DA340, self, side[want == 1 ? 0 : want == 2 ? 1 : all[0] <= all[1] ? 0 : 1]); // the sixteenth and on
#ifndef K2XPC_GUI
        static int was = -1; if (const int now = bots[0] * 1000000 + bots[1] * 10000 + all[0] * 100 + all[1]; now != was) { was = now; kz_log("skirmish: %d and %d bots among %d ISA and %d Helghast", bots[0], bots[1], all[0], all[1]); }
#endif
    }
    ctx.r[1] = sp; ctx.lr = lr;
}
static void tick(PPUContext& ctx, u8* base) { ticked(ctx, base, (u32)ctx.r[3], tick_orig); bots_hands(ctx, base); bots_badges(ctx, base); round_trophies(ctx, base); }
static void tick_2(PPUContext& ctx, u8* base) { ticked(ctx, base, (u32)ctx.r[3] - 4, tick_2_orig); bots_hands(ctx, base); bots_badges(ctx, base); round_trophies(ctx, base); }
void skirmish_init() {
    if (ld32(P(TICK)) != 0xF821FF71 || ld32(P(TICK_2)) != 0xF821FF71 || !code(TICK) || !code(TICK_2)) { kz_log("skirmish: %06X is not what it should be: 15 bots at most", TICK); return; }
    if (ld32(P(FIGHTER)) == 0xF821FEC1 && code(FIGHTER)) { fighter_orig = code(FIGHTER); code(FIGHTER) = fighter; PPUFunc* const with[4] = { ask<0>, ask<1>, ask<2>, ask<3> }; for (int i = 0; i < 4; i++) {
#ifndef K2XPC_GUI
        if (getenv("KZ_SKIRMISH_PAGE_FREE")) break; // tests: the page lets one choose anything, the spawn has to sort it out
#endif
        ask_orig[i] = code(ASKS[i]); code(ASKS[i]) = with[i]; } } else kz_log("skirmish: %06X is not what it should be: the match's weapons and badges stay", FIGHTER);
    PPUFunc* const locks[3] = { lock<0>, lock<1>, lock<2> }; for (int i = 0; i < 3; i++) if (code(LOCKS[i])) { lock_orig[i] = code(LOCKS[i]); code(LOCKS[i]) = locks[i]; } else kz_log("skirmish: %06X is not there, RANKS AND UNLOCKS locks nothing", LOCKS[i]);
    tick_orig = code(TICK); code(TICK) = tick; tick_2_orig = code(TICK_2); code(TICK_2) = tick_2;
}
