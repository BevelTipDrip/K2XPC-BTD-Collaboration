// The rows of the page TROPHIES: port_menu.cpp writes them into the menu, kbm.cpp sees them drawn, gpu/trophies.cpp lays the icons over them.
#pragma once
#include <vector>
constexpr float TROPHY_ICON = 49, TROPHY_LIST = 619;                   // the size of an icon and the width of the list, by which it is known (no other has it). In the menus' picture of 1280x720
int trophy_row_at(float top, float height);                            // port_menu.cpp: which row begins that far down the list, -1 none. A row is as high as its texts need in the language in use
struct TrophyRow { int index; float x, y, cx0, cy0, cx1, cy1, alpha; };  // of its icon, in the same measure, and what cuts it off
void trophy_rows_set(const std::vector<TrophyRow>& rows);              // those of the frame just drawn
void trophy_rows_prepare();                                            // the main menu opens: have the icons ready
