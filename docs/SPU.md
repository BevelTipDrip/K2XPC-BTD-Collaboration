# SPU static recompiler

`tools/spurecomp` translates every SPU program embedded in the v1.00 EBOOT to C++ in `generated/spu`.
58 programs, 459,584 instructions, 2,992 functions, 163 different instructions, none unhandled.

| Run | What |
|---|---|
| `tools/spurecomp/run.sh` | generate everything (about 5 s) |
| `K2XPC.exe --recompile-spu EBOOT.elf OUT` | the same in C++ (`spu_*.cpp`, 0.2 s): what players run. The scripts are its reference; a change goes into both |
| `tests/spurecomp/same.sh [EXE]` | both, compared file by file |
| `tools/spurecomp/build.cmd <generated/spu> <build dir> 5` | clang-cl 19 + Ninja -> `kz_spu.lib` (about 30 s with 5 jobs) |
| `tools/spurecomp/tests/run_tests.ps1 [-Break <insn>]` | build and run the tests (about 3 min) |
| `tools/spurecomp/mfc_report.py <EBOOT.elf>` | MFC commands and stop codes per program |

`generated/spu/report.json` has per-program statistics. `generated/spu/CMakeLists.txt` defines the static library
target `kz_spu`; use its compile options (they matter, see "Float").

## Programs
The EBOOT has more SPU code than the 23 ELFs. The other 35 images are raw, start on a 128-byte boundary with a 16-byte
module GUID, and hold much of the rendering and post-processing code.

| Names | Kind | Runs at |
|---|---|---|
| elf00-elf18 | SPURS tasks (00-04 Havok, 05 EDGE zlib inflate, 06-18 game) | 0x3000 |
| elf19-elf22 | jobs with a job header (19 and 20 are named `nextsy...` and `lr1_ww...`, 21 and 22 are the MP3 stereo and surround jobs) | 0x4000 |
| wws00-wws24 | raw jobs for the Sony "WWS" job manager, marker 0xC0DEC0DE at +0x20 | 0x4000 |
| wws25-wws31 | same header, linked at 0, relocatable | any 16-byte aligned address |
| spursjob | raw SPURS job (linked into the EBOOT next to `SPEEXJobChain`), relocatable | any 16-byte aligned address |
| policy0 | WWS job manager, a SPURS policy module | 0xA00 |
| policy1 | small SPURS policy module: DMAs a program to 0x1000 and calls it | 0xA00 |

The engine's names for nearly all programs are in SPURS.md, "What the jobs are".
WWS header after the GUID, big-endian words: entry offset, size, bss size, data size, marker, ?, link address, flags.
For wws01, 02, 03, 19, 20 and 23 the declared size runs past the next image in the EBOOT, because it includes scratch memory. The
engine transfers less than that (SPURS.md), and never more than what is recompiled here.

Modules at 0x4000 contain absolute code addresses (`ila $2,X; bi $2`), so they only work at that address; `spu_run` aborts
if a fixed program is started elsewhere.

`SpuProgram` (`kSpuPrograms[]`, `kz/spu_context.h`) describes each one: guest address of the image, GUID, link base, entry,
`pic`. `spu_find_program(ptr)` finds it by the GUID in the first 16 bytes of the module, in guest memory or local store.

## How translated code runs
- `uint32_t f_XXXXX(SpuContext& c, uint8_t* ls, uint32_t pc)`: one per SPU function. Returns the local store address where
  execution continues. Registers are host locals inside a function and are written back to `c.r` at calls, returns and stops.
- Register layout: 16 bytes fully reversed, SPU word 0 = host lane 3 (`spu_word0`). Local store stays big-endian.
- `brsl`/`bisl` are host calls. If the callee comes back with another address than the link value, the call site keeps
  dispatching until its own return address appears, so hand-loaded link registers and longjmp-style returns work.
- `br` to another function is `[[clang::musttail]]`, so tail-call loops use no host stack.
- Recursion deeper than `kSpuMaxDepth` (512) unwinds the host stack to the trampoline in `spu_run` and continues from there;
  every return address is enterable, and all SPU state is in the context at that point. Frame size was not measured; a frame that
  spills all 128 registers is a little over 2 KB, so reserve at least 2 MB of stack per SPU thread, more if modules nest.
- Jump tables become `switch`. Other indirect branches go through a per-program table indexed by address.
- An address inside the image that is not enterable calls `spu_fatal` with program and address. If that ever happens for real
  code, add the address to `EXTRA_ENTRIES` in `spurecomp.py` and regenerate.
- Loads from read-only data at constant addresses are compiled in as constants (2,667 of them; shuffle masks and float
  constants). This assumes local store `.rodata` is never overwritten while the program runs.
- Short load-only loops get a compiler barrier so that polling local store works.
- `policy0` writes 76 store (or load) instructions to 0x3FEC0 and calls them to save and restore registers. That block is a
  fixed function of a template, so it is translated ahead of time too (`GENERATED_CALLS`). No other self-modifying code was found.

## What the runtime must implement
Declared in `kz/spu_context.h`:

| Function | Contract |
|---|---|
| `spu_rdch(c, ch)` | channel read, blocks if the channel would. Result goes to word 0, other words are zero |
| `spu_wrch(c, ch, v)` | channel write, except 16-21 |
| `spu_rchcnt(c, ch)` | channel count |
| `spu_mfc_command(c, cmd)` | ch21 written. Parameters are in `c.mfc` (lsa, eah, eal, size, tag). Opcode is `cmd & 0xff` |
| `spu_stop(c, signal, pc, next)` | return `next` to continue, another address to jump, or `kSpuExit`. `stopd` passes 0x3fff |
| `spu_halt(c, pc)` | heq/hgt/hlgt fired. Normally an assertion: report and return `kSpuExit` |
| `spu_extern_branch(c, target)` | control left the program image. Do the work natively and return the next pc, normally `spu_word0(c.r[0])` |
| `spu_interrupts_enabled(c, next)` | only when the runtime set `c.int_pending`: interrupts were just enabled |
| `spu_fatal(c, pc, what)` | log and terminate; must not return |

Starting a program: allocate local store (256 KB, aligned to 64 or more), `spu_context_init`, copy the image to its address and
clear up to `mem_size`, set `$1` (stack) and arguments, then `spu_run(c, program, load_address, pc, stop_pc)`. It returns at
`stop_pc` (pass the value placed in `$0`) or with `kSpuExit`. It may be nested from `spu_extern_branch` to run a job that a policy
module or native job manager has loaded; pass the caller's link value as `stop_pc`.

Registers in `c.r` are current only in `spu_stop`, `spu_halt`, `spu_extern_branch` and `spu_interrupts_enabled`. The other
callbacks must not read or change them. All callbacks may change local store. `spu_run` sets MXCSR to truncate/FTZ/DAZ; callbacks
run in that mode, so native code that uses floats must save, set and restore MXCSR. A C++ exception or longjmp can leave generated frames
(they hold no destructors); restore MXCSR afterwards and reset `depth`, `nesting`, `program`, `bias` with `spu_context_init`.

### Channels used
| Channel | Use |
|---|---|
| 0 (rd, cnt), 1, 2 (wr), 11 (rd) | event status, mask, ack, mask read. Lock-line reservation events (SPURS waits) and the WWS interrupt handler |
| 8 (rd) | decrementer |
| 13 (rd) | machine status; bit 0 = interrupts enabled. Must reflect `c.int_enabled` |
| 16-21 (wr) | MFC command parameters and command |
| 22, 23 (wr), 24 (rd, cnt), 23 (cnt) | tag mask, tag update request (0 immediate, 1 any, 2 all), tag status |
| 25 (rd, cnt), 26 (wr) | list stall status and ack, policy0 only |
| 27 (rd) | atomic command status |
| 28, 30 (wr), 29 (rd, cnt) | outbound mailbox, outbound interrupt mailbox, inbound mailbox (tasks with lv2 event calls, printf) |
| 69 (wr) | elf08 only, four sites. Believed to be a performance-monitor bookmark; it returns nothing |

### MFC commands used
`cmd` word: opcode in the low byte (bits 16-31 hold class ids, which can be ignored).

| Opcode | Name | Where |
|---|---|---|
| 0x20 / 0x21 / 0x22 | PUT / PUTB / PUTF | all / wws24 / wws03, wws24 |
| 0x24 | PUTL | elf00, wws06-wws21 |
| 0x40 / 0x41 / 0x42 | GET / GETB / GETF | all / wws24 / wws03, wws24 |
| 0x44 / 0x45 | GETL / GETLB | elf00 / policy0 |
| 0xC0 | BARRIER | policy0 |
| 0xD0 | GETLLAR | most |
| 0xB4 | PUTLLC | most |

PUTLLUC (0xB0) and PUTQLLUC (0xB8) never appear as constants. About 40 sites pass the command as an argument or compute it, mostly in
library DMA wrappers, so implement the whole PUT/GET family (base 0x20 or 0x40, +1 barrier, +2 fence, +4 list) and PUTLLUC, and fail
loudly on anything else. Three sites (elf07:7d0c, elf08:95d4, elf09:99fc) show the constant 1 on one path, which is not a valid opcode;
not explained.

- Transfers: 1, 2, 4, 8 bytes or multiples of 16 up to 16 KB. Local store and guest memory are both big-endian, so DMA is a
  plain copy. For sizes under 16 the low 4 address bits match on both sides.
- List: elements of 8 bytes at `eal` in local store (`size` bytes in total): `{stall flag bit 31, size bits 17-31}`, `{EA low}`. The high
  EA word is `eah`. `lsa` advances per element and is rounded up to 16 after each. With the stall flag set, ch25 reports the tag and the
  list resumes when the tag is written to ch26.
- Completing every command inside `spu_mfc_command` is valid: ch24 then returns the mask of ch22 and ch23 counts 1.
- GETLLAR: copy 128 bytes (`eal & ~127` to `lsa & 0x3ff80`), record the reservation, ch27 returns 4.
- PUTLLC: store 128 bytes only if the reservation still holds. ch27 returns 0 on success, 1 on failure. Either way the reservation is gone.
- PUTLLUC: unconditional 128-byte store, ch27 returns 2.
- PUTLLC must be atomic against PPU `stwcx.`/`stdcx.`, plain PPU stores to the line and other SPUs. Losing a reservation raises event 0x400 (ch0),
  which SPURS code waits for with ch0/ch1/ch2.

### SPURS facts visible in the code
- Tasks read local store 0x1C0, 0x1D0 and 0x170 (SPURS kernel context) and use 0x80-0xFF as the lock-line buffer.
- Tasks load a pointer from word 2 of local store 0x2FB0 and call `*(pointer + 0xC4)` with the task system call number in `$3`
  (elf05:8fb0, 9020). That address is outside the image, so it arrives in `spu_extern_branch`.
- Havok tasks and elf05 use `stop 0x102` (thread exit).
- WWS jobs receive a context pointer in `$3` and call job manager functions through a table in it (wws06:4200, offsets 0x34 and
  0x44). With a native job manager, put distinct addresses outside 0x4000-0x3ffff in that table and handle them in `spu_extern_branch`.
- policy0 stores `bra 0xa2c` at local store 0 and runs its DMA completion handling there as an interrupt (ch0/25/26, `iret`).

### Interrupts
`bi`/`bisl` with the D or E bit update `c.int_enabled`. Asynchronous interrupts cannot be taken in the middle of a translated function. If the
runtime sets `c.int_pending`, the next enabling branch calls `spu_interrupts_enabled`; to deliver, set `c.srr0 = next`,
`c.int_enabled = 0` and return the handler address (0xA2C for policy0). policy0 expects interrupts at any point while a job runs, so
replacing the WWS job manager natively is the simpler route; the recompiled one has not been run as a scheduler.

## Float
Single precision follows the ISA's extended-range rules exactly: truncation, denormals are zero, zero results are +0, exponent 255
is an ordinary number, overflow saturates to 0x7FFFFFFF.
- The fast path uses AVX2/FMA with MXCSR truncate/FTZ/DAZ, which is exact while all values stay below 2^128. Every operation then
  tests for a result with magnitude >= FLT_MAX; that covers all out-of-range operands, and recomputes such vectors in double precision.
- Cost, on the 82 longest test runs of real code: about 1.9 billion SPU instructions per second on one i7-13700KF thread, against
  2.2 to 2.5 with the test removed. `KZ_SPU_FAST_FLOAT=1` removes it, after which 1/0 and similar produce host Inf/NaN. Default is exact.
- `frest`/`frsqest`: the ISA leaves the estimate tables to the implementation. Ours are derived in `gen_tables.py` (2^-12.7 and 2^-13.6 after
  `fi`, about 2^-22.9 after one Newton step). **They are not bit-identical to the Cell's tables**, so results that use them can differ from a
  console in the last bits. `fi` is exact.
- Double precision: IEEE with the rounding mode from `fscrwr` (default nearest), denormal operands are zero, NaN results are
  0x7FF8000000000000. MXCSR is switched around each operation. FPSCR status flags always read as zero (`fscrrd` is used in elf19, elf20 and
  wws31; whether they inspect the flags was not checked).
- Files with generated code need `-frounding-math` and `-fdenormal-fp-math=preserve-sign`, otherwise the compiler folds constants
  in the default rounding mode.

### Float runs
An exact float instruction checks its result for the extended range and turns -0 into +0, about eight host instructions for one. In a run of instructions without side effects the generator does the plain operations first and looks
at a few numbers, once, at the end. `floatrun.py` picks them: when what goes in is below 2^62 (2^41, 2^31), it can work out how large the results can get, and only where they could leave the host's range another look is needed.
A look adds the square of the number to a sum, which stays huge, infinite or NaN from then on. Comparisons of numbers known to be in range are the host's. If a result was out of range, everything that depends on the run's float results is computed again with the exact forms (`emit_run` in spurecomp.py). -0 is removed where anything but float arithmetic reads
the value. `spurecomp.py --verify` into `generated/spu_verify` and a build with `-DKZ_SPU_DIR=generated/spu_verify` compute both forms and stop at the first difference; the benchmark was played with it without one.

The exact form (`ext_fma`) first redoes lanes with a factor that is zero or denormal, which the SPU takes as zero whatever the other factor is: the depth of field multiplies 0 by `7FFFFC00`
(beyond the host's range) for about 90,000 lanes a frame, and each took the full double-precision path. Checked against the full form on 20 million operand sets (zero, denormal, largest exponent, mixed):
no difference; `run_tests.ps1` with `--steps` code: 55,107 checks, 0 failures.

`fi(a, frest(a))` and `fi(a, frsqest(a))` become a division (and square root). The table these steps used was our own anyway, good to 12 bits; the division is exact and faster. `--steps` keeps the two steps, as the tests expect: with
it all 55,107 checks pass, without it 319 runs differ, all through these estimates.

## Tests
1. 192 hand-derived cases in `tests/cases.py` (from the ISA text), covering every computational instruction the programs use. `tests/model.py` is an independent
   exact-arithmetic model that agrees with all of them.
2. 48,600 random vectors, expected values from the model, executed as recompiled code.
3. Control flow, fixed and relocated: loops, recursion 4,000 deep, 3,000,000 tail calls, jump tables, indirect and external calls, returns that
   skip a frame, hand-loaded link register, address wrap, conditional branches, halts, stop/exit, MFC parameter latching,
   interrupt flags, unknown target abort.
4. 6,213 runs of 1,922 real functions from the 58 programs (798,640 instructions) with random registers and memory: all 128
   registers, local store and channel traffic equal the model. The other 1,070 functions did not finish within 2,500 steps or left the program
   with random input, so they are compiled but not executed by the tests.

`-Break shufb` made the shufb case fail, and a deliberate error in `rotqmbybi` was caught by both the vectors and the real functions.
Not covered by a test: `stopd`, and any program running with real game data.

## Registers across calls (`regflow.py`)
Between functions of one program that are known to return normally, only what the callee reads is stored, and only what it may have changed is read back; everything else stays in host variables. `regflow.py` finds that by following
control flow and register values through the whole program; its head describes what is proven and what is taken from the calling convention. Programs with computed jumps to unknown places (policy0) and unknown callees keep the old scheme.
- `--no-flow` gives the old code (the tests use it: they enter functions anywhere and compare all 128 registers).
- `--poison` fills registers taken for dead with garbage, checks saved ones over every call, and stops when code is entered where it should not be. After any change to regflow.py, play with such a build:
  `spurecomp.py EBOOT build/spu_poison --poison`, then CMake with `-DKZ_SPU_DIR=build/spu_poison`. It found two mistakes in the first version.
- Recursion between such functions may be 2,000 deep, then the program stops with a message.
- Transfers of whole quadwords, and the tag status after them, are done in the game module (`spu_transfer`); lists, small sizes and atomic commands in the runtime.
