// What a microphone hears between the words is taken away before it is sent: the listener's filters (voice_filter.h) bring every quiet sound up to the loudness of a voice, a fan and a keyboard too.
// Here and not at the listener, because only here the room is known: the microphone runs during the whole match, so its noise has been heard long before somebody presses the key. Nothing is sent meanwhile either.
// 48 kHz, one channel, 10 ms at a time; the sound comes out 60 ms later, so that the beginning of a word is not lost. The voice itself passes unchanged.
//   floor: what is reached or passed 80 % of the last ten seconds: the noise. voice: how loud this player speaks, the loudest of late. It opens at 10 dB above the floor, but at least 24 and at most 10 dB below the voice.
//   A click is too short to open it (4 of 6 pieces are needed). What stays within 7 dB for three seconds is no voice, however loud: a fan that was just switched on.
#pragma once
#include "voice_filter.h"
#include <algorithm>
#include <cmath>
struct VoiceGate {
    static constexpr int STEP = 480, AHEAD = 6, LONG = 1000, SHORT = 300, BINS = 96;
    float operator()(const float* in, float* out) { // the gain at the end of this piece: 0 when it is silence
        double e = 0; for (int i = 0; i < STEP; i++) { const float y = rumble(in[i]); e += y * y; } const float now = std::clamp((float)(10 * log10(e / STEP + 1e-10)), -95.f, 0.f);
        const int bin = (int)-now; if (heard >= LONG) all[ring[heard % LONG]]--; if (heard >= SHORT) late[ring[(heard - SHORT) % LONG]]--; ring[heard % LONG] = (unsigned char)bin; all[bin]++; late[bin]++; heard++;
        for (int k = 0; k < AHEAD - 1; k++) level[k] = level[k + 1]; level[AHEAD - 1] = now;
        const int n = std::min(heard, LONG); const float floor = heard < 30 ? -60.f : share(all, n, .8f); const bool steady = heard >= SHORT && share(late, SHORT, .1f) - share(late, SHORT, .9f) < 7 && now < share(late, SHORT, .5f) + 6; // a voice that begins stands out of it at once
        float from = floor + 10; if (voice > -95) from = std::clamp(from, voice - 24, voice - 10); from = std::max(from, -58.f); int over = 0; float top = -95; for (float l : level) { over += l > from; top = std::max(top, l); }
        if (over >= 4 && !steady) { keep = floor > voice - 28 ? 12 : 20; voice = std::max(voice, top - 3); } else if (keep) keep--; // in a noisy room it closes sooner: there the noise is heard, and hides the soft end of a word anyway
        if (steady && now > voice - 10) voice = -95; else if (now > floor + 15 && now < from) voice -= .04f;                    // quieter speech than before, 4 dB a second
        const float was = gain; gain = keep ? 1.f : was * .63f < .01f ? 0.f : was * .63f; // open in 10 ms, closed in 100
        float* const old = delay[at]; for (int i = 0; i < STEP; i++) { const float s = old[i]; old[i] = in[i]; out[i] = s * (was + (gain - was) * (float)(i + 1) / STEP); } at = (at + 1) % AHEAD; return std::max(was, gain); }
private:
    static float share(const int* h, int n, float part) { int c = 0; for (int b = 0; b < BINS; b++) if ((c += h[b]) >= part * (float)n) return -(float)b; return -95; } // the level that this part of them reaches
    VoiceBiquad rumble{ VoiceBiquad::HIGH, 100, .707 }; float delay[AHEAD][STEP]{}, level[AHEAD]{ -95, -95, -95, -95, -95, -95 }, voice = -95, gain = 0; int at = 0, heard = 0, keep = 0, all[BINS]{}, late[BINS]{}; unsigned char ring[LONG]{};
};
