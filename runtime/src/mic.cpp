// See mic.h.
#include "mic.h"
#include "files.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <sstream>
void kz_log(const char* f, ...);
VoiceSettings voice_settings_read(const std::filesystem::path& user) {
    VoiceSettings s; std::ifstream i(user / "voice.txt"); std::string l;
    while (std::getline(i, l)) {
        const size_t c = l.find(' '); if (c == l.npos) continue; const std::string k = l.substr(0, c); std::string v = l.substr(c + 1); while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back(); const int n = atoi(v.c_str());
        if (k == "on") s.state = n ? VoiceSettings::ON : VoiceSettings::OFF; if (k == "used" || k == "on") s.used |= n != 0; if (k == "hear" && n) s.state = VoiceSettings::HEAR; if (k == "volume") s.volume = std::clamp(n, 0, 300);
        if (k == "masks") s.masks = n != 0; if (k == "radio") s.radio = n != 0; if (k == "mic") s.mic = v; if (k == "checked") s.checked = v; if (k == "asked") s.asked = v; }
    return s; }
static std::string text_of(const VoiceSettings& s) {
    std::ostringstream o; if (s.state == VoiceSettings::HEAR) o << "hear 1\n"; else o << "on " << (int)(s.state == VoiceSettings::ON) << "\n"; if (s.used || s.state == VoiceSettings::ON) o << "used 1\n";
    o << "volume " << s.volume << "\nmasks " << (int)s.masks << "\nradio " << (int)s.radio << "\n"; if (!s.mic.empty()) o << "mic " << s.mic << "\n"; if (!s.checked.empty()) o << "checked " << s.checked << "\n"; if (!s.asked.empty()) o << "asked " << s.asked << "\n"; return o.str(); }
bool voice_settings_change(const std::filesystem::path& user, const std::function<void(VoiceSettings&)>& f, VoiceSettings* now) {
    static std::mutex one; std::lock_guard g(one); const auto file = user / "voice.txt"; const FileLock others(file); VoiceSettings s = voice_settings_read(user); f(s); if (now) *now = s; if (others && files_json::replace(file, text_of(s))) return true;
    std::error_code e; const bool off = s.state != VoiceSettings::ON && (std::filesystem::remove(file, e) || !std::filesystem::exists(file, e)) && !e; kz_log("voice: the settings cannot be written%s", off ? ": the file is deleted, which is OFF" : ""); return off && s.state == VoiceSettings::OFF; }

// ---- files in place of microphones, for tests
const std::vector<std::string>& mic_test_files() { static const std::vector<std::string> f = [] { std::vector<std::string> v; const char* e = getenv("KZ_VOICE_TEST"); std::string s = e ? e : ""; while (!s.empty()) { const size_t c = s.find(';'); v.push_back(s.substr(0, c)); s = c == s.npos ? "" : s.substr(c + 1); } return v; }(); return f; }
static long long micros() { return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
struct FromFile final : MicDevice {
    std::vector<float> x; size_t at = 0; long long begun = 0, given = 0; std::string path; bool there = false;
    explicit FromFile(const std::string& p) : path(p) { if (FILE* f = fopen(p.c_str(), "rb")) { there = true; float v[4096]; for (size_t n; (n = fread(v, 4, 4096, f)) > 0;) x.insert(x.end(), v, v + n); fclose(f); } if (x.empty()) x.assign(48000, 0.f); begun = micros(); kz_log("voice: the test speech begins at %lld", begun); }
    bool read(std::vector<float>& to) override { if (std::error_code e; there && !std::filesystem::exists(path, e)) return false; /* the file taken away: unplugged */ const long long due = (micros() - begun) * 48 / 1000; if (due - given > 48000) given = due - 48000; for (; given < due; given++) { to.push_back(x[at]); at = (at + 1) % x.size(); } return true; } };

std::vector<MicInfo> mic_all() {
    const size_t n = mic_test_files().size(); if (!n) return mic_system_all(); std::vector<MicInfo> v; for (size_t k = 0; k < n; k++) v.push_back({ "test" + std::to_string(k), "Test microphone " + std::to_string(k + 1) }); return v; }
MicSource::Found MicSource::open(const std::string& id) {
    close(); if (!system) system = std::make_unique<MicSystem>(); const auto all = mic_all(); if (all.empty()) { now = {}; return NONE; } size_t k = 0; if (!id.empty()) while (k < all.size() && all[k].id != id) k++; if (k == all.size()) { now = { id, "" }; return GONE; } now = all[k]; bool refused = false;
    if (!mic_test_files().empty()) device = std::make_unique<FromFile>(mic_test_files()[k]); else { device = mic_system_open(now, refused); for (int i = 0; i < 3 && !device && id.empty(); i++) { const auto left = mic_all(); if (left.empty() || left[0].id == now.id) break; now = left[0]; device = mic_system_open(now, refused); } } /* the system's default one, when what was left of it from before it was plugged in again had been tried first (Linux) */ return device ? OK_ : refused ? REFUSED : NONE; }
