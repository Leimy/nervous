# M37 | Direct native calls through checked grid helpers

On limb, the ARM64 loop JIT can keep Forest Part One in generated code
from `scan` through `corners` and back. The two checked grid reads inside
the child are compiled inline. This experiment adds one direct call edge.
Arbitrary call trees and recursive native frames remain out of scope.

## Results

Median microseconds, one scheduler. Each row pools two series of 48
matched rounds. M36 is the stock control. Leaf and nested use the same
scratch binary with the new path disabled and enabled. Wins compare
nested against leaf. The Mac column is a loaded-code reference.

| Job | M36 | Leaf | Nested | Wins | Mac OTP 29 |
|---|---:|---:|---:|---:|---:|
| Forest cold | 1074.70 | 1030.66 | 810.18 | 91/96 | 423.71 |
| Forest reset | 973.83 | 971.27 | 761.56 | 95/96 | 423.71 |
| Forest warm | 700.04 | 710.03 | 495.23 | 96/96 | 423.71 |
| Calls cold | 328.04 | 270.92 | 262.73 | 57/96 | 41.87 |
| Calls reset | 254.02 | 201.42 | 214.23 | 41/96 | 41.87 |
| Calls warm | 156.35 | 77.32 | 77.30 | 53/96 | 41.87 |

Warm Forest saved 30.2%. The median paired saving was 215.56 us
(interquartile range 194.5 to 232.3). Time fell from 1.68x to 1.17x the
Mac reference, closing 75% of the elapsed-time gap measured as
(leaf - nested) / (leaf - OTP). Cold time fell 21.4%, still 1.91x the
loaded Mac run. The normal launcher starts cold each time.

A [second clean build](confirm/limb.tsv) with [two series](confirm/repeat.tsv)
reproduced the warm result at 705.57 to 492.32 us (95/96 wins) and
the cold result at 1058.75 to 815.60 us (93/96 wins). Warm calls moved
from 77.66 to 77.78 us. The call-heavy fixture still uses the original
919 direct leaf calls when warm. Its 1.85x ratio to OTP and roughly 69%
gap closure versus M36 come from [the first experiment](../m37-direct/README.md).
There is no clear incremental improvement on that workload.

## Where the time went

Both versions returned 327 with 1,748,415 reductions on Forest and 64
with 78,064 on `through_fair`. The warm Forest counters show the tradeoff.

| Counter | Leaf | Nested |
|---|---:|---:|
| Nested direct commits | 0 | 1,255 |
| Uncommitted attempts | 0 | 485 |
| Native batches | 5,691 | 2,206 |
| Frame entries / returns | 1,241 / 1,315 | 61 / 61 |
| Words committed by generated code | 13,231 | 4,467 |
| Collections | 10 | 8 |
| Dispatches | 1,811 | 1,933 |
| Pauses / resumes | 1,614 / 1,614 | 1,890 / 1,890 |

The successful path avoids materializing the grid argument and match
tuples before a VM call. The word counter covers JIT commits only.
More dispatches and the 485 retries are real costs. A retry counts
a discarded attempt, which can include several iterations of the child.
This experiment does not measure replay time or peer latency.

## Implementation and checks

Apply [nested.patch](nested.patch) after [direct.patch](../m37-direct/direct.patch)
in scratch. An eligible caller can compile first. Each native entry
checks the current module's published child, register count, matching
verified call entry and room for both the child and its grid helper.
Children that allocate, link further calls, or need a different entry
stay on the normal path. A private snapshot holds the child registers.
An early scratch version faulted in user space by reading the target
from the wrong snapshot. The patch loads the entry before switching bases.

The child gets the smaller of the remaining work and 1,000 reductions
in work units. Only a complete return and successful caller recurrence
commit the result, allocation and exact charge. A short child may yield
at an already advanced parent header. If that would make no progress,
or a guard fails, the caller restores its header, disables the link for
this invocation and takes the existing pre-call checkpoint. This bounds
speculation per attempt and keeps roots in ordinary VM state at GC.
The scheduler quantum is unchanged.

- Clean `mk jit-check` passed 221,648 boundaries and the full JIT-enabled
  regression suite passed. The original 1,256 leaf grants and fallback
  checks passed again.
- [The new oracle](nested.inc) appends [fixtures](probe.inc) to the
  real Forest source in scratch. All 4,480 grants across eight fractional
  work offsets matched the interpreter before and after moving GC and
  on completion. 1,718 grants made a nested commit before collection.
  A two-frame limit produced `system_limit`, a truncated grid produced
  `match_fail`, and a long child finished in 158,082 reductions.
- The extended [check driver](nested.rc) also interleaved two warmed
  grids. It checked 164 overlapping pauses, 1,470 moving collections
  and 530 single-step retries, including fallback under tracing,
  GC stress or disabled loop execution. Twice ordinary dispatch charged
  two reductions on a grant of one. The interpreter reached the same
  state on the same grant. No native pause exceeded its grant.
- A spawned peer replied before the search's zero-timeout receive.
  The answer was 140 in 22,522 reductions with links disabled, enabled,
  under GC stress (1,884 collections), and with two schedulers.
  Stress and multiple schedulers bypassed linking.

## Reproduce

From the Nervous root on limb with the same private Forest input and
M36 sources as [the leaf experiment](../m37-direct/README.md), run

```rc
mk
d=/tmp/nervous-m37-nested-$pid
rc bench/runs/m37-nested/run.rc $d full
```

The [driver](run.rc) builds disposable copies. The flags
`nervous_loopjit=1 nervous_direct=1 nervous_nested=1` select nested
calls in that build. Omit `full` for JIT and targeted checks plus
benchmarks. [Timing builds](timers.rc) and [balanced orders](series.rc)
use the same saved bytecode and timer as the first experiment. The
timer surrounds scheduler execution, including input and grid building,
excluding launch and module loading. Each round times fresh actors with
cold code, an explicit cache reset and two warm runs averaged together.
Round zero is discarded. The [Mac reference](mac.tsv) uses the same
input and [script](../m37-direct/mac.sh), OTP 29 JIT, one scheduler
and 96 measured rounds. OS, virtualization, I/O and timing boundaries
differ. There is no matching cold OTP measurement.

Use `python3 report.py` for [limb.tsv](limb.tsv) and [repeat.tsv](repeat.tsv),
then `python3 report.py confirm` for the rebuild. The [report](report.py)
checks the original row format plus nested commits and uncommitted
attempts. Mode off means leaf, on means nested. All measured rounds
are retained, including one stock Forest run whose dispatch, pause
and batch counts differed by one.
