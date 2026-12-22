// What the trophies show over the picture: the pop-up when one is completed, and the icons beside the rows of the page TROPHIES (port_menu.cpp). Like the FPS counter
// (counter.h) they are painted on the CPU by threads of their own and laid over the frame when it is presented. The game's threads only hand over where the rows are.
#pragma once
#include "vk.h"

namespace rsx {
void trophies_present(Present& p);                                     // queue thread, backend_flip, after counter_present
}
