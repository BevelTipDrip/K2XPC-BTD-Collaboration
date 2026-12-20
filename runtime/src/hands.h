// The hands on a valve. The console player turns the controller in the air; here the mouse goes round in circles, or left and right. No dependencies, so tests/pad checks it alone.
#pragma once
#include <algorithm>
#include <cmath>
struct Turning { // how the mouse turns things, clockwise positive: a circle of any size by its angle in radians, a straight stroke by its counts to the right
    double mx = 0, my = 0, dir = 99, h = 0, v = 0; unsigned long long last = 0; struct Step { double round, straight; };
    Step add(int dx, int dy, unsigned long long ms) {
        const double gap = (double)(ms - last); last = ms; if (gap > 250) { mx = my = h = v = 0; dir = 99; } const double keep = std::exp(-gap / 350), some = std::exp(-gap / 80); h = h * keep + std::abs(dx); v = v * keep + std::abs(dy); const bool circle = v > .3 * h; // the last third of a second went up and down as well
        mx = mx * some + dx; my = my * some + dy; double turn = 0; if (mx * mx + my * my < 16) dir = 99; // where it goes on average, so that a trembling hand turns nothing. At the ends of a stroke it goes nowhere
        else { const double d = std::atan2(my, mx); turn = dir > 90 ? 0 : std::remainder(d - dir, 6.283185307); dir = d; if (std::fabs(turn) > 2) turn = 0; }
        return { circle ? turn : 0, circle ? 0. : dx };
    }
};
struct Hands { // Arms reach from lo to hi. While the player holds on, the valve turns the way the mouse turns. At the end of the reach the hands open, go back and take hold again. Let go, they are open and wait where the last turn would go on.
    double owed = 0, against = 0; int way = 1; bool back = false;      // how far the valve has still to follow, in the direction `way` (1 clockwise); how far the mouse went the other way (a hand that draws a circle wobbles)
    struct Want { double hand; bool closed; };
    Want want(bool holds, double turned, double hand, double lo, double hi) {
        if (!holds) { owed = against = 0; back = false; return { way > 0 ? lo : hi, false }; } turned *= way;
        if (turned > 0) { owed = std::min(owed + turned, .8); against = std::max(0., against - turned); } else if ((against -= turned) > .2) { way = -way; owed = against; against = 0; back = false; } // the other way round from here
        const double end = way > 0 ? hi : lo, other = way > 0 ? lo : hi, room = std::fabs(hand - end) / (hi - lo);
        if (back) { if (std::fabs(hand - other) < .05 || (owed > 0 && room > .5)) back = false; } else if (owed > .005 && room < .01) back = true;
        if (back) return { other, false }; if (owed <= .005) return { hand, true }; return { std::min(std::max(hand + way * owed, lo), hi), true };
    }
    void moved(double by) { if (!back) owed = std::max(0., owed - by * way); }
};
