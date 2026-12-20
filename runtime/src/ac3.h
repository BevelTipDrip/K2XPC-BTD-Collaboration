// AC-3 decoder (ATSC A/52), the sound format of the disc's movies. Windows no longer ships one.
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>

struct Ac3Frame { int bytes, rate, acmod, channels, dialnorm; bool lfe; }; // channels: full-range channels + LFE
bool ac3_header(const uint8_t* d, size_t n, Ac3Frame& f);                  // false: no valid frame starts here

class Ac3Decoder {
public:
    Ac3Decoder(); ~Ac3Decoder();
    // Decodes one frame to 1536 samples per output channel, interleaved, full scale = 1.
    // out_channels 2: L R, folded down the way the console does it (see ac3.cpp). 6: L C R Ls Rs LFE, the order inside the format.
    // Returns nullptr, or what is wrong; the output is silence then.
    const char* decode(const uint8_t* d, size_t n, int out_channels, float* out);
    void reset();
private:
    struct State; std::unique_ptr<State> s_;
};
