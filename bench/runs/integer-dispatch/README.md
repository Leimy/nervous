# Arithmetic dispatch on 9front/arm64

The stock 7c build on limb went from 67 to 12 ms for `bench/cpubound.nv main 1 700000`. Native Erlang on the same Mac took 1.561 ms. The ratio of medians fell from 42.9× to 7.7×. Each runtime spawned a worker, received its answer and returned 1,400,000. Startup and compilation were outside the timing window.

| Execution | Median ms | Nervous reductions |
|---|---:|---:|
| Original VM, original module | 67 | 7,700,103 |
| Backedge dispatch, original module | 13 | 7,700,103 |
| Backedge dispatch, recompiled module | 12 | 7,000,102 |
| Mac Erlang/OTP 29 JIT, one scheduler | 1.561 | — |

All three Nervous configurations collected zero times. Keeping the program counter local and executing consecutive nonallocating bytecodes in one frame accounts for the largest improvement. Recompilation removes one move per hot iteration by writing the final arithmetic argument directly to its destination when earlier arguments no longer need that register. This saved a further median 1 ms within pairs. A potential allocation, non-small operand, wide multiplication or error transfers control to the ordinary interpreter at the original instruction. Each completed instruction consumes one reduction, including jumps around the loop. Tracing uses the ordinary interpreter.

On amd64 zombie the stock 6c-built VM and recompiled module took 29.5 ms, down from 144.5 ms across 12 alternating pairs after warm-up. All runs returned 1,400,000. Both machines ran the same saved modules built on limb. The faster loop is part of the standard 9front C build on both architectures.

## Independent loop controls

A second fixture adds a step to an accumulator 700,000 times. Both compilers emitted identical bytecode. One warm-up and twelve alternating pairs on limb gave these median wall times. Every result was checked. [Source](sums.nv) · [Raw trials](trials.tsv)

| Accumulator | Before | After |
|---|---:|---:|
| Small integer, step 3 | 47 ms | 9 ms |
| Boxed integer starting at 2^61, step 3 | 55 ms | 33 ms |
| Binary64 starting at 0.0, step 0.25 | 61 ms | 39 ms |

The boxed and float additions go through the ordinary arithmetic and allocation paths. The integer loop counter and its control flow can still use the cheaper dispatch path.

## Does the C compiler matter?

| Same source and same limb guest | 7c | GCC 16.1.0, -O2 |
|---|---:|---:|
| Isolated VM instruction loop, same recompiled module | 12 ms | 9 ms |
| Native C kernel, same 7c timer harness | 0.332 ms | 0.283 ms |

The isolated VM comparison replaced just one object. The scheduler, rest of the interpreter, bytecode, guest OS and guest CPU were identical. GCC saved a median 3 ms and won 23 of 24 pairs. The project build continues to use 7c. The experimental GCC port failed internally when compiling the entire interpreter translation unit, so these measurements support a claim about the isolated hot path only.

The 7c listing of the VM loop spills its completed-instruction count to the stack and loads the budget for its loop test. The GCC listing keeps both in registers. This difference occurs once per bytecode handled on that path. The timing compares the complete generated functions. As a separate control, changing the 7c loop to count its budget down still produced a stack spill and tied the original at a median 12 ms in 24 paired runs.

The native C kernel measures a different boundary. It performs signed 64-bit arithmetic on a bounded input with no term tags, heap, dispatch, actor or reduction budget. Both compilers ran it in well under a millisecond. The 7c assembly for the kernel uses a remainder by a register loaded with 7. GCC uses a high multiply by a constant and shifts. The Erlang JIT emits native instructions for this loop while retaining tagged-value and overflow checks. Its saved listing shows the loop state in CPU registers and signed division plus multiply-subtract for remainder. These observations identify concrete code-generation differences. They do not apportion the cross-OS Erlang gap between virtualization and the runtimes. [Equivalent Erlang ARM64 listing](../independent-rings/work-arm64.asm)

## Measurement

On limb, one warm-up block preceded 24 measured blocks. Each contained all nine guest variants, reversing order on every even measured block. Each VM invocation ran one scheduler, used the same entry arguments and checked its answer. VM wall times from `-s` have millisecond resolution. Native C durations from `nsec()` are recorded with nanosecond resolution. The ring control used the same ten actors and 20,000 laps with both VMs. Its bytecode was identical. It took 80.5 ms before and 81.5 ms after, with 4,240,290 reductions and 24,442 collections in both. Erlang ran separately on the Mac with one online scheduler, using one warm-up and 24 timed calls in one VM. The data file includes warm-ups as block zero. [Raw trials](trials.tsv)

## Repeating the comparisons

From the guest project root, compile `bench/cpubound.nv` once with each compiler and save the output of `-c`. Use `-s -p 1 -X module main 1 700000` with the old and new VM on the original module, then with the new VM on the new module. Archive both pre-change artifacts before updating the checkout. For native Erlang, compile [arithmetic.erl](arithmetic.erl) with `erlc`. From the directory with the resulting beam file, run:

```sh
erl +S 1:1 -noshell -eval '{module,arithmetic}=code:ensure_loaded(arithmetic), [begin {T,1400000}=timer:tc(arithmetic,run,[700000]), io:format("~p ~p~n",[I,T]) end || I <- lists:seq(0,24)], halt().'
```

Build [native.c](native.c) and [kernel.c](kernel.c) as separate 7c objects and link with 7l. For the GCC variant, compile the identical kernel with the aarch64-plan9 cross-compiler using `-O2 -S`, assemble with 7a, and link to the same native.7. Invoke each binary with 700000. Each prints the checked answer and elapsed nanoseconds.

The host helper [prepare-split.py](prepare-split.py) accepts a copy of the source root and a new scratch directory. It extracts the measured VM loop and its PC accessors, then emits a companion interpreter that calls this external function. Build the companion with 7c. Build the loop once with 7c and once with the GCC cross-compiler using `-O2 -fplan9-extensions -fno-strict-aliasing -fno-builtin -S` and the arm64 and common Plan 9 include directories. Assemble the GCC output with 7a. Link each loop object to the same companion and normal Nervous object set, substituting the companion for lib/exec.7. Run both with the same recompiled arithmetic module.

## Regression results

The full suite passed in normal, inline-GC stress and off-process GC stress modes on arm64 limb and in normal mode on amd64 zombie. The frontend regression runs both source and saved bytecode, checks that a peer runs during an integer loop, crosses small/boxed boundaries and exercises mixed arithmetic, arithmetic faults and a tail-argument alias. [Regression fixture](../../../tests/frontend/arithmetic-loop.nv)
