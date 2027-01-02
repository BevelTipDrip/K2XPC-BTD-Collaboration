// The players' build (CMake: -DKZ_PLAYER=ON), in front of every source file of the exe and the renderer: the switches that only log, record, measure or check
// are never set in it, and the compiler knows that. So what they guard is not in the program at all, instead of being asked for at every draw, job and import.
// A switch that changes what the game does, or that a player may be asked to set (KZ_BUGS, KZ_FRAMES, KZ_LOG_TIME ...), does not belong in this list.
#pragma once
#include <cstdlib>  // first: the C++ library of Linux takes a macro called getenv back in here
constexpr bool kz_tools_only(const char* name) {
    constexpr const char* ALL[] = {
        "KZ_WAITS", "KZ_WAITS_HASH", "KZ_WAITS_JOBS", "KZ_WAITS_LAST", "KZ_WAITS_TOUCH", "KZ_TRANSFERS", "KZ_TRANSFERS_FRAMES", "KZ_TIMELINE", "KZ_TIMELINE_FRAMES", // recorders
        "KZ_PROFILE", "KZ_PROFILE_JOBS", "KZ_PROFILE_PC", "KZ_SAMPLE", "KZ_MAIN_STACKS", "KZ_SPU_STACKS", "KZ_JOBSTATS", "KZ_GPU_PROFILE", "KZ_GPU_PASSES", "KZ_GPU_TRACE",
        "KZ_LATENCY", "KZ_PRESENT_LOG", "KZ_PACE_LOG", "KZ_SLOW", "KZ_SLOW_CALLS",
        "KZ_DRAW_LOG", "KZ_DRAW_LOG_FP", "KZ_DRAW_SEEN", "KZ_CONV_LOG", "KZ_FLAT_LOG", "KZ_FLASH_LOG", "KZ_FS_LOG", "KZ_SPU_LOG", "KZ_CAM_LOG", "KZ_CHEAT_LOG", "KZ_GYRO_LOG", // logs
        "KZ_HINT_LOG", "KZ_JIT_LOG", "KZ_KBM_LOG", "KZ_LUA_LOG", "KZ_MENU_LOG", "KZ_STICK_LOG", "KZ_TRACE_IMPORTS", "KZ_IOWATCH", "KZ_SMALL_WATCH", "KZ_DBG_POST", "KZ_DBG_ZOOM",
        "KZ_NATIVE_CHECK", "KZ_INDEX_CHECK", "KZ_HZB_CHECK", "KZ_VISIBLE_CHECK", "KZ_SKIN_CHECK", "KZ_RAY_CHECK", "KZ_RAY_MEMORY_CHECK", "KZ_CHORE_CHECK", "KZ_POST_CHECK", // checks
        "KZ_SPV_DUMP", "KZ_AUDIO_DUMP", "KZ_POST_CAPTURE", "KZ_PROBE", "KZ_TEST_KEPT", "KZ_MIND_TEST", "KZ_MIND_TURNS" };
    for (const char* t : ALL) { const char* n = name; while (*n && *n == *t) n++, t++; if (*n == *t) return true; }
    return false;
}
#define getenv(name) (kz_tools_only(name) ? nullptr : (getenv)(name))
