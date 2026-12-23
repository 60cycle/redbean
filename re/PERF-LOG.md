# Performance log of the emulator in `sim/`

Goal: **30 % less CPU per frame** with bit-identical output; after that the worst-case block time, the boot time and
the memory. Every number here was measured; an idea without a number is a hypothesis. Read this first when resuming.

Rules: exact emulation, no approximations; no allocation, locks or I/O per frame; GCC, Clang and MSVC, x86-64 and
ARM64; the MAME notices in `sim/sharc/` stay; the plugin test host is not run (it rewrites the real `flash.bin`).

## How to measure

Tool: `sim/podxt_bench.cpp` (the oracle, the benchmark, the DSP histogram) and `tools/bench_ab.py` (two builds
compared, interleaved). Build with the plugin's Release flags (`plugin/build/CMakeFiles/Redbean.dir/flags.make`:
`-O3 -DNDEBUG -fPIC -fvisibility=hidden -fvisibility-inlines-hidden -flto`, sim files with `-O3 -w`), from `sim/`:

    g++ -O3 -DNDEBUG -std=gnu++20 -fPIC -fvisibility=hidden -fvisibility-inlines-hidden -pthread -flto=auto -w \
      -I. -Isharc podxt_bench.cpp podmachine.cpp poddsp.cpp mcs51.cpp \
      sharc/sharc_core.cpp sharc/sharcops_table.cpp sharc/sharc_dasm.cpp -o /tmp/bench_new

    /tmp/bench_new oracle quick          # 4 lines of hashes, 20 s; "full" = all 128 presets, 45 s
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

**Benchmark.** Five presets from light to heavy (6, 0, 17, 43, 5: picked from a survey of all 128) and `switch` (a
program change every 0.25 s), plucked notes as input, 4 s each after 1.5 s to settle, flush-to-zero on as in the
plugin. Per 16-frame chunk the user-mode cycles and instructions are read from the CPU's counters; the chunk's lowest
count over 5 repetitions is taken as its undisturbed cost and the chunks are summed. `all` is the mean of the five
presets. The dearest 64 consecutive frames are reported as the worst-case block (64 frames are 1638 µs of audio).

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

