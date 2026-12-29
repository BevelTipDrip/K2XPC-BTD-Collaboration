// The same sentence for the player where the two systems need other words
#pragma once
#ifdef _WIN32
#define BY_SYSTEM(windows, linux) windows
#else
#define BY_SYSTEM(windows, linux) linux
#endif
