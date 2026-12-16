# M38 native continuation with the shared arena

The integrated ARM64 implementation retries the unfinished caller
iteration on a new turn after a direct leaf or its caller's construction
runs short of reductions. The caller must have completed at least one
iteration. The ordinary frame path guarantees progress on a longer child.
The quantum remains 1,000. No backoff or actor history is included.
[Execution rules](../../../tools/jit/README.md#native-continuation)

## Results on limb

The warm `through_fair` worker fell from **45.54 to 33.25 us** across
368 jobs per build (23 per process after one cold job). All 16 process
pairs favored the new build. Four collections and 78,064 reductions
were unchanged. Direct commits rose from 919 to 996. Using the older
native Mac OTP 29 JIT comparison of 26.79 us, this leaves about 1.24x
the elapsed time. That separate run includes different OS and VM costs.

For the table, average workers 20 through 23 in each process and take
the median across 16 processes. The last column is the median of the
paired time savings. [Full results](limb/summary)

| Workload | Before us | Integrated us | Paired saving |
| --- | ---: | ---: | ---: |
| through_fair | 45.47 | 33.33 | 26.8% |
| Curve with 4 samples | 22.57 | 15.48 | 31.0% |
| 16 samples | 54.46 | 30.03 | 44.4% |
| 64 samples | 193.59 | 87.89 | 54.4% |
| 128 samples | 316.03 | 316.05 | 1.1% |
| Alternating 4 and 128 | 172.36 | 169.48 | 1.8% |
| Both Forest parts | 5508 | 5400 | 2.0% |
| Both Forest parts, reverse order | 5669 | 5498 | 2.7% |

All 81 warm pauses on through_fair led to productive native resumes.
The alternating case retried 261 times and fell back on 254 of them.
Treat long and alternating calls as roughly flat. Forest kept the
same direct commits and reductions in both builds, so the small speed
difference cannot be attributed to new retries.

Heavy shuffled searches measured 2.68% slower across nine orders in
the instrumented build despite zero warm direct commits or pauses.
A second timer touched only the launcher, leaving the production
scheduler and loop JIT intact. In 24 pairs per input it measured a
0.06% slowdown and confirmed a 27.1% saving for through_fair. The
timers cover slightly different intervals. Cold through_fair results
also changed direction between timers.

A [clean replay](replay/summary) passed the suites and JIT checks
again. Warm through_fair fell from 45.79 to 33.29 us. Heavy searches
were 1.97% slower with counters and 4.45% slower with only the launcher
timer. Stripping copies of the launcher-timed executables gave matching
files across builds for each version. [Repeating the original launcher
run](limb/repeat-summary) without rebuilding measured a 0.42% slowdown
and a 26.52% through_fair gain. The heavy slowdown remains unresolved.

The peer timer starts when the peer yields with the root queued and
stops just before the peer is dispatched again. All 2,061,632 measured
rotations occurred in order. Median p99 across the heavy orders held
at 0.542 us. Short, mixed and long p99 changed from 3.625 to 3.583,
0.625 to 0.500 and 0.583 to 0.583 us respectively. The existing work
remainder may add one reduction to an individual charge.

## Results on zombie

The AMD64 fallback kept zero direct commits and ordinary frame
transitions. Pooled warm through_fair took 320.02 us before and
320.10 us after. Heavy shuffled searches saved 0.12% paired.
[Full results](zombie/summary)

Forest showed a separate order effect in both builds. On the integrated
build both parts took 301.58 ms with Part One first and 38.77 ms with
Part Two first. Both returned (327, 1242) at 35,541,863 reductions.
Both orders published five sites. The first order executed 1,721,005
reductions natively and collected 145 times. The reverse order executed
33,885,599 natively and collected 27 times. The subsequent
[AMD64 arena study](../m38-arena6/README.md) traced the three failed
attachments in each order and verified all eight sites after integration.

## Validation

Both machines built [the same source](limb/source) and passed
`mk tests` followed by the ordinary suite, `mk jit-check` and the
full suite with the JIT launcher and both flags enabled. See the
[ARM64 checks](limb/jit.log) and [AMD64 checks](zombie/jit.log).
Limb covered 624 scheduled leaf pauses with moving GC and two
interleaved actors. The [separate oracle](limb/oracle) checked short,
boundary, long and mixed calls over 3,204 collections. The compiler
still warns about divisor in lib/exec.c. On zombie 6c also reports
unsigned complement widening in lib/value.c and lib/exec.c.

## Reproduction

Use a fixed ARM64 kernel on limb. From the Nervous root with the
Forest data in input, choose a new directory on each machine.

```rc
d=/tmp/nervous-m38-recheck
rc bench/runs/m38-continuation/setup.rc $d
cd $d
rc accept.rc && rc measure.rc
```

For zombie, run the following from limb after the local run. The
jobs archive includes the private Forest input. Both scratch paths
must be fresh at the start of the respective runs.

```rc
rcpu -h zombie -c '
    d=/tmp/nervous-m38-recheck
    mkdir $d && cd $d && mkdir tree results &&
    cp /mnt/term^$d/^(common.tar jobs.tar) . &&
    tar xf common.tar &&
    @{cd tree && tar xf ../integrated.tar} &&
    rc accept.rc && rc measure.rc'
```

Copy the resulting limb and zombie subdirectories to a host with
Python 3. From this directory run `python3 report.py limb` and
`python3 report.py zombie` to check the saved measurements.
Use `python3 report.py replay` for the clean repeat. To repeat just
the launcher runs, run the commands from nervous_loopjit=1 onward in
outer.rc with results/outer changed to results/repeat. Compress this
file as limb/repeat.gz and use `python3 report.py limb repeat`.
Remove only the scratch directories after review.

The runner compares the shared-arena baseline with an overlay of
the integrated loop JIT and two tests. The original runs used
88237c77 plus growthtest.c for acceptance. The rerun driver pins
fe559450, which adds that test to the same base. Both runs use
unmodified bytecode, one scheduler, both JITs, normal GC and alternating
build order. The timer brackets first root dispatch through NvDone.
Limb uses a serialized ARM64 counter, zombie uses nsec. Separate peer
runs use the ARM64 counter. The launcher-only control brackets
nvmachinerun. Each worker gets fresh state with compiled sites retained.

In times.gz the columns are job, order, pair, version (0 before,
1 integrated), worker ticks, trial, Hz, whole ticks, reductions,
collections, dispatches, sites, native work, pauses, resumes, entries,
returns, continuations, links, grid retries and retry attempts.
real.gz contains cold counters from uninstrumented launches. The
driver checks every answer and total charge against the interpreter.
The report checks cold counters against the timed runs.
