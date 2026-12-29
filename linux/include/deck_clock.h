// STEADY GRAPHICS CLOCK (linux/src/deck_clock.cpp): holds a Steam Deck's graphics clock while a mission is played
#pragma once
bool deck_clock_possible();      // this is a Steam Deck
bool deck_clock_on();            // chosen on the setup screen; off unless switched on: at 60 frames a second the chip chooses better by itself
void deck_clock_set(bool on);
bool run_outside(const char* script); // a shell script as a program of the player's session: without the game's and Steam's libraries, and it goes on when the game ends
void deck_clock_start();         // KZ_STEADY_CLOCK=0 or 1: whatever was chosen
