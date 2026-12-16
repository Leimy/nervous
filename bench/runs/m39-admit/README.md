# M39 byte-based admission on limb

The late sum-of-squares loop gained **6.65x** after six fitting
functions warmed up. The integrated loop JIT raised throughput across
the three timed windows by 34.6%.

## Measurements

Median warm milliseconds for the opt-in JIT on ARM64. Ratios are
medians of matched throughput ratios. All runs used saved bytecode,
one scheduler, 1,000 reductions, inline GC and child resumption off.
Each workload has 12 pairs, alternating launch order. The reference
is f62e784c. Its comparison build changes the two backends, private
JIT header and loop and AVL compilers only. Both include the same
[clock markers](clock.patch). Compilation during warmup is excluded.

| Phase | 16 sites | Byte admission | Throughput |
|---|---:|---:|---:|
| Five long fits, all three windows | 49.446 | 49.598 | 0.995x |
| Six long fits, first | 23.230 | 23.288 | 0.994x |
| Late independent loop | 20.437 | 3.063 | 6.650x |
| Six long fits, again | 23.292 | 23.405 | 0.995x |
| Six long fits, all three windows | 66.905 | 49.841 | 1.346x |
| Scan 32 generated leaves | 1.191 | 0.224 | 5.398x |
| Scan 64 | 3.225 | 0.454 | 7.088x |
| Scan 128 | 7.316 | 0.878 | 8.322x |
| Scan 192 | 11.373 | 1.285 | 8.837x |
| Scan 224 | 13.428 | 2.005 | 6.701x |
| Scan 256 | 15.438 | 4.115 | 3.747x |

All six scan sizes won 12 of 12 pairs. These are synthetic tests
of site pressure. The five-function control and the earlier fit
phases changed by less than 1% each.

## What happens at the limit

After both the 224- and 256-leaf scans, 217 loop blocks left 256
bytes for loops. A diagnostic rerun showed the 320-byte energy loop
could not fit. In the 224 case a 192-byte return continuation got
there before the 256-byte energy chain. The late phase took 20.03 ms.
In the 256 case the chain arrived first and the phase took 3.14 ms.
Admission order still matters when the last few bytes are contested.
The 1 KiB lookup allowance is independent. A real late AVL lookup
after the 256-leaf scan made 34,678 native descents with a peer runnable
during the test.

The [JIT checks](saved/checks) fill loop space first, verify all
eight lookup reservations after a failed flush, test partial releases
and repeat eight lifetimes. A separate fixture hits the 512-attempt
budget with 25 published sites and 90,880 loop bytes still available.
It skips 224 more attempts. A later AVL lookup succeeds. The full
suite also passed using the JIT launcher with both switches enabled.
The [AMD64 replay](amd64/README.md) on zombie passed both full suites and JIT checks.

## Reproduction

From the checkout containing the new JIT files, choose a fresh path
on a fixed ARM64 9front system with f62e784c available through git/fs.

```rc
rc bench/runs/m39-admit/replay.rc /tmp/nervous-admit-recheck
```

Copy the resulting saved directory to the host. Run
`python3 report.py /path/to/saved` here with Python 3.9 or newer.
Run `python3 report.py` to validate the archived [results](saved/series). The [summary](summary) shows
all phases and the final site and free byte counts. Both builds
matched interpreter answers, reductions and GC counts. Only the
private replay directory needs cleanup.
