// SPU execution context and the interface between recompiled SPU code and the runtime.
// See port/docs/SPU.md. Everything marked RUNTIME must be defined by the runtime.
#pragma once
#include "base.h"

namespace kz {

// All 16 bytes of a register are reversed: SPU byte 0 is host byte 15, word 0 is host lane 3.
using SpuVec = __m128i;

constexpr uint32_t kSpuLsSize = 0x40000;
constexpr uint32_t kSpuLsMask = kSpuLsSize - 1;
// Host recursion allowed before the stack is unwound and execution resumes from the trampoline.
constexpr uint32_t kSpuMaxDepth = 512;
constexpr uint32_t kSpuMaxNesting = 32;

// Values returned in place of an address. SPU addresses are multiples of 4, so these cannot clash.
constexpr uint32_t kSpuUnwind = 1;   // continue at ctx.resume_pc from the outermost trampoline
constexpr uint32_t kSpuExit = 2;     // leave spu_run for good

struct SpuProgram;

// Latched MFC command parameters (channels 16..20). ctx.mfc is complete when spu_mfc_command runs.
struct SpuMfcParams {
    uint32_t lsa;    // ch16 MFC_LSA
    uint32_t eah;    // ch17 MFC_EAH
    uint32_t eal;    // ch18 MFC_EAL (or list address for list commands)
    uint32_t size;   // ch19 MFC_Size (or list size in bytes)
    uint32_t tag;    // ch20 MFC_TagID
};

struct SpuBeside; struct SpuShare; struct SpuMemo; struct SpuCalls;
struct alignas(64) SpuContext {
    SpuVec r[128];                 // authoritative only at function boundaries and in runtime callbacks
                                   // that receive a pc (stop/halt/extern/interrupt)
    uint8_t* ls;                   // 256 KB, at least 64-byte aligned, big-endian contents
    const SpuProgram* program;     // program currently executing
    uint32_t bias;                 // load address minus link address of that program
    uint32_t depth;                // host call depth since the innermost trampoline
    uint32_t nesting;              // nested spu_run levels
    uint32_t resume_pc;            // used with kSpuUnwind
    uint32_t stop_pc;              // where the innermost spu_run ends
    uint32_t int_enabled;          // set by the E form of indirect branches, cleared by the D form
    volatile uint32_t int_pending; // RUNTIME sets this nonzero to get spu_interrupts_enabled at the next bie
    uint32_t srr0;
    uint32_t dp_csr;               // MXCSR for double precision (rounding mode from fscrwr)
    SpuVec fpscr;
    SpuMfcParams mfc;
    void* user;                    // runtime's SPU thread object
    // What ordinary transfers need, so that they are done without a call into the runtime (spu_transfer). mem = nullptr: everything goes to the runtime.
    uint8_t* mem;                  // the game's memory
    uint32_t* sleep_on;            // 16 addresses of lines that SPUs sleep on (runtime)
    uint32_t tag_mask, tag_update, tag_requested; // channels 22 and 23
    uint32_t busy;                 // lists are stalled or commands wait behind them: no short cuts
    uint32_t lights_first;         // elf08: 1 when it starts the lights and shadows before its own work (spu_native.h, lights_first); set by spurs.cpp
    SpuBeside* beside;             // elf08: a second thread that takes half of its work (spu_native.h, Halves); set by spurs.cpp, nullptr: there is none
    SpuShare* share;               // wws04: others may take some of its list (spu_native.h, Rays); set by spurs.cpp, nullptr: nobody
    bool (*leave)(SpuContext& c);  // for those others only, nullptr for the job itself: is there other work, so that they should stop here?
    const void* bell; uint32_t rung; // what that looks at
    uint8_t* kept;                 // for them too: 64 KB to remember things in (spu_native.h, Triangles), and a SpuTrial
    SpuCalls* calls;               // elf01: calls whose results are remembered, or known already (spu_native.h, known_call); nullptr: none
};
// A program's second thread. RUNTIME: its own context, thread object and local store; start: `work` begins there, with what the caller has put into c and ls; wait: until it has come back.
struct SpuBeside {
    SpuContext* c; uint8_t* ls; void (*start)(SpuBeside&, uint32_t (*work)(SpuContext& c, uint8_t* ls, uint32_t pc)); void (*wait)(SpuBeside&);
    uint32_t share, items;         // how much of the work goes there, of 1024 parts: the runtime sees to it that both take the same time; items: for the log
    void (*peek)(SpuBeside&);      // waits until the other one is done, in the middle of the own work
    bool away;                     // the other one works and nobody has waited for it yet
    uint32_t jobs, used, full;     // wws03: the jobs that it has given out, the bytes that it has used, and those of the whole run before
    uint32_t part, cut, lean;      // wws03: the bytes that it may use; the part of the systems that it got last, of 1024, and the part of the bytes that they took
    SpuBeside* next;               // elf08: a third one, for the part after this one's; nullptr: there is none. start and wait of the first are for both
};

using SpuFn = uint32_t (*)(SpuContext& c, uint8_t* ls, uint32_t pc);
// A job that goes through lists whose items have nothing to do with each other, each result in a place of its own. When it takes long, workers that have nothing else to do take items too.
struct SpuShare {
    uint32_t next[2], items[2];    // of either list: the first item that nobody has taken, and how many there are
    void (*open)(SpuShare&, const SpuContext& c, const uint8_t* ls); // from here on others may join: each gets a copy of the two as they are now and calls `work`
    void (*close)(SpuShare&);      // nobody joins any more, and those who have are done
    SpuFn work; SpuVec regs[3], heap;     // for `work`: how it was when the job began with its lists (spu_native.h)
    uint64_t soon, due;            // after how long others are asked, and when that is, in ticks of the processor's counter
    uint32_t low;                  // the copy of the local store need not have what is below: the program's code
    bool opened;
    uint8_t* mem;                  // the game's memory
    const uint32_t* inside;        // not 0: somebody is in the last list still
    SpuMemo* memo;                 // elf01: what others have worked out for the job (spu_native.h, Triangles)
};
// Results that others work out ahead of a job that has to go through its list by itself: it takes what is ready, and does the rest.
struct SpuMemo {
    enum : uint32_t { ITEMS = 1024, ROOM = 240, SECTORS = 128, FREE = 0, BUSY = 1, READY = 2, OWN = 3 /* the job itself does it, or has to */ };
    struct alignas(64) Item { uint32_t size, calls /* of one that has been given up: the first of its calls that are known */, pad[2]; uint8_t data[ROOM]; };
    uint32_t state[ITEMS];         // the number of the list times 4, and one of the four
    Item* item; uint8_t* copy;     // SECTORS times 512 bytes: the old list, as it was
    uint32_t ea[SECTORS], sectors, list, at, over; // where that was in main memory; the number of this list; the job's own place in it; 1: it is through
    uint32_t took, mine; uint64_t waited; // the job's own count: results from others, triangles it did itself, time (rdtsc) it waited for somebody who was at one
    uint32_t (*guard)(SpuContext& c, uint32_t (*go)(void*), void* arg); // for the others: a call that may be broken off (~0), for they must not write to main memory
    // One call of the function that works out how far two bodies are apart (spu_native.h, known_call): all that it goes by, and all that it leaves.
    struct alignas(64) Call { uint32_t next, a[7]; uint64_t which[2]; uint32_t marks; uint8_t mark[116][2]; alignas(16) uint8_t notes[0x1d0], pose[0x40], shape[0x60], body[16], left[0x1d0], out[16]; SpuVec r[80]; }; // a: registers 0, 1, 3 to 7; which: of r, the ones that it has changed; left: the notes afterwards; mark: a word of them that is another one, moved
    enum : uint32_t { CALLS = 1024 }; Call* call; uint32_t calls, known; // calls: how many are given out; known: how many the job did not have to do
};
// What one of the others would have written to main memory, had it been allowed to: with that it can go on to the end of a triangle, where more calls wait that are worth knowing. It stands behind SpuContext::kept and is forgotten with the triangle.
struct SpuTrial {
    enum : uint32_t { AT = 0x10000, LINES = 120, LOOKS = 200 }; uint32_t lines, looks, ea[126]; alignas(128) uint8_t data[LINES][128]; // looks: at lines, so that nobody waits for a lock for ever
    uint8_t* find(uint32_t a) { for (uint32_t i = 0; i < lines; i++) if (ea[i] == a) return data[i]; return nullptr; }
    void over(uint8_t* to, uint32_t a, uint32_t n) const { for (uint32_t i = 0; i < lines; i++) { const uint32_t from = ea[i] > a ? ea[i] : a, end = ea[i] + 128 < a + n ? ea[i] + 128 : a + n; if (from < end) __builtin_memcpy(to + (from - a), data[i] + (from - ea[i]), end - from); } } // to: a copy of what is at a
    template <class Read> bool put(uint32_t a, const uint8_t* what, uint32_t n, Read read) { // false: it is getting too much
        while (n) { const uint32_t line = a & ~127u, k = 128 - (a - line) < n ? 128 - (a - line) : n; uint8_t* d = find(line); if (!d) { if (lines == LINES) return false; ea[lines] = line; read(line, d = data[lines++]); } __builtin_memcpy(d + (a - line), what, k); a += k; what += k; n -= k; }
        return true;
    }
};
struct SpuCalls { SpuMemo* m; bool job; uint32_t first, last, spare; }; // job: first is the next one that may fit. The others: first to last are those of this triangle, spare is a chain of ones that can be used again

struct SpuProgram {
    const char* name;              // elf00.., wws00.., policy0.., spursjob
    const char* label;             // name embedded in the binary, may be empty
    uint32_t guest_addr;           // effective address of the image in the v1.00 EBOOT
    uint32_t link_base;            // local store address the image is linked for
    uint32_t image_size;           // bytes that come from the file
    uint32_t mem_size;             // image plus bss
    uint32_t entry;                // link address of the entry point
    uint32_t pic;                  // 1: may run at any 16-byte aligned base; 0: link_base only
    uint8_t guid[16];              // first 16 bytes of the module (after the ELF headers)
    uint32_t text_base, text_words;
    const uint16_t* index;         // per text word: 1 + index into fns, 0 = not enterable
    const SpuFn* fns;
};

#ifndef KZ_RUNTIME                               // the runtime reads them through the game module's description (game_link.h)
extern const SpuProgram* const kSpuPrograms[];  // generated/spu/registry.cpp
extern const uint32_t kSpuProgramCount;
#endif

// ---------------------------------------------------------------- RUNTIME
// Channel access. Channels 16..20 are latched inline and 21 becomes spu_mfc_command;
// everything else comes here. A blocking channel must block inside the call.
KZ_RT uint32_t spu_rdch(SpuContext& c, uint32_t channel);
KZ_RT void spu_wrch(SpuContext& c, uint32_t channel, uint32_t value);
KZ_RT uint32_t spu_rchcnt(SpuContext& c, uint32_t channel);
// Executes or queues the MFC command in c.mfc. cmd is the MFC_Cmd word (bits 24..31 opcode).
KZ_RT void spu_mfc_command(SpuContext& c, uint32_t cmd);

// A transfer has written to [ea, ea + size), where an SPU may sleep on a line.
KZ_RT void spu_lines_written(uint32_t ea, uint32_t size);

// stop/stopd. Registers are in c.r. next_pc is the address after the stop. Return next_pc to continue,
// another local store address to jump, or kSpuExit. stopd passes signal 0x3fff.
KZ_RT uint32_t spu_stop(SpuContext& c, uint32_t signal, uint32_t pc, uint32_t next_pc);
// heq/hgt/hlgt family triggered.
KZ_RT uint32_t spu_halt(SpuContext& c, uint32_t pc);
// Control reached an address outside the current program: SPURS kernel/policy entry points,
// job API callbacks, another module. Returns the next pc (normally the link register value), or kSpuExit.
KZ_RT uint32_t spu_extern_branch(SpuContext& c, uint32_t target);
// Interrupts were just enabled by bie (or similar) while ctx.int_pending was nonzero. Registers are in c.r.
// Return next_pc, or the address to continue at (0 enters the SPU interrupt vector; set c.srr0 first).
KZ_RT uint32_t spu_interrupts_enabled(SpuContext& c, uint32_t next_pc);
// Unrecoverable translation gap: log program and address, then terminate. Must not return.
[[noreturn]] KZ_RT void spu_fatal(const SpuContext& c, uint32_t pc, const char* what);
// Only called by code generated with --verify (a float run differs from its exact form) and --count (a run had to be computed again).
[[noreturn]] KZ_RT void spu_verify_failed(SpuVec fast, SpuVec exact, uint32_t pc);
KZ_RT void spu_run_again(const char* program, uint32_t pc);
// ----------------------------------------------------------------

constexpr uint32_t kSpuMxcsr = 0x1f80 | 0x6000 | 0x8000 | 0x0040;  // masked, truncate, FTZ, DAZ
constexpr uint32_t kSpuDpMxcsr = 0x1f80 | 0x0040;                  // masked, nearest, DAZ

// Resets registers and control state. The runtime sets ls and user, then r[1], r[3].. as the ABI requires.
inline void spu_context_init(SpuContext& c, uint8_t* ls, void* user) {
    for (auto& v : c.r) v = _mm_setzero_si128();
    c.ls = ls; c.program = nullptr; c.bias = 0; c.depth = c.nesting = 0; c.resume_pc = c.stop_pc = 0;
    c.mem = nullptr; c.sleep_on = nullptr; c.tag_mask = c.tag_update = c.tag_requested = c.busy = 0;
    c.int_enabled = 0; c.int_pending = 0; c.srr0 = 0; c.dp_csr = kSpuDpMxcsr; c.fpscr = _mm_setzero_si128(); c.mfc = {}; c.user = user; c.calls = nullptr; c.lights_first = 0; c.beside = nullptr; c.share = nullptr; c.leave = nullptr; c.bell = nullptr; c.rung = 0; c.kept = nullptr;
}

inline uint32_t spu_word0(SpuVec v) { return static_cast<uint32_t>(_mm_extract_epi32(v, 3)); }
inline SpuVec spu_pref(uint32_t v) { return _mm_set_epi32(static_cast<int>(v), 0, 0, 0); }

// MFC commands: plain transfers of whole quadwords here, everything else in the runtime. These are short (128 bytes on average) and there are some 100,000 per frame.
__declspec(noinline) inline void spu_transfer(SpuContext& c, uint32_t cmd) {
    const SpuMfcParams& p = c.mfc; const uint32_t n = p.size, kind = cmd & 0xfc, how = cmd & 3;
    if (!c.mem || c.busy || (kind != 0x20 && kind != 0x40) || how == 3 || p.eah || p.tag > 31 || ((p.lsa | p.eal | n) & 15) || n < 32 || n > 0x4000 || (p.lsa & kSpuLsMask) + n > kSpuLsSize) return spu_mfc_command(c, cmd);
    uint8_t* l = c.ls + (p.lsa & kSpuLsMask), * g = c.mem + p.eal; const bool put = kind == 0x20; uint8_t* d = put ? g : l; const uint8_t* s = put ? l : g;
    if (n > 1024) __builtin_memcpy(d, s, n);
    else {
        uint32_t i = 0; for (; i + 64 <= n; i += 64) { __m256i a = _mm256_loadu_si256((const __m256i*)(s + i)), b = _mm256_loadu_si256((const __m256i*)(s + i + 32)); _mm256_storeu_si256((__m256i*)(d + i), a); _mm256_storeu_si256((__m256i*)(d + i + 32), b); }
        for (; i < n; i += 16) _mm_storeu_si128((__m128i*)(d + i), _mm_loadu_si128((const __m128i*)(s + i)));
    }
    if (put) { // see lines_written in the runtime
        __asm__ volatile("" : : : "memory"); const __m256i a = _mm256_load_si256((const __m256i*)c.sleep_on), b = _mm256_load_si256((const __m256i*)c.sleep_on + 1);
        if (const __m256i o = _mm256_or_si256(a, b); !_mm256_testz_si256(o, o)) [[unlikely]] spu_lines_written(p.eal, n);
    }
}

// nullptr if pc (local store address) is not an enterable address of the program at this bias.
inline SpuFn spu_lookup(const SpuProgram& p, uint32_t bias, uint32_t pc) {
    uint32_t w = (pc - bias - p.text_base) >> 2;
    if ((pc & 3) || w >= p.text_words) return nullptr;
    uint32_t i = p.index[w];
    return i ? p.fns[i - 1] : nullptr;
}

// One step: run whatever is at pc. Aborts for an unknown address inside the image.
inline uint32_t spu_dispatch(SpuContext& c, uint8_t* ls, uint32_t pc) {
    pc &= kSpuLsMask & ~3u;
    const SpuProgram& p = *c.program;
    if (SpuFn f = spu_lookup(p, c.bias, pc)) return f(c, ls, pc);
    if (pc - c.bias - p.link_base < p.mem_size) spu_fatal(c, pc, "branch to an address that was not recompiled");
    return spu_extern_branch(c, pc);
}

// Call from recompiled code: returns ret, or a control value (kSpuUnwind / kSpuExit).
// Tail jumps that surface as a different pc are continued here, so the host stack stays flat.
__declspec(noinline) inline uint32_t spu_call_slow(SpuContext& c, uint8_t* ls, uint32_t pc, uint32_t ret) {
    while (pc != ret && !(pc & 3)) {
        // The program returned past this frame to whoever started it.
        if (pc == c.stop_pc) { c.resume_pc = pc; return kSpuUnwind; }
        pc = spu_dispatch(c, ls, pc);
    }
    return pc;
}
__forceinline uint32_t spu_call(SpuContext& c, uint8_t* ls, SpuFn f, uint32_t pc, uint32_t ret) {
    if (c.depth >= kSpuMaxDepth) [[unlikely]] { c.resume_pc = pc; return kSpuUnwind; }
    c.depth++;
    pc = f(c, ls, pc);
    if (pc != ret) [[unlikely]] pc = spu_call_slow(c, ls, pc, ret);
    c.depth--;
    return pc;
}
// A call between functions that keep registers in host variables across it (tools/spurecomp/regflow.py): the host's stack cannot be given up half way, so
// recursion has to end by itself. Local store leaves room for some 2,700 of the smallest frames.
constexpr uint32_t kSpuMaxFlowDepth = 2000;
__forceinline uint32_t spu_call_flow(SpuContext& c, uint8_t* ls, SpuFn f, uint32_t pc, uint32_t ret) {
    if (c.depth >= kSpuMaxFlowDepth) [[unlikely]] spu_fatal(c, pc, "recursion too deep");
    c.depth++;
    pc = f(c, ls, pc);
    if (pc != ret) [[unlikely]] pc = spu_call_slow(c, ls, pc, ret);
    c.depth--;
    return pc;
}
__forceinline uint32_t spu_call_indirect(SpuContext& c, uint8_t* ls, uint32_t pc, uint32_t ret) {
    return spu_call(c, ls, &spu_dispatch, pc & kSpuLsMask & ~3u, ret);
}

// Runs program p, loaded at local store address load_addr, starting at pc, until control reaches
// stop_pc (returned) or the runtime asks to exit (kSpuExit returned). Nestable: spu_extern_branch may call it
// to enter another module with stop_pc = the caller's link register.
inline uint32_t spu_run(SpuContext& c, const SpuProgram& p, uint32_t load_addr, uint32_t pc, uint32_t stop_pc) {
    const SpuProgram* old_p = c.program; uint32_t old_bias = c.bias, old_depth = c.depth, old_stop = c.stop_pc, old_csr = _mm_getcsr();
    c.program = &p; c.bias = load_addr - p.link_base; c.depth = 0; c.stop_pc = stop_pc;
    if ((c.bias && !p.pic) || (c.bias & 15)) spu_fatal(c, pc, "program loaded at an unsupported address");
    if (++c.nesting > kSpuMaxNesting) spu_fatal(c, pc, "SPU module nesting too deep");
    _mm_setcsr(kSpuMxcsr);
    while (pc != stop_pc) {
        pc = spu_dispatch(c, c.ls, pc);
        if (pc == kSpuUnwind) { pc = c.resume_pc; c.depth = 0; }
        else if (pc == kSpuExit) break;
    }
    _mm_setcsr(old_csr);
    c.nesting--; c.program = old_p; c.bias = old_bias; c.depth = old_depth; c.stop_pc = old_stop;
    return pc;
}

// Identifies a module by the GUID in its first 16 bytes (local store or guest memory image).
inline const SpuProgram* spu_find_program(const uint8_t* module) {
    for (uint32_t i = 0; i < kSpuProgramCount; i++)
        if (!__builtin_memcmp(kSpuPrograms[i]->guid, module, 16)) return kSpuPrograms[i];
    return nullptr;
}

}  // namespace kz
