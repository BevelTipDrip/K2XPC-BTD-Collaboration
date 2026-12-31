// Whether the looking stick steers, beside a mouse, and what is left of it without its trembling (30 December 2026, GitHub issue 122). No engine and no game in here: tests/pad/test_use.cpp.
// Until then one count of the mouse, from a desk that shakes, stopped the stick until the engine asked for the controller again, up to a tick later, and its speed began at nothing; and a stick pushed by less than 37 % stayed dead after it.
// With the game's own curve such a push turns next to nothing, but with STICK ACCELERATION: LINEAR or DYNAMIC 11 and 25 % of the top speed: careful aiming stood still and then jumped.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
struct MouseMeant { // while a controller is in use the mouse takes over only when it goes somewhere: 20 counts within a tenth of a second (0.6 mm at 800 dpi). A desk that shakes sends it to and fro. Its buttons and the keyboard take over at once
    double x = 0, y = 0; int64_t since = -1000; static constexpr int64_t IDLE = 1000, WITHIN = 100; static constexpr double WAY = 20;
    bool add(int dx, int dy, int64_t now, int64_t pad_used) { if (now - pad_used >= IDLE) return true; if (now - since > WITHIN) { since = now; x = y = 0; } x += dx; y += dy; return x * x + y * y >= WAY * WAY; }
};
template <class State> struct LastGood { // a controller that does not answer for a moment (wireless, or asked by two at once) keeps what it said last: otherwise its stick is let go in the middle of a turn. Longer than HOLD: it is gone
    State was{}; int64_t good = -100000; static constexpr int64_t HOLD = 100;
    bool take(bool answered, State& s, int64_t now) { if (answered) { was = s; good = now; return true; } if (now - good >= HOLD) return false; s = was; return true; }
};
struct StickUse { // the axes -1 to 1, times in ms
    static constexpr float PUSHED = .378f /* of an axis: what counts as using the controller, input.cpp */, SAME = .032f /* four steps of a stick's 127: no movement */, MOVED = .12f, BAND = .03f; static constexpr int64_t LIES = 2500, QUIET = 300, FIRM = 60; static constexpr double EASE = 40;
    float at_x = 0, at_y = 0, rest_x = 0, rest_y = 0, x = 0, y = 0; int64_t moved = 0, unsure = 0; double last = 0; bool steers = true, begun = false;
    struct Out { float x, y; bool steers, used; /* the controller is in use because of it */ };
    Out step(float px, float py, float dead, bool mouse, int64_t mouse_quiet, double ms) {
        const int64_t now = (int64_t)ms; auto far = [](float a, float b) { return std::sqrt(a * a + b * b); }; if (!begun) { begun = true; at_x = rest_x = x = px; at_y = rest_y = y = py; moved = now - LIES; last = ms; unsure = now; }
        if (far(px - at_x, py - at_y) > SAME) { at_x = px; at_y = py; moved = now; } const bool lies = now - moved >= LIES; const float length = far(px, py); const bool pushed = std::max(std::fabs(px), std::fabs(py)) > PUSHED; bool used = false;
        // A controller that is put away may rest off its middle. It lies still, a thumb does not: so it steers no more once the mouse is in use, until it is pushed far, or a little while the mouse rests
        if (!mouse) { steers = true; unsure = now; used = length > dead; } // however still it is held: the mouse still takes over by going somewhere
        else if (steers) { if (lies && !pushed) { steers = false; rest_x = px; rest_y = py; } else if (length > dead + SAME && mouse_quiet >= QUIET) used = true; unsure = now; }
        else { if (lies || length < .15f) { rest_x = px; rest_y = py; } const bool little = length > dead + SAME && far(px - rest_x, py - rest_y) > MOVED && mouse_quiet >= QUIET; if (!pushed && !little) unsure = now; else if (pushed || now - unsure >= FIRM) steers = used = true; }
        // The place itself: never further than BAND from the stick's, so a movement shows at once, and what is left of the way, the trembling, over EASE
        const double dt = std::clamp(ms - last, 0., 100.); last = ms; if (const float d = far(px - x, py - y); d > BAND) { x = px - (px - x) * BAND / d; y = py - (py - y) * BAND / d; } const float k = (float)(1 - std::exp(-dt / EASE)); x += (px - x) * k; y += (py - y) * k;
        if (far(px - x, py - y) < .0005f) { x = px; y = py; } return { x, y, steers, used };
    }
};
