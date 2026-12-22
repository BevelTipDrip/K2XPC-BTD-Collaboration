// AMD: does this card read a multisampled depth surface back as it was drawn?
//
// The lights, the colour pass by distance, the fog and the post effects read the engine's two-sample depth as a texture. With AMD's own driver for Windows, cards with the chips Navi 21 and Navi 23
// (RX 6600 and RX 6800 XT; not the RX 6700 XT) return one constant for rows 4 to 7 of every 8x8 block whose depth is flat enough to be kept packed, that is, for the second of the two 256-byte
// halves of such a block (D32S8, two samples; drivers 26.8 to 26.12). No image layout helps. Others found the same on their own cards: the port of God of War III (its issue 65), and RPCS3 is right there
// only without MSAA. So where it goes wrong the surfaces get one sample, as with MSAA OFF, and there is no such image any more (docs/RENDERER.md).
//
// The chips that are known get that without asking. Every AMD card is also tried when the game starts: two flat planes are drawn as the engine draws, and read as it reads. KZ_DEPTH_TEST=1 tries any card,
// KZ_DEPTH_TEST=0 leaves test and list out (the fault shows again), KZ_DEPTH_TEST=2 takes the card for one of those chips.
// KZ_DEPTH_FAULT=1 imitates the fault on a card without it.
//
// The RX 580 (Polaris) has another fault, in the engine's 16-bit depth of one sample: the half-size copy of the depth that fog, light beams and particles hide behind, and the shadow maps. Where such a depth
// changes by less than about 16 steps of 2^-24 from pixel to pixel, as on a wall that faces the camera, what is read back runs away from what was drawn (GitHub issue 30, driver 26.11.2, docs/RENDERER.md).
// Those cards get D32F for it (vk.depth16). Chips of that family get it without asking; every other AMD card is tried with nearly flat planes. KZ_D16=0 keeps D16, KZ_D16=1 takes D32F;
// KZ_DEPTH_FAULT=2 imitates the fault.
#include "memory.h"
#include "../port_settings.h"
#include "../gcm.h"
#include "../runtime.h"
#include <cmath>
#include <cstdlib>
#include <string>

namespace rsx {
namespace {
constexpr u32 W = 1920, H = 1080; constexpr VkRect2D MIDDLE{ { W / 4, H / 4 }, { W / 2, H / 2 } };
float plane(int which, float x, float y) { x = x * 2 / W - 1; y = y * 2 / H - 1; return which ? .3f + .05f * x - .05f * y : .6f + .10f * x + .05f * y; } // glsl/plane.vert
struct Kind { const char* name; u32 samples; bool general, shared; };
struct Result { double first, second, low; bool right() const { return first < 1e-3 && second < 1e-3; } }; // shares of wrong texels; low: of those in rows 4 to 7 of 8, in the second reading

Image* depth_image(const Kind& k) {
    ImageDesc d{ vk.depth24, W, H }; d.samples = k.samples; d.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT; d.shared = k.shared;
    Image* i = image_create(d); i->general = k.general; return i;
}
void draw(Image* z, bool clear, int which, bool write, u32 stencil, VkRect2D part) {
    image_use(z, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, true); TargetKey t; t.samples = (u16)z->samples; t.depth = (u16)(z->fmt | (z->general ? DEPTH_GENERAL : 0));
    VkRenderPass rp = render_pass(t); VkImageView v = image_view(z, VK_IMAGE_VIEW_TYPE_2D, z->fmt, z->aspect, SW_ID, 0, 1); VkFramebuffer fb = framebuffer(rp, &v, 1, W, H); VkPipeline p = util_pipeline(U_PLANE, t, 0, write, stencil);
    cmd_fn([=](VkCommandBuffer cb) {
        VkRenderPassBeginInfo bi{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO }; bi.renderPass = rp; bi.framebuffer = fb; bi.renderArea = { { 0, 0 }, { W, H } }; vkCmdBeginRenderPass(cb, &bi, VK_SUBPASS_CONTENTS_INLINE);
        if (clear) { VkClearAttachment a{ VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT }; a.clearValue.depthStencil = { 1, 0 }; VkClearRect r{ bi.renderArea, 0, 1 }; vkCmdClearAttachments(cb, 1, &a, 1, &r); }
        VkViewport vp{ 0, 0, (float)W, (float)H, 0, 1 }; vkCmdSetViewport(cb, 0, 1, &vp); vkCmdSetScissor(cb, 0, 1, &part); vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p); UtilPush push;
        vkCmdPushConstants(cb, pipe_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, &push); vkCmdDraw(cb, 3, 1, 0, (u32)which); vkCmdEndRenderPass(cb); });
}
double wrong(Image* t, bool both, double& low) { // the share of texels that are not on the planes
    const std::vector<u8> d = image_read(t, 4); u64 bad = 0, half = 0;
    for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W * 2; x++) {
        const u8* q = &d[((size_t)y * W * 2 + x) * 4]; const u32 px = x / 2; const float z = (float)(q[3] << 16 | q[2] << 8 | q[1]) / 16777215.f; // depth_bytes in glsl/common.glsl, blue first
        const bool in = both && px >= W / 4 && px < W / 4 + W / 2 && y >= H / 4 && y < H / 4 + H / 2; if (std::fabs(z - plane(in, px + .5f, y + .5f)) > 1e-3f) { bad++; half += (y & 4) != 0; } }
    low = bad ? (double)half / bad : 0; return (double)bad / (W * 2 * H);
}
Result run(const Kind& k) {
    Image* z = depth_image(k), * t[2]; for (Image*& i : t) { ImageDesc d{ VK_FORMAT_B8G8R8A8_UNORM, W * 2, H }; d.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT; i = image_create(d); }
    UtilPush p; p.ax = 2; const Util u = k.samples > 1 ? U_MS_DEPTH_TO_TEXEL : U_DEPTH_TO_TEXEL; const VkRect2D all{ { 0, 0 }, { W, H } };
    draw(z, true, 0, true, 0x80, all); convert(u, t[0], z, p, false, 0);                                            // the G-buffer, and the first light
    for (u32 b = 1; b < 8; b <<= 1) draw(z, false, 1, false, b, MIDDLE);                                            // lights mark their place in the stencil
    draw(z, false, 1, true, 0, MIDDLE); convert(u, t[1], z, p, false, 0);                                           // what is drawn after the lights, and the colour pass
    Result r; r.first = wrong(t[0], false, r.low); r.second = wrong(t[1], true, r.low); for (Image* i : { z, t[0], t[1] }) { framebuffers_drop(i); image_release(i); } return r;
}
std::string say(const Result& r) { char b[120]; if (r.right()) return "right"; snprintf(b, sizeof b, "WRONG (%.1f %% and %.1f %% of the texels, %.0f %% of them in rows 4 to 7 of 8)", r.first * 100, r.second * 100, r.low * 100); return b; }
// Nearly flat planes in bands, drawn by the rasteriser (own = false) or with the depth from the program (own = true), into a depth of one sample without stencil. The share of texels that are off by more than 4 / 65535.
double flat(VkFormat f, bool own) {
    constexpr u32 w = 960, h = 536, BANDS = 8, B = h / BANDS; ImageDesc d{ f, w, h }; d.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT; // as surface_get
    Image* z = image_create(d); ImageDesc c{ VK_FORMAT_R16_UNORM, w, h }; c.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT; Image* t = image_create(c);
    image_use(z, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, true); TargetKey k; k.samples = 1; k.depth = (u16)f; VkRenderPass rp = render_pass(k); VkImageView v = image_view(z, VK_IMAGE_VIEW_TYPE_2D, f, z->aspect, SW_ID, 0, 1);
    VkFramebuffer fb = framebuffer(rp, &v, 1, w, h); VkPipeline p = util_pipeline(own ? U_PLANE_DEPTH : U_PLANE, k, 0, true, 0);
    cmd_fn([=](VkCommandBuffer cb) {
        VkRenderPassBeginInfo bi{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO }; bi.renderPass = rp; bi.framebuffer = fb; bi.renderArea = { { 0, 0 }, { w, h } }; vkCmdBeginRenderPass(cb, &bi, VK_SUBPASS_CONTENTS_INLINE);
        VkClearAttachment a{ VK_IMAGE_ASPECT_DEPTH_BIT }; a.clearValue.depthStencil = { 1, 0 }; VkClearRect r{ bi.renderArea, 0, 1 }; vkCmdClearAttachments(cb, 1, &a, 1, &r); vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
        VkViewport vp{ 0, 0, (float)w, (float)h, 0, 1 }; vkCmdSetViewport(cb, 0, 1, &vp); UtilPush push; vkCmdPushConstants(cb, pipe_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, &push);
        for (u32 b = 0; b < BANDS; b++) { VkRect2D s{ { 0, (s32)(b * B) }, { w, B } }; vkCmdSetScissor(cb, 0, 1, &s); vkCmdDraw(cb, 3, 1, 0, 2 + b); } vkCmdEndRenderPass(cb); });
    convert(U_DEPTH16_TO_TEXEL, t, z, UtilPush{}, false, 0); const std::vector<u8> q = image_read(t, 2); u64 bad = 0;
    for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) {
        const u32 b = y / B; const double e = (b < 4 ? .9931 : .71) + (b & 3) * .00015 * ((x + .5) * 2 / w - 1 + (y + .5) * 2 / h - 1); // glsl/plane.vert
        const u8* g = &q[((size_t)y * w + x) * 2]; bad += std::fabs((g[0] | g[1] << 8) - e * 65535) > 4; }
    for (Image* i : { z, t }) { framebuffers_drop(i); image_release(i); } return (double)bad / (w * h);
}
}
void depth16_choose() {
    static const bool once = [] {
        const char* e = getenv("KZ_D16"), * m = getenv("KZ_DEPTH_TEST"); const int want = e ? atoi(e) : -1, mode = m ? atoi(m) : -1; const bool amd = vk.props.vendorID == 0x1002 && vk.maker_driver; const u32 id = vk.props.deviceID;
        const bool known = amd && ((id >= 0x67C0 && id < 0x6800) || (id >= 0x6980 && id < 0x69A0) || id == 0x6FDF); // Polaris 10, 11 and 12: RX 460 to RX 590, and the RX 580 2048SP
        VkFormatProperties fp; vkGetPhysicalDeviceFormatProperties(vk.phys, VK_FORMAT_D32_SFLOAT, &fp); const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
        const bool can = (fp.optimalTilingFeatures & need) == need; bool use = want == 1 || (want != 0 && mode != 0 && known);
        if (want != 0 && mode != 0 && (amd || mode >= 1)) {
            const u64 t0 = gcm_time_ns(); const double a = flat(VK_FORMAT_D16_UNORM, false), b = flat(VK_FORMAT_D16_UNORM, true), c = can ? flat(VK_FORMAT_D32_SFLOAT, false) : 1, d = can ? flat(VK_FORMAT_D32_SFLOAT, true) : 1; const bool wrong = std::max(a, b) >= 1e-3;
            // a known chip gets D32F also where the test shows nothing: the test is a guess at what the game does
            batch_wait(cur->id); use |= wrong && std::max(c, d) < std::max(a, b);
            kz_log("depth test: 16-bit depth, nearly flat: %s (%.1f %% and %.1f %% of the texels wrong); as 32-bit: %s (%.1f %% and %.1f %%); device %04X%s, %.0f ms", wrong ? "WRONG" : "right", a * 100, b * 100, std::max(c, d) < 1e-3 ? "right" : "WRONG", c * 100, d * 100, id, known ? ", a chip that is known to misread it" : "", (gcm_time_ns() - t0) / 1e6);
        }
        if (use && can) { vk.depth16 = VK_FORMAT_D32_SFLOAT; kz_log("gpu: 16-bit depth is kept as 32-bit on this card"); } return true; }();
    (void)once;
}
u32 depth_safe(u32 n) {
    static const u32 unsafe = [] {
        const char* e = getenv("KZ_DEPTH_TEST"); const int mode = e ? atoi(e) : -1; if (mode == 0) return 0u; const bool amd = vk.props.vendorID == 0x1002 && vk.maker_driver; if (!amd && mode < 1) return 0u;
        const u32 id = vk.props.deviceID; const bool known = mode == 2 || (amd && ((id >= 0x73A0 && id < 0x73C0) || (id >= 0x73E0 && id < 0x7400))); // Navi 21, Navi 23
        const VkPhysicalDeviceLimits& l = vk.props.limits; const u32 can = l.framebufferDepthSampleCounts & l.framebufferStencilSampleCounts & l.sampledImageDepthSampleCounts & l.sampledImageStencilSampleCounts;
        const u64 t0 = gcm_time_ns(); u32 bad = 0; bool two = true;
        for (u32 s = 2; s <= 8; s *= 2) if (can & s) { const Result r = run({ "", s, vk.depth_general, false }); if (s == 2) two = r.right(); if (!r.right()) bad |= s; kz_log("depth test: %u samples: %s", s, say(r).c_str()); }
        if (known || !two) { // for the log alone: what would help
            const Kind other[] = { { "one sample", 1, vk.depth_general, false }, { "two samples, the other layouts", 2, !vk.depth_general, false }, { "two samples, shared with the compute queue", 2, true, true } };
            for (const Kind& k : other) if (!k.shared || vk.families > 1) kz_log("depth test: %s: %s", k.name, say(run(k)).c_str());
        }
        if (known) bad |= two ? 14 : 2; // where the test shows the fault it is also believed about 4X and 8X; where it does not, no MSAA is trusted
        batch_wait(cur->id); kz_log("depth test: device %04X%s, %.0f ms%s", id, known ? ", a chip that is known to misread it" : "", (gcm_time_ns() - t0) / 1e6, bad == 14 ? ": MSAA is off on this card" : bad & 2 ? ": MSAA ORIGINAL and 2X are off on this card" : bad ? ": some MSAA is off on this card" : "");
        msaa_unsafe = bad; return bad; }();
    return unsafe & n ? 1 : n;
}
}
