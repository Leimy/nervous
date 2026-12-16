# M38 resumable direct children

A curve worker tries 512 constants against two lists of samples and
checks the scores in order. Both runtimes wait for the peer's reply.
The [regression](../../../tests/jit/child.nv) separately requires a
reply to be ready before a zero-timeout receive. [JIT usage and
eligibility](../../../tools/jit/README.md#resumable-child-calls)

Each sample costs 13 reductions. The empty tail costs two and the
caller costs 18. A complete iteration therefore costs 995 at 75
samples, 1,008 at 76 and 1,684 at 128. A 1,000-reduction turn cannot
cover a whole 76-sample iteration even when it starts with a full
grant. We keep that limit and save completed work in ordinary frames.

## Limb

Median warm worker time in microseconds. Prior is 1673b223. Default
and enabled use the same integrated binary, changing only
`nervous_child` from unset to 1. Both JITs run on one scheduler.

| Samples | Prior | Default | Enabled | Default / enabled | Mac OTP 29 |
|---|---:|---:|---:|---:|---:|
| 75 | 137.92 | 137.67 | 109.71 | 1.25x | 96.56 |
| 76 | 224.23 | 225.54 | 113.10 | 1.99x | 97.29 |
| 128 | 311.33 | 312.52 | 175.25 | 1.78x | 163.67 |
| Alternating 4 and 128 | 167.69 | 168.12 | 100.77 | 1.67x | |
| 4 | 16.37 | 16.12 | 16.37 | 0.98x | |
| 16 | 30.75 | 30.50 | 30.67 | 0.99x | |
| 64 | 85.92 | 85.54 | 86.12 | 0.99x | |

Enabling child saving won all 32 matched launches at each of 75,
76, 128 and alternating lengths. Short controls took 0.17 to 0.58 us
longer. Keep the option explicit while investigating shorter and
irregular calls. The [Mac reference](curve.erl) ran natively on
macOS while limb used 9front under Apple Virtualization. These times
include differences between systems. They measure warm workers only.

| Samples | Total reductions | Native default | Native enabled | Child saves | Saved returns | Peer p99 default / enabled, us |
|---|---:|---:|---:|---:|---:|---:|
| 75 | 517366 | 511174 | 517253 | 511 | 0 | 0.625 / 0.333 |
| 76 | 524038 | 508203 | 523853 | 504 | 7 | 0.625 / 0.417 |
| 128 | 870982 | 850648 | 870648 | 510 | 0 | 0.583 / 0.333 |

The [slice oracle](limb/oracle) compared all frames, fractional work,
PCs, reductions and final results over 5,137 collections. A separate
CPU-bound actor measured the time from yielding with the root queued
until the next peer dispatch, including both scheduler transitions.
Every queued peer returned after exactly one root turn. No measured
turn exceeded 1,000 reductions. The 243,200 enabled intervals include
collection time. These are local scheduler waits.

## Zombie

AMD64 never links these direct calls. Both switch settings matched on
native work, dispatches, GC counts and results with zero child saves.
The three main cases stayed within 0.1% with the switch toggled.

| Samples | Prior | Default | Requested | Launcher only, prior / default |
|---|---:|---:|---:|---:|
| 75 | 487.56 | 489.14 | 488.80 | 485.70 / 485.44 |
| 76 | 490.38 | 489.84 | 489.49 | 487.42 / 487.10 |
| 128 | 716.55 | 717.42 | 717.12 | 718.27 / 714.96 |
| Alternating 4 and 128 | 452.22 | 477.53 | 479.48 | 473.60 / 453.02 |

The instrumented mixed run was 5.6% slower across revisions with
the switch unset. Changing only the launcher for timing reversed
the direction (4.3% faster). The launcher timer spans the scheduler
run and removes the worker and JIT probes. The mixed result is
sensitive to the measurement build. The cause remains unresolved.

## Reproduce

Start in the Nervous root on limb with the preceding Git revision
available. Choose a fresh private path on both machines.

```rc
d=/tmp/nervous-child-recheck
rc bench/runs/m38-child/setup.rc $d
cd $d
rc measure.rc
rc oracle.rc
rcpu -h zombie -c '
    d=/tmp/nervous-child-recheck
    mkdir $d && cd $d && cp /mnt/term^$d/bench.tar . &&
    tar xf bench.tar && rc measure.rc && rc outer.rc'
```

The setup uses a clean archive of the preceding revision with the
integrated source and test files overlaid. Both hosts use limb's
saved bytecode. The fixture hashes are checked before timing.
Copy each numbers directory to the host and run
`python3 report.py /path/to/limb /path/to/zombie`. Remove only the
private directories created for this run after checking the results.
Run `python3 report.py` here to verify the [saved summary](summary).
The scripts depend on the existing M37 timer and M38 peer probes.

Each of 32 rounds rotates the order of the three configurations.
Each process runs 24 workers, with the first eight excluded. The
summary pools 512 warm workers per case. A win compares within-process
medians in the same round. Timing runs from first root dispatch to
root completion using the serialized ARM64 clock or AMD64 nsec.
The peer histogram uses the final four workers per process.

On the Mac, compile with `erlc curve.erl` and run
`erl +S 1:1 -noshell -s curve run -s init stop` twice. Combine both
outputs with gzip as `otp.gz`. Each run checks the answer, waits for
the peer and times 256 warm jobs per size inside the worker.

The [limb](limb/source) and [zombie](zombie/source) acceptance builds
used identical input files. Each ran `mk tests`, `rc tests/run.rc`,
`mk jit-check`, then the full suite again with the scratch launcher
replaced by nervous-jit and all three of `nervous_loopjit`,
`nervous_avljit` and `nervous_child` set to 1. See the [ARM64](limb/jit.log)
and [AMD64](zombie/jit.log) JIT checks.
