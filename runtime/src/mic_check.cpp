// See mic_check.h.
#include "mic_check.h"
#include "voice_filter.h"
#include "voice_gate.h"
#include <opus.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
void kz_log(const char* f, ...);
static long long ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
MicCheck::Verdict mic_verdict(const std::vector<float>& x) {
    std::vector<float> r; for (size_t i = 0; i + 960 <= x.size(); i += 960) { double e = 0; for (size_t k = 0; k < 960; k++) e += x[i + k] * x[i + k]; r.push_back((float)sqrt(e / 960)); } if (r.empty()) return MicCheck::SILENT; std::sort(r.begin(), r.end());
    const float loud = r[r.size() * 9 / 10], quiet = r[r.size() / 10]; const bool speech = loud > 3 * quiet; kz_log("mic check: loud parts %.1f dB, quiet ones %.1f dB", 20 * log10(loud + 1e-7), 20 * log10(quiet + 1e-7));
    if (loud < .0015f && !speech) return MicCheck::SILENT; if (loud < .0001f) return MicCheck::SILENT; if (!speech) return MicCheck::NOISE; return loud < .01f ? MicCheck::QUIET : MicCheck::GOOD; } // -40 dB: below it even the evening out of loudness (voice_filter.h) does not bring a voice up to the others
static std::vector<float> mic_filtered(const std::vector<float>& x, bool helmet, int volume) {
    int bad; OpusEncoder* e = opus_encoder_create(48000, 1, OPUS_APPLICATION_VOIP, &bad); OpusDecoder* d = opus_decoder_create(48000, 1, &bad); std::vector<float> y; if (e && d) { opus_encoder_ctl(e, OPUS_SET_BITRATE(24000)); opus_encoder_ctl(e, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE)); // as voice.cpp
        VoiceHelghast h; VoiceIsaClose c; for (size_t i = 0; i < x.size(); i += 960) { float f[960]{}, o[960]; for (size_t k = 0; k < 960 && i + k < x.size(); k++) f[k] = x[i + k]; unsigned char p[160]; const int n = opus_encode_float(e, f, 960, p, sizeof p); if (n < 1 || opus_decode_float(d, p, n, o, 960, 0) != 960) memset(o, 0, sizeof o); for (float s : o) y.push_back(std::clamp((helmet ? h(s) : c(s)) * 1.5f * (float)volume / 100, -1.f, 1.f)); } }
    if (e) opus_encoder_destroy(e); if (d) opus_decoder_destroy(d); return y; }
std::vector<float> mic_as_heard(const std::vector<float>& said, bool helmet, int volume) {
    std::vector<float> x = said, z; x.resize((said.size() / VoiceGate::STEP + 1 + VoiceGate::AHEAD) * VoiceGate::STEP); z.resize(x.size()); const auto gate = std::make_unique<VoiceGate>(); // twice: in a match it has heard the room before
    for (int k = 0; k < 2; k++) for (size_t i = 0; i < x.size(); i += VoiceGate::STEP) (*gate)(&x[i], &z[i]); x.assign(z.begin() + VoiceGate::AHEAD * VoiceGate::STEP, z.end()); x.resize(said.size()); return mic_filtered(x, helmet, volume); }
MicCheck::MicCheck(std::filesystem::path u, bool closed) : user(std::move(u)), shut(closed) { now.shut = closed; thread = std::thread([this] { run(); }); }
MicCheck::~MicCheck() { end = true; if (thread.joinable()) thread.join(); }
MicCheck::State MicCheck::state() { std::lock_guard g(lock); return now; }
void MicCheck::next() { want_next = true; shut = false; } void MicCheck::record(bool helmet) { { std::lock_guard g(lock); if (now.phase != LISTENING || (!now.any && !shut)) return; } stop = false; want = helmet ? 2 : 1; shut = false; } void MicCheck::release() { stop = true; }
void MicCheck::play(const std::vector<float>& x) {
    if (!mic_test_files().empty()) { if (const char* e = getenv("KZ_MIC_DUMP")) if (FILE* f = fopen(e, "wb")) { fwrite(x.data(), 4, x.size(), f); fclose(f); } for (int i = 0; i < 100 && !end; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10)); return; } // tests: nothing is heard
    mic_system_play(x, end);
}
void MicCheck::run() {
    { MicSource mic; std::vector<float> x, said; long long again = 0; int helmet = 0; float level = 0; auto set = [&](auto f) { std::lock_guard g(lock); f(now); };
        while (!end) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            if (want_next.exchange(false)) { const auto all = mic_all(); size_t k = 0; while (k < all.size() && all[k].id != mic.now.id) k++; const bool gone = k == all.size(); if (all.size() > 1 || gone) { k = gone ? 0 : (k + 1) % all.size(); voice_settings_change(user, [&](VoiceSettings& s) { s.mic = k ? all[k].id : ""; }); } mic.close(); again = 0; helmet = 0; set([](State& s) { s.verdict = NOTHING_YET; s.phase = LISTENING; }); }
            if (shut) { if (ms() < again) continue; again = ms() + 1000; const std::string id = voice_settings_read(user).mic; const auto all = mic_all(); size_t k = 0; if (!id.empty()) while (k < all.size() && all[k].id != id) k++; const bool there = k < all.size(); mic.now = there ? all[k] : MicInfo{ id, "" }; // which one it would be. Nothing is opened
                set([&](State& s) { s.any = there; s.gone = !there && !id.empty(); s.id = mic.now.id; s.name = mic.now.name; }); if (shut) continue; }
            if (now.shut) { again = 0; set([](State& s) { s.shut = false; }); }
            if (mic.other() && voice_settings_read(user).mic.empty()) { mic.close(); again = ms() + 200; }
            if (!mic.is_open()) { if (ms() < again) continue; again = ms() + 1000; const auto f = mic.open(voice_settings_read(user).mic); x.clear(); set([&](State& s) { s.any = mic.is_open(); s.refused = f == MicSource::REFUSED; s.gone = f == MicSource::GONE; if (s.id != mic.now.id) s.verdict = NOTHING_YET; s.id = mic.now.id; s.name = mic.now.name; s.level = 0; if (!s.any) s.phase = LISTENING; }); if (!mic.is_open()) { helmet = 0; want = 0; continue; } }
            const size_t had = x.size(); if (!mic.read(x)) { mic.close(); helmet = 0; again = ms() + 300; std::fill(said.begin(), said.end(), 0.f); said.clear(); set([](State& s) { s.phase = LISTENING; s.seconds = 0; }); continue; } float top = 0; for (size_t i = had; i < x.size(); i++) top = std::max(top, fabsf(x[i])); level = std::max(top, level * .85f);
            if (const int w = want.exchange(0)) { helmet = w; said.clear(); x.clear(); set([](State& s) { s.phase = RECORDING; s.verdict = NOTHING_YET; }); }
            if (helmet) said.insert(said.end(), x.begin(), x.end()); x.clear(); set([&](State& s) { s.level = std::clamp((20 * log10f(level + 1e-5f) + 60) / 57, 0.f, 1.f); s.seconds = helmet ? (float)said.size() / 48000 : 0; });
            if (helmet && stop && said.size() < 48000 * 3 / 10) { std::fill(said.begin(), said.end(), 0.f); said.clear(); helmet = 0; stop = false; set([](State& s) { s.phase = LISTENING; s.seconds = 0; }); continue; } // only a tap
            if (helmet && (stop || said.size() >= 5 * 48000)) { if (said.size() > 5 * 48000) said.resize(5 * 48000); const auto v = mic_verdict(said); static const char* const words[] = { "?", "good", "quiet", "nothing", "noise" }; kz_log("mic check: %s", words[v]); if (v == GOOD) voice_settings_change(user, [&](VoiceSettings& s) { s.checked = mic.now.id; }); const bool loud = v == GOOD || v == QUIET; set([&](State& s) { s.verdict = v; s.phase = loud ? PLAYING : LISTENING; });
                if (loud) play(mic_as_heard(said, helmet == 2, voice_settings_read(user).volume)); std::fill(said.begin(), said.end(), 0.f); said.clear(); helmet = 0; stop = false; want = 0; x.clear(); mic.read(x); x.clear(); level = 0; set([](State& s) { s.phase = LISTENING; s.seconds = 0; }); }
        } std::fill(said.begin(), said.end(), 0.f); }
}
