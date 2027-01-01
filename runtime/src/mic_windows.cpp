// Windows' part of the microphone (mic.h): WASAPI, shared with other programs, which also converts to 48 kHz.
#include "mic.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <objbase.h>
#include <propsys.h>
#pragma comment(lib, "ole32.lib")
void kz_log(const char* f, ...);
const char* const mic_system_refused = "WINDOWS DOES NOT LET K2XPC USE THE MICROPHONE: SETTINGS, PRIVACY, MICROPHONE, LET DESKTOP APPS";
template <class T> struct Com { T* p = nullptr; ~Com() { reset(); } void reset() { if (p) p->Release(); p = nullptr; } T** put() { reset(); return &p; } T* operator->() const { return p; } };
static std::string narrow(const wchar_t* w) { char b[512]; return w && WideCharToMultiByte(CP_UTF8, 0, w, -1, b, sizeof b, nullptr, nullptr) > 0 ? b : ""; }
static HRESULT enumerator(Com<IMMDeviceEnumerator>& e) { return CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)e.put()); }
static const WAVEFORMATEX* format(WAVEFORMATEX& w, int ch) { w = { WAVE_FORMAT_IEEE_FLOAT, (WORD)ch, 48000, (DWORD)(48000 * 4 * ch), (WORD)(4 * ch), 32, 0 }; return &w; }
static MicInfo info_of(IMMDevice* d) { // its name comes from Windows; nothing is opened
    MicInfo m; LPWSTR s = nullptr; if (d->GetId(&s) >= 0 && s) m.id = narrow(s); CoTaskMemFree(s); static const PROPERTYKEY NAME{ { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 14 }; // PKEY_Device_FriendlyName
    Com<IPropertyStore> p; PROPVARIANT v; PropVariantInit(&v); if (d->OpenPropertyStore(STGM_READ, p.put()) >= 0 && p->GetValue(NAME, &v) >= 0 && v.vt == VT_LPWSTR) m.name = narrow(v.pwszVal); PropVariantClear(&v); if (m.name.empty()) m.name = "?"; return m; }

struct MicWatch final : IMMNotificationClient { std::atomic<bool> other{ false }; // called by Windows on a thread of its own: only notes it, never waits
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; } ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID i, void** o) override { if (i == __uuidof(IUnknown) || i == __uuidof(IMMNotificationClient)) { *o = this; return S_OK; } *o = nullptr; return E_NOINTERFACE; }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return S_OK; } HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; } HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow f, ERole r, LPCWSTR) override { if (f == eCapture && r == eConsole) other = true; return S_OK; } // what players see as the default input device (eConsole); the one for communication can be another
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; } };
struct MicSystem::Own { bool com = false, watching = false; Com<IMMDeviceEnumerator> all; MicWatch watch; };
MicSystem::MicSystem() : own(std::make_unique<Own>()) { own->com = CoInitializeEx(nullptr, COINIT_MULTITHREADED) >= 0; own->watching = enumerator(own->all) >= 0 && own->all->RegisterEndpointNotificationCallback(&own->watch) >= 0; }
MicSystem::~MicSystem() { if (own->watching) own->all->UnregisterEndpointNotificationCallback(&own->watch); own->all.reset(); if (own->com) CoUninitialize(); }
bool MicSystem::other() { return own->watch.other.exchange(false); }

std::vector<MicInfo> mic_system_all() {
    std::vector<MicInfo> v; Com<IMMDeviceEnumerator> e; Com<IMMDevice> d; Com<IMMDeviceCollection> c; if (enumerator(e) < 0) return v; if (e->GetDefaultAudioEndpoint(eCapture, eConsole, d.put()) >= 0) v.push_back(info_of(d.p));
    UINT n = 0; if (e->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, c.put()) >= 0) c->GetCount(&n); for (UINT k = 0; k < n; k++) if (c->Item(k, d.put()) >= 0) { const MicInfo m = info_of(d.p); if (v.empty() || m.id != v[0].id) v.push_back(m); } return v; }

struct WindowsMic final : MicDevice {
    Com<IAudioClient> client; Com<IAudioCaptureClient> capture; ~WindowsMic() override { if (client.p) client->Stop(); capture.reset(); }
    bool read(std::vector<float>& to) override {
        for (;;) { UINT32 n; if (capture->GetNextPacketSize(&n) < 0) return false; if (!n) return true; BYTE* d; DWORD fl; if (capture->GetBuffer(&d, &n, &fl, nullptr, nullptr) < 0) return false; const size_t at = to.size(); to.resize(at + n); if (!(fl & AUDCLNT_BUFFERFLAGS_SILENT)) memcpy(&to[at], d, n * 4); capture->ReleaseBuffer(n); } } };
std::unique_ptr<MicDevice> mic_system_open(const MicInfo& m, bool& refused) {
    Com<IMMDeviceEnumerator> e; Com<IMMDevice> d; HRESULT r = enumerator(e); std::wstring w(m.id.size() + 1, 0); MultiByteToWideChar(CP_UTF8, 0, m.id.c_str(), -1, w.data(), (int)w.size()); auto o = std::make_unique<WindowsMic>(); WAVEFORMATEX f;
    if (r >= 0) r = e->GetDevice(w.c_str(), d.put()); if (r >= 0) r = d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)o->client.put()); if (r >= 0) r = o->client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 1000000, 0, format(f, 1), nullptr);
    if (r >= 0) r = o->client->GetService(__uuidof(IAudioCaptureClient), (void**)o->capture.put()); if (r >= 0) r = o->client->Start(); if (r >= 0) return o;
    static std::atomic<HRESULT> told{ 0 }; if (told.exchange(r) != r) kz_log("voice: the microphone \"%s\" cannot be opened (%08lX)", m.name.c_str(), (unsigned long)r); refused = r == E_ACCESSDENIED; return nullptr; }
void mic_system_play(const std::vector<float>& x, const std::atomic<bool>& end) {
    Com<IMMDeviceEnumerator> e; Com<IMMDevice> d; Com<IAudioClient> c; Com<IAudioRenderClient> o; WAVEFORMATEX f; UINT32 size = 0, held = 0; if (enumerator(e) < 0 || e->GetDefaultAudioEndpoint(eRender, eConsole, d.put()) < 0 || d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)c.put()) < 0) return;
    if (c->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 1000000, 0, format(f, 2), nullptr) < 0 || c->GetBufferSize(&size) < 0 || c->GetService(__uuidof(IAudioRenderClient), (void**)o.put()) < 0 || c->Start() < 0) return;
    for (size_t at = 0; at < x.size() && !end;) { if (c->GetCurrentPadding(&held) < 0) return; const UINT32 n = (UINT32)std::min<size_t>(size - held, x.size() - at); BYTE* b; if (n) { if (o->GetBuffer(n, &b) < 0) return; for (UINT32 k = 0; k < n; k++) ((float*)b)[k * 2] = ((float*)b)[k * 2 + 1] = x[at + k]; o->ReleaseBuffer(n, 0); at += n; } Sleep(5); }
    while (!end && c->GetCurrentPadding(&held) >= 0 && held) Sleep(5); c->Stop();
}
