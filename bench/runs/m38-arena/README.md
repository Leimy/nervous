# M38 shared ARM64 code arena on limb

One executable segment let the heavy shuffled search publish eight
native blocks alone and nine with a peer. The existing backend
stopped at five in both cases. With the arena the checksum ran in
native code on the first trial in all 27 peer replays. Later the JIT
also compiled call entries for search and check. Once these were hot,
all three policies reached about 2.1 million searches/s and a peer
p99 of 14 timer ticks (0.583 us).

## Results

Medians across eight extra shuffles. Each solo job includes building
the table, 4 x 256 searches and four checksums. The base order is
separate in the [summary](summary). Old uses one segment per block.
Stock uses the existing linked-call policy, resume adds native
continuation and score adds repeated-miss backoff. Only executable
storage changes within each pair. All numbers below include GC.

| Trials 20-23 | Solo us old | Solo us arena | Paired throughput gain | Peer p99 us old | Peer p99 us arena |
| --- | ---: | ---: | ---: | ---: | ---: |
| Stock | 573.08 | 487.78 | 17.30% | 1.354 | 0.583 |
| Resume | 576.78 | 487.16 | 18.99% | 0.979 | 0.583 |
| Score | 543.02 | 489.40 | 10.96% | 1.354 | 0.583 |

Peer p95 went from 0.583 to 0.500 us for all three. Score's p99
fell 57%. All eight extra orders and the base order gained throughput
in each policy. The base score job went from 543.16 to 492.25 us
(+10.56% paired), with p99 from 1.042 to 0.583 us.

The [earlier experiment](../m38-tail/README.md) measured the last
four trials of 16. Repeating that window gives a different result.

| Trials 12-15 | Solo us old | Solo us arena | Paired throughput gain | Peer p99 us old | Peer p99 us arena |
| --- | ---: | ---: | ---: | ---: | ---: |
| Stock | 577.95 | 590.99 | -2.15% | 1.375 | 0.625 |
| Resume | 587.22 | 591.27 | -0.66% | 1.000 | 0.625 |
| Score | 550.02 | 557.99 | -1.55% | 1.396 | 0.667 |

The latency benefit appeared early. The original timing window
includes two new compilations on trial 15 (zero based). It misses
most of the benefit from those call entries. The two windows
measure different stages of warmup. Their difference includes
changes in execution paths as well as compilation expense.

## What ran

In the untimed peer replay the first six publications were spin,
probe, search, the probe call entry, and the search continuation
and check loop in either order. The batches continuation followed
on trial 7 and the two remaining call entries on trial 15.
The ninth block still fit in the first page. The nine blocks used
2,648 bytes of instructions for stock (2,944 aligned) and 2,668
for resume and score (3,008 aligned). The process segment maps show
one additional 96 KiB mapping.

On trials 20-23 the linked commit counter was zero. Separate
counters confirmed native work in check, search and probe through
their call entries for every order and policy. In the base peer job
these accounted for 13,112, 400,752 and 1,049,577 reductions
respectively. The scoring decision lost its leverage over this path.
This workload alone cannot settle whether to adopt scoring for other
callers. Test the arena independently before changing backoff.

## Prototype and checks

[arena.patch](arena.patch) changes only lib/jitarm64.c in scratch
builds. The single-scheduler backend lazily reserves one segment for
16 loop plus eight AVL sites at 1,024 four-byte words apiece. Blocks
start on 64-byte boundaries. Encoding precedes allocation. The
allocator advances only after a successful segflush. Failure returns
nil for existing fallback. Code never moves. Partial releases leave
holes until the last reference drops and the segment detaches.
The capacity follows today's site limits and assumes one release per
successful publication. This prototype has no concurrent allocator
or eviction protocol.

* [Capacity test](saved/capacity) executed 24 simultaneous full-size
  blocks over eight lifetimes, rejected overflow, exercised mixed
  release order and a cross-page block, and injected attach and
  first/later flush failures. Earlier code remained callable.
* The arena builds passed mk jit-check, including 4,480 nested
  grants with moving GC. Resume and score also passed the M38
  continuation, forced-GC and phase checks. This was a focused run.
  Full regression and architecture fallback checks remain for
  integration.
* All trials matched the interpreter's answer and reduction count
  (1,495,762 solo and 4,995,791 with peer). The 1,000-reduction
  quantum and existing 1,001 charge bound were unchanged. The
  analysis independently reconstructs each answer.

## Reproduce

From the Nervous root on limb with git/fs mounted, use a fresh path.

    rc bench/runs/m38-arena/run.rc /tmp/nervous-m38-arena-check

The driver reuses the M38 controls and checks saved bytecode hashes
against the previous peer trace. Copy the resulting saved directory
to the analysis host. Run `python3 report.py path/to/saved` here or
`python3 report.py` for the archived recording. The two large series
are gzip-compressed in this archive.

One ARM64 scheduler, loop JIT on, AVL JIT off, inline GC. For each
order, alternate layout order and rotate policies across 18 matched
process pairs for trials 12-15 and 12 pairs for trials 20-23. Take
the mean of four timed trials per process, then the per-order median
of elapsed times and of paired old/arena time ratios separately.
Peer waits use separate runs of peer_heavy. A wait starts when the
spinner gives up the CPU with the root queued and ends just before
its next turn. It includes dispatch and inline GC. Pool histograms
within an order and use nearest-rank quantiles at 24 MHz. The two
windows contain 5,876,352 and 3,893,184 peer rotations across all
builds. The extra site tracing in audit.rc runs separately from both
timing series. Its counters are specific to the saved fixture.
