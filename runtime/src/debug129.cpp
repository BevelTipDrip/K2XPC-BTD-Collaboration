// TEMPORARY (1.29 bring-up): the patch name function's inputs. Built only with KZ_DEBUG129 and build/v129/hooks_debug.txt.
#ifdef KZ_DEBUG129
#include "runtime.h"
static std::string gstr(u32 a) { std::string r; if (a < 0x10000 || a >= 0xF0000000u) return r; for (int k = 0; k < 160; k++) { char c = (char)g_mem[a + k]; if (c < 32 || c > 126) break; r += c; } return r; }
static std::string words(u32 a, int n) { std::string r; if (a < 0x10000 || a >= 0xF0000000u) return r; for (int k = 0; k < n; k++) { char t[12]; snprintf(t, 12, "%08X ", ld32(g_mem + a + 4 * k)); r += t; } return r; }
PPU_FUNC(orig_007F0A58); PPU_FUNC(sub_007F0A58);
PPU_FUNC(sub_007F0A58) {
    static int n; if (n++ < 60) {
        kz_log("debug: name args r3 %08llX r4 %08llX r5 %08llX r6 %08llX r7 %08llX r8 %08llX", ctx.r[3], ctx.r[4], ctx.r[5], ctx.r[6], ctx.r[7], ctx.r[8]);
        for (int r = 3; r <= 8; r++) { const u32 a = (u32)ctx.r[r]; const std::string s = gstr(a); kz_log("debug:   r%d -> \"%s\" | %s", r, s.c_str(), words(a, 6).c_str()); }
    }
    orig_007F0A58(ctx, base);
}
#endif
#ifdef KZ_DEBUG129
PPU_FUNC(orig_007EFB58); PPU_FUNC(sub_007EFB58);
PPU_FUNC(sub_007EFB58) { const u64 b = ctx.r[4]; orig_007EFB58(ctx, base); static int n; if ((ctx.r[3] & 0xFF) || n < 400) { n++; kz_log("debug: patch check \"%s\" -> %llu", gstr((u32)b).c_str(), ctx.r[3] & 0xFF); } }
#endif
