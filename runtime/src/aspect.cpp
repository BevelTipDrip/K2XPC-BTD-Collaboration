// ASPECT RATIO: pictures wider or taller than 16:9 (docs/PC_SETTINGS.md).
// The engine always draws a picture of 1280x720 and the renderer makes it as wide and as high as the player wants (res_x, res_y in gpu/memory.h). Two small functions decide what is in it.
// sub_002772E8 says what shape the picture has, 16:9, and the camera, what it leaves out as unseen, and the projection all ask it. sub_002F6750 makes the angle from top to bottom of the one
// from side to side, by dividing it by that shape. So a wide picture gets its own shape from the first, and the second goes on dividing by 16:9: top to bottom stays what it is and more is
// seen at the sides. A picture taller than 16:9 divides by its own shape: side to side stays and more is seen above and below. At 16:9 nothing is changed.
#include "hle.h"
#include "port_settings.h"
#include "services.h"
#include <cmath>
#include <cstring>
PPU_FUNC(orig_002772E8); PPU_FUNC(sub_002772E8); PPU_FUNC(orig_002F6750); PPU_FUNC(sub_002F6750);
static constexpr float NORMAL = 16 / 9.f; static bool normal(float s) { return std::fabs(s - NORMAL) < .001f; }
PPU_FUNC(sub_002772E8) { orig_002772E8(ctx, base); if (const float s = picture_shape(); !normal(s)) ctx.f[1].d = s; } // (settings): the shape of the picture
PPU_FUNC(sub_002F6750) { if (picture_shape() > NORMAL + .001f && ctx.f[2].d > NORMAL) ctx.f[2].d = NORMAL; orig_002F6750(ctx, base); } // (angle, shape): the angle from top to bottom
// What the HUD pins to a place in the world (the arrow over a comrade, the target of a rocket) and the spread of the crosshair it works out with the view, and puts them on its page of
// 1280x720. That page is 16:9 in the middle of the picture (flat_draw in gpu/state.cpp), so the HUD has to be given a view of that shape: the same without what a wide or tall picture shows
// more of. What lies beyond the page then gets a place beyond it, which is where it is seen.
// sub_0066F688 makes the matrices and planes of a view (0x540 bytes) from a frustum: {type, three axes, +28 near, far, left, right, top, bottom}. The renderer (sub_00276AB8) has it make the
// player's view, copies it to +20 of what it hands to everything it draws, and calls the HUD last: sub_0027FB88(hud, that). The HUD gets a copy with the other view. One element, sub_0029AE58,
// makes a view of its own.
PPU_FUNC(orig_0066F688); PPU_FUNC(sub_0066F688); PPU_FUNC(orig_0027FB88); PPU_FUNC(sub_0027FB88);
static constexpr u32 VIEW = 0x540, DRAWN = 0x640; alignas(16) static u8 hud_view[VIEW]; static bool hud_view_ready;
static float frustum(u32 a) { const u32 v = ld32(g_mem + a); float f; memcpy(&f, &v, 4); return f; } static void frustum(u32 a, float f) { u32 v; memcpy(&v, &f, 4); st32(g_mem + a, v); }
PPU_FUNC(sub_0066F688) { // (view, frustum)
    const u32 lr = (u32)ctx.lr, view = (u32)ctx.r[3], f = (u32)ctx.r[4]; const float shape = picture_shape(); const bool player = lr == 0x276BE0;
    if (player) hud_view_ready = false; if (normal(shape) || (!player && lr != 0x29AF18)) return orig_0066F688(ctx, base);
    u32 keep[4]; memcpy(keep, g_mem + f + 0x30, 16); const float w = frustum(f + 0x34), h = frustum(f + 0x38);
    if (shape > NORMAL) { frustum(f + 0x30, -h * NORMAL); frustum(f + 0x34, h * NORMAL); } else { frustum(f + 0x38, w / NORMAL); frustum(f + 0x3C, -w / NORMAL); }
    if (!player) { orig_0066F688(ctx, base); memcpy(g_mem + f + 0x30, keep, 16); return; }
    PPUContext c = ctx; orig_0066F688(c, base); memcpy(hud_view, g_mem + view, VIEW); hud_view_ready = true; memcpy(g_mem + f + 0x30, keep, 16); orig_0066F688(ctx, base);
}
PPU_FUNC(sub_0027FB88) { // (hud, what is drawn with): the HUD of the player's view
    if ((u32)ctx.lr == 0x277108 && hud_view_ready) { static const u32 own = svc_alloc(DRAWN, 16); memcpy(g_mem + own, g_mem + (u32)ctx.r[4], DRAWN); memcpy(g_mem + own + 0x20, hud_view, VIEW); ctx.r[4] = own; }
    orig_0027FB88(ctx, base);
}
