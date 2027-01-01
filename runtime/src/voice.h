// Voice chat in an online match (voice.cpp).
#pragma once
#include "runtime.h"
void voice_init();                                                      // after the game code is linked, before the game starts: reads userdata/voice.txt
void voice_tick();                                                      // once per game tick, on the game's thread: who is where
void voice_switch();                                                    // F7 was pressed: on or off. Nothing before that, and nothing without online play. Any thread
void voice_over();                                                      // the program ends: the line about the match in the log, if one is still running
void voice_mix(float* bus, int frames);                                 // the sound thread: adds the voices to the port's 8 channels
