// Talking with a controller (voice.cpp). No game and no system in here: tests/voice/test.cpp.
//   The d-pad's up, on every controller: held longer than 0.3 s it talks, and the game does not see it. A shorter press goes on to the game when it is let go. All that the game has on this button (SHOW DIRECTION, the zoom of a sniper
//   rifle) asks only whether it was pressed just now, never whether it is held. When voice may not talk any more meanwhile (a menu, another window), that is the end of it until the button is let go and pressed anew. In between nothing else is touched, and with another direction of the d-pad it is the game's at once.
//   The Steam Deck's back buttons: R4 held talks, L4 held is the radio, both together for a second switch voice on or off. While both are held, and until both are let go, nothing is sent.
//   Steam can give a back button another job, and goes on doing that job. Then a button or key goes down whenever the back button does; from the second time on ours keeps out of it. At the first press nobody knows, so it does nothing either.
#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <vector>
inline std::atomic<bool> pad_back_wanted{ false };                      // the back buttons are to be read (linux/src/steam_hid.cpp, pads.cpp)
inline uint64_t voice_pad_ms() { return (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
// What a controller holds, said again and again by the thread that reads it. When nothing is said for a quarter of a second it is gone (unplugged, empty, asleep): nothing is held then, and after that only what is let go and pressed anew
struct HeldNow { static constexpr uint64_t LOST = 250; std::atomic<unsigned> bits{ 0 }; std::atomic<uint64_t> at{ 0 }; bool lost = true; void say(unsigned b, uint64_t now) { bits = b; at = now; }
    unsigned ask(uint64_t now) { const uint64_t t = at; const unsigned b = bits; if (now > t + LOST) { lost = true; return 0; } if (lost && b) return 0; lost = false; return b; } }; // one thread
inline HeldNow pad_back, voice_up_held;                                 // 1 R4, 2 L4 (linux/src/steam_hid.cpp, pads.cpp); 1: the d-pad's up talks (input.cpp)
inline std::atomic<unsigned> pad_rises[16];                             // how often each button of the controllers went down, in the order of cellPad's two bytes
inline std::atomic<bool> voice_buttons{ false }, voice_takes_up{ false }; // voice.cpp: voice was switched on at some time, before that nothing here is asked; the d-pad's up may talk now

struct VoiceUp { // one controller; asked each time the game reads it
    static constexpr uint64_t HOLD = 300, TAP = 60; enum { IDLE, WAIT, TALK, SPENT, PASS, TAPPED, GAP } is = IDLE; uint64_t since = 0, seen = 0; int reads = 0;
    void gone() { is = PASS; }                                          // unplugged: what is held when it comes back is the game's until it is let go
    bool tick(bool up, bool other, bool wanted, uint64_t now) { // what the game gets
        if (now > seen + 500 && is != IDLE) is = PASS; seen = now;
        if (is == TAPPED) { if (++reads < 3 || now - since < TAP) return true; is = GAP; return false; } // long enough for every reader
        if (is == GAP) is = IDLE;
        if (is == IDLE) { if (!up) return false; is = !wanted || other ? PASS : WAIT; since = now; }
        if (is == WAIT) { if (other || !wanted) is = PASS; else if (!up) { is = TAPPED; since = now; reads = 1; return true; } else if (now - since >= HOLD) is = TALK; }
        if (is == TALK && !wanted) is = SPENT; if ((is == TALK || is == SPENT) && !up) is = IDLE; if (is == PASS) { if (!up) is = IDLE; return up; }
        return false; }
    bool talks(uint64_t now) const { return is == TALK && now <= seen + HeldNow::LOST; } };

struct VoiceBack { // asked every few milliseconds
    static constexpr uint64_t JUDGE = 80, BEFORE = 40, SECOND = 1000; struct Out { int held = 0; bool both = false, toggled = false; int taken = 0; }; // held: 1 talk, 2 radio. taken: once, 1 R4 or 2 L4, when Steam turns out to have it
    void rose(int code, uint64_t now) { seen.push_back({ code, now }); }  // any other button or key went down
    Out tick(unsigned back, uint64_t now) {
        std::erase_if(seen, [&](const Rise& r) { return now - r.at > 400; }); Out o;
        for (int k = 0; k < 2; k++) { One& b = one[k]; const bool d = back >> k & 1; if (d && !b.down) b.at = now, b.judged = false; b.down = d;
            if (d && !b.judged && now - b.at >= JUDGE) { b.judged = true; if (b.judge(seen)) o.taken = k + 1; } }
        const bool r = one[0].down, l = one[1].down; if (!r || !l) pair = false; if (r && l) { if (!mixed) mixed = true, done = false; if (!pair) pair = true, together = now; if (!done && now - together >= SECOND && one[0].free() && one[1].free()) done = o.toggled = true; } else if (!r && !l) mixed = false;
        o.both = mixed; if (!mixed) for (int k = 0; k < 2; k++) if (one[k].down && one[k].judged && one[k].free()) o.held = k + 1; return o; }
private:
    struct Rise { int code; uint64_t at; }; std::vector<Rise> seen; bool mixed = false, pair = false, done = false; uint64_t together = 0;
    struct One { bool down = false, judged = false, proved = false; uint64_t at = 0; int streak = 0; std::vector<int> common; // what went down with each of the last `streak` presses. proved: it has been pressed without
        bool free() const { return proved ? streak < 6 : !streak; }        // in a fight others are pressed all the time, so once it was alone it takes more to say that Steam has it now
        bool judge(const std::vector<Rise>& s) { std::vector<int> with; for (auto& r : s) if (r.at + BEFORE >= at) with.push_back(r.code); const bool was = streak >= 2 && !free(); std::vector<int> both; for (int c : common) if (std::find(with.begin(), with.end(), c) != with.end()) both.push_back(c);
            if (streak && !both.empty()) common = both, streak++; else { proved |= streak || with.empty(); common = with; streak = !with.empty(); } if (with.empty()) proved = true; return !was && streak >= 2 && !free(); } } one[2]; };
