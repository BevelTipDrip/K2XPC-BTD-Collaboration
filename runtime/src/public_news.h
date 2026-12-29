// What online/server.txt says beside the servers, in a line that begins with "# meet": when everybody meets. A server on which nobody is at a given hour can still be full once a week.
// The file is read anyway (server_browse.h). There is no meeting by default.
//   # meet Saturday 20:00            UTC, every week
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

struct PublicNews { int day = -1, minute = 0; std::vector<std::string> keys; }; // day: 0 Sunday to 6, -1: no meeting; minute: of that day, UTC; keys: of the public servers' ways in, 64 hex digits
PublicNews public_news_in(const std::string& text);
PublicNews public_news(const std::filesystem::path& folder);              // from the copy the launcher and the game keep there (servers_public.txt)
int64_t next_meeting(const PublicNews& n, int64_t now, int64_t lasts = 7200); // its next beginning, or that of the one that runs now. 0: none
