# Performance log of the emulator in `sim/`

Goal: **30 % less CPU per frame** with bit-identical output; after that the worst-case block time, the boot time and
the memory. Every number here was measured; an idea without a number is a hypothesis. Read this first when resuming.

**Where it stands (24 December 2026):** the goal is met, -31.5 % cycles per frame against the baseline, and the
profile is flat. The numbers are in *Result* at the end.

Rules: exact emulation, no approximations; no allocation, locks or I/O per frame; GCC, Clang and MSVC, x86-64 and
ARM64; the MAME notices in `sim/sharc/` stay; the plugin test host is not run (it rewrites the real `flash.bin`).

## How to measure

Tool: `sim/podxt_bench.cpp` (the oracle, the benchmark, the DSP histogram) and `tools/bench_ab.py` (two builds
compared, interleaved). Build with the plugin's Release flags (`plugin/build/CMakeFiles/Redbean.dir/flags.make`:
`-O3 -DNDEBUG -fPIC -fvisibility=hidden -fvisibility-inlines-hidden -flto`, sim files with `-O3 -w` and, since
experiment 16, `-falign-functions=64`; the numbers of experiments 1 to 15 are without it), from `sim/`:

    g++ -O3 -DNDEBUG -std=gnu++20 -fPIC -fvisibility=hidden -fvisibility-inlines-hidden -pthread -flto=auto -w \
      -falign-functions=64 -I. -Isharc podxt_bench.cpp podmachine.cpp poddsp.cpp mcs51.cpp \
      sharc/sharc_core.cpp sharc/sharcops_table.cpp sharc/sharc_dasm.cpp -o /tmp/bench_new

    /tmp/bench_new oracle quick          # 4 lines of hashes, 20 s; "full" = all 128 presets, 45 s
    /tmp/bench_new diff                  # the DSP's fast paths against its plain interpreter: DIFF-SAME
    tools/bench_ab.py --rounds 3 base=/tmp/bench_base new=/tmp/bench_new
    taskset -c 7 /tmp/bench_new bench 5 4 alone
    /tmp/bench_new hist 5 2 80 forms     # DSP instruction counts by address and by form
    /tmp/bench_new boot 7

**Oracle.** Two sessions through the whole machine (`PodMachine`, as the plugin drives it), each in two float modes:
`tour` (presets, plucked notes into each, then silence) and `panel` (knobs, switches, model changes, tuner, the edit
pages, two saves to flash, a tone dump). Hashed: every output sample from power-on (`audio`); every byte on the
8051-DSP link in both directions, MIDI out, tone dumps, the LCD on every change, and every 0x2000 frames the LEDs, the
flash serial and both cores' registers (`events`); at the end both cores, internal RAM, SDRAM, flash, XRAM and LCD
(`state`). A change is exact only if all twelve hashes stay the same. The flash image used:
`firmware/extracted/20_data.raw`, sha256 `2fc1d692…2220ac`.

Float modes: the plugin boots the unit on a thread in the default float mode and then runs it on the audio thread
under JUCE's `ScopedNoDenormals` (flush-to-zero, denormals-are-zero); the tools in `sim/` run in the default mode
throughout. The emulated results differ between the two where denormals occur (state hashes differ, the audio of
these sessions does not), so the oracle runs both (`default`, `ftz`). That dependence was there before this work.

**Differential test.** `diff` runs one session (presets 5, 0, 17) twice: as it is, and with a trace hook set, which
turns the DSP's predecoded paths off and leaves MAME's interpreter, instruction by instruction. Audio, events and
state must hash the same. Two options make the fast paths take the ways out that the firmware by itself never takes:
an interrupt line that changes at every Nth write to internal memory (`diff 97 29`; with line 8 the firmware fails,
the same way in both runs), and `poison`: denormals, infinities and NaNs written into the speaker filters' memory,
which a fast path has to leave to the interpreter (`diff 0 29 1 poison`). `diff panel` compares the oracle's panel
session the same way (knobs, models, the tuner, a save to the flash).

**Benchmark.** Five presets from light to heavy (6, 0, 17, 43, 5: picked from a survey of all 128) and `switch` (a
program change every 0.25 s), plucked notes as input, 4 s each after 1.5 s to settle, flush-to-zero on as in the
plugin. Per 16-frame chunk the user-mode cycles and instructions are read from the CPU's counters; the chunk's lowest
count over 5 repetitions is taken as its undisturbed cost and the chunks are summed. `all` is the mean of the five
presets. The dearest 64 consecutive frames are reported as the worst-case block (64 frames are 1638 µs of audio).

Since experiment 15 there is also `save` (the seconds after SAVE has been pressed twice, while the firmware programs
the flash word by word) and the dearest 512 consecutive frames (13 ms): the unit is busiest not while it plays but
while it does something else as well, and some of that lasts longer than 64 frames.

**Noise.** The machine is a desktop in use (Ryzen 7 7700X, load average about 5). Plain wall times of identical runs
differ by 4.5 %. With `taskset`, the SMT sibling kept idle (`alone`: Linux core scheduling) and the per-chunk minimum:

| measure | spread between identical runs |
|---|---|
| host instructions per frame | 0.00 % |
| cycles per frame | 0.75 % at most (A/A, two copies of one binary, 3 rounds each) |
| ns per frame | 0.3 % (A/A); drifts by 2 % over minutes with the core's frequency |
| dearest 64 frames | 1.5 % cycles, 1.8 % µs |

So a change counts only if cycles per frame move by clearly more than 1 %, and the instruction count says whether a
small change is real or code layout. Wall time follows cycles (the core's frequency does not depend on the build).

## Baseline (commit 7b898b3, GCC 15.2, x86-64)

Oracle, quick:

    tour       default frames   906248  audio a896a03409658078  events 8157ac684c767f4e  state 13025ef1b7f7be13
    tour       ftz     frames   906248  audio a896a03409658078  events 322eeb2086a15a86  state 3454ca7f1bea9739
    panel      default frames  2123005  audio e1969b833df82a26  events 2e4797916dca8537  state 51cafb71bea364ff
    panel      ftz     frames  2123005  audio e1969b833df82a26  events a1c6cffc397659f3  state d3f9e6de65692f39

Oracle, full (the panel lines are the same):

    tour-full  default frames  7624904  audio 80a5b05351458a41  events 7e0c4cee2080c58a  state a17c5b3060248b64
    tour-full  ftz     frames  7624904  audio 80a5b05351458a41  events 219e98d3db6c6514  state 2045067c8b80998e

Benchmark (`bench 5 4 alone`, lowest of 3 rounds; one frame is 25 600 ns of audio):

| preset | instructions/frame | cycles/frame | ns/frame | dearest 64 frames | audio hash |
|---|---|---|---|---|---|
| p06 | 89 415 | 19 644 | 3 993 | 274 µs, 1.337 Mcyc | 21cc664f60babc39 |
| p00 | 109 430 | 23 533 | 4 773 | 325 µs, 1.595 Mcyc | 8d2fd169c52bd4c0 |
| p17 | 120 248 | 25 929 | 5 260 | 354 µs, 1.734 Mcyc | 9d7dcc481b34cc26 |
| p43 | 126 594 | 27 568 | 5 579 | 378 µs, 1.858 Mcyc | 40cab56da3085c4a |
| p05 | 146 724 | 31 728 | 6 421 | 431 µs, 2.113 Mcyc | 18d499b40f9c9290 |
| switch | 126 308 | 27 389 | 5 556 | 649 µs, 3.162 Mcyc | ca1114678af59e4a |
| **all** | **118 482** | **25 689** | **5 209** | | |

So one instance costs 16 to 25 % of a core, and its dearest block 17 to 40 % of the block's time.

Survey of all 128 programs (1 s each): 89 k to 147 k instructions per frame; 6 is the lightest, 5 the heaviest;
programs 64 to 127 all cost the same (115.7 k).

Boot (`boot 7`): load 0.29 ms; the 3.2 s of frames the plugin runs before audio take 764 ms (lowest 672 ms);
`sizeof(PodMachine)` 244 800 bytes; peak resident memory of the process 11.2 MB.

### Where the time goes

`perf record -e cycles:u` on preset 5 (steady state) and, in brackets, preset 0:

| share | function |
|---|---|
| 20.5 % (19.4) | `adsp21062_device::run_simple()`: the DSP's dispatch loop |
| 9.7 % (13.1) | `mcs51::Cpu::step()`: the 8051 |
| 8.9 % (12.2) | `lop_dm_pm<FMUL_FADD, …>`: multiply-accumulate with two memory reads |
| 5.8 % (4.7) | `COMPUTE()`: compute operations without a handler of their own |
| 4.7 % (2.6) | `lop_compute<FMUL_FADD>` |
| 3.9 % (2.4) | `lop_immmod<FMUL_FADD, …>` |
| 3.6 % (3.4) | `lop_dreg_dmpm<FMUL_FADD, …>` |
| 3.3 % (3.3) | `PodDsp::frame()` (with `run()` inlined) |
| about 35 % | some 60 further handlers, each under 1.6 % |

- The DSP executes 1138 instructions per frame on preset 5 (of 1536 cycles; `hist`), all of them in internal program
  memory. By form: compute only 21 %, compute with memory access 60 %, the rest moves, loops, calls.
- That is 129 host instructions per DSP instruction, at 4.6 host instructions per cycle: the cost is the number of
  host instructions, not cache misses or mispredictions. The multiply-accumulate handler is 140 instructions long,
  the dispatch loop adds 19 per instruction and 25 to 30 at every loop end.
- `sim/dsp_run.cpp`'s histogram (the DSP board alone, PC sampled once a frame) shows 92 % at the idle address 0x826F
  and 6 % at 0x9108: without the 8051 no amp model is loaded, so it says little about the cost. `podxt_bench hist`
  counts every executed instruction on the whole machine instead.
- Build flags: the shipping build already has `-O3` and LTO. No PGO.

## Experiments

Each entry: the hypothesis and its expected gain, what was changed, the numbers, kept or reverted. Changes against the
build before them unless stated.

### 1. Build flags: PGO, `-O2`, the distribution's hardening (nothing changed)

Hypothesis: the shipping flags leave something on the table; PGO in particular should help an interpreter (10 %?).
Three builds of the baseline source against the shipping flags (`bench_ab.py --rounds 2 --reps 3 --seconds 3`, all
presets; the base took 26 380 cycles per frame in that session):

| build | instructions | cycles |
|---|---|---|
| PGO (`-fprofile-generate` / `-fprofile-use`, trained on `bench 1 2`) | -0.17 % | -2.10 % |
| `-O2` in place of `-O3` | -1.04 % | -1.69 % |
| `-fno-stack-protector -fcf-protection=none` | -2.56 % | -2.84 % |

- PGO: small, and it cannot be trained where the releases are built (the firmware is not in the repository, three
  compilers). Not adopted.
- `-O2`: about twice the noise, and as likely code layout as anything else. Not adopted.
- The hardening is not in the project's flags: Ubuntu's GCC turns it on by default (a stack canary in every function
  with an array on its stack, `endbr64` at the start of every function that can be called indirectly, which is every
  handler). Turning it off is a decision about the build's security, not taken here. What it costs can be had back in
  the code where a hot function only has a canary because of a small array: experiment 2 removed the one in the
  dispatch loop.

### 2. The DSP's dispatch loop (kept: -7.1 % instructions, -3.4 % cycles)

Hypothesis: `run_simple()` is the largest share (20 % of the cycles) and pure overhead: 19 host instructions per DSP
instruction, and at every pass of a counter loop about 60 more to work out again how far the run may go. Expected:
8 % fewer instructions.

Per frame on preset 5 (an instrumented build): 32 runs, 886 instructions in straight code, 187 loop-end
instructions, 31 runs ended early by an instruction that is not simple, 34 instructions outside the runs.

What was tried, on preset 5 (`play 5 3`, 146 723 instructions per frame before):

| variant | instructions/frame | |
|---|---|---|
| handlers return the next cell, loop unrolled four times | 148 120 (+0.95 %) | the loop got 9 k cheaper, the handlers as much dearer |
| the same, ASTAT history in a buffer, interrupt change through a member | 149 967 (+2.2 %) | |
| the same, later passes of a counter loop without the checks | 140 398 (-4.3 %) | handlers still 3.9 k dearer: a returned value costs every generic handler its tail call |
| handlers as before; an instruction that is not simple has a stub in its cell that ends the run | 136 848 (-6.7 %) | cycles only -1.55 %: 29 more mispredicted indirect calls per frame (58 -> 87), one per run that ends at such an instruction |
| handlers as before, the flag tested in the loop as it was (kept) | 135 986 (-7.3 %) | mispredictions as before (66 against 67 in the same session) |

Kept, against the baseline (`bench_ab.py --rounds 3 --reps 3 --seconds 3`):

| preset | instructions/frame | cycles/frame | ns/frame | dearest 64 frames, cycles |
|---|---|---|---|---|
| p06 | 89 420 -> 83 804 (-6.3 %) | 20 122 -> 19 502 (-3.1 %) | -3.2 % | -2.6 % |
| p00 | 109 411 -> 101 486 (-7.2 %) | 23 995 -> 22 993 (-4.2 %) | -4.6 % | -3.5 % |
| p17 | 120 254 -> 111 628 (-7.2 %) | 26 583 -> 25 555 (-3.9 %) | -4.1 % | -3.5 % |
| p43 | 126 596 -> 117 674 (-7.0 %) | 28 232 -> 27 343 (-3.2 %) | -3.4 % | -3.2 % |
| p05 | 146 724 -> 135 987 (-7.3 %) | 32 297 -> 31 325 (-3.0 %) | -3.9 % | -2.4 % |
| switch | 126 285 -> 116 879 (-7.5 %) | 27 933 -> 26 884 (-3.8 %) | -4.6 % | -5.9 % |
| **all** | **118 481 -> 110 116 (-7.1 %)** | **26 248 -> 25 344 (-3.4 %)** | **-3.9 %** | |

Oracle: quick and full identical.

What changed: the passes of a counter loop after the first go on in a short loop of their own (nothing a simple
instruction does can change the loop, so only the room for a whole pass and the simple flags are checked again); ASTAT
before each instruction goes into a buffer, one after the other, instead of a ring on the stack (which also had
given the function a stack canary); a change of an interrupt line ends the run through one member (`m_run_end`)
instead of a comparison after every instruction. A run is now at most 256 instructions long: a longer one is two.

Learned:
- The instructions removed here were cheap ones: 7.1 % fewer instructions gave 3.4 % fewer cycles. `perf stat -M
  PipelineL1` on the baseline: 64 % retiring, 13 % front end, 7 % back end, 2 % bad speculation, the rest lost to the
  other hardware thread (not kept idle in that run). So the number of instructions is still what costs, but not all
  instructions cost the same.
- A mispredicted branch costs about as much as 90 instructions. The baseline has 55 to 58 per frame (40 indirect,
  18 conditional); by where they are (`perf record -j any,u -e ex_ret_brn_misp:u`): 45 % inside `mcs51::Cpu::step()`
  (its opcode switch: 92 instructions of the 8051 per frame), 35 % at the calls of the DSP's handlers.
- Per-function instruction counts of two builds: `perf record -e ibs_op/cnt_ctl=1,swfilt=1/u` (precise; the plain
  `instructions:u` event skids into the callees and gave wrong deltas).

### 3. Operands decoded once for the leaf handlers (kept: -7.2 % instructions, -4.1 % cycles)

Profile after experiment 2 (preset 5, `ibs_op`): the leaf handlers (`lop_*`) 41 % of the cycles, `run_simple` 20 %,
the 8051 10.5 %, the generic handlers 8 %. The dearest handler, `lop_dm_pm<FMUL_FADD>` (92 calls per frame), runs
about 140 host instructions a call; 42 of them only take register numbers out of the instruction word (twelve fields,
a shift and a mask each, two of them spilled), 14 are the function's entry and exit.

Hypothesis: the decoder can note these numbers once, a byte each, next to the cell; a handler then loads a byte where
it shifted and masked. Expected: 6 to 9 % fewer instructions.

Change: an array beside the program memory, 16 bytes a word, filled by `decode_fast` for the instructions that get a
leaf handler. The bytes have a type of their own (an enumeration, not a character type), so the compiler knows that a
register write cannot change them and loads each once. The post-modify also takes the index value the handler has
already loaded. Every write to a program memory word already puts the decoder back in its cell, so the bytes cannot
go stale.

Against experiment 2 (`bench_ab.py --rounds 3 --reps 3 --seconds 3`, two runs for the cycles):

| preset | instructions/frame | cycles/frame | ns/frame | dearest 64 frames, cycles |
|---|---|---|---|---|
| p06 | 83 804 -> 78 426 (-6.4 %) | 19 535 -> 18 716 (-4.2 %; -3.4 %) | -3.8 % | -3.7 % |
| p00 | 101 486 -> 93 764 (-7.6 %) | 23 008 -> 22 021 (-4.3 %; -4.0 %) | -4.4 % | -4.2 % |
| p17 | 111 628 -> 103 521 (-7.3 %) | 25 562 -> 24 503 (-4.2 %; -4.0 %) | -4.4 % | -4.0 % |
| p43 | 117 675 -> 109 719 (-6.8 %) | 27 286 -> 26 312 (-3.6 %; -3.5 %) | -4.0 % | -3.6 % |
| p05 | 135 987 -> 125 338 (-7.8 %) | 31 363 -> 29 843 (-4.9 %; -4.3 %) | -4.7 % | -4.6 % |
| switch | 116 879 -> 109 207 (-6.6 %) | 26 913 -> 25 920 (-3.7 %; -3.2 %) | -3.5 % | -1.5 % |
| **all** | **110 116 -> 102 154 (-7.2 %)** | **25 370 -> 24 283 (-4.3 %; -3.9 %)** | **-4.4 %** | |

The first cut (plain `uint8_t` bytes, the index register read again for the post-modify) gave -5.7 % instructions
and -3.6 % cycles; the typed bytes and the reused index the rest.

Oracle: quick and full identical.

Cost: 131 072 bytes more per machine (`sizeof(PodMachine)` 245 840 -> 376 912; peak RSS of the benchmark 11 228 ->
11 468 KB). Boot of 3.2 s: 551 ms at best, 563 ms median (baseline 672 and 764 ms, measured in another session).

### 4. Compute operations resolved when the instruction is decoded (kept: -4.2 % instructions, -3.3 % cycles)

Profile after experiment 3 (preset 5): `run_simple` 21 % of the cycles, the 8051 10 %, `lop_dm_pm<FMUL_FADD>` 8 %,
`COMPUTE` 7.7 %, then nothing above 4.5 %. Exact counts per handler (an instrumented copy; preset 5 with its boot):
1164 DSP instructions per frame, 832 through leaf handlers, 208 through the generic ones (`fop_*`), 123 through
MAME's own. 165 a frame reach `COMPUTE`, which costs 59 host operations a call, about 40 of them to find the
operation again (two switches, three registers saved and restored). Over all presets (`oracle full tour`): 95 calls
a frame, 68 different operations, none above 11 % of the calls.

Hypothesis: the operation is known when the instruction is decoded, so the decoder can note a function that does
only that operation. Expected: 35 operations less per call, 4 to 5 % fewer instructions on preset 5.

Change: `COMPUTE`'s body became an inline function (`compute_any`); `compute_op<Sel, Mask>` calls it with the
operation's bits as constants, which leaves the compiler one case of the switches; the decoder puts the function
for the instruction's operation next to its cell and the generic handlers call it. The operations are a list in
`sharcfast.hxx` (what the tour uses); one that is not listed goes through `COMPUTE` as before. No operation's code
was written again, so the results cannot differ. 69 functions, 21 KB of code.

Against experiment 3. Instructions are exact; the machine was busy during these runs (load average 20 to 30), so
the cycles are from three runs (`bench_ab.py`, 3, 3 and 5 rounds):

| preset | instructions/frame | cycles/frame, three runs |
|---|---|---|
| p06 | 78 426 -> 75 384 (-3.9 %) | -2.5 %, -4.4 %, -3.3 % |
| p00 | 93 764 -> 90 945 (-3.0 %) | -1.1 %, -3.6 %, -2.8 % |
| p17 | 103 521 -> 99 253 (-4.1 %) | -2.4 %, -4.6 %, -3.4 % |
| p43 | 109 719 -> 103 847 (-5.4 %) | -3.4 %, -5.4 %, -3.7 % |
| p05 | 125 338 -> 120 061 (-4.2 %) | -2.8 %, -4.4 %, -3.3 % |
| switch | 109 207 -> 105 071 (-3.8 %) | -1.9 %, -3.0 %, -2.7 % |
| **all** | **102 154 -> 97 898 (-4.2 %)** | **-2.3 %, -4.4 %, -3.3 %** (24 416 -> 23 607 in the last) |

Dearest 64 frames (last run): -3.9 % to -4.9 % cycles. The first run was of a build that had the 16 forms of
`Fa = Fx + Fy, Fs = Fx - Fy` as one entry: the compiler did not fold that one (8.6 KB, the whole switch still in
it), so each form is listed on its own now.

Oracle: quick and full identical.

Seen on the way, not done yet:
- 20 to 24 reads a frame of block 1 as 16-bit words (0x18000 to 0x1BFFF) and 26 to 39 reads and writes a frame of
  the external RAM (0x02000000, the delay memory) leave the leaf handlers for MAME's handler, the slow read or write
  and a `std::function`: about 100 host operations each, 5 % of all of them on preset 5.
- The 8051 executes 106 instructions a frame at 4732 different addresses (preset 5), no loop above 5 %: there is
  nothing to skip, only the cost of a step to cut (about 90 of its 113 host operations are the same for every
  instruction: interrupt check, timers, serial countdowns, entry and exit).

### 5. External RAM and 16-bit reads without leaving the leaf handlers (kept: -4.5 % instructions, -3.7 % cycles)

Measured first (instrumented copy, `oracle quick tour`, per frame): 20.5 reads of block 1 as 16-bit words
(0x18000 to 0x1BFFF), 12.6 reads and 12.6 writes of the external RAM at 0x02000000 (the delay memory); preset 5 has
23.5, 20.9 and 18.1. 38 of these 46 come from two leaf handlers, `lop_immmod` and `lop_dreg_dmpm`, which gave the
instruction up: MAME's handler decodes it again, the slow read or write walks its address ranges, and external
memory is behind a `std::function`. About 100 host operations an access.

Hypothesis: with a direct path for these two kinds of address an access costs about 45. Expected: 2 to 3 % fewer
instructions.

Change: the device can be given a window of external memory that is plain RAM (`ext_ram`, `ext_ram_base`,
`ext_ram_words`; `PodDsp` gives its delay memory). The two handlers exist a second time for an address that is in
the window or a 16-bit read of block 1; the handler for internal RAM hands over to its twin before it has changed
anything, so its own path is as it was. What the twin reads and writes is what the slow path did: the same array
element, the same sign extension switch. A watched address still goes to MAME's handler.

Against experiment 4 (`bench_ab.py --rounds 5 --reps 3 --seconds 3`; load average 15 to 25 during the run):

| preset | instructions/frame | cycles/frame | dearest 64 frames, cycles |
|---|---|---|---|
| p06 | 75 384 -> 71 140 (-5.6 %) | 18 135 -> 17 270 (-4.8 %) | -4.8 % |
| p00 | 90 945 -> 86 692 (-4.7 %) | 21 465 -> 20 624 (-3.9 %) | -3.6 % |
| p17 | 99 253 -> 94 780 (-4.5 %) | 23 742 -> 22 828 (-3.9 %) | -4.1 % |
| p43 | 103 847 -> 99 165 (-4.5 %) | 25 300 -> 24 363 (-3.7 %) | -3.3 % |
| p05 | 120 061 -> 115 798 (-3.6 %) | 28 841 -> 28 035 (-2.8 %) | -2.5 % |
| switch | 105 071 -> 97 679 (-7.0 %) | 25 099 -> 23 735 (-5.4 %) | -7.7 % (2 911 698 -> 2 686 123) |
| **all** | **97 898 -> 93 515 (-4.5 %)** | **23 497 -> 22 627 (-3.7 %)** | |

More than expected: the slow path cost more than the profile of preset 5 alone showed, and the preset switch
(the worst case for block time) uses the external RAM most.

Oracle: quick and full identical. Boot of 3.2 s: 543 ms at best.

Left as they are (together 8 accesses a frame): the same addresses reached from the generic handlers and from
MAME's `ureg = DM(imm, I)` handler.

### 6. Calls, returns and loop starts inside the runs (reverted: -2.1 % instructions, cycles unchanged)

Profile after experiment 5 (preset 5): `run_simple` 23 % of the cycles. About 36 times a frame a run ends at an
instruction that is not simple (13 `DO UNTIL` of counter loops, 8 calls, 7.5 returns, 4.7 jumps), which costs the
end of the run, one turn of `run()` and the start of the next run: about 100 host instructions more than the
instruction itself (measured below).

Hypothesis: `DO UNTIL` with a counter, calls and returns change only the next address, the two stacks and the loop
registers, all of which `run_simple` can read again; doing them inside the run saves 2 % of the instructions and,
at the usual yield, 1 % of the cycles.

Change (three steps, each with the quick oracle identical): a flag for these instructions, set by the decoder;
`run_simple` executes one with the pipeline registers as `run()` would have them and goes on from where the core
then is (a delayed branch ends the run); the later passes of a counter loop no longer end the run at one. Runs per
frame on preset 5 went from 32 to 20 with the first two steps (and 6.7 slow instructions were left).

Against experiment 5 (`bench_ab.py`, 5 and 6 rounds; load average 8 to 30):

| | instructions/frame (all) | cycles/frame (all) | per preset, cycles |
|---|---|---|---|
| loop starts only | 93 515 -> 92 376 (-1.2 %) | | +0.2 % to +1.0 % |
| with calls, returns and the later passes | 93 515 -> 91 549 (-2.1 %) | 22 582 -> 22 528 (-0.24 %) | -1.1 % to +0.1 %; second run -0.5 % to +0.4 % |

Not outside the noise in two runs: reverted. The instructions that went away (ending and starting a run) are
straight code without branches that could be mispredicted; the processor did them beside the rest.

Probe, in a scratch copy only (it is not exact): is the status register, which every compute instruction reads,
changes and writes back, a chain that bounds the time? With the leaf handlers writing ASTAT without reading it
(audio still identical, so the same work): 1.7 % fewer instructions, 1.2 % fewer cycles. No: the time follows the
instructions there, and the chain is not what limits.

Learned: how much time an instruction cut gives depends on what is cut. So far: bookkeeping in the dispatch loop
0.5 % of cycles per 1 % of instructions (experiment 2), operand extraction 0.6 (3), a switch with an indirect jump
and register saves 0.8 (4), a path with a `std::function` call and range checks 0.8 (5), straight-line entry and
exit code 0.1 (6).

### 7. Leaner leaf handlers (kept: -3.8 % instructions, -2.4 to -3.0 % cycles)

Profile after experiment 5 (preset 5): the leaf handlers 41.5 % of the cycles (46.6 % of the micro-operations), the
dispatch loop 22.8 %, the 8051 12.2 %. The dearest handler, the multiply-accumulate with two memory reads (107 calls
a frame), ran 115 host instructions a call. By instruction (`annot.py` on `ibs_op` samples): 12 are six registers
saved and restored, 9 read a word of block 1 as two halves that are shifted together, 2 widen an index a second
time, 1 loads the instruction word that only a bail-out needs; the arithmetic itself, its four checks and the flags
are about 35.

Hypothesis: these are artefacts of how the handlers are written, not work that has to be done. Expected: 4 % fewer
instructions, 2 % fewer cycles.

Change, in two steps:
- A word of block 1 (kept as two 16-bit halves, low half first) is read and written in one access where the host has
  that byte order, by `memcpy`; the two-halves code stays for any other host. The bail-out reads the instruction
  word when it happens. The index of a post-modify is unsigned. Preset 5: 115 797 -> 111 348 instructions per frame.
- The compute operation is worked out and checked before the addresses are looked at, and put into the core after
  the address check (`compute_check`, `compute_commit`), so that addresses and results are not all at hand at once:
  111 348 -> 111 234, and 61 instructions less code in each of the two handlers with one memory access.

Against experiment 5 (`bench_ab.py`, 4 and 5 rounds, `--reps 3 --seconds 3`; load average 9 to 15):

| preset | instructions/frame | cycles/frame, two runs |
|---|---|---|
| p06 | 71 140 -> 68 892 (-3.2 %) | -3.0 % |
| p00 | 86 692 -> 83 290 (-3.9 %) | -3.2 % |
| p17 | 94 780 -> 91 137 (-3.8 %) | -3.2 % |
| p43 | 99 165 -> 95 377 (-3.8 %) | -2.5 %, -2.1 % |
| p05 | 115 798 -> 111 235 (-3.9 %) | -3.1 %, -2.5 % |
| switch | 97 679 -> 94 194 (-3.6 %) | -3.1 %, -2.4 % |
| **all** | **93 515 -> 89 986 (-3.8 %)** | **-3.0 %** (22 494 -> 21 816), **-2.4 %** (22 602 -> 22 054) |

Dearest 64 frames (second run): -1.0 % to -2.4 % cycles.

Oracle: quick and full identical.

Not got: the multiply-accumulate handler still saves five registers (the others three or none). It holds four
pointers (the device, the core, the cell, the cell's notes) and, across the compute operation, both addresses in
two forms each. Doing the memory accesses only after the compute operation is in the core would free them, but
then an address outside internal RAM can no longer be handed to MAME's handler untouched: it needs a second
function for the rest of the instruction. About 2 % of the instructions; not done here.

### 8. The 8051's work around every instruction (kept: -6.9 % instructions, -4.8 to -5.4 % cycles)

Profile after experiment 7 (preset 5): `mcs51::Cpu::step()` 11.1 % of the cycles, 10 387 of 111 234 host
instructions a frame for 94 instructions of the 8051. By address (`annot.py`): 85 % of that is the same for every
instruction and only 15 % the instruction itself. Per step, in host instructions: the interrupt check 24 (it works
out the request bits from four flag registers and stores them, every time), both timers 23 (read, add, compare,
write back, each), a closure for three helper lambdas 9, a stack guard 5, the prefix flag and two transmit
countdowns 8, fetch and dispatch 15, the address ring 5.

Hypothesis: nearly all of it can wait until something happens. Expected: 45 fewer host instructions a step, 4 %
of all, and 2 % of the cycles.

Change, in three steps (preset 5, instructions per frame):
- The helper lambdas became member functions and the external bus access went out of line, which takes the closure
  and the stack guard out of `step()` (a call through a `std::function` takes the address of its arguments):
  111 234 -> 110 125.
- (Tried in between: the interrupt check with an early exit on its five conditions, the prefix and the countdowns
  behind a test each: 110 125 -> 109 785 only. The compiler loads all five anyway.)
- One flag, `m_slow`, says whether anything before the instruction needs looking at: the prefix, a countdown, a
  possible interrupt request. It is false only while all are known idle, and every place that can change one of
  them sets it (`attend()`: a write to TCON, SCON, SBUF, T2CON or the second SFR bank, a timer overflow, a change
  from outside). The work itself is unchanged, in `preStep()`. The timers are counted when they are looked at:
  while both are 16-bit counters the registers stay as they were at the last look, a read adds the cycles since,
  a write to them, TCON or TMOD counts first, and `step()` compares the cycle count with the cycle of the next
  overflow, where TF has to appear. In any other timer mode they are counted after every instruction as before.
  110 125 -> 105 087.

`step()` is 31 host instructions around the instruction now, from about 100.

Against experiment 7 (`bench_ab.py --rounds 5 --reps 3 --seconds 3`, two runs; load average 40 to 60):

| preset | instructions/frame | cycles/frame, two runs |
|---|---|---|
| p06 | 68 892 -> 62 725 (-9.0 %) | -7.0 %, -7.0 % |
| p00 | 83 290 -> 77 101 (-7.4 %) | -6.8 %, -5.8 % |
| p17 | 91 137 -> 84 977 (-6.8 %) | -4.7 %, -4.7 % |
| p43 | 95 377 -> 89 223 (-6.5 %) | -4.7 %, -4.1 % |
| p05 | 111 235 -> 105 085 (-5.5 %) | -3.7 %, -3.3 % |
| switch | 94 194 -> 88 372 (-6.2 %) | -4.8 %, -3.7 % |
| **all** | **89 986 -> 83 822 (-6.9 %)** | **-5.4 %** (22 257 -> 21 054), **-4.8 %** (22 115 -> 21 044) |

Oracle: quick and full identical (it hashes the 8051's cycle count, RAM and every SFR, the timer registers as the
program would read them, every 0x2000 frames and at the end).

The dearest 64 frames did not change (-1.9 % to +1.2 %, inside their noise). Counted in an instrumented copy: 4 to
5 % of the steps still take the slow path, and they come in stretches: while the second serial port (MIDI out)
sends a byte its countdown runs for 1000 steps, and those are the dear blocks now.

### 9. The dispatch loop's bookkeeping, once more (kept: -1.2 % instructions, -0.7 to -1.3 % cycles)

Profile after experiment 8 (preset 5): `run_simple` 25 % of the cycles, 25 400 of 105 000 micro-operations a frame,
about 1010 dispatches: 14 host instructions each around the call. Three of them are there only because of how the
loop is written: the history index is copied to be widened, and the instruction's address is kept twice (one copy
to store, one incremented copy across the call).

Hypothesis: with the history position as a pointer and the address incremented after the call the loop is 12
instructions. Expected: 2 % fewer instructions, 1 % fewer cycles, which is at the edge of what can be measured.

Change: `run_simple` keeps a pointer into `m_run_astat` where it kept an index, and counts the address after the
call. Nothing else. The main copy of the loop is 13 instructions now (the compiler keeps the run's end in a
register for the comparison after the loop), the copy for the first stretch of a run 15, as before.

Against experiment 8 (`bench_ab.py --reps 3 --seconds 3`, 6 and 8 rounds, three and four builds in turn; load
average 12 to 17):

| preset | instructions/frame | cycles/frame, two runs |
|---|---|---|
| p06 | 62 725 -> 61 918 (-1.3 %) | -0.3 %, -1.0 % |
| p00 | 77 101 -> 76 201 (-1.2 %) | -0.5 %, -1.6 % |
| p17 | 84 977 -> 83 938 (-1.2 %) | -0.9 %, -1.3 % |
| p43 | 89 223 -> 88 131 (-1.2 %) | -1.0 %, -0.9 % |
| p05 | 105 085 -> 103 782 (-1.2 %) | -1.2 %, -1.6 % |
| switch | 88 372 -> 87 353 (-1.2 %) | -1.1 %, -1.1 % |
| **all** | **83 822 -> 82 794 (-1.2 %)** | **-0.7 %** (20 909 -> 20 774), **-1.3 %** (20 964 -> 20 702) |

Small against the noise of one run (the ranges over the rounds are 1 to 2 %), so by round: the new build was the
cheaper one in 13 of the 14 rounds, by 1.1 % on average (0.3 % worse to 2.3 % better). Kept on that.

Oracle: quick identical (and full, with the two experiments that follow).

### 10. Index register writes without the slow path (kept: -1.0 % instructions, -1.9 to -2.8 % cycles)

Profile after experiment 8 (preset 5): `SET_UREG_slow` 2.2 % of the cycles for 2.0 % of the micro-operations, about
62 calls a frame. It is what every write to a register that is not a data register goes through: a switch over the
register's group. Nearly all of the calls load an index, modify, length or base register (I, M, L, B: the set-up
before a loop). A call costs 33 host instructions: two registers saved, a stack guard (one case of the switch calls
through a `std::function`), a jump table that every caller shares, then one store.

Hypothesis: these four groups are plain stores and can be done where the write is. Expected: 25 fewer host
instructions a call, 1.5 % of all, and 1 to 1.5 % of the cycles.

Change: `SET_UREG` handles I, M, L and B itself, with the same assignments as the slow function (B also loads I);
anything else still goes there.

Against experiment 9 (the same two runs):

| preset | instructions/frame | cycles/frame, two runs |
|---|---|---|
| p06 | 61 918 -> 61 270 (-1.0 %) | -2.1 %, -1.5 % |
| p00 | 76 201 -> 75 507 (-0.9 %) | -2.9 %, -2.0 % |
| p17 | 83 938 -> 83 084 (-1.0 %) | -2.6 %, -1.5 % |
| p43 | 88 131 -> 87 081 (-1.2 %) | -3.5 %, -2.6 % |
| p05 | 103 782 -> 102 725 (-1.0 %) | -3.0 %, -1.9 % |
| switch | 87 353 -> 86 558 (-0.9 %) | -2.4 %, -1.8 % |
| **all** | **82 794 -> 81 933 (-1.0 %)** | **-2.8 %** (20 774 -> 20 204), **-1.9 %** (20 702 -> 20 302) |

By round: cheaper in all 14, by 2.1 % on average. Twice what the instructions alone would give: what went was a
jump through a table shared by all callers, which the processor predicts badly, and a stack guard.

Oracle: quick identical (and full, with experiment 11).

Learned: where the mispredicted branches are now (`perf record -j any,u -e ex_ret_brn_misp:u`, preset 5, about 60
a frame): half at the dispatch loop's call of the handlers, mostly in the first stretch of a run (the set-up code
between the loops, each address a few times a frame), 22 % at the 8051's opcode switch, 5 % at the call for an
instruction that is not simple, 3 % inside the multiply-accumulate handler (the circular buffers' wrap).

### 11. The other compute operations with a memory access (kept: -0.9 % instructions, -2.0 % cycles)

Profile after experiment 8 (preset 5): the generic handlers for `compute, DM(I, modifier) <-> register` with a
compute operation that has no inline form (clip, fixed-point add, absolute value, comparison ...) 4.3 % of the
cycles: about 75 instructions a frame at 62 host instructions each, the operation itself not counted. Five
registers are saved and restored because the operation is a call in the middle, and the register numbers are taken
out of the instruction word again each time.

Hypothesis: a handler with the numbers decoded once and without the saved registers costs half. Expected: 1.5 %
fewer instructions.

First attempt, discarded: the call stays in the middle and what the memory access needs is worked out again after
it. 102 727 -> 103 262 instructions per frame on preset 5 (+0.5 %): as dear as before, as the device and the cell
still have to be kept across the call.

Change: the memory access is done first and the operation last, as a jump to its function, so the handler saves
nothing. That order differs from the `sharcop_*` handler's, so the decoder gives an instruction this handler only
when it cannot be told apart:
- the operation reads and changes data registers, the multiplier's result registers and flags only (true of every
  compute operation: none touches memory or an index register);
- it cannot fail, as a failure would leave the memory access done: the ALU operations and the pairs of a
  multiplication with an ALU operation that are in the list of experiment 4 qualify, the multiplier's own forms
  and the moves from and to its result registers have cases that stop the emulation and stay with the generic
  handler (`compute_movable`);
- a register that is stored is read before either, as before;
- a register that is loaded must not be one the operation reads or changes, or the generic handler is used: which
  registers those are is taken from the fields that `COMPUTE`'s switch hands to the operation (`compute_regs`).
- The instruction word and the function are taken before the access: an instruction can write over itself.
An address outside internal RAM or a watched one goes to the `sharcop_*` handler untouched, as in the other leaf
handlers. On the way: the notes of a cell are reached by pointer arithmetic, which the compiler turns into a fixed
offset from the cell (as an array index it took four instructions; the generic handlers gain from that as well).
Preset 5: 102 727 -> 101 596 instructions per frame.

Against experiment 10 (`bench_ab.py --rounds 8 --reps 3 --seconds 3`, four builds in turn):

| preset | instructions/frame | cycles/frame |
|---|---|---|
| p06 | 61 270 -> 60 657 (-1.0 %) | 15 303 -> 14 943 (-2.4 %) |
| p00 | 75 507 -> 74 939 (-0.8 %) | 18 174 -> 17 861 (-1.7 %) |
| p17 | 83 084 -> 82 554 (-0.6 %) | 20 491 -> 20 170 (-1.6 %) |
| p43 | 87 081 -> 86 397 (-0.8 %) | 21 942 -> 21 680 (-1.2 %) |
| p05 | 102 725 -> 101 594 (-1.1 %) | 25 416 -> 24 794 (-2.5 %) |
| switch | 86 558 -> 85 978 (-0.7 %) | 21 640 -> 21 340 (-1.4 %) |
| **all** | **81 933 -> 81 228 (-0.9 %)** | **20 302 -> 19 894 (-2.0 %)** |

By round: cheaper in 7 of 8, by 0.8 to 2.9 % (the eighth was disturbed: 21 717 cycles where the other seven are
19 894 to 20 141; the rounds of experiment 10's build are 20 302 to 20 556).

Experiments 9 to 11 together, against experiment 8: instructions -3.1 %, cycles -5.1 % (20 964 -> 19 894), the
dearest 64 frames -4.3 % to -6.0 % (preset switch: -1.0 %, inside its noise).

Oracle: quick and full identical.

### 12. The flag history of the dispatch loop without stores (kept: -2.1 % instructions, -1.9 % cycles)

Profile after experiment 11 (preset 5): `run_simple` still a quarter of the cycles. Of its 14 host instructions per
DSP instruction, three keep ASTAT as it was before the instruction (a load, a store into an array, the array
position), for the three history values that a `DO UNTIL` loop on a condition reads at its end.

Measured first: the firmware never runs such a loop (an instrumented build over the quick oracle: 0 of 2.8 billion
instructions with one on the loop stack), so the history is written 1000 times a frame and never read. It is state
all the same, and the oracle hashes it. A probe without the stores (not exact, not kept): -2.7 % instructions,
-3.6 % cycles (6 rounds, all lower): what the history costs at most.

Hypothesis: the three values can be kept in registers, written straight from the load, if each instruction's value
goes where the oldest of the three was: three copies of the loop body one after the other, and the names put right
only where a stretch ends. With the instruction's address counted in memory (`++pc`) and the end of the stretch as
a cell pointer, the body needs no address register at all. Expected: 9 instructions per DSP instruction for 14.

Discarded on the way (instructions per frame, preset 5, same audio):
- three locals shifted at every instruction: 100 054 -> 102 947 (+2.9 %): three moves per instruction and spills;
- the three copies, with the stretch's instructions counted inside the shared code: 100 054 -> 101 467 (+1.4 %):
  9 instructions per DSP instruction as planned, but 25 or so more per stretch, and stretches are short (a loop
  pass is 3.8 instructions on average, a quarter of them one instruction).

Kept: the three copies, with the counting left to the two places that know the length beforehand, and the loop
end's own bookkeeping cut to one comparison and one subtraction per pass. Per DSP instruction in a stretch 9 host
instructions around the call (14); per loop pass 17 for the loop's last instruction and 6 to 10 to close the pass.
A loop that ends at the first program address is left to `run()`: its cell is the mark for "an interrupt line has
changed".

Against experiment 11 (`bench_ab.py --rounds 8 --reps 3 --seconds 3`, three builds in turn, two runs):

| preset | instructions/frame | cycles/frame, two runs |
|---|---|---|
| p06 | 60 657 -> 59 141 (-2.5 %) | -1.5 %, -1.8 % |
| p00 | 74 939 -> 73 585 (-1.8 %) | -1.2 %, -1.4 % |
| p17 | 82 554 -> 80 958 (-1.9 %) | -1.9 %, -1.7 % |
| p43 | 86 397 -> 84 543 (-2.2 %) | -2.2 %, -2.6 % |
| p05 | 101 594 -> 99 394 (-2.2 %) | -1.6 %, -1.6 % |
| switch | 85 978 -> 84 391 (-1.9 %) | -1.5 %, -1.7 % |
| **all** | **81 228 -> 79 524 (-2.1 %)** | **-1.9 %** (19 972 -> 19 601), **-1.9 %** (20 016 -> 19 643) |

By round: cheaper in all 16, by 1.9 % on average. Dearest 64 frames: -0.8 % to -2.8 % (preset switch +0.3 %, -1.9 %).

Exactness, beyond the oracle (quick and full identical), as the oracle sees the history only in its last state:
- a build that keeps the old array next to the registers and compares the two at the end of every run: no
  difference in 281 million runs (the quick oracle's four sessions), and the same instruction counts;
- the fast paths against the plain interpreter (a trace hook turns them off), same session in both: audio, events
  (with the processor state every 8192 frames) and final state identical. Also with an interrupt line changed in
  the middle of instructions, which the firmware never does: at every 97th and every 7th write to internal memory
  (a masked line), and at every 61st (the host interrupt, which makes the firmware fail: identically). All ways out
  of the loop are then taken: after one, two and three instructions, at an interrupt in a stretch (519 095 times),
  at the loop's last instruction (1 755 572) and at its last pass (120 048).

### 13. The processor state inside the device (kept on top of 12: -2.0 % instructions, -1.6 to -2.0 % cycles)

Every handler starts by loading the pointer to the DSP's state (`m_core`, a heap object) from the device, then
works through that pointer and through the device at once.

Hypothesis: with the state inside the device there is no pointer to load: one instruction less per DSP instruction,
1.5 % of all. A load like that is seldom on the critical path, so the cycles may not follow.

Change: the device holds the room for the state as its first member, the constructor makes the object there, and
`m_core->` is an accessor that gives that address (the struct itself stays where it is defined, after the class).
The 2496 bytes move from the heap into the device (3072 reserved, checked when compiling); one allocation less.

Alone, against experiment 11 (two runs of 8 rounds): instructions 81 228 -> 80 029 (-1.5 %); cycles +0.4 % and
-0.1 % by the lowest values, -0.7 % and -0.2 % by round. Inside the noise: on its own it would have gone.

On top of experiment 12 it frees the register that the dispatch loop was short of (the device and its state were
two): the loop no longer spills.

Against experiment 12 (the same two runs as there):

| preset | instructions/frame | cycles/frame, two runs |
|---|---|---|
| p06 | 59 141 -> 58 161 (-1.7 %) | -0.8 %, -1.2 % |
| p00 | 73 585 -> 72 039 (-2.1 %) | -1.7 %, -1.9 % |
| p17 | 80 958 -> 79 252 (-2.1 %) | -2.2 %, -2.2 % |
| p43 | 84 543 -> 82 777 (-2.1 %) | -1.9 %, -2.1 % |
| p05 | 99 394 -> 97 320 (-2.1 %) | -1.8 %, -2.0 % |
| switch | 84 391 -> 82 608 (-2.1 %) | -2.0 %, -1.7 % |
| **all** | **79 524 -> 77 910 (-2.0 %)** | **-1.6 %** (19 601 -> 19 280), **-2.0 %** (19 643 -> 19 259) |

By round: cheaper in 15 of 16, by 1.7 % on average.

Experiments 12 and 13 together, against experiment 11: instructions -4.1 %, cycles -3.5 % and -3.8 % (cheaper in
all 16 rounds), the dearest 64 frames -2.1 % to -4.4 %.

Oracle: quick and full identical. The checks of experiment 12 were run on this build.

Learned: an instruction taken out of every handler is not a cycle taken out. What decided here was the register it
freed in the one loop that had none to spare.

### 14. The speaker filters' loops in one piece (kept: -6.1 % instructions, -5.4 % cycles)

Profile after experiment 13 (preset 5, preset 0 in brackets): `run_simple` 25.5 % (22.8 %) of the cycles, the leaf
handlers together 44.7 % (45.7 %), the 8051 7.5 % (10.4 %). One handler leads the rest by far: `lop_dm_pm<FMUL_FADD>`
with 8.7 % (12.5 %), 10 650 host instructions a frame. In the DSP's histogram it is two counter loops, the speaker
filters at 0x87EC and 0x8811: two instructions each, both the same (`F8 = F0 * F4, F12 = F8 + F12, R4 = DM(I3, M1),
R0 = PM(I8, M8)`), 27 and 17 passes a frame. That is 88 of the 1138 DSP instructions (7.7 %) in presets 0, 5, 17 and
43, none in 6. Each costs 107 host instructions in its handler and 20 around it (the loop end 17 and 6 to 10 to close
the pass, the one at the top 9): 11.5 % of the frame's host instructions.

First hypothesis: the passes of such a loop from one function that has the handler's body inside, without the
dispatch. Expected: 20 instructions less per DSP instruction, 1 % of all (the handler's body is no cheaper inlined
than called: 107 against 106).

- One loop over the instructions, with a check for the loop's last in it: -0.25 % instructions on preset 5, +0.4 %
  on preset 6. Discarded.
- Pass by pass, the history in a ring of four: 97 320 -> 96 301 (-1.05 %) on preset 5, 72 039 -> 70 965 (-1.49 %) on
  preset 0; cycles -1.6 % to -2.4 % in five runs of 8 to 10 rounds, cheaper in 40 of 42 rounds.
- The same for two-instruction loops only, both instructions in one loop body: the same instruction counts, but
  1.8 % more cycles than the form before (two runs, by round +1.8 % and +1.9 %), which left it cheaper than
  experiment 13 in 20 of 34 rounds only. Two causes, found in the machine code: the compiler passed a float through
  the stack inside the body, and the new way out in the caller (`at = top; continue`) made `run_simple` keep its
  address variable in memory, which cost preset 6 one percent although it never runs a filter loop. (The bench
  tool's own growth was ruled out: the same core with and without the new `diff` mode differs by 0.1 %.)

Second hypothesis, from reading that machine code: of the handler's 107 instructions most are what an interpreter
does for every instruction and a loop need do once. The registers come from the register file and go back (four
loads, four stores, each behind an operand number read from the notes), likewise the two index registers with their
buffers; both addresses are checked; the sum's operands are checked for being normal numbers, though the
instruction before has just produced them; and the running sum goes through memory from one instruction to the
next. With all of that in local variables an instruction is two loads, a multiplication, an addition, the two
results' checks, the flags and two index steps. Expected: 107 + 20 -> about 50 host instructions, 4 % of all on the
presets with a speaker filter.

Kept: `fir_passes`. It runs when the loop's two instructions are the same instruction with this shape (the product
goes where the sum takes it from, the sum is added up in place, the two values fetched are the next product's
operands), both index registers are inside circular buffers that lie in internal RAM and step by no more than the
buffer's length (then they stay inside: no address check), and the product and the sum are normal numbers or zeros
to begin with. Anything else is left to the handlers as before. It executes whole passes only: if an instruction of
a pass is not plain (a denormal, an infinity, a NaN), nothing of the pass is done and the handlers take over. The
state is written back when the run ends. In the firmware every one of these conditions holds on every call
(measured: none declined in 11.9 million).

Instructions per frame on the way (preset 5 / preset 0; experiment 13: 97 320 / 72 039):

| step | instructions/frame | cycles/frame against experiment 13 |
|---|---|---|
| the handler's body pass by pass (above) | 96 301 / 70 965 | -1.6 % to -2.4 % |
| registers in locals, addresses checked at every instruction | 92 584 / 67 284 | |
| product and sum carried as floats, not as bits | 92 240 / 66 941 | |
| index registers confined to their buffers | 91 451 / 66 151 | -3.6 %, -3.7 % (preset 6: +1.8 %, +1.3 %) |
| whole passes only, the caller without the extra way out | 91 255 / 65 952 | -4.8 % (preset 6: -0.3 %) |
| the buffer wrap marked as the rare case | 91 391 / 66 088 | -5.4 %, -5.1 %, -5.4 % |

The last step adds instructions and takes two taken jumps out of every index step: 1.4 % fewer cycles (7 of 8
rounds). The step before it is the fix for the dispatch loop: with it `run_simple`'s machine code is the same as in
experiment 13 outside the loop end.

Against experiment 13 (`bench_ab.py --rounds 8 --reps 3 --seconds 3`, the build that is committed):

| preset | instructions/frame | cycles/frame |
|---|---|---|
| p06 | 58 161 -> 58 195 (+0.06 %) | 14 527 -> 14 515 (-0.1 %) |
| p00 | 72 039 -> 66 091 (-8.3 %) | 17 401 -> 16 106 (-7.4 %) |
| p17 | 79 252 -> 73 309 (-7.5 %) | 19 397 -> 18 133 (-6.5 %) |
| p43 | 82 777 -> 76 813 (-7.2 %) | 20 736 -> 19 450 (-6.2 %) |
| p05 | 97 320 -> 91 389 (-6.1 %) | 24 058 -> 22 683 (-5.7 %) |
| switch | 82 608 -> 78 287 (-5.2 %) | 20 554 -> 19 684 (-4.2 %) |
| **all** | **77 910 -> 73 159 (-6.1 %)** | **19 234 -> 18 189 (-5.4 %)** |

By round: -5.9 -5.3 -4.6 -5.9 -5.5 -5.7 -4.8 -6.1 %, cheaper in 8 of 8. Two earlier runs of the same core: -5.4 %
and -5.1 % (8 of 8 each). Time per frame -5.6 %. Dearest 64 frames: -4.9 % to -6.8 % on the four presets with a
speaker filter, unchanged on preset 6 (+0.05 %) and on the program change (-0.6 %).

Profile after (preset 5, preset 0 in brackets): `fir_passes` 3.8 % (5.4 %) of the cycles, 4 380 host instructions a
frame for 84 DSP instructions, 52 each; `lop_dm_pm<FMUL_FADD>` 1.5 % (2.0 %) for each loop's last pass and its other
uses; `run_simple` 23.4 % (22.5 %), 19 680 host instructions for 21 350; the 8051 8.5 % (11.1 %).

Exactness (the firmware's own numbers are all normal, so its sessions never make the function stop early):
- oracle, quick and full: identical;
- a build that runs the function on the core and the handler, instruction by instruction, on a copy of the state,
  and compares the two after every call: no difference in 11.9 million calls (the quick oracle's four sessions),
  nor with the function made to stop after every 1st, 2nd, 3rd, 4th, 5th or 7th instruction (in the first or the
  second instruction of a pass), and the oracle identical in all seven builds;
- `diff` (the fast paths against the plain interpreter, now a mode of the bench tool): the same without and with an
  interrupt line changing at every 97th and 7th write (line 29) and every 61st (line 8), and in both float modes;
- `diff ... poison`, new for this: with denormals, infinities and NaNs in the filters' samples and coefficients the
  function is stopped by a value 102 061 times in the session (123 200 with flush-to-zero), 10 215 (30 680) of them
  after at least one pass; the comparing build finds no difference there either, and the session is the same as
  the interpreter's in both float modes and with the interrupt line changing.

Not verified: any compiler but GCC on x86-64. One thing to look at on ARM64: this is the only place where a product
is added to something inside one function. It must stay a multiplication and an addition, each rounded; a fused
multiply-add would round once. The product's bits are examined before the addition, which keeps GCC from fusing
(it only does when the addition is the product's sole use), and Clang fuses within one expression only.

Learned: the largest gain since the 8051 came from the shape of the DSP's program, not from the interpreter's
mechanics; it showed in the histogram by address, not in the profile by function. And twice here the same number
of instructions cost 1 to 2 % more cycles, once for a value that went through the stack and once because a rare
way out next to the dispatch loop changed that loop's register allocation: after a change next to `run_simple`,
compare its machine code with the last kept build.

### 15. The firmware's waits (kept: a save -57 % cycles, a program change -5 %; its dearest 512 frames -27 %)

The goal for the cost per frame is met after experiment 14 (-31.0 % cycles against the baseline, two runs), so the
next thing in the brief: the worst-case block. A preset's dearest 64 frames are 10 to 13 % above its mean (preset
5: 1.58 million cycles). A program change's cost 2.50 million and a save's 2.22 million: the peaks are where the unit
does something else as well. Measured over time, in windows of 16 frames (scratch modes of the bench tool, not
kept):

- a program change: 17 ms (670 frames) at 34 500 cycles a frame where the preset before it took 16 000, then the
  set-up of the new tone with peaks of 40 000 to 46 000 for 0.4 to 1.2 ms;
- a save (SAVE pressed twice): 5.7 s at 31 700 cycles a frame;
- the same again some seconds after any change to a parameter, when the firmware writes its edit buffer to the
  flash by itself.

In the DSP's histogram by address the long plateaus are three loops of three instructions:

| at | the loop | when |
|---|---|---|
| 0x95D3 | `R0 = DM(0x2, I0); F0 = F1 - F0; IF LT JUMP 0x95D3` | while the old tone fades out, before a program change |
| 0x896B | `R0 = DM(0x2, I0); F0 = F0 - F1; IF GT JUMP 0x896B` | likewise, in the tuner's and other switches |
| 0x9330 | `R0 = DM(0xC293); R0 = R0 OR R0; IF NE JUMP 0x9330` | while the flash is programmed, a word per timer interrupt |

A DSP that waits executes all 1536 cycles of its slice (playing, it executes 660 to 1140 instructions and idles),
at 62 host cycles a pass. Hypothesis: a wait that is recognised costs what the idle rest of a slice costs: nothing.
Expected: a save at the cost of the lightest preset (14 000 cycles a frame instead of 32 000), a program change's
first 17 ms likewise, which is 670 of the 9766 frames between two changes in the `switch` row: -6 %.

Exactness. The loop's instructions only compute and read internal RAM into data registers, so a pass changes
nothing but the processor's own state, and that state alone decides what the next pass does: nothing outside the
DSP changes during `run()`, and an interrupt that was not taken in one pass is not taken in the next. So when a pass
ends in exactly the state the pass before it ended in (the whole state structure compared, the cycle count aside),
every further pass of the slice does too, and the whole passes left in the slice are taken off the count; a rest of
a pass runs as ever. Nothing is assumed about what the loop waits for. Not when a trace hook is set, so `diff`
compares the skip with the plain interpreter. (The baseline already did this for a jump to itself, the kernel's
wait for the host.)

Three forms:

- The check in the dispatch loop's generic step, next to the baseline's check for a jump to itself (`pc - target
  <= 3` instead of `target == pc`): the gains below, but 105 to 120 host instructions a frame more on every preset
  (+0.13 to +0.19 %), as the check grew from two to five instructions in three inlined copies. Discarded.
- The jump's own handler, chosen when the instruction is decoded (a direct jump to one of the three instructions
  before it): the generic step is the baseline's again; 18 to 34 instructions a frame more (+0.02 to +0.06 %), all
  from the main loop's `JUMP 0x826F`, which is such a jump and is declined once a frame.
- Only jumps on a condition: 4 instructions a frame more (+0.01 %). Kept.

Steady state. The second form read 1 % dearer in cycles on the presets, with 30 instructions a frame more: by round
+0.97 %, +1.16 % and +0.31 % (means of three runs of 8 rounds; lower in 2 of 8 each time). Two builds to tell code
from data: experiment 14's code with the new members in the device +0.29 % (median -0.02 %), the new code with its
data outside the device +1.28 % (median). So it is the code, of which next to nothing executes: a matter of where
the functions lie. Checked by moving them: the same two sources built with functions aligned to 16 (the default),
32 and 64 bytes, six builds in one run of 8 rounds:

| functions aligned to | `all`, kept form against experiment 14 (by round: mean, median; by lowest values) |
|---|---|
| 16 | +1.04 %, +0.94 %; +0.98 % |
| 32 | -0.26 %, -0.59 %; -0.49 % |
| 64 | +0.30 %, -0.10 %; -0.13 % |

No cost that belongs to the change: the default layout of this one build is 1 % unlucky. (That functions aligned
to 64 are cheaper for both sources is experiment 16.)

Against experiment 14, default alignment and aligned to 64 (`bench_ab.py --rounds 8 --reps 3 --seconds 3`, lowest
values; instructions are the same in both):

| row | instructions/frame | cycles/frame, 16 | cycles/frame, 64 |
|---|---|---|---|
| p06 | 58 195 -> 58 198 (+0.01 %) | 14 479 -> 14 551 (+0.5 %) | 14 191 -> 14 162 (-0.2 %) |
| p00 | 66 091 -> 66 095 (+0.01 %) | 16 042 -> 16 194 (+0.9 %) | 15 865 -> 15 868 (+0.0 %) |
| p17 | 73 309 -> 73 313 (+0.01 %) | 17 987 -> 18 192 (+1.1 %) | 17 825 -> 17 835 (+0.1 %) |
| p43 | 76 813 -> 76 816 (+0.00 %) | 19 207 -> 19 431 (+1.2 %) | 19 086 -> 18 993 (-0.5 %) |
| p05 | 91 389 -> 91 393 (+0.00 %) | 22 493 -> 22 743 (+1.1 %) | 22 319 -> 22 386 (+0.3 %) |
| all | 73 159 -> 73 163 (+0.01 %) | 18 063 -> 18 241 (+1.0 %) | 17 883 -> 17 860 (-0.1 %) |
| **switch** | 78 287 -> 73 411 (-6.2 %) | **19 556 -> 18 597 (-4.9 %)** | **19 248 -> 18 179 (-5.6 %)** |
| **save** | 146 776 -> 57 917 (-60.5 %) | **32 341 -> 13 969 (-56.8 %)** | **31 898 -> 13 580 (-57.4 %)** |

Worst case, cycles (default alignment; aligned to 64 in brackets):

| row | dearest 64 frames | dearest 512 frames |
|---|---|---|
| switch | 2 500 965 -> 2 266 358, -9.4 % (-10.5 %) | 17 591 153 -> 12 826 595, -27.1 % (-28.1 %) |
| save | 2 221 016 -> 1 020 068, -54.1 % (-54.3 %) | 17 238 715 -> 7 587 335, -56.0 % (-56.6 %) |

The second form measured the same in three earlier runs (save -56.5 %, -56.8 % and -56.6 %, switch -4.3 %, -4.4 %
and -4.4 %, dearest 512 frames of a program change -26.9 %). What is left in a program change's dearest 64 frames is
the set-up of the new tone: code spread over 1100 to 1800 addresses that runs once, with no loop to take out.

Exactness:
- oracle, quick and full: identical;
- a build that does not skip but notes what the skip claims and compares: in the quick oracle's four sessions
  269 394 slices with a skip (366 million DSP instructions), all 122 million passes after the decision found in
  the same state as the pass before, every slice with the claimed number of passes and the claimed end; the oracle
  identical in that build too;
- `diff` against the plain interpreter, ten runs: the three presets and the panel session (`diff panel`: knobs,
  models, tuner and a save, new for this), in both float modes, with an interrupt line changing at every 97th and
  7th write (line 29) and every 61st (line 8), and with `poison`: all the same.

Memory: 3 KB more in every instance (a copy of the processor state: `sizeof(PodMachine)` 378 976 -> 382 064).

Learned: the worst case was not in the interpreter at all but in what the emulated program does when it has
nothing to do, and it took a measurement over time to see it: neither the profile by function nor the mean per
frame shows a plateau. And a second time (after 14) a cost of 1 % turned out to be the layout of one build: before
believing a difference of that size between two sources, build both a second way.

### 16. Build flags again: the emulator's functions on cache lines (kept: -2.0 % cycles)

Not predicted: found in experiment 15's layout check, where both sources were cheaper built with
`-falign-functions=64` than with the default of 16. A guess at why, after the fact: most of the emulator's
functions are instruction handlers reached through a pointer, a few hundred bytes long; one that starts on a cache
line has its entry in one line, and where a function lies no longer depends on the sizes of those before it. What
counts is the measurement, on four sources (`all` cycles per frame, 64 against 16; each cell one run of 8 rounds):

| source | by round (mean; lower in) | by lowest values |
|---|---|---|
| baseline | -0.58 % (8 of 8) | -0.49 % |
| experiment 14 | -1.88 % (8 of 8), -1.16 % (8 of 8) | -1.11 %, -1.00 % |
| experiment 15, second form | -1.50 % (7 of 8) | -1.81 % |
| experiment 15 as committed | -1.88 % (7 of 8), -1.98 % (8 of 8) | -2.09 %, -2.00 % |

Aligned to 32: +0.46 % on experiment 14's source (lower in 2 of 8), -0.83 % on experiment 15's (7 of 8): nothing
that holds. Not tried: more than 64, or aligning loops and jump targets, which puts padding where it executes.

The instruction counts are the same to the digit (the padding lies between functions). The bench binary grows by
16 KB (847 296 -> 863 680 bytes).

Kept: `-falign-functions=64` in the options of the emulator's six sources in `plugin/CMakeLists.txt`, for every
compiler but MSVC, which has no such option (there the functions stay where the linker puts them). Checked in the
plugin's standalone target as linked with LTO by GCC 15.2: 609 of the emulator's 617 functions start on a 64-byte
boundary, the hot ones all (the other eight: destructors, the disassembler, cold ones); JUCE's own functions are
left alone (a quarter of them on such a boundary, as by chance). GCC 11.3 and Clang 16 for x86-64 and GCC 12.2 and
Clang 16 for ARM64 honour the flag too (619 of 621, 729 of 729, 619 of 620, 730 of 730 functions), with the oracle
unchanged.

Not measured: what it does on ARM64, or on another x86-64 processor than this Zen 4. It cannot add instructions.

## Result (GCC 15.2, x86-64, Ryzen 7 7700X)

Baseline against the final build, both with the current bench tool, interleaved (`bench_ab.py --rounds 8 --reps 3
--seconds 3`, lowest values). The baseline is commit 7b898b3's `sim/` with the flags of its time, the final build
has the plugin's flags as they are now.

| row | instructions/frame | cycles/frame | ns/frame |
|---|---|---|---|
| p06 | 89 440 -> 58 198 (-34.9 %) | 20 028 -> 14 223 (-29.0 %) | 4 091 -> 2 918 (-28.7 %) |
| p00 | 109 434 -> 66 095 (-39.6 %) | 23 863 -> 15 867 (-33.5 %) | 4 888 -> 3 267 (-33.2 %) |
| p17 | 120 278 -> 73 313 (-39.0 %) | 26 403 -> 17 835 (-32.5 %) | 5 359 -> 3 639 (-32.1 %) |
| p43 | 126 626 -> 76 816 (-39.3 %) | 28 046 -> 19 139 (-31.8 %) | 5 720 -> 3 906 (-31.7 %) |
| p05 | 146 758 -> 91 393 (-37.7 %) | 32 178 -> 22 356 (-30.5 %) | 6 562 -> 4 582 (-30.2 %) |
| **all** | **118 507 -> 73 163 (-38.3 %)** | **26 139 -> 17 901 (-31.5 %)** | **5 340 -> 3 662 (-31.4 %)** |
| switch | 126 327 -> 73 411 (-41.9 %) | 27 885 -> 18 179 (-34.8 %) | 5 701 -> 3 739 (-34.4 %) |
| save | 194 259 -> 57 917 (-70.2 %) | 40 221 -> 13 629 (-66.1 %) | 8 285 -> 2 810 (-66.1 %) |

`all` by round: -31.4 -30.9 -32.3 -31.3 -30.8 -31.5 -31.7 -31.6 %, mean -31.4 %, cheaper in 8 of 8. The lightest
preset stays below the goal (-29.0 %): it has no speaker filter, so experiment 14 gave it nothing. Without the
alignment flag the same source is at -30.1 % (by round -29.4 to -30.5 %, mean -30.0 %): its default layout is the
unlucky one of experiment 15. Before that experiment, two runs with the tool of the time: -31.0 % and -31.0 %.

Worst-case block, cycles:

| row | dearest 64 frames | dearest 512 frames |
|---|---|---|
| p06 | 1 353 825 -> 1 029 458 (-24.0 %) | 10 436 205 -> 7 533 174 (-27.8 %) |
| p00 | 1 595 277 -> 1 143 693 (-28.3 %) | 12 377 048 -> 8 413 931 (-32.0 %) |
| p17 | 1 757 855 -> 1 268 343 (-27.8 %) | 13 693 137 -> 9 413 384 (-31.3 %) |
| p43 | 1 865 763 -> 1 349 099 (-27.7 %) | 14 616 982 -> 10 148 947 (-30.6 %) |
| p05 | 2 145 868 -> 1 556 868 (-27.4 %) | 16 723 866 -> 11 745 750 (-29.8 %) |
| switch | 3 168 805 -> 2 128 283 (-32.8 %) | 22 665 575 -> 12 530 081 (-44.7 %) |
| save | 2 738 039 -> 986 966 (-64.0 %) | 21 703 584 -> 7 358 570 (-66.1 %) |

In time: the dearest 64 frames (1638 µs of audio) of any row took 649 µs, a program change's; now 443 µs, still a
program change's (-31.7 %). A save's went from 565 µs to 203 µs.

Boot (`boot 7`, three runs each, in turn): the 3.2 s of frames the plugin runs before audio take 407 ms, lowest,
where the baseline took 627 ms (-35 %); medians of the quietest run 413 ms against 641 ms. Loading: 0.25 ms as
before.

Memory: it grew. `sizeof(PodMachine)` 244 800 -> 382 064 bytes, 137 KB more in every instance: 16 bytes of operand
notes beside each of the 8192 program words (experiment 3: 131 KB), the processor state, which was an allocation
of its own before (13: 3 KB, not new memory), and a copy of it for experiment 15 (3 KB). The process's peak resident
memory 11.3 -> 11.6 MB. Nothing is allocated, locked or written per frame: all of it lies inside the machine object.

Profile of the final build (preset 5; preset 0 in brackets): `run_simple` 23.8 % (22.8 %) of the cycles, the leaf
handlers together 41.9 % (38.2 %) with the largest at 5.6 %, the 8051 7.9 % (11.2 %), `fir_passes` 3.8 % (5.4 %),
`PodDsp::frame` 4.0 % (3.8 %). Nothing stands out any more.

Exactness of the final build: oracle quick and full identical to the baseline's; `diff`, `diff panel ftz` and
`diff 97 29 1 poison` the same; `sim/podxt_wav.cpp` renders the same file as the baseline's build of it, byte for
byte, and `sim/dsp_run.cpp` prints the same histogram.

Other compilers (in a Debian 12 container; ARM64 built by cross compilers and run under `qemu-user`):

| build | result |
|---|---|
| GCC 11.3, GCC 12.2, Clang 16, x86-64 | build; oracle (quick) identical to the reference |
| GCC 12.2 and Clang 16 for ARM64 | build; baseline, experiment 14 and final give the same hashes as each other (two of the four sessions run: `tour default`, `panel ftz`) |
| every source in `sim/` with Clang 16 (both targets) and GCC 11 | compiles |
| the plugin's standalone target, GCC 15.2 with LTO | builds and links (not run) |
| the plugin in the repository's CI: Visual Studio 2022; Apple's Clang, one binary for arm64 and x86_64; GCC 11 | builds (not run). MSVC needed one fix: it does not look a nested type up in its class in the name of a conversion function defined outside the class |

No fused multiply-add in any of the DSP's functions on ARM64, with either compiler (the one such instruction in
the emulator is in `PodMachine::frame`, the tap light's average, in the baseline too).

Found on the way, there before this work and left alone: on ARM64 the oracle's audio differs from x86-64's
(`tour default`: audio `1772a096bc0e8e78`, events and state as on x86-64; `panel ftz`: all three differ), the same
for the baseline and the final build and for both compilers. The cause is MAME's `FIX` (float to integer,
`sim/sharc/compute.hxx`): for a value out of the integer's range the C++ conversion is undefined, x86-64 returns
0x80000000 and ARM64 saturates. Shown on x86-64: with a saturating conversion in those six places the build gives
ARM64's hashes exactly. So the firmware does convert values out of range in these sessions (probably where the
bench's full-scale plucks clip: not looked at), and the two platforms emulate that differently. Which is right is
in the ADSP-21065L manual, not looked up here; changing it changes the output, which this work must not do.

Not verified:
- MSVC and Apple's Clang beyond building: nothing was run on Windows or macOS, so no oracle and no timing there;
- ARM64 on real hardware: only the cross builds under emulation, and no timing at all on ARM64;
- the plugin in a host: its test host is not to be run; only the build of the standalone target was checked;
- the cost on other x86-64 processors.

Kept, in order (cycles per frame of `all` unless said; each against the build before it):

| | change | gain |
|---|---|---|
| 2 | the DSP's dispatch loop | -3.4 % |
| 3 | operands decoded once | -4.1 % |
| 4 | compute operations resolved at decode | -3.3 % |
| 5 | external RAM and 16-bit reads in the leaf handlers | -3.7 % |
| 7 | leaner leaf handlers | -2.4 to -3.0 % |
| 8 | the 8051's work around every instruction | -4.8 to -5.4 % |
| 9 | the dispatch loop's bookkeeping | -0.7 to -1.3 % |
| 10 | index register writes | -1.9 to -2.8 % |
| 11 | the other compute operations with a memory access | -2.0 % |
| 12 | the flag history without stores | -1.9 % |
| 13 | the processor state inside the device | -1.6 to -2.0 % |
| 14 | the speaker filters' loops in one piece | -5.4 % |
| 15 | the firmware's waits | a save -57 %, a program change -5 %; nothing on a preset |
| 16 | functions on cache lines | -2.0 % |

Not kept: PGO (-2.1 %, cannot be trained where the releases are built), `-O2` (-1.7 %, as likely layout), and the
distribution's hardening turned off (-2.8 %: a decision about the build's security, the user's to take), all in 1;
calls, returns and loop starts inside the runs (6: -2.1 % instructions, cycles unchanged); and the forms discarded
inside 8, 11, 12, 14 and 15, each with its numbers there.

Open, should more be wanted: the hardening (above); the 8051's run loop inside one call (estimated 0.3 to 0.6 %,
not built); leaner handlers for three move forms (0.8 % at most, not built); the memory, if it matters (the operand
notes are 131 of the 137 KB; what smaller notes would cost per frame is not measured).
