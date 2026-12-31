// KZ_SPEED_LOG (cmake -DKZ_SPEED_LOG=ON): every 600 frames the log says how the work of a frame was spread: who works and who waits, geometry's threads, rays, collisions, the physics' lock, workers woken. Costs little, but not nothing
#pragma once
#ifdef KZ_SPEED_LOG
constexpr bool KZ_WATCHES = true;
#else
constexpr bool KZ_WATCHES = false;
#endif
