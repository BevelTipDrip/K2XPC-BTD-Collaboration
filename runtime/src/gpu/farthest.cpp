// KZ_HZB: a small picture of how far one can see, made of the depth of each frame's solid scene as soon as that is complete, and sent to main memory. Nobody waits for it: it is told (rsx_depth_ready) when the card is through
// with it and the frame's number has come, which the engine writes at the end of the frame's commands (label E0000048). ../hzb.cpp hides with it what lies behind.
#include "memory.h"
#include "pipeline.h"
#include "../rsx_backend.h"
namespace rsx {
struct Far { Buffer b; u32 frame = 0; bool there = false; }; static Far fars[8]; static Far* open_one; static Image* small; bool farthest_made; /* this frame's */ u32 farthest_waiting; // pictures on their way: whoever draws looks for them
static void tell(Far& f) { if (!f.frame || !f.there) return; rsx_depth_ready(f.frame, (const float*)f.b.mem.map); f.frame = 0; f.there = false; }
void farthest_make(Image* depth) { // before the first draw into something else than the solid scene
    if (!small) { small = color_image(VK_FORMAT_R32_SFLOAT, FAR_W, FAR_H); for (auto& f : fars) f.b = buffer_create(FAR_W * FAR_H * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true, true); }
    farthest_made = true; static u32 at; Far& f = fars[at++ % std::size(fars)]; f.frame = 0; f.there = false; open_one = &f;
    UtilPush p; p.ax = FAR_W; p.ay = FAR_H; convert(depth->samples > 1 ? U_MS_FARTHEST : U_FARTHEST, small, depth, p, false, 0); image_use(small, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, false);
    cmd_fn([i = small->i, b = f.b.b](VkCommandBuffer cb) {
        VkBufferImageCopy c{}; c.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; c.imageExtent = { FAR_W, FAR_H, 1 }; vkCmdCopyImageToBuffer(cb, i, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b, 1, &c);
        VkMemoryBarrier m{ VK_STRUCTURE_TYPE_MEMORY_BARRIER }; m.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; m.dstAccessMask = VK_ACCESS_HOST_READ_BIT; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &m, 0, nullptr, 0, nullptr); });
    farthest_waiting++; cur->done.push_back([&f] { farthest_waiting--; f.there = true; tell(f); }); batch_submit(); // at once: the sooner it is back, the fewer frames behind
}
void farthest_frame(u32 number) { farthest_made = false; if (open_one) { Far& f = *open_one; open_one = nullptr; f.frame = number; tell(f); } }
}
