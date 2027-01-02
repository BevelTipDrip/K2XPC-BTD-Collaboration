// K2XPC BTD Edition: what of its changes is on by itself. Each change has a switch of its own, an environment variable, and asks for it once, where it is needed first; many ask before main() runs. So this
// table is put into the environment before any of them can ask. A value given from outside stays as it is: KZ_HZB=0 switches that one off (on Linux in Steam's launch options: KZ_HZB=0 %command%), and
// KZ_DEFAULTS=0 all of them, which leaves K2XPC as it is without them. Only in builds with K2XPC_BTD (CMake: with K2XPC_PACKAGE; linux/ninja.py): tests and development set what they want themselves.
#include "runtime.h"
#include <cstdlib>
#include <cstring>
#ifdef K2XPC_BTD
namespace {
struct Switch { const char* name; const char* value; };
constexpr Switch ALL[] = {
    // the SPU programs of the game written anew for a PC's processor
    { "KZ_ANIM_NATIVE", "1" }, { "KZ_REVERB_NATIVE", "1" }, { "KZ_SYNTH_NATIVE", "1" }, { "KZ_UPDATE_NATIVE", "1" }, { "KZ_GEOMETRY_NATIVE", "1" }, { "KZ_FEEDER_NATIVE", "1" }, { "KZ_VERTICES_NATIVE", "1" },
    { "KZ_PROBES_NATIVE", "2" }, { "KZ_FORWARD_NATIVE", "1" }, { "KZ_SHADOWS_NATIVE", "1" }, { "KZ_RAYCAST_NATIVE", "1" }, { "KZ_KDTREE_NATIVE", "1" }, { "KZ_COLLIDE_WHOLE", "1" }, { "KZ_INTEGRATE_NATIVE", "1" },
    { "KZ_VISIBILITY_NATIVE", "1" }, { "KZ_SKIN", "1" }, { "KZ_SKIN_CARD", "1" }, { "KZ_SKIN_GROUPS", "16" }, { "KZ_MIX_NATIVE", "1" }, { "KZ_MP3_NATIVE", "1" }, { "KZ_DECALS_NATIVE", "1" }, { "KZ_LIGHTS_NATIVE", "1" }, { "KZ_SCHEDULE_NATIVE", "1" }, { "KZ_VISIBLE", "1" }, { "KZ_PARTICLE_VERTEX", "1" }, { "KZ_LIGHT_PROBES", "1" }, { "KZ_RAYS_NATIVE", "1" }, { "KZ_PHYSICS_RAYS", "1" },
    { "KZ_COLLIDE", "1" }, { "KZ_TRIANGLES", "1" },
    // jobs that start sooner, lie better side by side, or are done in parts
    { "KZ_ASIDE", "1" }, { "KZ_TASK_SLOTS", "1" }, { "KZ_LIGHTS_EARLY", "1" }, { "KZ_RAY_SPLIT", "32" }, { "KZ_SOUND_RAYS", "33" }, { "KZ_LIST_HALVES", "4" }, { "KZ_SHADOW_PARTS", "3" },
    { "KZ_TICK_SPREAD", "16" }, { "KZ_MIND_START", "28" }, { "KZ_DECALS_FIRST", "1" }, { "KZ_PARTICLE_FEEDERS", "1" }, { "KZ_PARTICLE_GROUPS", "3" }, { "KZ_MANAGER_NATIVE", "1" }, { "KZ_PHYSICS_LOCK", "1" },
    // the renderer
    { "KZ_HZB", "1" }, { "KZ_QUEUE_STAGES", "1" }, { "KZ_INDEX_KEEP", "1" }, { "KZ_VERTEX_KEEP", "2" }, { "KZ_MEMORY_AHEAD", "1" }, { "KZ_PASS_ONCE", "1" }, { "KZ_PIECE", "100000" }, { "KZ_DEPTH_STRAIGHT", "1" }, { "KZ_GRADING_FOUR", "1" }, { "KZ_SCENE_NEW", "1" }, { "KZ_HALVES_FOUR", "1" }, { "KZ_PROBE_HOMES", "1" }, { "KZ_DRAW_SAME", "1" },
    // the mouse: a reader of its own, and one frame's time of its way in each picture
#ifdef _WIN32
    { "KZ_MOUSE_READER", "2" }, { "KZ_CARD_WATCH", "1" },
#endif
    { "KZ_MOUSE_CUT", "1" },
    // when a frame is handed over
    { "KZ_PRESENT_THREAD", "1" }, { "KZ_POST_AT_ONCE", "1" }, { "KZ_MENU_FPS", "60" }, { "KZ_PRESENT_RESERVE", "auto" }, { "KZ_QUEUE_DRAIN", "1" }, { "KZ_EARLY_BLOCKS", "2" }, { "KZ_READER", "3" },
#ifdef _WIN32
    { "KZ_BEAT", "2" }, { "KZ_MIND_PIECES", "8" }, { "KZ_VERTEX_VRAM", "1" }, { "KZ_FRAMES_AHEAD", "auto" },
#else
    { "KZ_BEAT", "3" }, { "KZ_MIND_PIECES", "2" }, { "KZ_LEAD", "auto" }, { "KZ_ARRIVE", "auto" }, { "KZ_LEAVE_OUT", "2" }, { "KZ_AHEAD_TIGHT", "70" }, { "KZ_DRAW_RECORDS", "3" },
#endif
};
constexpr size_t COUNT = sizeof ALL / sizeof *ALL; constinit bool given[COUNT]{}; constinit bool none = false;
void put(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}
struct Before { Before() { if (const char* e = getenv("KZ_DEFAULTS"); e && *e == '0') { none = true; return; } for (size_t i = 0; i < COUNT; i++) if (getenv(ALL[i].name)) given[i] = true; else put(ALL[i].name, ALL[i].value); } };
}
#ifdef _WIN32
#pragma init_seg(lib)
static const Before before;
#else
static const Before before __attribute__((init_priority(101)));
#endif
void btd_log() {
    kz_log("K2XPC BTD Edition " K2XPC_BTD ", made from K2XPC 1.1.2 with parts of 1.1.3 to 1.2.1"); if (none) { kz_log("switches: KZ_DEFAULTS=0, none of the changes is on by itself"); return; }
    std::string s; for (size_t i = 0; i < COUNT; i++) if (const char* v = getenv(ALL[i].name); given[i] && v && strcmp(v, ALL[i].value)) s += std::string(" ") + ALL[i].name + "=" + v; kz_log("switches: %s", s.empty() ? "all as they come" : ("changed from outside:" + s).c_str());
}
#else
void btd_log() {}
#endif
