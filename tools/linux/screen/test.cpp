// a pretended Steam Deck: SDL always tells 89.887 Hz, the kernel the real rate, which changes every 20 seconds; the engine's blank as in gcm.cpp
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstdarg>
static int fake_ioctl(int, unsigned long, void*); static int fake_ioctl(int f, unsigned long w, int) { return fake_ioctl(f, w, nullptr); } static int fake_open(const char* p, int) { return p[13] == '0' ? 100 : -1; } static int fake_close(int) { return 0; }
#define ioctl fake_ioctl
#define open fake_open
#define close fake_close
#include SOURCE
#undef ioctl
static double now; static double rate_at(double t) { static const double r[] = { 90.004, 60.003, 62.019, 59.0, 60.003, 50.0, 60.003, 90.004, 60.003 }; return r[std::min((int)(t / 20), 8)]; }
static int fake_ioctl(int, unsigned long w, void* a) {
    static double base = 0, hz = 0; static u32 seq = 0; if (hz != rate_at(now)) { base = now; hz = rate_at(now); }
    if (w == DRM_IOCTL_MODE_GETRESOURCES) { auto* r = (drm_mode_card_res*)a; if (r->crtc_id_ptr) *(u32*)r->crtc_id_ptr = 7; r->count_crtcs = 1; return 0; }
    if (w == DRM_IOCTL_MODE_GETCRTC) { auto* c = (drm_mode_crtc*)a; c->mode_valid = 1; c->mode.hdisplay = 800; c->mode.vdisplay = 1280; c->mode.htotal = 1000; c->mode.vtotal = 1000; c->mode.clock = (u32)(hz * 1000 + .5); return 0; }
    if (w == DRM_IOCTL_WAIT_VBLANK) { auto* v = (drm_wait_vblank_t*)a; const double n = std::floor((now - base) * hz), t = 1000 + base + n / hz; seq = (u32)(u64)((1000 + base) * 60 + n); v->reply.tval_sec = (long)t; v->reply.tval_usec = (long)((t - (long)t) * 1e6); v->reply.sequence = seq; return 0; }
    return 0; }
extern "C" { SDL_DisplayID SDL_GetDisplayForWindow(SDL_Window*) { return 1; } SDL_DisplayID SDL_GetPrimaryDisplay() { return 1; } Uint64 SDL_GetTicks() { return (Uint64)(now * 1000); }
const SDL_DisplayMode* SDL_GetCurrentDisplayMode(SDL_DisplayID) { static SDL_DisplayMode m{}; m.w = 1280; m.h = 800; m.refresh_rate = 89.887f; m.pixel_density = 1; return &m; } }
bool sdl_window_thread(std::function<void()> what, bool wait) { what(); return true; }
void kz_log(const char* f, ...) { va_list a; va_start(a, f); printf("      %6.1f s  ", now); vprintf(f, a); puts(""); va_end(a); }
int main(int argc, char** argv) {
    const int fps = argc > 1 ? atoi(argv[1]) : 60; const double want = fps == 30 ? 60 : fps == 45 ? 90 : fps; double next = 1000, from = 0; int frames = 0, on_n = 0; double part = 5;
    for (now = 0; now < 180;) { bool sync; display_follow(&sync); const double was = next; next += 1001 / (1000 * want); bool one = false; double due; const bool on = display_next(was, want, fps == 30 || fps == 45 ? fps : want, due, one); if (on) next = due; now = next - 1000;
        frames++; on_n += on; if (now >= part) { printf("%5.0f s: screen %6.3f Hz, blanks %6.3f a second, %s\n", part, rate_at(part - 1), frames / (now - from), on_n == frames ? "on the screen" : on_n ? "partly" : "ON THE TIMER"); from = now; frames = on_n = 0; part += 5; } }
}
