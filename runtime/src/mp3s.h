// The decoder of the game's music, for mix.cpp: MP3 with a few hundred bits behind each frame that say how its two channels become six ("MP3 Surround"). See mp3s.cpp.
#pragma once
#include "runtime.h"
namespace mp3s {
constexpr u32 FRAME = 1152, CHANNELS = 6; // samples in a frame
struct Song { // where things lie in the game's memory: a frame and its size; what the song is (80 bytes); tables of the decoder (3F00), what a piece of 1024 samples is weighed with (1180), the bands of the surround part (1180), the music module itself
    const u8 *frame, *kind, *tables, *weigh, *bands, *module; u32 size; const u8 *core, *room, *own; // what goes on from frame to frame: of the MP3 part (2680), of the surround part (2A80), and the block that the mixer keeps for it (200)
};
bool read(const Song& s);                                                    // reads all of a frame. false: something in it that we do not know. Nothing is written in either case
void sound(const Song& s, u8* core, u8* room, u8* own, s16 to[CHANNELS][FRAME]); // the frame that was read last, by the same thread. core, room, own: the same as in Song, now changed
}
