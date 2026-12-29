// The clipboard, for the launcher (linux/src/ui.cpp); on the window's thread
#pragma once
#include <string>
std::string clip_read();                       // UTF-8; empty: no text
bool clip_write(const std::string& s);
