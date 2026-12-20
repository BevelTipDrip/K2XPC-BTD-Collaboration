// Trophies for the renderer: a notice to show without holding up the game.
#pragma once
#include <string>
#include <vector>
struct TrophyNotice { int id; char grade; std::string name, detail; std::vector<unsigned char> png; }; // grade P, G, S or B; texts in UTF-8
bool trophy_take_notice(TrophyNotice& out);
