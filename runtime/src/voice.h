// Voice chat in an online match (voice.cpp).
#pragma once
#include "runtime.h"
#include <string>
void voice_init();                                                      // after the game code is linked, before the game starts: reads userdata/voice.txt
void voice_tick();                                                      // once per game tick, on the game's thread: who is where
void voice_switch();                                                    // F7 was pressed: on or off. Nothing before that, and nothing without online play. Any thread
// The page MUTE PLAYERS in the pause menu of an online match (port_menu.cpp)
constexpr int VOICE_ROWS = 31;                                          // a match has 32 players at most
bool voice_rows_can();                                                  // whether the page can be opened: an online match, and voice chat was on at some time
void voice_rows_open();                                                 // the rows are made anew: who is here now and can use voice chat, the one heard last first
std::string voice_row(int row, bool state);                             // UTF-8: the name, or whether it is muted; " " for an empty row
void voice_row_press(int row);                                          // muted, or heard again; kept in userdata/voice_muted.txt
void voice_over();                                                      // the program ends: the line about the match in the log, if one is still running
void voice_mix(float* bus, int frames);                                 // the sound thread: adds the voices to the port's 8 channels
