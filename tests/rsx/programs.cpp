// Runs the shipped programs on the GPU with random inputs and compares every result with the reference evaluator.
// Fragment programs go through the whole renderer: microcode and patched constants in guest memory, RSX texture and vertex state,
// four float targets. Vertex programs run with their outputs captured.
#include "rig.h"
#include "eval.h"
#include <algorithm>
#include <cfloat>
#include <cstring>
#include <set>
namespace {
struct Prog { u32 kind, control; std::vector<u8> code; std::vector<u16> patched; char name[17]; };
std::vector<Prog> load(const char* path) {
    FILE* f = fopen(path, "rb"); if (!f) { printf("cannot open %s\n", path); exit(1); } std::vector<u8> d; fseek(f, 0, SEEK_END); d.resize(ftell(f)); rewind(f); size_t n = fread(d.data(), 1, d.size(), f); fclose(f); if (n != d.size() || memcmp(d.data(), "KZP1", 4)) exit(1);
    u32 c; memcpy(&c, &d[4], 4); std::vector<Prog> v; size_t at = 8; for (u32 i = 0; i < c; i++) { u32 h[4]; memcpy(h, &d[at], 16); Prog p; p.kind = h[0]; p.control = h[1]; for (int k = 0; k < 8; k++) snprintf(p.name + k * 2, 3, "%02x", d[at + 16 + k]); at += 24; p.patched.resize(h[3]); memcpy(p.patched.data(), &d[at], h[3] * 2); at += (h[3] * 2 + 3) & ~3u; p.code.assign(&d[at], &d[at] + h[2]); at += h[2]; v.push_back(std::move(p)); }
    return v;
}
std::mt19937 rng(20261214); float rnd(float a, float b) { return a + (b - a) * (rng() % 100001) / 100000.f; }

struct Hull { float lo = INFINITY, hi = -INFINITY; bool undefined = false; void add(float v) { if (!std::isfinite(v)) undefined = true; else { lo = std::min(lo, v); hi = std::max(hi, v); } } bool has(float v) const { float m = std::max({ std::fabs(lo), std::fabs(hi), 1e-6f }), slack = m * 4e-6f + (hi - lo) * .5f; return v >= lo - slack && v <= hi + slack; } };
constexpr int NOISE = 24;

constexpr u32 TILE = 4, GRID = 32, SIZE = TILE * GRID, PER = GRID * GRID;
struct Scene { float base[15][4], dx[15][4], dy[15][4]; u8 kind[16]; std::vector<u8> code; u32 in_mask, tex_mask; };
u8 texels[16][8 * 8 * 4], faces[16][6][4]; float shadow_at[16]; u32 tex_ea, cube_ea, depth_ea;

void lookup(const Scene& s, u32 u, const float a[4], float o[4], ref::Noise& n) {
    auto bytes = [&](const u8* p) { o[0] = p[1] / 255.f; o[1] = p[2] / 255.f; o[2] = p[3] / 255.f; o[3] = p[0] / 255.f; }; float e = n.scale ? 2e-4f : 0; // texture coordinates have 8 bits below the texel on most hardware, so stay clear of edges
    if (s.kind[u] == TK_SHADOW) { float r = std::clamp(a[2], 0.f, 1.f), v = n.abs(r, 1e-6f) <= shadow_at[u]; for (int c = 0; c < 4; c++) o[c] = v; if (!std::isfinite(a[2])) o[0] = NAN; return; }
    if (s.kind[u] == TK_CUBE) { float x = n.rel(a[0], 1000), y = n.rel(a[1], 1000), z = n.rel(a[2], 1000), ax = std::fabs(x), ay = std::fabs(y), az = std::fabs(z); if (!std::isfinite(ax + ay + az)) { o[0] = o[1] = o[2] = o[3] = NAN; return; } int f = az >= ax && az >= ay ? (z < 0 ? 5 : 4) : ay >= ax ? (y < 0 ? 3 : 2) : (x < 0 ? 1 : 0); bytes(faces[u][f]); if (ax + ay + az == 0) o[0] = o[1] = o[2] = o[3] = NAN; return; }
    float uv[2]; for (int i = 0; i < 2; i++) { float v = n.abs(a[i], e + std::fabs(a[i]) * 1e-6f); if (!std::isfinite(v) || std::fabs(v) > 60000) { o[0] = o[1] = o[2] = o[3] = NAN; return; } uv[i] = v - std::floor(v); } int x = (int)(uv[0] * 8) & 7, y = (int)(uv[1] * 8) & 7; bytes(&texels[u][(y * 8 + x) * 4]);
}

struct Verdict { u64 compared = 0, undefined = 0, wrong = 0, kills = 0; };
// Evaluates one tile and compares it with what the GPU wrote; returns the number of wrong components. why: first one found.
u32 judge(const Scene& s, const std::vector<u8>& code, u32 control, const std::vector<float>* got, u32 tile, Verdict& v, char* why) {
    u32 tx = tile % GRID * TILE, ty = tile / GRID * TILE, wrong = 0; float w = 2;
    for (u32 q = 0; q < 4; q++) { // the four quads of a tile
        Hull h[4][4][4]; u32 written = 0, dead[4]{}; 
        for (int run = 0; run <= NOISE; run++) {
            ref::Noise n; n.rng.seed(run * 7919 + tile * 4 + q + 1); n.scale = run ? (run & 1 ? 1.f : 2.f) : 0; ref::Pixel in[4]; ref::Result out[4];
            for (u32 L_ = 0; L_ < 4; L_++) { float px_ = tx + (q & 1) * 2 + (L_ & 1) + .5f, py = ty + (q >> 1) * 2 + (L_ >> 1) + .5f; for (u32 k = 1; k < 14; k++) for (u32 c = 0; c < 4; c++) { float b = s.base[k][c] + s.dx[k][c] * (px_ - tx) + s.dy[k][c] * (py - ty); in[L_].in[k][c] = n.abs(b, 4e-7f * (1 + std::fabs(s.base[k][c]))); } in[L_].in[0][0] = px_; in[L_].in[0][1] = py; in[L_].in[0][2] = .5f; in[L_].in[0][3] = 1 / w; for (u32 c = 0; c < 4; c++) in[L_].in[14][c] = 1; }
            ref::fragment(code.data(), control, in, out, [&](u32 u, const float a[4], float o[4]) { lookup(s, u, a, o, n); }, n);
            for (u32 L_ = 0; L_ < 4; L_++) { dead[L_] += out[L_].killed; written = out[L_].written; for (u32 t = 0; t < 4; t++) for (u32 c = 0; c < 4; c++) h[L_][t][c].add(out[L_].color[t][c]); }
        }
        for (u32 L_ = 0; L_ < 4; L_++) { u32 x = tx + (q & 1) * 2 + (L_ & 1), y = ty + (q >> 1) * 2 + (L_ >> 1); if (dead[L_] && dead[L_] <= NOISE) { v.undefined += 4; continue; } if (dead[L_]) v.kills++;
            for (u32 t = 0; t < 4; t++) if (written >> t & 1) for (u32 c = 0; c < 4; c++) { const Hull& k = h[L_][t][c]; if (k.undefined) { v.undefined++; continue; } float g = got[t][(y * SIZE + x) * 4 + c]; v.compared++; if (dead[L_] ? g == 0 : k.has(g)) continue; if (!wrong++) snprintf(why, 200, "target %u component %u pixel %u,%u: GPU %.9g, evaluator %.9g .. %.9g%s", t, c, x - tx, y - ty, g, k.lo, k.hi, dead[L_] ? " (discarded)" : ""); } }
    }
    v.wrong += wrong; return wrong;
}

int fragments(std::vector<Prog>& all, u32 limit) {
    std::vector<Prog*> fp; for (auto& p : all) if (p.kind == 1 && fp.size() < limit) fp.push_back(&p); programs_load("gamedata/shaders/programs.bin");
    tex_ea = L + 0x6000000; cube_ea = tex_ea + 0x10000; depth_ea = cube_ea + 0x10000; guest_write(tex_ea, 0x30000); for (u32 u = 0; u < 16; u++) { for (u8& b : texels[u]) b = (u8)rng(); memcpy(g_mem + tex_ea + u * 256, texels[u], 256); for (u32 f = 0; f < 6; f++) { for (u8& b : faces[u][f]) b = (u8)rng(); memcpy(g_mem + cube_ea + u * 1024 + f * 128, faces[u][f], 4); } u32 d = rng() % 0xFFFFFF; shadow_at[u] = (float)(d / 16777215.0); st32(g_mem + depth_ea + u * 64, d << 8); }
    Rt r; r.fmt = 12; r.w = r.h = SIZE; r.n = 4; Verdict v, mutant; u32 bad = 0, mutants = 0, caught = 0, exact_skips = 0; std::set<std::string> listed;
    for (u32 first = 0; first < fp.size(); first += PER) {
        u32 n = std::min<u32>(PER, (u32)fp.size() - first); reset_state(); use_rt(r); clear_all(0); std::vector<Scene> sc(n); u32 ea = L + 0x7000000; use_pass_vp({ { 0, 0 }, { 1, 1 }, { 2, 2 }, { 6, 13 }, { 7, 3 }, { 8, 4 }, { 9, 5 }, { 10, 6 }, { 11, 7 }, { 12, 8 }, { 13, 9 }, { 14, 10 }, { 15, 11 } });
        static const u32 from[14] = { 0, 1, 2, 0, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13 }; // fragment input -> vertex attribute
        for (u32 i = 0; i < n; i++) {
            Prog& p = *fp[first + i]; Scene& s = sc[i]; s.code = p.code; for (u16 q : p.patched) for (u32 c = 0; c < 4; c++) { float f = rnd(-1.5f, 1.5f); u32 b = std::bit_cast<u32>(f), k = b << 16 | b >> 16; for (int j = 0; j < 4; j++) s.code[q * 16 + c * 4 + j] = (u8)(k >> (24 - 8 * j)); }
            FpInfo inf = fp_scan(s.code.data(), (u32)s.code.size(), p.control); s.in_mask = inf.in_mask; s.tex_mask = inf.tex_mask; guest_write(ea, (u32)s.code.size()); memcpy(g_mem + ea, s.code.data(), s.code.size()); use_fp(ea, (p.control & 0xFFFFFF) & ~0xEu); ea += ((u32)s.code.size() + 255) & ~255u;
            for (u32 k = 0; k < 15; k++) for (u32 c = 0; c < 4; c++) { s.base[k][c] = rnd(-1.2f, 1.2f); s.dx[k][c] = rnd(-.05f, .05f); s.dy[k][c] = rnd(-.05f, .05f); if (c == 3) s.base[k][c] = rnd(.3f, 1.2f); }
            for (u32 u = 0; u < 16; u++) { if (!(s.tex_mask >> u & 1)) { M(TEX + u * 0x20 + 12, 0); continue; } u32 c = rng() % 10; s.kind[u] = c < 6 ? TK_2D : c < 9 ? TK_CUBE : TK_SHADOW; if (c < 6) use_tex(u, { .ea = tex_ea + u * 256, .fmt = 0xA5, .w = 8, .h = 8, .pitch = 32, .wrap = 0x00030101 }); else if (c < 9) use_tex(u, { .ea = cube_ea + u * 1024, .fmt = 0x85, .w = 1, .h = 1, .cube = 1 }); else use_tex(u, { .ea = depth_ea + u * 64, .fmt = 0xB0, .w = 1, .h = 1, .pitch = 64, .wrap = 0x60030303 }); }
            float x0 = (float)(i % GRID * TILE), y0 = (float)(i / GRID * TILE), w = 2; M(SCISSOR_H, TILE << 16 | (u32)x0); M(SCISSOR_V, TILE << 16 | (u32)y0); M(BEGIN_END, 8);
            static const float cx[4] = { 0, TILE, TILE, 0 }, cy[4] = { 0, 0, TILE, TILE }; for (int k = 0; k < 4; k++) { for (u32 a = 1; a < 14; a++) if (a != 3) attr(from[a], s.base[a][0] + s.dx[a][0] * cx[k] + s.dy[a][0] * cy[k], s.base[a][1] + s.dx[a][1] * cx[k] + s.dy[a][1] * cy[k], s.base[a][2] + s.dx[a][2] * cx[k] + s.dy[a][2] * cy[k], s.base[a][3] + s.dx[a][3] * cx[k] + s.dy[a][3] * cy[k]); attr(0, ((x0 + cx[k]) / SIZE * 2 - 1) * w, (1 - (y0 + cy[k]) / SIZE * 2) * w, 0, w); } M(BEGIN_END, 0);
        }
        std::vector<float> got[4]; for (u32 t = 0; t < 4; t++) { guest_read(r.ea[t], SIZE * SIZE * 16); got[t].resize(SIZE * SIZE * 4); for (u32 k = 0; k < got[t].size(); k++) got[t][k] = std::bit_cast<float>(ld32(g_mem + r.ea[t] + k * 4)); }
        for (u32 i = 0; i < n; i++) {
            Prog& p = *fp[first + i]; char why[200]; if (u32 w = judge(sc[i], sc[i].code, p.control & 0xFFFFFF, got, i, v, why)) { if (getenv("DUMP")) { u32 tx = i % GRID * TILE, ty = i / GRID * TILE; for (u32 t = 0; t < 4; t++) printf("  gpu target %u: %.9g %.9g %.9g %.9g\n", t, got[t][(ty * SIZE + tx) * 4], got[t][(ty * SIZE + tx) * 4 + 1], got[t][(ty * SIZE + tx) * 4 + 2], got[t][(ty * SIZE + tx) * 4 + 3]); ref::Noise n0; ref::Pixel in[4]; ref::Result out[4]; for (u32 q = 0; q < 4; q++) { for (u32 k = 1; k < 14; k++) for (u32 c = 0; c < 4; c++) in[q].in[k][c] = sc[i].base[k][c] + sc[i].dx[k][c] * ((q & 1) + .5f) + sc[i].dy[k][c] * ((q >> 1) + .5f); in[q].in[0][0] = tx + (q & 1) + .5f; in[q].in[0][1] = ty + (q >> 1) + .5f; in[q].in[0][2] = in[q].in[0][3] = .5f; } ref::fragment(sc[i].code.data(), p.control & 0xFFFFFF, in, out, [&](u32 u, const float a[4], float o[4]) { lookup(sc[i], u, a, o, n0); printf("  tex%u kind %u (%g %g %g) = %g %g %g %g\n", u, sc[i].kind[u], a[0], a[1], a[2], o[0], o[1], o[2], o[3]); }, n0); for (u32 t = 0; t < 4; t++) printf("  ref target %u: %.9g %.9g %.9g %.9g %s\n", t, out[0].color[t][0], out[0].color[t][1], out[0].color[t][2], out[0].color[t][3], out[0].killed ? "dead" : ""); }
                if (++bad <= 40) printf("fragment program %s (%zu instructions): %u wrong, %s\n", p.name, p.code.size() / 16, w, why); }
            else if (i % 9 == 0) { // would an error be noticed? change one swizzle, sign or source register and evaluate again
                std::vector<u8> m = sc[i].code; std::vector<u32> at; for (u32 q = 0; q * 16 < m.size(); q++) { u32 w0 = fp_word(&m[q * 16]), w1 = fp_word(&m[q * 16 + 4]); u32 o = w0 >> 24 & 63; FpInfo inf = fp_scan(m.data(), (u32)m.size(), p.control); if (o && o != 0x3D && o != 0x3E && o != 0x12 && !(w0 >> 30 & 1) && !std::binary_search(inf.consts.begin(), inf.consts.end(), (u16)q)) at.push_back(q); (void)w1; }
                if (at.empty()) continue; u32 q = at[rng() % at.size()]; m[q * 16 + 4 + 3] ^= 0x02; mutants++; Verdict mv; caught += judge(sc[i], m, p.control & 0xFFFFFF, got, i, mv, why) != 0; } // bit 17 of the second word: sign of the first operand
        }
    }
    printf("fragment programs: %zu run, %u wrong; %llu components compared, %llu wrong, %llu pixels discarded, %llu components undefined in the evaluator and skipped\n", fp.size(), bad, v.compared, v.wrong, v.kills, v.undefined); printf("sensitivity: %u of %u programs with one flipped sign were noticed\n", caught, mutants); (void)exact_skips; (void)mutant;
    return bad || caught * 2 < mutants;
}

int vertices(std::vector<Prog>& all, u32 limit) {
    std::vector<Prog*> vp; for (auto& p : all) if (p.kind == 0 && vp.size() < limit) vp.push_back(&p); const u32 V = 8, N = (u32)vp.size(); Buffer cap = buffer_create(N * V * 256ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, true, true);
    VkDescriptorPoolSize ps{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1 }; VkDescriptorPoolCreateInfo pi{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO }; pi.maxSets = 1; pi.poolSizeCount = 1; pi.pPoolSizes = &ps; VkDescriptorPool pool; VKC(vkCreateDescriptorPool(vk.dev, &pi, nullptr, &pool)); VkDescriptorSetAllocateInfo ai{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO }; ai.descriptorPool = pool; ai.descriptorSetCount = 1; ai.pSetLayouts = &set_capture; VkDescriptorSet set; VKC(vkAllocateDescriptorSets(vk.dev, &ai, &set));
    VkDescriptorBufferInfo bi{ cap.b, 0, VK_WHOLE_SIZE }; VkWriteDescriptorSet wr{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }; wr.dstSet = set; wr.descriptorCount = 1; wr.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; wr.pBufferInfo = &bi; vkUpdateDescriptorSets(vk.dev, 1, &wr, 0, nullptr);
    TargetKey tk; tk.color[0] = VK_FORMAT_B8G8R8A8_UNORM; VkRenderPass rp = render_pass(tk); Image* im = image_create({ VK_FORMAT_B8G8R8A8_UNORM, 4, 4, 1, 1, 1, 1, false, false, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT }); VkImageView iv = image_view(im, VK_IMAGE_VIEW_TYPE_2D, im->fmt, VK_IMAGE_ASPECT_COLOR_BIT); VkFramebuffer fb = framebuffer(rp, &iv, 1, 4, 4);
    struct In { float a[V][16][4], c[512][4]; }; std::vector<In> in(N); std::vector<VkPipeline> pipes; std::vector<VpInfo> infos; u32 bad = 0, mutants = 0, caught = 0; u64 compared = 0, undefined = 0;
    for (u32 i = 0; i < N; i++) {
        Prog& p = *vp[i]; VpInfo inf = vp_scan(p.code.data(), (u32)p.code.size() / 16); infos.push_back(inf); for (auto& v : in[i].a) for (auto& a : v) for (float& f : a) f = rng() % 20 ? rnd(-2, 2) : 0; for (auto& c : in[i].c) for (float& f : c) f = rng() % 20 ? rnd(-2, 2) : 0;
        VpOptions o; o.capture = true; for (auto& a : o.attr) a.flags = 1; auto w = vp_translate(p.code.data(), inf, o); VkShaderModuleCreateInfo mi{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO }; mi.codeSize = w.size() * 4; mi.pCode = w.data(); VkShaderModule m; VKC(vkCreateShaderModule(vk.dev, &mi, nullptr, &m));
        VkPipelineShaderStageCreateInfo st{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO }; st.stage = VK_SHADER_STAGE_VERTEX_BIT; st.module = m; st.pName = "main"; VkPipelineVertexInputStateCreateInfo vi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO }; VkPipelineInputAssemblyStateCreateInfo ia{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO }; VkPipelineRasterizationStateCreateInfo rs{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO }; rs.rasterizerDiscardEnable = VK_TRUE; rs.lineWidth = 1;
        VkGraphicsPipelineCreateInfo gi{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO }; gi.stageCount = 1; gi.pStages = &st; gi.pVertexInputState = &vi; gi.pInputAssemblyState = &ia; gi.pRasterizationState = &rs; gi.layout = pipe_layout; gi.renderPass = rp; VkPipeline pl; VKC(vkCreateGraphicsPipelines(vk.dev, VK_NULL_HANDLE, 1, &gi, nullptr, &pl)); vkDestroyShaderModule(vk.dev, m, nullptr); pipes.push_back(pl);
    }
    pass_end(); image_use(im, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, true);
    for (u32 i = 0; i < N; i++) {
        ring_room(65536, 65536); RingPtr va = vring_alloc(V * 256, 0); memcpy(va.p, in[i].a, V * 256); RingPtr u = ring_alloc(vs_block_vec4s(infos[i]) * 16, 256); memset(u.p, 0, 32); u32* o = (u32*)(u.p + 32); for (u32 m = infos[i].in_mask; m; m &= m - 1, o += 4) { u32 w[4] = { va.off + __builtin_ctz(m) * 16 - i * V * 256, 256, 0, 0 }; memcpy(o, w, 16); } for (u16 c : infos[i].consts) { memcpy(o, in[i].c[c], 16); o += 4; }
        cmd_fn([=](VkCommandBuffer cb) { VkRenderPassBeginInfo b{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO }; b.renderPass = rp; b.framebuffer = fb; b.renderArea = { { 0, 0 }, { 4, 4 } }; vkCmdBeginRenderPass(cb, &b, VK_SUBPASS_CONTENTS_INLINE); u32 dyn[2] = { u.off, 0 }; vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipes[i]); vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_layout, 0, 1, &state_set, 2, dyn); vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_layout, SET_CAPTURE, 1, &set, 0, nullptr); vkCmdDraw(cb, V, 1, i * V, 0); vkCmdEndRenderPass(cb); });
    }
    cmd_fn([](VkCommandBuffer cb) { VkMemoryBarrier m{ VK_STRUCTURE_TYPE_MEMORY_BARRIER }; m.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT; m.dstAccessMask = VK_ACCESS_HOST_READ_BIT; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &m, 0, nullptr, 0, nullptr); }); backend_wait();
    auto run = [&](u32 i, const std::vector<u8>& code, bool tell) { u32 wrong = 0; for (u32 v = 0; v < V; v++) { Hull h[16][4]; u32 written = 0; for (int k = 0; k <= NOISE; k++) { ref::Noise n; n.rng.seed(k * 7919 + i * 8 + v + 1); n.scale = k ? (k & 1 ? 1.f : 2.f) : 0; ref::Vertex o; ref::vertex(code.data(), infos[i].count, in[i].a[v], in[i].c, o, n); written = o.written; for (int a = 0; a < 16; a++) for (int c = 0; c < 4; c++) h[a][c].add(o.out[a][c]); } const float* g = (const float*)(cap.mem.map + (i * V + v) * 256);
        for (int a = 0; a < 16; a++) if (written >> a & 1) for (int c = 0; c < 4; c++) { if (h[a][c].undefined) { undefined += tell; continue; } compared += tell; float x = g[a * 4 + c]; if (!h[a][c].has(x) && !wrong++ && tell && bad < 40) printf("vertex program %s: o[%d].%c vertex %u: GPU %.9g, evaluator %.9g .. %.9g\n", vp[i]->name, a, "xyzw"[c], v, x, h[a][c].lo, h[a][c].hi); } } return wrong; };
    for (u32 i = 0; i < N; i++) { if (run(i, vp[i]->code, true)) bad++; else if (i % 5 == 0) { auto m = vp[i]->code; u32 q = rng() % infos[i].count; m[q * 16 + 5 + 0] ^= 0x00; m[q * 16 + 7] ^= 0x80; mutants++; caught += run(i, m, false) != 0; } } // sign of the first operand
    for (auto p : pipes) vkDestroyPipeline(vk.dev, p, nullptr); printf("vertex programs: %u run, %u wrong; %llu components compared, %llu undefined in the evaluator and skipped\nsensitivity: %u of %u programs with one flipped sign were noticed\n", N, bad, compared, undefined, caught, mutants); return bad || caught * 3 < mutants;
}
}
int program_tests(const char* path, u32 limit) { auto all = load(path); int a = vertices(all, limit), b = fragments(all, limit); return a | b; }
