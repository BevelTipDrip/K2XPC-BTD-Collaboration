// The player's two careers: the points, ribbons and wins of SKIRMISH (RANKS AND UNLOCKS), and those of the server.
#pragma once
#include <string>
#include <vector>

void career_update(bool online);                                       // from the game's main thread, again and again, with net_online()
bool career_clean(const std::string& file, unsigned at, const unsigned char* d, unsigned size, std::vector<unsigned char>& out); // what the game writes into its save has SKIRMISH's career, also when it saves online; false: as it is
