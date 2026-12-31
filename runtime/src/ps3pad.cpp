// DualShock 3 and SIXAXIS (PS3 controllers) over USB: what their input report says, and the one-time change of driver they need (docs/INPUT.md).
// Such a controller sends nothing until it gets a command (feature report F4) that is missing from its own list of reports, and Windows' driver for game pads refuses what is not on that list.
// So the controller is given Windows' own general USB driver, WinUSB (Windows\INF\winusb.inf, "WinUsb Device"): nothing to download, signed by Microsoft. ds4.cpp then talks to it directly.
#include "pad.h"
#include "ps3pad.h"
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <setupapi.h>
#include <newdev.h>
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "newdev.lib")
#pragma comment(lib, "advapi32.lib")

const GUID PS3_INTERFACE = { 0x6b1f2c0e, 0x3d57, 0x4c8a, { 0x9e, 0x21, 0x5a, 0x70, 0xc4, 0x13, 0x8d, 0x62 } }; // K2XPC's own name for the controller's interface, written by the setup
static const wchar_t INTERFACE_TEXT[] = L"{6B1F2C0E-3D57-4C8A-9E21-5A70C4138D62}\0"; // REG_MULTI_SZ: ends in two zeros
static const wchar_t USB_DEVICE_CLASS[] = L"{88bae032-5a81-49f0-bc3d-a4ff138216d6}"; // the class of winusb.inf

// Input report 01, 49 bytes: buttons 2-3 (the bits of cellPad, as the PS3's own library hands them on), PS button 4, sticks 6-9, how hard each button is pressed 14-25, accelerometer 41-46 and yaw gyro 47-48
// (big-endian, 10 bits, about 512 at rest).
bool ds3_decode(const uint8_t* r, size_t n, float yaw_zero, PadState& s) {
    if (n < 49 || r[0] != 0x01) return false;
    auto be = [&](int i) { return r[i] << 8 | r[i + 1]; }; auto axis = [](float v) { return (uint16_t)std::clamp((int)std::lround(v), 0, 1023); };
    s.d1 = r[2]; s.d2 = r[3]; s.lx = r[6]; s.ly = r[7]; s.rx = r[8]; s.ry = r[9];
    static const uint8_t from[12] = { 15, 17, 14, 16, 22, 23, 24, 25, 20, 21, 18, 19 }; // right, left, up, down, triangle, circle, cross, square, L1, R1, L2, R2: the order of cellPad's data
    static const uint8_t bit[12] = { 5, 7, 4, 6, 12, 13, 14, 15, 10, 11, 8, 9 }; const int down = s.d1 | s.d2 << 8;
    for (int i = 0; i < 12; i++) s.press[i] = down >> bit[i] & 1 ? r[from[i]] ? r[from[i]] : 255 : 0; // controllers without pressure say 0 for a button that is down
    s.pressure = true; s.l2 = s.press[10]; s.r2 = s.press[11];
    s.sx = axis(1023.f - be(41)); s.sz = axis((float)be(43)); s.sy = axis((float)be(45)); s.sg = axis(512.f + be(47) - yaw_zero);
    s.motion = true; return true;
}
// The gyro's zero differs from controller to controller: while the controller lies still it is what is read.
void YawZero::add(int v) {
    lo = n ? std::min(lo, v) : v; hi = n ? std::max(hi, v) : v; sum += v;
    if (++n == 50) { if (hi - lo <= 6) { zero = (float)sum / n; known = true; } n = 0; sum = 0; }
}
// The command that makes it send, and the motors and lights (output report 01, without its number)
const uint8_t DS3_START[4] = { 0x42, 0x0C, 0, 0 };
void ds3_output(uint8_t out[48], uint8_t small, uint8_t large) {
    memset(out, 0, 48); out[1] = out[3] = 0xFE; out[2] = small >= 127 ? 1 : 0; /* this one only knows on and off */ out[4] = large; out[9] = 0x02; // five seconds at most: a game that stopped leaves no motor running; player light 1
    for (int i = 0; i < 4; i++) { static const uint8_t led[5] = { 0xFF, 0x27, 0x10, 0x00, 0x32 }; memcpy(out + 10 + i * 5, led, 5); }
}

// ---- the driver
static bool is_ps3(const wchar_t* id) { return wcsstr(id, L"VID_054C&PID_0268") != nullptr; }
static bool ours(const wchar_t* id) { // its interface is there: set up, and the driver runs
    HDEVINFO s = SetupDiGetClassDevsW(&PS3_INTERFACE, id, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE); if (s == INVALID_HANDLE_VALUE) return false;
    SP_DEVICE_INTERFACE_DATA it{ sizeof it }; const bool r = SetupDiEnumDeviceInterfaces(s, nullptr, &PS3_INTERFACE, 0, &it); SetupDiDestroyDeviceInfoList(s); return r;
}
template <class F> static void each_ps3(F f) {
    HDEVINFO s = SetupDiGetClassDevsW(nullptr, L"USB", nullptr, DIGCF_PRESENT | DIGCF_ALLCLASSES); if (s == INVALID_HANDLE_VALUE) return; SP_DEVINFO_DATA d{ sizeof d };
    for (DWORD i = 0; SetupDiEnumDeviceInfo(s, i, &d); i++) { wchar_t id[300] = L"", sv[100] = L""; if (!SetupDiGetDeviceInstanceIdW(s, &d, id, 300, nullptr) || !is_ps3(id)) continue;
        SetupDiGetDeviceRegistryPropertyW(s, &d, SPDRP_SERVICE, nullptr, (BYTE*)sv, sizeof sv - 2, nullptr); f(s, d, id, sv); }
    SetupDiDestroyDeviceInfoList(s);
}
// Another driver (Sony's sixaxis.sys, DsHidMini) is the player's choice and stays
static bool changeable(const wchar_t* service) { return !*service || !_wcsicmp(service, L"HidUsb") || !_wcsicmp(service, L"WINUSB"); }
int ps3_waiting() { int n = 0; each_ps3([&](HDEVINFO, SP_DEVINFO_DATA&, const wchar_t* id, const wchar_t* sv) { n += changeable(sv) && !ours(id); }); return n; }

static void say(FILE* log, const char* f, ...) { va_list a; va_start(a, f); char b[600]; vsnprintf(b, sizeof b, f, a); va_end(a); fprintf(stderr, "PS3 controller: %s\n", b); if (log) { fprintf(log, "%s\n", b); fflush(log); } }
static bool name_interface(HDEVINFO s, SP_DEVINFO_DATA& d) { // in the device's own settings; WinUSB reads it when it starts
    HKEY k = SetupDiCreateDevRegKeyW(s, &d, DICS_FLAG_GLOBAL, 0, DIREG_DEV, nullptr, nullptr); if (k == INVALID_HANDLE_VALUE) return false;
    const LSTATUS r = RegSetValueExW(k, L"DeviceInterfaceGUIDs", 0, REG_MULTI_SZ, (const BYTE*)INTERFACE_TEXT, sizeof INTERFACE_TEXT); RegCloseKey(k); return r == ERROR_SUCCESS;
}
static bool restart(HDEVINFO s, SP_DEVINFO_DATA& d) {
    SP_PROPCHANGE_PARAMS p{}; p.ClassInstallHeader = { sizeof p.ClassInstallHeader, DIF_PROPERTYCHANGE }; p.StateChange = DICS_PROPCHANGE; p.Scope = DICS_FLAG_GLOBAL;
    return SetupDiSetClassInstallParamsW(s, &d, &p.ClassInstallHeader, sizeof p) && SetupDiCallClassInstaller(DIF_PROPERTYCHANGE, s, &d);
}
// winusb.inf's own "WinUsb Device", known by its section
static bool find_winusb(HDEVINFO s, SP_DEVINFO_DATA& d, SP_DRVINFO_DATA_W& found) {
    SP_DEVINFO_DATA* const at = &d;
    SP_DEVINSTALL_PARAMS_W p{ sizeof p }; if (!SetupDiGetDeviceInstallParamsW(s, at, &p)) return false;
    p.Flags |= DI_ENUMSINGLEINF; p.FlagsEx |= DI_FLAGSEX_ALLOWEXCLUDEDDRVS; if (!GetWindowsDirectoryW(p.DriverPath, 200)) return false; wcscat_s(p.DriverPath, L"\\INF\\winusb.inf");
    if (!SetupDiSetDeviceInstallParamsW(s, at, &p) || !SetupDiBuildDriverInfoList(s, at, SPDIT_CLASSDRIVER)) return false;
    SP_DRVINFO_DATA_W v{ sizeof v }; for (DWORD k = 0; SetupDiEnumDriverInfoW(s, at, SPDIT_CLASSDRIVER, k, &v); k++) {
        alignas(8) BYTE b[8192]; auto* t = (SP_DRVINFO_DETAIL_DATA_W*)b; t->cbSize = sizeof *t; if (!SetupDiGetDriverInfoDetailW(s, at, &v, t, sizeof b, nullptr) && GetLastError() != ERROR_INSUFFICIENT_BUFFER) continue;
        if (!_wcsicmp(t->SectionName, L"WINUSB")) { found = v; return true; } }
    return false;
}
int ps3_setup(const wchar_t* log_path) { // as administrator
    FILE* log = nullptr; if (log_path) _wfopen_s(&log, log_path, L"w"); int seen = 0, done = 0; bool again = false;
    each_ps3([&](HDEVINFO s, SP_DEVINFO_DATA& d, const wchar_t* id, const wchar_t* sv) {
        seen++; say(log, "%ls, driver %ls", id, *sv ? sv : L"none"); if (ours(id)) { say(log, "is set up already"); done++; return; } if (!changeable(sv)) { say(log, "has a driver of its own, left alone"); return; }
        if (_wcsicmp(sv, L"WINUSB")) {
            SP_DRVINFO_DATA_W v{ sizeof v }; BOOL reboot = FALSE, ok = FALSE; name_interface(s, d);
            // The list of a device holds the drivers of its present class (HID) only, so its class is changed first, as Device Manager does. (The driver from a list of all classes: refused, error 57.)
            wchar_t was[64] = L""; SetupDiGetDeviceRegistryPropertyW(s, &d, SPDRP_CLASSGUID, nullptr, (BYTE*)was, sizeof was - 2, nullptr);
            const bool cls = SetupDiSetDeviceRegistryPropertyW(s, &d, SPDRP_CLASSGUID, (const BYTE*)USB_DEVICE_CLASS, sizeof USB_DEVICE_CLASS); if (!cls) say(log, "class not changed (%08lX)", GetLastError());
            if (cls) { ok = find_winusb(s, d, v) && SetupDiSetSelectedDriverW(s, &d, &v) && DiInstallDevice(nullptr, s, &d, &v, DIIDFLAG_NOFINISHINSTALLUI, &reboot); say(log, "WinUSB: %s (%08lX)", ok ? "installed" : "not taken", ok ? 0 : GetLastError()); }
            if (!ok && cls && *was) { SetupDiSetDeviceRegistryPropertyW(s, &d, SPDRP_CLASSGUID, (const BYTE*)was, (DWORD)(wcslen(was) + 1) * 2); restart(s, d); }
            if (!ok) return; again |= reboot != FALSE;
        }
        if (!name_interface(s, d)) say(log, "its interface could not be named (%08lX)", GetLastError());
        if (!restart(s, d)) say(log, "could not be restarted (%08lX)", GetLastError());
        for (int i = 0; i < 40 && !ours(id); i++) Sleep(100);
        if (ours(id)) { say(log, "ready"); done++; } else { say(log, "installed, but it has to be unplugged and plugged in again"); again = true; done++; }
    });
    const int r = !seen ? PS3_NONE : done < seen ? PS3_FAILED : again ? PS3_REPLUG : PS3_READY; say(log, "%d controller(s), %d done, result %d", seen, done, r); if (log) fclose(log); return r;
}
int ps3_undo(const wchar_t* log_path) { // back to Windows' own choice of driver, that for game pads
    FILE* log = nullptr; if (log_path) _wfopen_s(&log, log_path, L"w"); int seen = 0, done = 0; bool again = false;
    each_ps3([&](HDEVINFO s, SP_DEVINFO_DATA& d, const wchar_t* id, const wchar_t* sv) { if (!ours(id)) return; seen++; BOOL reboot = FALSE; const BOOL ok = DiUninstallDevice(nullptr, s, &d, 0, &reboot); say(log, "%ls, driver %ls: %s (%08lX)", id, sv, ok ? "taken off" : "not taken off", ok ? 0 : GetLastError()); done += ok != 0; again |= reboot != FALSE; });
    const int r = !seen ? PS3_NONE : done < seen ? PS3_FAILED : PS3_REPLUG; if (log) fclose(log); return r; // unplugged and plugged in again, Windows chooses anew
}
