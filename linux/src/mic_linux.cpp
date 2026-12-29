// Linux' part of the microphone (runtime/src/mic.h): SDL's recording devices (PipeWire, PulseAudio or ALSA), which SDL also converts to 48 kHz and one channel.
// SDL's numbers for devices are new at every start, so a microphone is known by its name. Two with the same name are "name#1" and "name#2" as long as both are there:
// when one goes, the other is not taken for it, as it has another name then.
// One that is unplugged goes on giving silence (SDL_audio.c, "zombie"), but it leaves SDL's list at once: read() looks there twice a second.
#include "../../runtime/src/mic.h"
#include "sdl_start.h"
#include <algorithm>
#include <map>
#include <mutex>
#include <set>
#include <thread>
void kz_log(const char* f, ...);
const char* const mic_system_refused = "THIS SYSTEM DOES NOT LET K2XPC USE THE MICROPHONE. YOU STILL HEAR THE OTHERS";
// With PulseAudio SDL can take the wrong device out of its list when one is unplugged (it looks for the number alone, and speakers have the same ones), so one that is gone stays there. It is found out when it does not open or stops: then it no longer counts beside another of its name
static std::mutex lock; static std::set<SDL_AudioDeviceID> stopped; static std::map<SDL_AudioDeviceID, bool> stuck; // stuck: being closed; true: nothing came from it any more, so that can last
struct Listed { SDL_AudioDeviceID d; MicInfo m; };
static std::vector<Listed> listed() { // the default one first
    std::vector<Listed> v; if (!sdl_start(SDL_INIT_AUDIO)) return v; int n = 0; SDL_AudioDeviceID* const all = SDL_GetAudioRecordingDevices(&n); std::vector<SDL_AudioDeviceID> ids(all, all + (all ? n : 0)); SDL_free(all); std::sort(ids.begin(), ids.end()); std::map<std::string, std::vector<SDL_AudioDeviceID>> same;
    for (const SDL_AudioDeviceID d : ids) if (const char* s = SDL_GetAudioDeviceName(d)) same[s].push_back(d);
    { std::lock_guard g(lock); for (auto& [name, l] : same) if (std::any_of(l.begin(), l.end(), [](SDL_AudioDeviceID d) { return !stopped.contains(d); })) std::erase_if(l, [](SDL_AudioDeviceID d) { return stopped.contains(d); }); }
    for (auto& [name, l] : same) for (size_t k = 0; k < l.size(); k++) v.push_back({ l[k], { l.size() > 1 ? name + "#" + std::to_string(k + 1) : name, name } });
    std::sort(v.begin(), v.end(), [](const Listed& a, const Listed& b) { return a.d < b.d; });
    if (const char* s = SDL_GetAudioDeviceName(SDL_AUDIO_DEVICE_DEFAULT_RECORDING)) { const std::string first = s; std::stable_partition(v.begin(), v.end(), [&](const Listed& l) { return l.m.name == first; }); } return v; }
static bool there(SDL_AudioDeviceID d) { int n = 0; SDL_AudioDeviceID* const all = SDL_GetAudioRecordingDevices(&n); const bool r = std::find(all, all + (all ? n : 0), d) != all + (all ? n : 0); SDL_free(all); return r; }
std::vector<MicInfo> mic_system_all() { std::vector<MicInfo> v; for (auto& l : listed()) v.push_back(l.m); return v; }

struct MicSystem::Own { std::string first; Uint64 looked = 0; };
static std::string first_name() { const char* s = sdl_start(SDL_INIT_AUDIO) ? SDL_GetAudioDeviceName(SDL_AUDIO_DEVICE_DEFAULT_RECORDING) : nullptr; return s ? s : ""; }
MicSystem::MicSystem() : own(std::make_unique<Own>()) { own->first = first_name(); own->looked = SDL_GetTicks(); }
MicSystem::~MicSystem() = default;
bool MicSystem::other() { if (SDL_GetTicks() - own->looked < 500) return false; own->looked = SDL_GetTicks(); const std::string now = first_name(); if (now == own->first) return false; own->first = now; return !now.empty(); }

// Closing can wait for ever, when nothing comes any more (PulseAudio: SDL waits for its next piece of sound first), and nobody can tell that beforehand. So each is closed aside, and left alone until that is done
static void close_aside(SDL_AudioStream* s, SDL_AudioDeviceID d, bool silent) { { std::lock_guard g(lock); stuck[d] = silent; } std::thread([s, d] { SDL_DestroyAudioStream(s); std::lock_guard g(lock); stuck.erase(d); }).detach(); }
static bool is_stuck(SDL_AudioDeviceID d) { for (int k = 0;; k++) { { std::lock_guard g(lock); const auto i = stuck.find(d); if (i == stuck.end()) return false; if (i->second || k >= 100) return true; } SDL_Delay(5); } } // one that was just closed is waited for

static bool take(SDL_AudioStream* s, std::vector<float>& to, size_t& got) { // false: SDL reports a fault
    for (got = 0;;) { const int n = SDL_GetAudioStreamAvailable(s) / 4; if (n < 0) return false; if (!n) return true; const size_t at = to.size(); to.resize(at + (size_t)n); const int r = SDL_GetAudioStreamData(s, &to[at], n * 4); to.resize(at + (size_t)std::max(0, r / 4)); if (r <= 0) return !r; got += (size_t)r / 4; } }
struct LinuxMic final : MicDevice {
    SDL_AudioStream* s = nullptr; SDL_AudioDeviceID d = 0; Uint64 looked = 0, last = 0; std::vector<float> begun; ~LinuxMic() override { if (s) close_aside(s, d, SDL_GetTicks() - last > 500); }
    bool read(std::vector<float>& to) override {
        to.insert(to.end(), begun.begin(), begun.end()); begun.clear(); const Uint64 t = SDL_GetTicks(); if (t - looked >= 500) { looked = t; if (!there(d)) return false; }
        size_t got; const bool ok = take(s, to, got); if (got) last = t; if (ok && t - last < 3000) return true; std::lock_guard g(lock); stopped.insert(d); return false; } }; // three seconds without a sound, not even silence: it is no longer connected
std::unique_ptr<MicDevice> mic_system_open(const MicInfo& m, bool& refused) {
    const auto all = listed(); const auto i = std::find_if(all.begin(), all.end(), [&](const Listed& l) { return l.m.id == m.id; }); if (i == all.end()) return nullptr;
    if (is_stuck(i->d)) { refused = true; return nullptr; } auto o = std::make_unique<LinuxMic>(); o->d = i->d; const SDL_AudioSpec want{ SDL_AUDIO_F32, 1, 48000 }; std::string why; o->s = SDL_OpenAudioDeviceStream(i->d, &want, nullptr, nullptr);
    if (!o->s || !SDL_ResumeAudioStreamDevice(o->s)) why = SDL_GetError();
    else { // PipeWire and PulseAudio say yes at first also where they then connect nothing: it is open once something has come
        const Uint64 t = SDL_GetTicks(); size_t got = 0; while (!got && take(o->s, o->begun, got) && SDL_GetTicks() - t < 2000) if (!got) SDL_Delay(5); if (got) { o->looked = o->last = SDL_GetTicks(); return o; } why = "nothing comes from it"; }
    { std::lock_guard g(lock); stopped.insert(i->d); } refused = there(i->d); static std::string told; if (told != why) { told = why; kz_log("voice: the microphone \"%s\" cannot be opened (%s)", m.name.c_str(), why.c_str()); } return nullptr; }

void mic_system_play(const std::vector<float>& x, const std::atomic<bool>& end) {
    const SDL_AudioSpec have{ SDL_AUDIO_F32, 1, 48000 }; SDL_AudioStream* const s = sdl_start(SDL_INIT_AUDIO) ? SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &have, nullptr, nullptr) : nullptr; if (!s) return;
    if (SDL_PutAudioStreamData(s, x.data(), (int)(x.size() * 4)) && SDL_FlushAudioStream(s) && SDL_ResumeAudioStreamDevice(s)) { const Uint64 most = SDL_GetTicks() + x.size() / 48 + 2000; while (!end && SDL_GetAudioStreamAvailable(s) > 0 && SDL_GetTicks() < most) SDL_Delay(5); if (!end) SDL_Delay(100); } // what the device still holds
    SDL_DestroyAudioStream(s); }
