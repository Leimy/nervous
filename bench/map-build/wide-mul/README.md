# Checked multiplication in the fast interpreter

Building the same 4,096-entry persistent hashmap took 15.2% less time
on limb and 10.7% less time on native macOS. The checked executor won
all 18 paired rounds on each platform. The control already fit the
signed 32-bit operand check and showed little change.

| Platform | Case | Before (µs) | After (µs) | Median time saved per pair | Faster rounds |
|---|---|---:|---:|---:|---:|
| limb ARM64 | Spread | 1,273.1 | 1,081.3 | 15.2% | 18/18 |
| Native macOS ARM64 | Spread | 701.0 | 626.3 | 10.7% | 18/18 |
| limb ARM64 | Control | 1,093.6 | 1,090.7 | 0.5% | 10/18 |
| Native macOS ARM64 | Control | 639.3 | 633.8 | 0.7% | 13/18 |

Native Erlang on the same Mac took 503.2 µs for spread. The change
closed 38% of the native Mac gap and 25% of the limb gap by the
medians. The limb comparison includes 9vz, OS and compiler differences.

## Mechanism and checks

The original multiplier, 2,654,435,761, exceeds the positive signed
32-bit limit. Previously it stopped the fast interpreter, so the
remaining arithmetic and argument moves also went through general
dispatch. The new path uses the executor's checked signed multiply
for wider tagged operands. Products that need boxing or signal overflow
return to the original instruction before changing the destination or
charging a reduction. A separate temporary lets 7c keep the common
arithmetic result in a register.

Every spread trial returned 4,096 and used 168,508 reductions, 175
dispatches, zero sends and 11 collections. The control took 176,700
reductions, 183 dispatches, zero sends and 11 collections on both builds.
The loop JIT compiled one site, with zero compiled callbacks and
2,657,976 native reductions per 80 tasks in every Nervous group.

The [executor regression](../../../tests/process/exectest.c) covers 13
operand pairs at quanta 1–6 under GC stress, including an overlapping
destination, boxed inputs and outputs, the signed minimum and overflow
with a zero low half. On limb, `mk tests` followed by `rc tests/run.rc`
and `mk jit-check` passed. Clang's signed-overflow sanitizer also passed
1,060 products checked against arbitrary-precision arithmetic, including
310 expected overflow faults.

## Reproduction

Use the [HAMT harness](../hamt/README.md) and [spread source](../hamt/spread.nv).
Compare the parent version of [exec.c](../../../lib/exec.c) at
`2353482f215b65ee64c688adb0e81e913ec45d54` with the checked multiply
change. Keep the integrated `lib/hashmap.nv` under the harness name
`hamt`. Build the runner twice, changing only the executor. Use 7c on
limb and Clang -O2 on the same Apple Silicon Mac with the hosted port
patches 01–03 and Plan9port. Compile the images once on limb.

The main image calls `spread 4096` with the unmodified key expression
`(x * 2654435761) % 4294967296`. The control uses
`4294967296 - ((x * 1640531535) % 4294967296)`. The two factors sum to
2³² and neither product has a zero remainder for inputs 1 through
4,096. Both expressions produce identical keys in that range. Only
the second keeps both multiplication inputs within signed 32 bits.
A separate full-map comparison returned true on all four executors.

Run each binary on the same saved image with one scheduler, a quantum
of 1,000 reductions, loop and AVL JIT plus direct calls enabled, child
resumption and GC offload disabled. The timed region on both Nervous
platforms includes root spawn, list construction and incremental map
updates through root completion. The [Erlang reference](../hamt/map_ref.erl)
uses OTP 29 JIT with `+S 1:1` and measures the original spread case
inside a new worker. Image loading and executable startup are excluded.

Rotate through all six platform orders, alternating the two executors
within each pair. Run 80 builds per group, retaining trials 28–79 to
allow for warmup. [Block medians](paired.tsv) are in microseconds.
Use the median of block medians for latency and the median of each
round's percentage change for the paired saving.
