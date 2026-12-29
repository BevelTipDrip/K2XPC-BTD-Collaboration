// Linux: starting SDL's sound again and again leaves the open device alone (sdl_start). SDL counts the starts in one byte: at the 257th it took the sound for not started and freed everything in use. No sound card needed
#ifndef _WIN32
#include "sdl_start.h"
#include <atomic>
#include <cstdio>
void test_sound(std::atomic<int>& checks, std::atomic<int>& failures) {
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy"); checks += 2; if (!sdl_start(SDL_INIT_AUDIO)) { failures += 2; printf("FAIL test_sound.cpp: SDL's sound does not start: %s\n", SDL_GetError()); return; }
    const SDL_AudioDeviceID d = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr); if (!d) { failures++; printf("FAIL test_sound.cpp: no device: %s\n", SDL_GetError()); }
    int lost = 0; for (int i = 1; i <= 600 && !lost; i++) if (!sdl_start(SDL_INIT_AUDIO) || !SDL_GetAudioDeviceName(d)) lost = i;
    if (lost) { failures++; printf("FAIL test_sound.cpp: the open device was gone after %d more starts\n", lost); }
}
#endif
