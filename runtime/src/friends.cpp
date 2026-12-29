#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "friends.h"
#include <windows.h>
#include "files.h"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iterator>

namespace fs = std::filesystem;
static bool same(const std::string& a, const std::string& b) { return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return tolower((uint8_t)x) == tolower((uint8_t)y); }); }
static bool good_name(const std::string& s) { return s.size() >= 3 && s.size() <= 16 && std::all_of(s.begin(), s.end(), [](char c) { return isalnum((uint8_t)c) || c == '-' || c == '_'; }); }
static bool good_mark(const std::string& s) { if (s.empty()) return true; if (s.size() != 9 || s[4] != '-') return false; for (size_t i = 0; i < 9; i++) if (i != 4 && !isxdigit((uint8_t)s[i])) return false; return true; }
template <class L> static auto find(L& l, const std::string& name) { return std::find_if(l.begin(), l.end(), [&](auto& f) { return same(f.name, name); }); }

// ---- the file: JSON. Names and marks are plain characters, so a text with an escape in it is no name of ours and is only passed over
namespace {
struct FriendsText {
    const std::string& t; size_t i = 0; int deep = 0;
    char next() { while (i < t.size() && strchr(" \t\r\n", t[i]) && t[i]) i++; return i < t.size() ? t[i] : 0; }
    bool is(char c) { if (next() != c || !c) return false; i++; return true; }
    bool text(std::string& s) { s.clear(); if (!is('"')) return false; while (i < t.size() && t[i] != '"') { if ((uint8_t)t[i] < 0x20) return false; if (t[i] == '\\') s += t[i++]; if (i < t.size()) s += t[i++]; } return i++ < t.size(); }
    template <class F> bool object(F field) { if (!is('{') || ++deep > 16) return false; if (is('}')) return deep--, true; std::string k; do if (!text(k) || !is(':') || !field(k)) return false; while (is(',')); deep--; return is('}'); }
    template <class F> bool list(F item) { if (!is('[') || ++deep > 16) return false; if (is(']')) return deep--, true; do if (!item()) return false; while (is(',')); deep--; return is(']'); }
    bool number(long long& v) { next(); const size_t from = i; while (i < t.size() && (isalnum((uint8_t)t[i]) || strchr("+-.", t[i])) && t[i]) i++; if (i == from) return false; v = atoll(t.substr(from, i - from).c_str()); return true; } // also true, false, null
    bool skip() { std::string s; long long v; const char c = next(); return c == '"' ? text(s) : c == '{' ? object([&](auto&) { return skip(); }) : c == '[' ? list([&] { return skip(); }) : number(v); }
};
}
static bool parse(const std::string& t, Friends& f) {
    FriendsText r{ t };
    auto player = [&](std::string& name, std::string& mark, long long& when) { return r.object([&](const std::string& k) { return k == "name" ? r.text(name) : k == "mark" ? r.text(mark) : k == "when" ? r.number(when) : r.skip(); }); };
    auto players = [&](auto& l, size_t most) { return r.list([&] { std::string name, mark; long long when = 0; if (!player(name, mark, when)) return false; if (!good_mark(mark)) mark.clear();
        if (good_name(name) && l.size() < most && find(l, name) == l.end()) { l.push_back({}); l.back().name = name; l.back().mark = mark; if constexpr (requires { l.back().when; }) l.back().when = when; } return true; }); };
    return r.object([&](const std::string& k) { return k == "friends" ? players(f.friends, kMaxFriends) : k == "blocked" ? players(f.blocked, kMaxBlocked) : k == "met" ? players(f.met, kMaxMet) : r.skip(); }) && !r.next();
}
static Friends read(const fs::path& user, std::string* wrong, bool* busy = nullptr) { // busy: it is there and cannot be opened now, so nobody knows what is in it
    Friends f; std::string t; if (wrong) wrong->clear(); const fs::path p = user / "friends.json";
    const files_json::Got got = files_json::slurp(p, t, 1 << 20); if (got == files_json::Got::missing || (got == files_json::Got::yes && parse(t, f))) return f;
    if (busy) *busy = got == files_json::Got::no; if (wrong) *wrong = "The list of friends could not be read: it starts empty."; return {};
}
static std::string write(const fs::path& user, const Friends& f) {
    std::string t = "{\n  \"version\": 1"; auto put = [&](const char* name, auto& l) { t += std::string(",\n  \"") + name + "\": ["; bool first = true;
        for (auto& x : l) { t += (first ? "\n    " : ",\n    ") + std::string("{ \"name\": \"") + x.name + "\", \"mark\": \"" + x.mark + "\""; if constexpr (requires { x.when; }) t += ", \"when\": " + std::to_string(x.when); t += " }"; first = false; } t += first ? "]" : "\n  ]"; };
    put("friends", f.friends); put("blocked", f.blocked); put("met", f.met); t += "\n}\n";
    return files_json::replace(user / "friends.json", t) ? "" : "The list of friends could not be saved.";
}
Friends friends_read(const fs::path& user, std::string* wrong) { return read(user, wrong); } // the file is always whole
// The launcher and one or two games may change it at the same moment: one after the other
template <class F> static std::string change(const fs::path& user, const std::string& name, F make) {
    if (!good_name(name)) return "A player's name has 3 to 16 letters, digits, - or _."; files_json::FileLock alone(user / "friends.json"); if (!alone) return "The list of friends is being used by another program. Try again in a moment."; std::string wrong; bool busy = false; Friends f = read(user, &wrong, &busy); if (busy) return "The list of friends cannot be opened now. Try again in a moment.";
    if (!wrong.empty()) { std::error_code ec; fs::copy_file(user / "friends.json", user / "friends.json.bad", fs::copy_options::overwrite_existing, ec); }
    bool same_as_before = false; const std::string no = make(f, same_as_before); return !no.empty() || same_as_before ? no : write(user, f);
}
template <class A, class B> static std::string move_to(A& to, B& from, Friends& f, size_t most, const std::string& name, const std::string& mark, bool& nothing, const char* full) {
    std::string m = good_mark(mark) ? mark : ""; if (auto i = find(f.met, name); i != f.met.end()) { if (m.empty()) m = i->mark; f.met.erase(i); }
    if (auto i = find(from, name); i != from.end()) { if (m.empty()) m = i->mark; from.erase(i); }
    if (auto i = find(to, name); i != to.end()) { nothing = m.empty() || i->mark == m; i->mark = m.empty() ? i->mark : m; return {}; }
    if (to.size() >= most) return full; to.push_back({ name, m }); return {};
}
std::string friends_add(const fs::path& user, const std::string& name, const std::string& mark) {
    return change(user, name, [&](Friends& f, bool& nothing) { return move_to(f.friends, f.blocked, f, kMaxFriends, name, mark, nothing, "The list is full: it holds 100 friends. Remove one first."); }); }
std::string friends_block(const fs::path& user, const std::string& name, const std::string& mark) {
    return change(user, name, [&](Friends& f, bool& nothing) { return move_to(f.blocked, f.friends, f, kMaxBlocked, name, mark, nothing, "The list is full: it holds 100 blocked players. Unblock one first."); }); }
std::string friends_remove(const fs::path& user, const std::string& name) {
    return change(user, name, [&](Friends& f, bool&) -> std::string { auto i = find(f.friends, name); if (i == f.friends.end()) return name + " is not in your list of friends."; f.friends.erase(i); return {}; }); }
std::string friends_unblock(const fs::path& user, const std::string& name) {
    return change(user, name, [&](Friends& f, bool&) -> std::string { auto i = find(f.blocked, name); if (i == f.blocked.end()) return name + " is not blocked."; f.blocked.erase(i); return {}; }); }
std::string friends_met(const fs::path& user, std::vector<std::pair<std::string, std::string>> all) {
    std::erase_if(all, [](auto& x) { return !good_name(x.first); }); if (all.empty()) return {};
    return change(user, all[0].first, [&](Friends& f, bool& nothing) -> std::string {
        nothing = true; for (auto& [name, mark] : all) { if (find(f.friends, name) != f.friends.end() || find(f.blocked, name) != f.blocked.end()) continue; nothing = false;
            PlayerMet p{ name, good_mark(mark) ? mark : "", (long long)time(nullptr) }; if (auto i = find(f.met, name); i != f.met.end()) { if (p.mark.empty()) p.mark = i->mark; f.met.erase(i); }
            f.met.insert(f.met.begin(), p); } if (f.met.size() > kMaxMet) f.met.resize(kMaxMet); return {}; }); }
std::string friends_met(const fs::path& user, const std::string& name, const std::string& mark) { return good_name(name) ? friends_met(user, { { name, mark } }) : "A player's name has 3 to 16 letters, digits, - or _."; }
