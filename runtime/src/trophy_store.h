// Trophy definitions from the disc and local progress. Independent of guest memory, so tests can use it directly.
#pragma once
#include "trophy.h"
#include <filesystem>
#include <map>
struct Trophy { char grade = 'B'; int platinum = -1; bool hidden = false; std::string name, detail; long long when = 0; }; // when: Unix time of unlocking, 0 = locked
class TrophyStore {
public:
    bool load(const std::filesystem::path& trp, const std::filesystem::path& progress);
    enum class Unlock { ok, already, unknown, is_platinum, not_saved };
    Unlock unlock(int id, long long now, int& platinum); // platinum: id of a platinum trophy completed by this one, or -1
    Unlock mark(int id, long long now, int& platinum);   // the same without writing the file: save() does that, on another thread (trophy.cpp)
    bool save() const;
    struct Text { std::string name, detail; }; std::map<int, Text> texts(int language) const; // language: the console's number of it, the xx of TROP_xx.SFM. Empty: the set does not have it
    const std::map<int, Trophy>& all() const { return t_; }
    std::vector<unsigned char> icon(int id) const;
private:
    bool file(const char* name, std::vector<unsigned char>& out) const;
    std::filesystem::path trp_, progress_; std::map<int, Trophy> t_;
};
