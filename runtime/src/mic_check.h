// The launcher's page CHECK YOUR MIC (launcher_online.cpp): speak, and hear yourself as the others would.
#pragma once
#include "mic.h"
#include <atomic>
#include <mutex>
#include <thread>
struct MicCheck {                                                       // the page. What was spoken stays in memory and goes with it
    enum Phase { LISTENING, RECORDING, PLAYING }; enum Verdict { NOTHING_YET, GOOD, QUIET, SILENT, NOISE };
    struct State { std::string name, id; bool any = false, refused = false, gone = false, shut = false; float level = 0, seconds = 0; Phase phase = LISTENING; Verdict verdict = NOTHING_YET; };
    explicit MicCheck(std::filesystem::path user, bool shut = false); ~MicCheck(); State state(); /* shut: it only says which microphone it would be, and opens it at the first record or next: for a page that the player did not choose */ void next(); void record(bool helmet); void release(); // release: heard back at once, as the others would; less than 0.3 s was only a tap, and nothing of it is kept
private:
    void run(); void play(const std::vector<float>& x); std::filesystem::path user; std::mutex lock; State now; std::atomic<bool> end{ false }, want_next{ false }, stop{ false }, shut; std::atomic<int> want{ 0 }; std::thread thread; };
MicCheck::Verdict mic_verdict(const std::vector<float>& x);             // measured: how loud the loud parts are, and how far above the quiet ones
std::vector<float> mic_as_heard(const std::vector<float>& x, bool helmet, int volume); // through Opus and the sound of the side, as somebody beside the player hears it
