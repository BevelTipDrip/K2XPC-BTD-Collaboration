// Stands in for the runtime: guest memory with video memory at C0000000 and 64 MB of IO memory at 20000000, and no game code.
#pragma once
#include "../../runtime/src/gpu/state.h"
#include "../../runtime/src/gpu/watch.h"
#include "../../runtime/src/rsx_backend.h"
#include "../../runtime/src/runtime.h"
void host_init();
extern unsigned short host_io[512];                                    // IO map in megabytes, FFFF = unmapped
