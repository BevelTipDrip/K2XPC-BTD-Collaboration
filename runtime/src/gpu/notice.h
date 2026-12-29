#pragma once
// A message in the place of the trophy pop-ups, shown also with those switched off. text: a key of port_text.cpp; again within 6 seconds: once. Any thread, returns at once
namespace rsx { void notice_online(const char* text); }
#include <atomic>
#include <string>
#include <utility>
#include <vector>
// Who is talking (voice.cpp), shown under the FPS counter or in its place: {text, red: this player's own microphone}. Null, or an empty list: nothing. Any thread
namespace rsx { using Voices = std::vector<std::pair<std::wstring, bool>>; extern std::atomic<Voices (*)()> voices_shown; }
