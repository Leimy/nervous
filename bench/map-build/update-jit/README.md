# Allocating hashmap updates in the loop JIT

A warm 4,096-entry spread-key build took **456.5 µs on native macOS**
and **792.4 µs on limb**. Native Erlang/OTP 29 on the same Mac took
**510.0 µs**. The native Mac build used 10.5% less time than OTP by
the medians and won all 18 rounds. The guest took 1.55 times OTP's
time, down from 2.10 times. This comparison includes 9vz, OS, timer
and C compiler differences. It describes one workload.

| Platform and case | Previous JIT (µs) | Update JIT (µs) | Median paired saving | Faster rounds |
|---|---:|---:|---:|---:|
| limb ARM64, spread | 1,072.92 | 792.42 | 26.29% | 18/18 |
| macOS ARM64, spread | 626.75 | 456.50 | 28.02% | 18/18 |
| limb ARM64, narrow control | 1,081.34 | 797.66 | 26.30% | 18/18 |
| macOS ARM64, narrow control | 633.50 | 457.75 | 27.75% | 18/18 |

## Zombie on 9front/amd64

On zombie the allocating JIT reduced spread-key build time by **34.92%**
across [18 matched rounds](amd64.tsv). It won every round on both
images. Each row below shows warm medians from the same 6c build setup.

| Case | Previous JIT (µs) | New JIT, callbacks off (µs) | New JIT (µs) | Median paired saving vs previous |
|---|---:|---:|---:|---:|
| Spread | 2,495.42 | 2,495.36 | 1,622.19 | 34.92% |
| Narrow control | 2,520.03 | 2,519.98 | 1,636.67 | 35.09% |

The baseline includes checked multiplication. Turning off callback
inlining in the new binary with `nervous_callbackjit=0` kept the
list-building loop native and reproduced the previous timings.
Enabling callbacks saved 34.94% on spread in that same executable.
The interquartile range of paired savings against the previous build
was 34.68% to 35.15%.

Both saved images matched the ARM64 runs byte for byte. Rotate all six
orders of the three configurations three times, using one scheduler,
the same 1,000-reduction quantum and the warmup described below. Each
configuration had 936 warm builds per case. All 8,640 builds, including
warmup, returned 4,096. The per-task counters and native update counts
matched ARM64. No Erlang run was made on zombie.

A clean build passed 598 regular checks and 208 AMD64 JIT checks.
The update probes matched the interpreter across 116,903 grant
boundaries and 576 forced collections, including direct insertion
and callbacks for both insertion and deletion. They also checked
peer progress, overflow and fallback under explicit limits.

## What ran

Both builds include the [checked fast multiply](../wide-mul/README.md).
The new loop JIT accepts a terminal `hput` or `hremove` in the loop
or at the end of a guarded callback. The caller may move values into
the next iteration's registers and must then recur. Callback arithmetic
also handles a positive wide constant multiplier with a checked
nonnegative product and a nonnegative remainder by a fixed power of two.

The generated leaf stages the arguments and next registers. The C
runtime reuses the interpreter's persistent trie traversal and copying
code. It checks the exact variable work and space before allocating,
then publishes the new header. A short grant, full heap, boxed key,
collision tree or failed guard leaves the last complete iteration in
place. Bytecode handles collection, retry and faults with live roots.
No collector runs with private native scratch as the only root.
Explicit limits, tracing, stress GC and multiple schedulers bypass the path.

In each 80-task spread group the JIT committed 316,579 of 327,680
updates. Loop accounting rose from 2,657,976 to 13,105,543 reductions
(19.7% to 97.2% of total work). This includes work charged to the C
primitive. CPU time in generated instructions was not measured separately.
Every task returned 4,096 with 168,508 reductions, 175 dispatches,
zero sends and 11 collections on all three platforms. The narrow control
matched at 176,700 reductions, 183 dispatches, zero sends and 11 collections.

## Reproduce

Use the [HAMT harness](../hamt/setup.rc) with the integrated
`lib/hashmap.nv` as `hamt.nv`. Compile the same [spread case](../hamt/spread.nv)
with `maps` replaced by `hamt` once on limb. Run `spread 4096` on the
same saved image in both builds. The multiplier is 2,654,435,761 and
the modulus is 4,294,967,296. For the control substitute
`4294967296 - ((x * 1640531535) % 4294967296)` for the key.
It generates the same keys for these inputs.

Use 7c on limb and Apple Clang 21 at -O2 with the hosted port patches
01–03 and Plan9port on macOS. Run the JIT executable on one scheduler
with loop, callback, AVL and direct calls enabled, child resumption and
GC offload disabled. Keep the default 1,000-reduction quantum.
Nervous times root spawn through completion, including the list and
map build. The [OTP reference](../hamt/map_ref.erl) times the same
spread calculation inside a fresh worker with `+S 1:1`. Both exclude
startup and loading.

Rotate the six platform orders and alternate build order. Discard the
first 28 of 80 tasks per group, leaving 936 timed tasks per cell.
Report the median of the 18 [round medians](paired.tsv) and the
median within-round percentage saving. On limb, `mk tests` and
`rc tests/run.rc` passed 598 checks. `mk jit-check` passed 224,
including the [update regressions](../../../tests/jit/updates.rc)
with 116,903 grant boundaries and 576 forced collections.
