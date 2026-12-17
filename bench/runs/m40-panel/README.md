# Five reports on limb, M40

The [M39 panel](../m39-integrated/panel.nv) took 146.41 us on limb
and 46.34 us in native Mac OTP 29, a 3.16x ratio and a 100.07 us gap.
The previous 141.82 and 43.63 us gave 3.25x. This compares warm workers
on different systems, including Apple Virtualization and 9front on
the Nervous side. It cannot assign the difference to either OS or
give BEAM's cost per component.

Both compute five four-channel reports from twelve readings 72 times.
The answer is 5654160. One scheduler, 1000 reductions per Nervous turn,
inline GC, both JITs enabled and child saving off. M39 revision
8450f9cb supplied the compiler, executor and bytecode. All Nervous
variants check 262785 reductions. The timer spans the first root
dispatch to its completion, including any intervening work. Erlang
times the same computations inside a fresh process. Timings exclude
root creation, code loading, printing and the initial heap reservation.

## Where the worker spends time

Here the separate profiling harness has a 158.61 us median with
only its worker timer active. Its layout, clock calibration between
workers and sample window differ from the M39 harness. Compare the
components with this local control. All numbers below are us.

| Component | Every event | One in eight |
|---|---:|---:|
| Generated code including native leaves and construction | 36.70 | 36.96 |
| JIT entry, exit, argument handling and eligibility outside generated code | 27.18 | 14.01 |
| Interpreter frame setup and return | 6.59 | 7.13 |
| Interpreter list and tuple allocation calls | 1.60 | 1.72 |
| Instruction preparation in general dispatch | 14.17 | 13.49 |
| Other VM work by subtraction | 34.39 | 47.32 |
| Inline collections | 23.64 | 23.64 |
| Remaining time between dispatches | 14.33 | 14.33 |

Each column accounts for the worker once. The largest uncertainty is
the boundary between the JIT and the residual. Timing every gateway
raises total elapsed time to 261 us even though the probes subtract
the estimated clock overhead. Sparse sampling gives 171 us. An
independent control at 148.97 us measured 36.18 us generated, 14.36 us
in other JIT work, 23.90 us in GC and 12.91 us in other scheduler
work. The residual includes fast interpretation and accounting as
well as ordinary fallback. Some general dispatch handles the outer
function even when the inner loop never fails.

The JIT charged 255527 reductions (97.2%) and completed 1343 direct
helpers. Yet only about a quarter of elapsed time was inside generated
code. There were 1170 calls into machine code, 1034 productive batches,
290 dispatches and 26 collections. In the final worker, 2710 of
4483 general prepare attempts belonged to the outer process function.
It made 720 register calls and prepared 1468 moves. Across functions,
2150 prepares were moves. Counts include retries and exclude the
fast interpreter. Of 69 linked entries that made no progress, 68
reported a short grant and one had two words left in the heap.

## Register traffic and allocation

The following probes overlap the table. They answer different questions.

* Timing memmove for ordinary register arguments and JIT snapshot
  inputs and outputs estimates 3.10 to 4.37 us. It excludes scalar
  register restores and native instructions.
* A scratch path handles consecutive verified moves together while
  charging each move. It saved 8.26 us median paired (41 of 48 wins,
  median interval 5.74 to 10.42). That includes avoided dispatch and
  preparation. The shortcut has only been checked on this fixture.
* A second copy of each generated spill store versus a same-size
  register self-move changed time by -0.15 us (-2.62 to +2.09).
  Extra constructor field and header stores added 4.41 us (+1.63
  to +7.03). These measure sensitivity to extra stores. They cannot
  measure the cost of removing the original necessary stores.
* The JIT committed 8070 words. The VM executed 468 list allocation
  calls and 108 tuple allocations. Native allocation checks, stores
  and cursor updates are inside generated time. The larger costs are
  collection and the way its timing changes execution.

## Initial heap control

Only the diagnostic launcher requests extra space before timing.
These are median warm times and paired savings against the same
binary's normal initial collection, in us. Capacities are words.

| Initial | GC count | Direct commits | Non-JIT reductions | Time | Paired saving |
|---:|---:|---:|---:|---:|---:|
| 64 | 26 | 1343 | 7258 | 148.97 | 0 |
| 256 | 25 | 1342 | 7290 | 148.96 | -1.40 |
| 512 | 23 | 1346 | 7188 | 147.04 | 0.05 |
| 1024 | 10 | 1401 | 5633 | 126.94 | 21.54 |
| 2048 | 4 | 1156 | 8835 | 148.46 | -0.69 |
| 4096 | 2 | 1402 | 5112 | 114.28 | 33.22 |
| 8192 | 1 | 1433 | 4723 | 108.64 | 38.05 |
| 16384 | 0 | 1435 | 4671 | 103.94 | 41.66 |

With 2048 words the final worker selected a chain for high_all 56
times. Its 1583 general prepares compare with zero at the default.
The 16384-word run leaves only one linked short miss and 3339
general prepare attempts. Different GC points can change both
remaining grants and choices made during warmup. The measurements
do not isolate a single cause. An initial 128 KiB per actor would
also be expensive across idle actors. Preserve the small default.

## Reproduce

Run from the project root on a fixed ARM64 9front kernel with git/fs.
Use a fresh private directory. The scripts apply probes only there.

    rc bench/runs/m40-panel/replay.rc /tmp/nervous-panel-repeat

Retrieve its result directory as saved beside the Python scripts.
On a Mac with OTP 29 run `sh mac.sh >saved/otp` from a writable
copy containing ref40.erl. To verify the archived measurements,
run the following in this directory with normal Python assertions.

    (python3 report.py && python3 extra.py && python3 contrast.py) >check
    cmp check summary

The M39 timer takes the median of 24 launch means (12 on the Mac),
each using the last four of 24 fresh workers. Other series use the
last eight to rotate all sampling phases. The main and heap probes
use 24 rounds. The register controls alternate order for 48 rounds.
Intervals are the 17th and 32nd sorted paired differences. Check
[saved data](summary) for individual counters and calibration results.

Modes 0 and 1 time the worker, gaps and inline GC. Subtract GC from
gaps. Mode 2 covers calls to nvlooprun, nvloopafter, nvloopcall and
interpreter queries. Subtract mode 3 calls into generated code. Modes
4 to 6 time frame operations, preparation, allocation and selected
copies. Mode 7 is a separate large reservation. Mode 8 counts only.
Mode 9 observes output restoration. Modes 12 to 19 repeat selected
probes once in eight events. Each trial estimates empty timestamp
cost over 10000 pairs using the serialized 24 MHz counter. The
count-only trace records the final worker separately from timing.
