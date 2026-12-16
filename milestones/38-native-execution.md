# M38 Native function execution

## First profile on limb

[Experiment, controls and saved measurements](../bench/runs/m38-calls/README.md)

M37's warm through_fair benchmark took 76.74 us on limb. The loaded
Mac OTP 29 reference took 39.21 us. Four moving collections accounted
for 45.57 us on limb. Selecting the final destination capacity before
copying saved 22.66 us with identical collection counts and capacities.
Passing the direct helper's arguments in registers saved 1.13 us.

## Adaptive heap growth on limb

[Scratch patches, pressure tests and matched trials](../bench/runs/m38-growth/README.md)

Predicting growth from the previous collection saved 22.59 us but
doubled peak requested bytes when survival fell to zero. Using the
actual live count and relocating the completed trial with byte offsets
saved 18.83 us (83% of the original opportunity). It kept the same
retained capacities across 512 survival levels and 4,096 small actors.
The high-survival peak fell from 288 to 224 KiB. Low-survival elapsed
time showed no clear change. Both relocation variants passed the full
suite and JIT checks on limb. Heap limits and injected allocation
failures preserved the original outcomes and allowed retry.

## AMD64 verification

[Zombie measurements, checks and controls](../bench/runs/m38-amd64/README.md)

The offset patch passed the full suite, JIT checks, pressure, actor and
rollback tests on zombie. Memory results matched limb. The warm retained
list fell from 412.06 to 353.98 us. Churn rose from 362.22 to 366.73 us
across 128 pairs. A single executable with a relocation switch measured
zero growth attempts on churn and no clear difference between settings.

## Common path on zombie

[6c and 6l listings, candidate patch, controls and checks](../bench/runs/m38-6c/README.md)

Relocation added no register spills on the no-growth path. The cause of
the original 1.25% slowdown remains uncertain. Bypassing redundant sizing
and skipping root updates on an empty copy reduced warm churn time 1.52%
against M37 while retaining a 14.04% gain on the retained list. The
combined patch passed the full suite, JIT and memory checks on zombie.

## Combined collector on ARM64

[Matched limb runs, JIT checks and memory probes](../bench/runs/m38-armcheck/README.md)

The same combined patch passed the full suite and JIT checks on limb.
Warm retained-list time fell from 77.50 to 56.87 us and tuple churn from
190.60 to 184.70 us against M37. Against relocation alone, the shortcuts
cut churn time by 3.19%. Both workloads also improved with a fresh JIT
and with the interpreter. The high-survival pressure peak remained
224 KiB against 288 KiB stock.

## Collector integration

The combined implementation is now in [lib/gc.c](../lib/gc.c) for the
interpreter and JIT. No flag, bytecode change or larger per-actor heap
is required. The measurements above describe the pre-integration builds.
Only the collector's introductory comment changed from the tested patch.

[Managed heap growth tests](../tests/memory/README.md#managed-heap-growth)
are part of `mk tests` and the aggregate runner. The new test failed on
M37 at the allocation count for a growing trial. On the new collector it
verifies in-heap pointers, opaque bits, ownership and rollback, including
a failed relocation followed by a failed allocation on the copying retry.

Clean 7c and 6c builds on limb and zombie passed the ordinary and
JIT-enabled full suites and `mk jit-check`. Each architecture checked
221,648 loop boundaries. ARM64 also checked 1,256 grants and 4,480
nested grants with moving GC. AMD64 retained the existing fallback.
The first ordinary run on zombie saw a hangup during replacement-client
negotiation in the 9P isolation test. Five focused retries and the full
rerun passed without changing the fixture or timeout. The cause is open.

To repeat in a clean disposable source tree on a supported kernel, run
the ordinary suite and JIT checks first. The last two commands select
the JIT executable for the aggregate runner in that disposable tree.

```rc
mk tests && rc tests/run.rc
mk jit-check
cp nervous-jit nervous
nervous_loopjit=1 nervous_avljit=1 rc tests/run.rc
```

## Profile after collector integration

[Measured scopes, register controls and Erlang runs](../bench/runs/m38-reprofile/README.md)

Warm through_fair took 56.75 us on limb against 39.42 us on the Mac.
Including root spawn in a separate limb run raised the median to
66.19 us. Managed GC took 25.21 us, including about 16.95 us in
copyroots. Keeping two arguments in registers and shortening the
generated child entry saved a paired 0.42 us over 192 rounds.
The fixture still returned 64 with 78,064 reductions.

## Three-word forwarding

The [forwarding profile](../bench/runs/m38-forward/README.md) found
1,782 three-word objects among 1,802 copies in through_fair. Small
copies accounted for more time than either ownership or header checks.
The shared collector now copies three words directly when the validated
size including the header is three. The destination is separate trial
storage. All other sizes use memmove. No checks, forwarding metadata or
commit rules changed.

[Warm time](../bench/runs/m38-three/README.md) fell from 56.39 to 52.42 us
on limb and 353.52 to 330.43 us on zombie. The isolated collector took
1.12% and 1.44% longer on graphs with no such objects. The two
[message controls](../bench/runs/m38-mail/README.md) containing only
other sizes showed no corresponding slowdown end to end. A list of
pairs took 4.32% less time on limb and 7.39% less on zombie.

The [memory suite](../tests/memory/README.md) now exercises adjacent
copy sizes, rejects an invalid three-word header in an adopted fragment
and verifies rollback and retry. Both architectures passed the ordinary
and JIT-enabled full suites and mk jit-check with the integrated sources.

## Profile after three-word copying

The [profile and growth diagnostic](../bench/runs/m38-aftercopy/README.md)
measured 52.27 us on limb and 40.00 us for loaded Erlang on the Mac.
GC took 21.22 us. With full survival, allocating the final destination
up front saved 5.75 us over four collections. The last growth alone
saved 4.02 us. Shorter entry with register arguments saved 0.52 us.
These were scratch measurements. The runtime still sizes from live data.

## Predictive growth on limb

Two [scratch policies](../bench/runs/m38-predict/README.md) recovered
5.56 and 5.77 us on the retained list. Losing one two-word tuple could
halve the required capacity and make both slower than exact sizing.
Reusing the completed copy on a miss reduced the time penalty but
increased peak requested storage from 160 to 256 KiB in that case.
Both passed the memory and failure tests. A clean rerun confirmed the
tradeoff. Neither policy is enabled.

## Exact relocation on limb

The [scratch batch loop](../bench/runs/m38-rebase/README.md) adjusts
pointers while copying the live prefix. It saved 4.03 us on through_fair
and preserved measured allocation peaks. Both sides of the earlier
4,092 / 4,094 word cutoff improved. Memory tests and JIT checks passed.
Separate builds showed a small slowdown in two local message workloads.
The direction changed with link order in the shared executable.

## Exact relocation on zombie

The [6c builds](../bench/runs/m38-rebase/amd64/README.md) passed both
full suites and JIT checks. Retained-list time fell 0.48% in separate
builds and 1.97% with both collectors linked together. The message
slowdown on limb did not reproduce. Churn slowed 0.94% in separate
builds even though the changed relocation loop never ran for it.

## Zombie executable layout

The [6c and 6l comparison](../bench/runs/m38-layout6/README.md) reproduced
the churn slowdown at 0.87%. Only expandcopy grew. Moving libc's treesplay
by the same 330 bytes with stock GC cost 7.58 us in isolation. Restoring
its alignment in the batch build recovered 7.25 us. With identical text
outside the helper, churn showed no clear change and retained-list time
fell 1.65-2.14%. This is evidence for code placement sensitivity on zombie.

## Limb message controls

The [ARM64 comparison](../bench/runs/m38-layout7/README.md) reproduced
the slowdown in separate builds. Both layout and 7c register choices
changed. With just the relocation helper selected at startup, median
times moved by at most 0.05% over 384 pairs per workload. Comparing the
original helper with itself moved medians by up to 0.06%. The source of
all the variation between executable copies remains unresolved.

## Integrated batch relocation

The [two-host run](../bench/runs/m38-batch/README.md) uses the measured
loop without padding. Only expandcopy changed in the runtime. Managed
growth still uses the live count, retains the original scratch size and
falls back to a larger copying trial on allocation failure. The new
memory regression covers transitions between opaque runs and pointer
fields, including an opaque run ending at the live boundary.

The ordinary and JIT-enabled suites passed on limb and zombie. Each
mk jit-check run covered 221,648 boundaries and seven nested fairness
cases.

## Profile after batch relocation

The [worker comparison](../bench/runs/m38-afterbatch/README.md) found
47.61 us on limb against 26.42 us on Mac OTP 29. The older timer scopes
gave 48.96 us versus 39.98 us because only the Mac timer included root
creation and completion. Four collections took 17.45 us on limb. Avoiding
all four second moves saved 2.26 us. Register arguments saved 0.34 us.
The large-heap worker gap was still 24.34 us.

The [large-heap profile](../bench/runs/m38-largepath/README.md)
repeated the comparison at 32.93 versus 8.25 us. Generated code took
12 to 13 us, transitions about 6 us, interpreter and other VM work
about 11 us and scheduling 3.63 us. Moving the diagnostic grant from
1,013 to 1,014 saved 8.68 us paired with only one fewer dispatch gap.
Native pauses and resumes rose from 9 to 76 while interpreter
preparations dropped from 980 to 368.

The [linked call continuation](../bench/runs/m38-resume/README.md)
prototype on limb took 20.64 us against 33.19 us with a large heap,
and 35.92 us against 48.86 us with four collections. The clean repeat
took 20.68 us with the large heap. The scratch JIT checks passed at
the normal quantum, including forced GC between pause and resume.
This first experiment used a scratch runtime.

The [least-squares curve](../bench/runs/m38-distance/README.md)
confirmed the gain on a second caller. With 64 samples per child the
large-heap time fell from 199 to 90 us. At 128 samples the child
cannot finish in one slice and both builds take about 338 us against
278 us with direct calls disabled. The GC and turn-order checks passed.
Alternating 4 and 128 samples increased discarded child work from
128,024 to 312,260 reduction equivalents.

The [backoff prototype](../bench/runs/m38-backoff/README.md)
observes the cost of a fallback and limits speculation for expensive
iterations. At 128 samples discarded work fell from 249,301 to 221
reduction equivalents. The alternating workload fell from 312,260 to
819. The ordinary-heap jobs improved about 9% and 7% respectively.
Short uniform calls kept their native commits. The original through_fair
ordinary-heap control slowed by 1.5 to 2.3% across the two runs.

The [on-demand variant](../bench/runs/m38-sparse/README.md) restored
NvExec to 400 bytes on limb. Ordinary-heap through_fair took 35.12 us
against 35.74 for continuation alone and 36.22 with inline history.
Long and alternating calls saved 11.3% and 10.1% against continuation.
Each scheduler grew by 16 bytes. With limb's pool charges inline history
uses less memory once about 42% of live actors have acquired a hint.
Forced failure of the optional allocation preserved answers and charges.

The [irregular call study](../bench/runs/m38-irregular/README.md)
found a 5.8% saving on grouped 128-key searches and a 7.2% penalty
when shuffled. Both history layouts showed the same direction across
eight more shuffles. Rare long calls raised runnable peer p99 from
0.58 to 1.38 us in the base order. Nine of 64 mixed workers acquired
history. One heavy request per worker over 256 rounds raised coverage
to 64 of 64 in a separate staggered test.

The [repeated-call experiment](../bench/runs/m38-streak/README.md)
kept about 10% on uniform long calls. A running score reduced the
shuffled 128 penalty to about 1% and saved 5.5 to 6.5% across extra
256-key permutations. In the head-to-head comparison, median peer
p99 on those heavier searches rose from 1.00 to 1.38 us. Four
consecutive misses kept p99 near 1.04 us but saved only 0.3% there.
Both policies gave up the alternating-call gain.

The [peer trace](../bench/runs/m38-tail/README.md) found that limb
could attach five JIT segments in this process. Later blocks fell
back, including the checksum loop in 15 of 18 cases. Scoring changed
how the same interpreted work split across turns. Median peer p99
across eight shuffles rose from 1.02 to 1.38 us. Filtering out
checksum turns left 0.625 vs 0.667 us with GC still included.
The clean repeat confirmed the result.

The [ARM64 arena prototype](../bench/runs/m38-arena/README.md)
held 24 maximum-size blocks in one segment and compiled eight sites
alone or nine with a peer. The checksum ran natively on trial zero.
Two call entries appeared on trial 15, leaving the original four-trial
window 0.7-2.1% slower in throughput. Over trials 20-23 throughput
rose 11-19% and median peer p99 across eight shuffles reached
0.583 us for all three policies. The arena passed the focused JIT,
capacity, failure and moving-GC checks on limb.

The [mixed JIT study](../bench/runs/m38-mixedjit/README.md) verified
both release orders and native execution after a partial release.
Warm throughput rose 8.7% for the encoder and 43.7% with an AVL
histogram. Running both Forest solvers on one grid took about 5.7 ms
in either order, down from 133.4 or 16.5 ms. A five-block cap inside
the same arena reproduced the slowdown. Hill, Airfield and Soft Serve
already fit in five slots and stayed within 0.3% warm.

## Shared ARM64 code arena

The opt-in, single-scheduler ARM64 backend now packs loop and AVL
code into one lazily attached segment. Both compilers and the
allocator use the site limits in `lib/jitcode.h`. A failed flush
leaves the write offset and live count unchanged. Native call targets
remain stable until the last release. AMD64 still used per-block
mapping at this checkpoint. [Operation and checks](../tools/jit/README.md#shared-code-arena)

On limb, `mk jit-check` executed 24 full blocks in each of eight
lifetimes. The injected attachment and flush failures, retry across
a page boundary and partial releases passed. The two mixed entry
points each published eight loop sites and one AVL site. Both
returned the expected result at 1,552,434 interpreter reductions.
The [combined Forest fixture](../bench/runs/m38-mixedjit/both.inc)
also published eight loop sites in either order on the integrated
build, returning both answers (327, 1242) at 35,541,863 reductions.
The timings above are from the prototype.

Clean builds on limb (ARM64) and zombie (AMD64) used the same
source archive. Both passed `mk tests` followed by `rc tests/run.rc`,
`mk jit-check` and a second full suite using `nervous-jit` as the
launcher with both JIT flags enabled in disposable copies. This first set of arena
checks ran only on ARM64. The existing AMD64 native execution and
direct-call fallback checks passed on zombie.

## Native continuation

The opt-in ARM64 loop JIT now retries an unfinished direct leaf call
from a committed parent loop header. It also handles budget exhaustion
while constructing the caller's result. There is no additional actor
state. The 1,000-reduction quantum, grid fallback and AMD64 frame path
are unchanged. [Execution rules](../tools/jit/README.md#native-continuation)

Limb and zombie passed the ordinary suite, `mk jit-check` and the full
suite with both JITs enabled from the same source archive. Limb passed
624 scheduled leaf boundaries with moving GC. Interleaved actors
overlapped at 79 pauses with 144 collections and 50 tiny retries.
A separate oracle ran short, long, alternating and boundary cases
through 3,204 collections. Zombie executed no direct links.

[Integrated measurements](../bench/runs/m38-continuation/README.md)
on limb gave 45.54 to 33.25 us for warm `through_fair`, with 78,064
reductions in both builds. A launcher-only timer confirmed a 27% saving.
Across two clean builds, warm heavy shuffled searches were 1.97-2.68%
slower with counters. The launcher-only timer measured slowdowns of
0.06%, 4.45% and 0.42% across three runs. The cause remains open.
Median peer p99 across those orders held at 0.542 us.

## Shared AMD64 code arena

The opt-in AMD64 loop and AVL JITs now share a single segment. Before
this change, five blocks exhausted the available segment slots on
zombie. Whichever solver ran second could lose its hot loops. Both
Forest orders now publish eight sites. With Part One first, warm time
for both parts fell from 297.94 to 15.34 ms (20.26x paired).
Part Two first took 39.02 ms before and 15.74 ms after. Answers and
the 35,541,863 reduction total stayed fixed.

The allocator reserves 388 KiB of address space including a leading
page. It aligns code to 64 bytes and starts each flush at the containing
page. AMD64 still uses ordinary frames for calls between separate
blocks. The scheduler quantum and interpreter fallback are unchanged.

Clean builds of the same source archive passed the ordinary suite,
`mk jit-check` and the JIT-enabled suite on limb and zombie. Both
backends ran the same capacity, failure, partial release and mixed
publication checks. [Results and reproduction](../bench/runs/m38-arena6/README.md)
and [operating requirements](../tools/jit/README.md#shared-code-arena).

## Resumable child calls

The single-scheduler ARM64 loop JIT can now save an incomplete direct
leaf at its last charged recurrence. When the child has returned, a
short caller can instead retain the result at the return PC. The
[opt-in switch](../tools/jit/README.md#resumable-child-calls) is
`nervous_child=1`. The regular launcher, default JIT path and AMD64
fallback retain their previous scheduling rules.

The full ordinary and JIT-enabled suites and JIT checks passed on
limb and zombie. In 616 first-iteration grants on limb, 496 saved a
child and 96 saved a return. Both paths matched the interpreter
across moving GC. [Benchmarks and reproduction](../bench/runs/m38-child/README.md)

## Irregular calls and default decision

M38 is complete. Keep child resumption opt-in and backoff separate.
On limb, the [irregular workloads](../bench/runs/m38-irregular-child/README.md)
matched the reference answers and search reductions. Collection counts
and peak live words matched across pairs. During early heavy searches
throughput rose 60.36% and runnable peer p99 fell from 0.583 to
0.375 us. The smallest shuffled jobs lost 8.66% on a cold start.

Once the JIT compiled the call chain, all five search cases recorded
zero saves and less than 1% change in warm throughput. A diagnostic
build kept the direct loop available and cut the warm heavy job from
487.71 to 353.79 us with resumption enabled. Compare those paths in
one executable before changing how hot calls are compiled.
