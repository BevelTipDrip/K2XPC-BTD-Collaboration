// How a voice sounds, by the side its player is on. 48 kHz, one channel, sample by sample, nothing allocated while it runs.
// The numbers were fitted to the game's own infantry lines: at the same pitch the Helghast ones have more around 200 Hz, fall off from 1.5 kHz and are 2 dB more squashed. The radio's (2500 Hz, 0.8, 3) are the
// game's own, SoundSystemSettings in its system file: RadioFilterCenterFrequency, RadioFilterBandwidth, RadioDistortionDrive.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
struct VoiceBiquad { // the usual audio cookbook formulas
    enum Kind { LOW, HIGH, BAND, PEAK, LOWSHELF, HIGHSHELF }; float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    VoiceBiquad() = default;
    VoiceBiquad(Kind k, double f, double q, double db = 0) {
        const double w = 2 * 3.14159265358979 * f / 48000, c = cos(w), s = sin(w), a = s / (2 * q), A = pow(10, db / 40), r = 2 * sqrt(A) * a; double b[3], d[3];
        switch (k) {
        case LOW: b[0] = b[2] = (1 - c) / 2; b[1] = 1 - c; d[0] = 1 + a; d[1] = -2 * c; d[2] = 1 - a; break;
        case HIGH: b[0] = b[2] = (1 + c) / 2; b[1] = -1 - c; d[0] = 1 + a; d[1] = -2 * c; d[2] = 1 - a; break;
        case BAND: b[0] = a; b[1] = 0; b[2] = -a; d[0] = 1 + a; d[1] = -2 * c; d[2] = 1 - a; break;
        case PEAK: b[0] = 1 + a * A; b[1] = -2 * c; b[2] = 1 - a * A; d[0] = 1 + a / A; d[1] = -2 * c; d[2] = 1 - a / A; break;
        case LOWSHELF: b[0] = A * ((A + 1) - (A - 1) * c + r); b[1] = 2 * A * ((A - 1) - (A + 1) * c); b[2] = A * ((A + 1) - (A - 1) * c - r); d[0] = (A + 1) + (A - 1) * c + r; d[1] = -2 * ((A - 1) + (A + 1) * c); d[2] = (A + 1) + (A - 1) * c - r; break;
        default: b[0] = A * ((A + 1) + (A - 1) * c + r); b[1] = -2 * A * ((A - 1) + (A + 1) * c); b[2] = A * ((A + 1) + (A - 1) * c - r); d[0] = (A + 1) - (A - 1) * c + r; d[1] = 2 * ((A - 1) - (A + 1) * c); d[2] = (A + 1) - (A - 1) * c - r; }
        b0 = (float)(b[0] / d[0]); b1 = (float)(b[1] / d[0]); b2 = (float)(b[2] / d[0]); a1 = (float)(d[1] / d[0]); a2 = (float)(d[2] / d[0]); }
    float operator()(float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};
struct VoiceLevel { float e = 0; float operator()(float x) { e += (x * x - e) * 4.1658e-4f; const float r = sqrtf(e); return r > .003f ? x * std::min(.12f / (r + 1e-4f), 6.f) : 0.f; } }; // every voice at one loudness, 50 ms
inline float voice_drive(float x, float d) { return tanhf(d * x * 4) * .25f; }
// Pitch and size of a voice together: a delay line read a little slower than it is written. When the reading hand is 30 ms behind it jumps forward to where the wave fits best and fades over. Delay 20 ms on average, 42 at most
struct VoiceDeeper {
    static constexpr int SIZE = 8192, N = 1440, S = 576, C = 480, F = 288; float z[SIZE]{}, pos = 0, old = 0, rate; int w = 0, fade = F;
    explicit VoiceDeeper(float semitones) : rate(1 - powf(2, semitones / 12)) {}
    float at(float back) const { const int i = (int)back; const float f = back - (float)i; return z[(w - i) & (SIZE - 1)] * (1 - f) + z[(w - i - 1) & (SIZE - 1)] * f; }
    float operator()(float x) {
        w = (w + 1) & (SIZE - 1); z[w] = x; pos += rate; old += rate;
        if (pos >= N) { float ref[C], line[C + S]; const int p = (int)pos; for (int i = 0; i < C; i++) ref[i] = z[(w - p - i) & (SIZE - 1)]; for (int i = 0; i < C + S; i++) line[i] = z[(w - i) & (SIZE - 1)];
            float best = -2; int to = 0; for (int d = 0; d < S; d += 2) { float dot = 0, e = 1e-9f; for (int i = 0; i < C; i++) { dot += ref[i] * line[d + i]; e += line[d + i] * line[d + i]; } dot /= sqrtf(e); if (dot > best) { best = dot; to = d; } }
            old = pos; pos = (float)to; fade = 0; }
        if (fade >= F) return at(pos); const float k = (float)fade++ / F; return at(pos) * k + at(old) * (1 - k); }
};
struct VoiceHelmet { VoiceBiquad a{ VoiceBiquad::HIGH, 90, .707 }, b{ VoiceBiquad::LOWSHELF, 280, .8, 6 }, c{ VoiceBiquad::PEAK, 750, 1, 5 }, d{ VoiceBiquad::HIGHSHELF, 2300, .7, -10 }, e{ VoiceBiquad::LOW, 6500, .7 };
    float operator()(float x) { return e(d(voice_drive(c(b(a(x))), 1.5f))); } };
struct VoiceHelghast { VoiceDeeper deeper{ -3 }; VoiceLevel level; VoiceHelmet helmet; float deep = 0; // deep: the voice before the helmet, for their radio
    float operator()(float x) { return helmet(level(deep = deeper(x))); } };
struct VoiceIsaClose { VoiceLevel level; VoiceBiquad a{ VoiceBiquad::HIGH, 130, .707 }, b{ VoiceBiquad::LOWSHELF, 250, .8, -2 }, c{ VoiceBiquad::PEAK, 2600, .9, 3 }; // a real voice, only a little thinner and more urgent, as the game's ISA lines are
    float operator()(float x) { return voice_drive(c(b(a(level(x)))), 1.1f); } };
// The loudness for a radio. VoiceLevel follows so fast that it turns up what is between the words and pushes down the next word; on a radio, which squashes as well, that was an up and down. This one keeps in mind how loud the
// player speaks: up in 5 ms, down by 12 dB a second, in a pause by 2. under: what is quieter than this part of the voice is made quieter still, for a radio that squashes much
struct VoiceSteady { float e = 0, loud = .02f; const float less; explicit VoiceSteady(float under = 0) : less(under) {} float operator()(float x) { e += (x * x - e) * 1.0411e-3f; const float r = sqrtf(e); loud = r > loud ? loud + (r - loud) * 4.158e-3f : std::max(.02f, loud * (r > loud * .1f ? .99997122f : .9999952f)); return x * .12f / loud * (r < loud * less ? r / (loud * less) : 1.f); } };
// ISA's radio
struct VoiceRadio { VoiceSteady level; VoiceBiquad a{ VoiceBiquad::BAND, 2500, 1.7805 }, b{ VoiceBiquad::BAND, 2500, 1.7805 }; float operator()(float x) { return b(voice_drive(a(level(x) * 2), 3)) * 1.95f; } };
// The Helghast radio, of VoiceHelghast::deep. Fitted to the game's own: the Helghast voice that leads a match is strongest at 630 Hz, has a hole at 1.6 kHz and is rough above it. Below 500 Hz more of the deep voice is left
struct VoiceHelghastRadio { VoiceSteady level{ .35f }; VoiceHelmet helmet; VoiceBiquad a{ VoiceBiquad::HIGH, 420, .9 }, b{ VoiceBiquad::HIGHSHELF, 1700, .8, 13 }, c{ VoiceBiquad::PEAK, 680, 1.4, 5 }, d{ VoiceBiquad::PEAK, 1700, 2.6, -13 }, e{ VoiceBiquad::HIGH, 480, .9 }, f{ VoiceBiquad::HIGHSHELF, 4200, .8, -9 };
    float operator()(float deep) { return f(e(d(voice_drive(c(b(a(helmet(level(deep))))), 6)))) * .8f; } };
// What is around a voice on the radio, the same on both sides: a short rough tone when the key goes down and up, and a little static while it is held, 23 dB below the voice. The game's voices that lead a match have both, longer
struct VoiceKey {
    VoiceBiquad s{ VoiceBiquad::BAND, 900, .6 }, t{ VoiceBiquad::PEAK, 3000, .8, 5 }; unsigned dice = 1; float open = 0, low = 0, high = 0; int at = 0, tone = 0;
    void click(bool down) { at = 0; tone = down ? 5280 : 3840; }
    float operator()(bool held, float share) { // share: of the static, when others are on the radio as well
        open += ((held ? share : 0.f) - open) * .002f; dice = dice * 1664525u + 1013904223u; const float noise = (float)(int)dice / 2147483648.f; float y = t(s(noise)) * .028f * open; if (at >= tone) return y;
        const float g = std::min({ 1.f, (float)at / 48, (float)(tone - at) / 240 }) * (at * 27 % 48000 < 29760 ? 1.f : .25f); low += 940.f / 48000; high += 2060.f / 48000; low -= (float)(int)low; high -= (float)(int)high; at++;
        return y + tanhf((low < .5f ? .5f : -.5f) + (high < .5f ? .6f : -.6f) + noise * .5f) * .07f * g; } };
