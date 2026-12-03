# ARM64 dispatch layout and active-frame access on limb

On the original 256 × 256 AVL Hill Climbing bytecode, code placement can move elapsed time by the entire size of the previously observed 1.74% penalty. A portable change to the dispatch loop recovered substantially more. It reads the function, register base and program counter from one freshly computed frame pointer each iteration. The loop still reacquires the frame after calls, returns, stack growth and scheduler re-entry. The bytecode, bounds checks, and skip handler are unchanged. [C change](frame.patch)

## Measurements

All comparisons below use the median of **within-block** differences or percentages. When combining register placements, first average times for the specified arms within each block. The individual arm times are medians, so subtracting the table entries need not give the paired difference. [Raw measurements and arithmetic](analysis.txt)

| Stock-linked executor on fixed AVL bytecode | Median elapsed |
|---|---:|
| Old executor object, before prefix skipping | 2,558.45 ms |
| Current executor object with `binskip` | 2,567.08 ms |
| Current executor with one frame lookup | 2,228.11 ms |

The frame change saved 339.50 ms (13.21%) against current and 337.50 ms (13.11%) against old, winning all ten blocks against each. The 7c listing shows three fewer calls on entry to the general dispatch iteration. This comparison measures the complete compiled C change, including any layout effects. A different saved module that actually uses `binskip`, the 256 × 256 packed-bitset traversal, improved from 1,310.33 to 1,136.82 ms, a paired 170.89 ms (13.04%) in six of six blocks. [AVL trials](recovery.trials) · [Packed trials](packed.trials) · [Compiler output](loop-calls.txt)

The old/current difference itself varied. A four-block screen measured current 2.01% slower. In the ten-block recovery series the paired median had current 0.37% faster, winning six blocks, despite its slightly higher standalone median. The earlier eight-block executor-only test measured 1.74% slower. These are fresh native links of the identified sources. The complete executable hashes differ from the earlier run. Treat 1.74% as an observation from that run. [Screen](screen.trials) · [Previous experiment](../README.md) · [Sources](sources.sha1) · [This run's images](executables.sha1)

## Register allocation and placement

A private copy of the native linker varied the already-compiled ARM64 instructions. With its controls off it reproduced the stock-linked image byte for byte. All production builds use the ordinary tools.

* **Register names.** Across four placements we permuted R18, R19 and R20 in the dispatcher to restore the old register numbers for the executor pointer and current instruction. At a given placement, the complete file differed only in register fields in 664 instructions. The combined paired change was +0.03%, faster in four of eight blocks.
* **Register residency.** Another control replaced exactly three loads of the executor pointer from the stack after leaf calls with moves from its still-live register. The linker checked each callee and preserved every instruction address. This saved 0.22% on current and 0.33% on old. These controls test specific allocator decisions. Other live ranges and spills can still contribute.
* **Code placement.** We distributed 128 bytes of unreachable padding across the beginning, interior or end of the dispatcher. Moving 32 or 96 bytes from the end to the beginning, at fixed allocation, saved 2.06% and 2.18% respectively after averaging the two register assignments. Moving 64 bytes to the interior before the tuple handler changed the median by +0.11%. The next function stayed at the same address.
* **Four-byte alignment.** From the new dispatch entry at 0x17344, a four-byte shift to the old address saved 48.12 ms (1.86%), in all six blocks. Applying the same shift from 0x173a4 cost 17.48 ms (0.69%), in all six. With old and new dispatchers placed at identical start addresses and the following function held fixed, new was 1.26% and 0.87% faster at the two starts. Internal handler locations and some farther-away code still differ between old and new.

The experiments directly establish layout sensitivity at this scale. They cannot distinguish instruction fetch, branch prediction or cache effects or allocate an exact fraction of the historical slowdown. The production change needs no preferred address. [Crossed trials](crossed.trials) · [Matched-address trials](aligned.trials) · [Address map](symbols.txt) · [Linked-word verification](word-check.txt)

## Reproduction and checks

Use the old revision and pre-frame prefix-skip tree from the [parent study](../README.md). For a scratch checkout containing the frame change, reverse [frame.patch](frame.patch) on a copy of `lib/exec.c` to reconstruct the prefix-skip control. Check source hashes first. Use the parent recipe through its `avl.nvb` and `grid.in` hash check, then, from that same fresh scratch directory, run:

```rc
rc $study/controls.rc $old $new $study || exit experiments
```

Here `study` is this directory and `old` and `new` are absolute source directories. The private linker build uses the ARM64 7l build objects in /sys/src/cmd/7l on limb. No linker changes or flags are needed to build Nervous. `python3 audit.py` alongside the trial files reproduces the summary. For linked-word verification, run `python3 checkwords.py /path/to/experiment/images` beside the matching symbols.txt. [Linker controls](layout.inc) · [Timing harness](timing.rc)

Each series warmed each arm, rotated positions and used one scheduler with inline GC. Every recorded AVL run used the same serialized program and input, returned `${510, 255}`, and performed 326,801,988 reductions. In the complete crossed, recovery and address-matched series, each recorded trial also had 331,849 dispatches, 6,618 collections and zero GC failures. An exploratory crossed series stopped on a one-collection variation with the right answer and reduction count. The final harness records dispatch and collection counts, checks for GC failures, and requires the exact answer and reductions. For the packed check the corresponding reduction count was 136,092,707. [Inputs](inputs.sha1) · [Validation](validation.txt)

On [amd64 zombie](zombie/README.md), the same frame change saved 8.05% on AVL and 8.84% on the packed bitset, winning every matched pair after the full suite passed.
