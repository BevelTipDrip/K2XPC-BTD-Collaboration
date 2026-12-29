// The microphone, and what the player chose about voice chat (userdata/voice.txt). The part of a system is MicSystem and mic_system_*: mic_windows.cpp, linux/src/mic_linux.cpp.
#pragma once
#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>
struct VoiceSettings {
    enum State { OFF, HEAR, ON } state = OFF;                           // OFF, also when nothing was ever chosen: nothing is heard, sent or told. HEAR: the others are heard, the microphone stays closed. ON: it is open during a match
    bool used = false; int volume = 100; bool masks = true, radio = true; std::string mic, checked, asked; }; // used: it was ON at some time; before that a controller has no button for it. masks, radio: the sounds of the sides (voice_filter.h). mic: the id of the one chosen with NEXT MICROPHONE; empty: the system's default one. checked: the last one that was heard; asked: the one PLAY led to the check for
VoiceSettings voice_settings_read(const std::filesystem::path& user);
bool voice_settings_change(const std::filesystem::path& user, const std::function<void(VoiceSettings&)>& f, VoiceSettings* now = nullptr); // reads, changes and writes them, one at a time, through a new file; now: as they are then, also when that fails. False: not kept. OFF is kept even where nothing can be written, if the old file can at least be deleted

struct MicInfo { std::string id, name; };                               // UTF-8
struct MicDevice { virtual ~MicDevice() = default; virtual bool read(std::vector<float>& to) = 0; }; // an open one, 48 kHz, one channel. read: adds what has come since, without waiting; false: it is gone

// ---- the part of a system
struct MicSystem { MicSystem(); ~MicSystem(); bool other(); struct Own; std::unique_ptr<Own> own; }; // one in each thread that opens microphones, for as long as it does. other: true once after the system's default one has changed
std::vector<MicInfo> mic_system_all();                                  // those that can be used now, the default one first. Records nothing
std::unique_ptr<MicDevice> mic_system_open(const MicInfo& m, bool& refused); // null: it cannot be opened; refused: because the system does not let us
extern const char* const mic_system_refused;                            // what the player reads then, in the game
void mic_system_play(const std::vector<float>& x, const std::atomic<bool>& end); // 48 kHz, one channel, to the default speakers, until all of it was heard or end is set. In a thread with a MicSystem

// ---- the same everywhere (mic.cpp)
std::vector<MicInfo> mic_all();
struct MicSource {                                                      // one thread
    enum Found { NONE, REFUSED, GONE, OK_ };                            // GONE: the chosen one is not there, and no other is opened in its place. Only who has chosen none gets the default one
    Found open(const std::string& id); bool is_open() const { return (bool)device; } void close() { device.reset(); } bool read(std::vector<float>& to) { return device && device->read(to); } bool other() { return system && system->other(); }
    MicInfo now; private: std::unique_ptr<MicSystem> system; std::unique_ptr<MicDevice> device; }; // system: from the first open on
// Tests: KZ_VOICE_TEST=file[;file..] (48 kHz, one channel, 32-bit float) are the microphones of this PC, spoken into without end; no real one is touched then.
const std::vector<std::string>& mic_test_files();
