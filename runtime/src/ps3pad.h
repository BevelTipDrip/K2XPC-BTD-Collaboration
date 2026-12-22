// PS3 controllers over USB (ps3pad.cpp): their reports, and the one-time change to Windows' WinUSB driver.
#pragma once
#include <cstddef>
#include <cstdint>
struct PadState; struct _GUID;
extern const _GUID PS3_INTERFACE;                    // the controller's interface once it is set up
bool ds3_decode(const uint8_t* report, size_t n, float yaw_zero, PadState& out); // false: not an input report
struct YawZero { float zero = 0; bool known = false; int n = 0, lo = 0, hi = 0; long sum = 0; void add(int raw); };
extern const uint8_t DS3_START[4];
void ds3_output(uint8_t out[48], uint8_t small_on, uint8_t large);

enum { PS3_READY = 0, PS3_NONE = 10, PS3_FAILED = 11, PS3_REPLUG = 12 };
int ps3_waiting();                                   // PS3 controllers plugged in that still have Windows' driver for game pads
int ps3_setup(const wchar_t* log_path);              // as administrator (K2XPC.exe --ps3-setup): one of the results above
int ps3_undo(const wchar_t* log_path);               // as administrator (K2XPC.exe --ps3-undo)
