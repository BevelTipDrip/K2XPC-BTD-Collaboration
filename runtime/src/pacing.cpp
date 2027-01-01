// Even frames (29 Dec 2026, issue 158). The engine moves its world on by the time that went by since its last frame, and a picture went out the moment it was done. The two jitter each in its own way, so that
// what moves on the screen was off by a part of a step although the frame rate held; and a frame limit from outside (RTSS, the driver, an overlay) holds frames back two stages after the engine has chosen
// their time: the pictures come evenly, but show moments 8, 17 or 25 ms apart. No counter sees that. Here
//  - the game's step (398348) follows the clock evenly: a filter of position and speed, exactly one frame of the limit while frames keep up with it. It sums up to the real time;
//  - every picture carries the time it shows, and goes out as long after that as nearly all of the last ones needed (pace_due). A thread of its own waits for that (vk.cpp, shower_main);
//  - a limit from outside is recognised by the time it holds pictures back, and the engine's blanks then keep to its rhythm, just early enough that pictures wait for it a little (pace_outside).
// KZ_PACING=0: all as before. KZ_PACE_LOG=file: records for tools/bench/evenness.py. The step and the thread come from the sister project K3XPC.
#include "hle.h"
#include "gcm.h"
#include "replace.h"
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <mutex>
u64 kz_timebase(); u64 gcm_frame_ns(); u64 gcm_refresh_after(u64 at); bool gcm_own_place();
static const char mode = [] { const char* e = getenv("KZ_PACING"); return e ? *e : '1'; }(); bool pace_on() { return mode != '0'; }
// records of 24 bytes {what << 32 | thread, time in ns, value}: 1 the step (ticks gone by << 32 | ticks given), 2 flip queued, 3 flip carried out, 4 picture done (the time it shows), 5 asked to be shown (how long it was held), 9 shown (the time it shows), 10 the limit from outside (ns; 0: none), 11 held back by (ns), 12 the camera takes the input
void pace_note(u32 what, u64 value, u64 at = 0) {
    static FILE* f = [] { const char* e = getenv("KZ_PACE_LOG"); return e ? fopen(e, "wb") : nullptr; }(); if (!f) return;
    static std::mutex m; std::lock_guard g(m); const u64 r[3] = { (u64)what << 32 | GetCurrentThreadId(), at ? at : gcm_time_ns(), value }; fwrite(r, 8, 3, f); static u32 n; if (++n % 64 == 0) fflush(f);
}
// ---- the time a frame shows, in gcm_time_ns
static std::atomic<bool> on_beat{ false }; static std::atomic<u64> world_ns{ 0 }, length_ns{ 0 }; // of the frame that is being made; how long frames are of late
static u64 world_now() { const u64 w = world_ns; return w && gcm_time_ns() - w + 50000000 < 150000000 ? w : 0; } // 0: nobody keeps it (films, loading)
static constexpr u32 STEP = 0x398348; static PPUFunc* step_orig;
static void step(PPUContext& ctx, u8* base) { // (the game's clock): +8 when it last went on, set to now; +32 the seconds to go on by; +0 not 0: a fixed step instead (+4)
    const u32 self = (u32)ctx.r[3]; const u64 last = ld64(P(self + 8)), now = kz_timebase(); constexpr double MS = 79800; const double raw = (double)(s64)(now - last); // ticks
    static u32 whose; static u64 before; static double ahead, length, sum; // when it was here last; how far the game's time is ahead of the clock; how long a frame is
    const u64 at = gcm_time_ns(); if (!pace_on() || P(self)[0]) { step_orig(ctx, base); static u64 w; const u64 gave = (u64)(ldf32(P(self + 32)) * 79.8e6); w += (u64)(gave / 79.8e-3); if ((s64)(at - w) > 100000000 || (s64)(w - at) > 100000000) w = at; world_ns = w; pace_note(1, (u64)(u32)raw << 32 | (u32)gave); return; }
    double go = raw; const bool goes_on = self == whose && length > 0 && (s64)(last - before) < (s64)MS && raw > 0 && raw < 60 * MS;
    if (goes_on) {
        const double beat_len = gcm_frame_ns() * 79.8e-3; const bool beat = beat_len > 0 && std::fabs(length - beat_len) < .03 * beat_len && std::fabs(ahead) < .25 * beat_len; // the frames keep up with the limit: then the time goes on by exactly that
        const double by_itself = beat ? beat_len : length, off = raw - ahead - by_itself, near_ = std::clamp(off, -1.5 * length, 1.5 * length); // where the clock is, seen from where the game's time would go by itself
        go = std::max(by_itself + (beat ? .02 : .3) * near_, .3 * length); length += beat ? .05 * (std::min(raw, 2 * beat_len) - length) : .05 * near_; length = std::max(length, .5 * MS); ahead += go - raw; if (std::fabs(ahead) > 40 * MS) { go = std::max(raw - (ahead - (go - raw)), 0.); ahead = 0; }
    } else { ahead = 0; length = std::clamp(raw, .5 * MS, 34 * MS); }
    whose = self; before = now; const u64 give = (u64)go; if (goes_on) st64(P(self + 8), kz_timebase() - give);
    step_orig(ctx, base); const double got = ldf32(P(self + 32)) * 79.8e6; if (goes_on && got + .1 * MS < go) { ahead = 0; length = 0; } // the engine gave less than was asked for
    { const double b = gcm_frame_ns() * 79.8e-3; on_beat = b > 0 && std::fabs(length - b) < .03 * b; } length_ns = (u64)(length / 79.8e-3); world_ns = at + (s64)(ahead / 79.8e-3); pace_note(1, (u64)(u32)raw << 32 | (u32)got);
}
void pace_install() { // once the game module is there
    PPUFunc* f = nullptr; for (u32 i = 0; i < kz_func_count; i++) if (kz_func_entries[i].addr == STEP) f = kz_func_entries[i].fn;
    if (f && ld32(P(STEP)) == 0x7D6C42E6) step_orig = (PPUFunc*)kz::replace_function((void*)f, (void*)&step);
    if (!step_orig) kz_log("pacing: %06X is not as expected (%08X): the game's step stays as it is", STEP, ld32(P(STEP)));
}
// ---- it goes along with the picture: the engine's thread queues one flip per frame, the queue thread takes them in the same order
static std::atomic<u64> ring[64]; static std::atomic<u32> put{ 0 }, got{ 0 }; static std::atomic<u64> flip_shows{ 0 };
void pace_queue_flip() { static u64 last; u64 w = world_now(); if (w == last) w = 0; else last = w; const u32 n = put; ring[n % 64] = w; put = n + 1; pace_note(2, w); }
// Films, menus and loading screens go by without the game's step. Their pictures get the time of their flip, evened out; bit 0 tells such a time from the others
static std::atomic<u64> flip_ns{ 0 }; // how long one is, of late
static u32 no_step; // that many in a row
static u64 flips_even() { // the queue thread's
    static u64 last; static double even, len; const u64 now = gcm_time_ns(); const double took = (double)(now - last); last = now; if (++no_step < 4) return 0;
    if (no_step == 4 || took > 1e8) { even = (double)now; len = took; return 0; }
    len += std::clamp(took - len, -len * .3, len * .3) * .05; const double own = (double)gcm_frame_ns(), l = own > 0 && std::fabs(len / own - 1) < .03 ? own : len, off = (double)now - (even + l);
    even = std::fabs(off) > l * .5 ? (double)now : even + l + off * .08; flip_ns = (u64)l; return (u64)even | 1;
}
void pace_take_flip() { u32 n = got; const u32 p = put; if (p - n > 64) n = p; u64 w = 0; if (n != p) { w = ring[n % 64]; n++; } if (w) no_step = 0; got = n; pace_note(3, w); flip_shows = w ? w & ~1ull : flips_even(); }
u64 pace_flip_shows() { return flip_shows.exchange(0); }
// ---- a limit from outside. The shower's thread tells how long each picture was held back in its present; vblank_main asks for the rhythm.
// Being held back proves nothing: a present can take 2 ms on its own, and then every scene the computer is too slow for looked like a limit; the engine kept to it, and the frame rate stayed down for good after
// a few explosions (issue 169). But a real limit lets the pictures out at its own times: one that is handed over 1 ms later is held 1 ms less, and still comes at the same moment. So some are handed over later on
// purpose, four, then four not, three times: before a limit is believed, and every 64 pictures from then on. The answer also tells how much of the time is the present's own.
static std::atomic<u64> cap_ns{ 0 }; static std::atomic<s64> cap_shift{ 0 };
u64 pace_outside(s64* shift) { const u64 c = cap_ns; if (c && shift) *shift = cap_shift.exchange(0); return c; }
static std::atomic<u32> later_ns{ 0 }; // the test runs: by how much
u32 pace_later() { static u32 n; const u32 d = later_ns; if (!d) { n = 0; return 0; } return n++ / 4 % 2 ? 0 : d; } // the recorder, once a picture: how much later it is handed over, before the submit and before the present
// Some drivers hold a limit only on average: a handful of pictures goes out as fast as they come, then one waits for all of them (GitHub issue 198: 117 a second, half the frames in 4.4 ms, every 5th to 8th in 25 to 38). What is
// above looks for a wait in nearly every picture and never sees that. Here: when the waits come like that and the average stays the same, the engine keeps evenly to the average, and then nothing waits any more. If that does not
// help it is left alone; and the rhythm gets a little faster all the time until something waits again, so that it ends when the limit does. KZ_BURSTS=0: without.
std::atomic<bool> pace_short{ false }; // the shower gives the driver no more than two pictures then (vk.cpp, gate): more would pile up there unseen
bool pace_hidden = false; // the shower's: this picture waited because more than one lay in the driver, not in the call that shows it
std::atomic<bool> pace_new_display{ false }; // another swapchain: a limit that was there may be gone (a window instead of fullscreen), so all is looked for anew
static bool pace_bursts(u64 back, u64 wait, bool other) { // true: it has the rhythm
    constexpr u32 N = 64; static const bool on = [] { const char* e = getenv("KZ_BURSTS"); return !e || *e != '0'; }(); static u64 last, banned, ban = 10000000000ull; static double sum, waits, before, keep, first, kept; static u32 n, big, row, since, shifts, calm, tries, slow, told; // since: pictures since the last wait; kept: the sum of the rhythm over them
    static u64 from, to; static u32 at, from_at, to_at; // the first and the last long wait: between them lie whole bursts, so that gives the limit to a thousandth
    const u64 took = back - last; last = back; auto fresh = [&] { n = big = 0; sum = waits = 0; }; auto none = [&] { row = 0; from = to = 0; };
    auto off = [&](const char* why, bool failed) { keep = 0; cap_ns = 0; cap_shift = 0; pace_short = false; none(); fresh(); pace_note(10, 0); if (failed) { banned = back + ban; ban = std::min<u64>(ban * 4, 600000000000ull); } if (told++ < 20) kz_log("pacing: %s", why); };
    if (!on || other) { none(); fresh(); return false; } if (took > 150000000) { if (keep) off("a long frame: do the bursts come back?", false); none(); fresh(); return false; }
    n++; at++; sum += (double)took; if (wait > 300000) waits += (double)wait; if (wait > 3000000 && wait > took / 2) { big++; if (!from) { from = back; from_at = at; } to = back; to_at = at; }
    if (!keep) {
        if (n < N) return false; const double m = sum / N, part = waits / sum; const u32 b = big; fresh(); const u64 own = gcm_frame_ns();
        if (b < 4 || b > N / 2 || part < .2 || back < banned || m > 5e7 || (row && std::fabs(m / before - 1) > .12)) { none(); return false; } // some wait, and long; the others go by
        before = m; if (++row < 4) return false; const double limit = (double)(to - from) / (to_at - from_at); none(); if (own && limit < own * 1.001) return false;
        keep = first = limit; since = shifts = calm = tries = slow = 0; kept = 0; cap_shift = 0; cap_ns = (u64)keep; pace_short = true; pace_note(10, (u64)keep); if (told++ < 20) kz_log("pacing: pictures go out in bursts, %.1f a second on average (%u of %u waited, %.0f %% of the time): a frame limit from outside; frames keep to the average", 1e9 / keep, b, N, part * 100); return true;
    }
    // One picture may always lie in the driver unseen; the one after it waits only for what is more than that. So a wait means: a frame and that much behind. All of it is let go once, and by the number of pictures it took to gather,
    // this rhythm was faster than the limit's.
    static double most; static u32 k; since++; kept += keep; static bool pace_hidden_most; if ((double)wait > most) { most = (double)wait; pace_hidden_most = pace_hidden; } if (++k >= 16) { const double w = most; most = 0; k = 0;
        if (w > 1500000 && since > 16) { const double late = (pace_hidden_most ? keep : 0) + std::min(w, 2 * keep); // a present takes up to half a millisecond on its own
             if (since >= 48) { const double is = std::clamp((kept + late) / since, first * .97, first * 1.03); first = tries && std::fabs(is / first - 1) < .004 ? (first + is) / 2 : is; } tries = 0; keep = first * 1.0005; /* just slower than the limit: then nothing waits */ cap_ns = (u64)keep; cap_shift = (s64)late; since = calm = 0; kept = 0; fresh(); if (++shifts >= 24) { off("keeping to the average does not stop the bursts", true); return false; } return true; } }
    if (n < N) return true; const double m = sum / N, part = waits / sum; fresh(); if (shifts && calm > 2) shifts--;
    slow = m > keep * 1.05 && part < .05 ? slow + 1 : 0; if (slow >= 3) { slow = 0; off("slower than the limit: nothing to keep to", false); return false; }
    if (++calm > 16) { if (!tries) { since = 0; kept = 0; } if (++tries > 3) { off("no bursts any more, also faster: the limit is gone", false); return false; } keep *= .985; } // is it still there? Every 1,000 pictures or so a little faster: then something waits after some 75 more, or never
    cap_ns = (u64)keep;
    return true;
}
void pace_shown(u64 back, u64 held, u32 later, u64 starved) { // the present came back at `back`, after `held` ns; it was handed over `later` on purpose
    constexpr u32 N = 32; constexpr double WAIT = 900000, SOME = 400000, LATER = 800000; static double h[N]; static u64 t[N]; static u32 n, waited; static double cap; static u64 banned, ban = 2000000000ull; // h, t: of the last pictures; waited: one bit for each
    static double with[16], without[16], base; static u32 withs, withouts, same, last_later, since, next, bad, good; static bool testing; // base: what a present takes although nothing waits
    const u64 was = n ? t[(n - 1) % N] : 0; pace_note(11, held); if (pace_new_display.exchange(false)) { if (cap) { cap = 0; cap_ns = 0; cap_shift = 0; pace_note(10, 0); } n = bad = good = 0; testing = false; later_ns = 0; withs = withouts = 0; pace_bursts(back + 1000000000, 0, false); }
    if (pace_bursts(back, std::max(held, starved), cap != 0 || testing)) { n = 0; return; } static const bool say = getenv("KZ_PACE_SAY") != nullptr;
    auto test = [&](bool on) { testing = on; withs = withouts = same = 0; last_later = ~0u; later_ns = on ? (u32)LATER : 0; };
    auto off = [&](const char* why) { cap = 0; cap_ns = 0; cap_shift = 0; n = 0; test(false); pace_note(10, 0); static u32 told; if (told++ < 20) kz_log("pacing: %s", why); };
    if (n && back - was > 150000000) { n = 0; if (cap) off("a long frame: is there still a frame limit from outside?"); else if (testing) test(false); } // loading: from the start
    h[n % N] = (double)(held + later); t[n % N] = back; n++; waited = waited << 1 | (held > SOME); // as it would have been
    if (testing) { // the first two of four still show the ones before
        same = later == last_later ? same + 1 : 0; last_later = later; if (same >= 2) { if (later && withs < 16) with[withs++] = (double)held; else if (!later && withouts < 16) without[withouts++] = (double)held; }
        if (withs >= 6 && withouts >= 6) {
            std::sort(with, with + withs); std::sort(without, without + withouts); const double usually = without[withouts / 2], less = usually - with[withs / 2]; test(false); next = 64;
            if (say) kz_log("PS test: held %.2f, less %.2f, base %.2f, cap %.2f, bad %u good %u", usually / 1e6, less / 1e6, base / 1e6, cap / 1e6, bad, good);
            const bool yes = less > .5 * LATER; if (!cap) {
                if (n < N) return; good = yes ? good + 1 : 0; bad = yes ? 0 : bad + 1; if (good < 2) { if (bad < 2) test(true); else { bad = 0; banned = back + ban; ban = std::min<u64>(ban * 2, 60000000000ull); } return; } // twice, for the frames before may still have been catching up. Until then nothing is slowed down
                double a[N - 1]; for (u32 i = 0; i + 1 < N; i++) a[i] = (double)(t[(n + i + 1) % N] - t[(n + i) % N]); std::nth_element(a, a + N / 2, a + N - 1);
                if (const u64 own = gcm_frame_ns(); own && a[N / 2] < own * 1.001) { good = 0; return; } // that is the engine's own rhythm
                cap = a[N / 2]; since = bad = good = 0; base = 0; cap_shift = 0; cap_ns = (u64)cap; pace_note(10, (u64)cap); static u32 told; if (told++ < 20) kz_log("pacing: a frame limit from outside, %.2f a second: frames keep to it", 1e9 / cap); return;
            }
            if (yes) base = std::min(base * .8, std::max(0., usually - LATER)); else if (less < .25 * LATER && usually < 6000000) base = usually; // nothing waited: all of it is the present's own. That is looked for from below, for it may get less
            if (yes) { bad = 0; if (++good == 10) ban = 2000000000ull; } else { next = 32; if (++bad == 3) { banned = back + ban; ban = std::min<u64>(ban * 4, 600000000000ull); off("that was no frame limit"); return; } } // (after the first the frames start earlier, and then there is something that waits)
        }
    }
    if (n < N) return;
    u64 apart[N - 1]; for (u32 k = 0; k + 1 < N; k++) apart[k] = t[(n + k + 1) % N] - t[(n + k) % N]; std::sort(apart, apart + N - 1); const double usual = (double)apart[N / 2]; /* the usual time between two; single long frames do not count */ double s[N]; std::copy(h, h + N, s); std::sort(s, s + N); const double q = s[1]; // nearly every picture waits for the limit this long at least
    if (!cap) {
        const u64 own = gcm_frame_ns(); if (testing || back < banned || s[N / 8] < 1200000 || usual > 7e7 || (own && usual < own * 1.001) || apart[N - 5] - apart[3] > .1 * usual) return; // nearly every picture was held back, and they come evenly, and slower than the engine lets them go
        good = bad = 0; test(true); return;
    }
    if (++since > N) {
        if (std::popcount(waited) < 4) { off("no frame limit from outside any more"); return; } // or the frames do not reach it
        if (std::fabs(usual / cap - 1) > .03) { off("another frame rate: is there still a frame limit from outside?"); return; } // a limit does not change with the scene
    }
    if (!testing && next && !--next) test(true);
    if (waited == ~0u) cap += .1 * (usual - cap); else if (!(waited & 1)) cap *= .9995; // only while every picture is held back is the time between them the limit's. Not held back at all: is this slower than the limit?
    cap_ns = (u64)cap; if (!testing && cap_shift.load() == 0) { const s64 by = (s64)std::clamp((q - base - WAIT) / 6, -cap / 20, cap / 6); cap_shift = by; for (auto& x : h) x -= (double)by; } // what comes will wait that much less
}
// ---- when to show a picture. The shower's
u64 pace_due(u64 world, u64 ready) {
    constexpr u32 N = 64; static double took[N]; static u32 n; static u64 last; if (!world || !pace_on() || gcm_own_place()) { n = 0; return ready; }
    const bool flips = world & 1; const u64 length = flips ? flip_ns : length_ns; static bool capped, were; if (ready - last > 200000000 || capped != (cap_ns != 0) || were != flips) n = 0; capped = cap_ns != 0; were = flips; last = ready; took[n++ % N] = (double)(s64)(ready - world); double s[N]; const u32 k = std::min(n, N); std::copy(took, took + k, s); static const u32 part = [] { const char* e = getenv("KZ_PACE_PART"); return e ? (u32)atoi(e) : 0u; }(); const u64 own = gcm_frame_ns(); const bool beat = flips ? own && std::fabs((double)length - own) < .03 * own : on_beat.load(); const u32 i = std::min(k - 1, k * (part ? part : beat ? 95 : 70) / 100); std::nth_element(s, s + i, s + k); // frames that keep a limit differ little
    static double hold; hold = k < 16 || std::fabs(s[i] - hold) > 3e6 ? s[i] : hold + std::clamp((s[i] - hold) * .1, -.06e6, .1e6); // moves by little at a time
    const u64 most = std::min<u64>(length / 2, 8000000); u64 due = (u64)((s64)world + (s64)hold); // may lie before `ready`
    // A monitor with a fixed refresh that the frames follow: shown shortly before a refresh, some pictures would make it and some not. So they all go out a little later, just behind it; that much changes by little at a time too
    static double aside; static bool just_before; if (const u64 r = gcm_refresh_after(due)) { const double before = (double)(r - due); just_before = before < (just_before ? 1.1e6 : .6e6); aside += std::clamp((just_before ? before + .15e6 : 0) - aside, -.03e6, .03e6); due += (u64)aside; } else aside = 0;
    return due <= ready ? ready : due - ready > most ? beat ? ready : ready + most : due;
}
