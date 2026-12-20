#include <kz/ppu_ops.h>
#include <cstdio>
#include <cstdlib>
#include <windows.h>
PPUFunc** kz_func_table;
#define DIE(sig, txt) sig { printf("FAIL: %s\n", txt); fflush(stdout); ExitProcess(1); }
DIE(void kz_trap(PPUContext&, u32), "trap") DIE(void kz_bad_call(PPUContext&, u32, u32), "bad call") DIE(void kz_bad_jump(PPUContext&, u32, u32), "bad jump")
DIE(void kz_unimplemented(PPUContext&, u32, u32), "unimplemented") DIE(void kz_exception_resume(PPUContext&, u32), "resume")
void kz_import(PPUContext&, u8*, u32) {} void kz_syscall(PPUContext&, u8*) {} u64 kz_timebase() { return 0; }
int main() {
    u8* base = (u8*)VirtualAlloc(nullptr, 1ull << 32, MEM_RESERVE, PAGE_READWRITE); VirtualAlloc(base + 0x100000, 0x200000, MEM_COMMIT, PAGE_READWRITE);
    static PPUContext c; PPUFunc* entry = nullptr;
    for (u32 i = 0; i < kz_func_count; i++) if (kz_func_entries[i].addr == 0x10200) entry = kz_func_entries[i].fn;
    if (!entry) { puts("FAIL: no entry"); return 1; }
    int bad = 0;
    for (int k = 0; k < 100000; k++) { // repeats would expose host stack growth
        c.r[1] = 0x2F0000; c.r[2] = 0x30000; c.r[13] = 13; c.r[31] = 99; c.r[3] = 0x110000 + (k % 16); c.r[4] = 0; c.v[20].i = _mm_set1_epi32(k); c.f[14].d = k;
        entry(c, base);
        bool ok = (u32)c.r[3] == 42 && c.r[5] == 0x1234 && c.r[6] == 2 && c.r[1] == 0x2F0000 && c.r[13] == 13 && c.v[20].sw[2] == k && c.f[14].d == k;
        if (!ok && !bad++) printf("FAIL at %d: r3 %llX r5 %llX r6 %llu r1 %llX\n", k, c.r[3], c.r[5], c.r[6], c.r[1]);
    }
    printf(bad ? "FAIL: %d\n" : "longjmp: 100000 round trips ok\n", bad); return bad != 0;
}
