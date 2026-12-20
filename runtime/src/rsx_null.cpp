// KZ_GPU=null: runs the engine without a renderer. NOTHING IS DRAWN. Keeps the command queue moving so boot can continue, says so, and
// answers GPU pixel counts with a made-up FIXED value, logged as such. Whatever the engine decides from such a count (light visibility,
// occlusion, coronas) is meaningless until a renderer measures it.
#include "gcm.h"
#include "rsx_backend.h"
static constexpr u32 FAKE_PIXELS = 1000;
static u32 draws, since_clear, dma_report = 0x66626660;
static void null_init() { kz_log("gpu: NO RENDERER - commands are consumed, nothing is drawn"); }
static void null_method(u32 m, u32 v) {
    switch (m) {
    case 0x1808: if (v) { draws++; since_clear++; } return;
    case 0x01A8: dma_report = v; return;
    case 0x17C8: since_clear = 0; return;
    case 0x1800: { // report {u64 time in ns, u32 value, u32 0}; type 1 counts pixels that passed the depth test
        if (v >> 24 != 1) kz_fatal(nullptr, "gpu: report type %u needs the renderer", v >> 24);
        u32 ea = gcm_report_ea(dma_report, v & 0xFFFFFF), px = since_clear ? FAKE_PIXELS : 0; // no draw since the counter was cleared: exactly zero pixels
        static u64 fakes; if (px && (++fakes <= 5 || fakes % 1000 == 0)) kz_log("gpu: NO RENDERER - report at %08X answered with the FIXED value %u pixels (fake answer %llu)", ea, px, fakes);
        st32(g_mem + ea + 8, px); st32(g_mem + ea + 12, 0); st64(g_mem + ea, gcm_time_ns()); return; }
    }
}
static void null_flip(u32 offset, u32, u32 w, u32 h) {
    static u32 n; if (++n <= 3 || n % 300 == 0) kz_log("gpu: flip %u, buffer %08X %ux%u, %u draw calls consumed", n, offset, w, h, draws); draws = 0;
}
const RsxBackend rsx_null = { null_init, null_method, [](u32 m, const u32* w, u32 n, bool same) { for (u32 i = 0; i < n; i++) null_method(same ? m : m + i * 4, __builtin_bswap32(w[i])); }, [] {}, null_flip, [](int) {}, [] {}, [](u32, u32) {}, [](u32, u32) { return false; } };
