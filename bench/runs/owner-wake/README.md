# What a slow burst worker’s scheduler was doing

On arm64 limb, Nervous delivered the release message and issued the wake credit promptly. The owner could still spend milliseconds inside the idle semaphore call. Guest kernel events put almost all of the long post-credit interval between the scheduler process becoming ready and 9front running it.

## Same-runtime controls

Four schedulers ran eight persistent ten-node rings, 40,000 useful hops per burst and a 40 ms quiet period. Each of two series paired the existing sparse worker timestamp probes with an added probe. Each pair used the same compiled module and runtime policy. Across 20 measured blocks each variant contributed 240 bursts and 1,920 worker deliveries. Rates are medians of per-run active throughput. Latencies are pooled empirical percentiles from each worker’s own send marker to its handler marker.

| Probe | Active million hops/s | p50, µs | p95, ms | p99, ms |
|---|---:|---:|---:|---:|
| Sparse stages, first series | 1.110 | 29.3 | 3.282 | 5.393 |
| Owner phases | 1.062 | 41.8 | 4.193 | 6.586 |
| Sparse stages, repeat series | 1.100 | 29.1 | 3.278 | 5.469 |
| Sparse stages plus migration timestamps | 1.124 | 30.0 | 3.585 | 5.658 |

The owner-phase probe reduced median paired throughput by 5.0% and increased pooled p95 by 0.911 ms. It also changed how often workers moved in the p94–p96 band. The lighter migration probe provides an independent check on attribution. Use the sparse controls for the absolute baseline. All four schedulers were inside their idle wait across the middle 20 ms of every measured quiet period. Every invocation returned the expected result, completed 89 actors without faults, and accounted for all 572,312 sends without drops.

## Where the time went

The owner-phase probe partitions enqueue-to-dispatch wall time at scheduler and nested lock transitions. Of the 40 deliveries around p95, 36 retained their owner. Aggregated over those 36 intervals, 90.3% of runnable wait elapsed **after the wake credit had been released and before the idle semaphore call returned**. Shard acquisition accounted for 7.0%, reacquiring the gate after waking accounted for 2.5%, and another actor’s interpreter execution accounted for 0.03%. Twenty-four of the 36 workers joined an otherwise empty runnable queue. Time inside a call includes any time the guest scheduler process spent off CPU.

For the actual p95 delivery, the worker waited runnable for 4.170 ms. Of that, 4.155 ms elapsed after the credit release inside the wait. Four migrating deliveries in the percentile band were excluded from the phase partition.

The separate migration probe timestamps each transfer and attributes only the interval when that scheduler actually owned the worker. Across **all 40** deliveries around its p95, including 11 that moved, **99.7%** of runnable wait overlapped a recorded long idle semaphore call on the then-owner. All 40 spent the majority there. This probe records idle calls lasting at least 5 ms, including the quiet time before enqueue. The percentage counts only the overlap with the worker’s runnable interval.

## Kernel cross-check

A third series rotated the traced scheduler across 40 measured invocations. Each invocation enabled guest process tracing on one of its own four scheduler PIDs. Samples used the same workload, with median active throughput of 1.059 million hops/s and p95 of 3.669 ms. Each process-trace clock was aligned to the guest marker clock using a bracketed user event at both ends. The widest bracket was 8.71 µs.

We selected nonmigrating deliveries on the traced scheduler with at least 1 ms between credit completion and wait return while the worker was runnable. All 132 such intervals matched a unique adjacent kernel ready/run event pair at that wake. Multiple workers could share the same wake. There were **92 distinct wakes across 29 runs**. Guest ready-to-run time covered 99.95% of the selected post-credit time. Counting each wake once, ready to running took a median 2.847 ms (p95 5.682 ms). Once running, the scheduler returned from the semaphore call in a median 1.45 µs. This locates the delay at the guest scheduling boundary. Distinguishing guest CPU competition from host vCPU availability would require a different measurement.

For a Nervous-side follow-up, test whether an already-running scheduler can take runnable work from an owner that has been signalled and has yet to resume. Measure active throughput and p95 together and retain the quiet-period sleep check. Shortening the actor quantum has little evidence behind it for this tail.

## Reproduction

The [raw samples](samples.tgz) contain the paired stage and migration series and the single-PID kernel series. Unpack them into a fresh host directory, then run [analyze.py](analyze.py) there with Python 3. It checks timestamp ordering, stable-owner accounting, transfers, actor outcomes and sends, and writes delivery, burst, kernel match and clock-calibration TSVs. Block zero and the first burst of every invocation are warm-ups.

To rerun on limb, use scratch copies of the current source. Apply [markers.py](../idle-bursts/markers.py) followed by [trace.py](../burst-worker-trace/trace.py) in each tree, passing the tree path as the argument. The resulting tree is the stages build. For the owner build also apply [owner.py](owner.py). For the kernel build apply owner.py followed by [kernel.py](kernel.py). For the route build apply only [route.py](route.py) after the two original probes. Build each with mk nervous on the guest. Compile [bursts.nv](../idle-bursts/bursts.nv) once with the stock compiler. Its measured saved-module SHA-1 was 6d70c70bf4b135e81bc5f763146ccaddc15232f8.

Place the four binaries under stages/, owner/, kernel/ and route/, alongside burst.nvb in a fresh guest experiment directory. Run [measure.rc](measure.rc) there. The kernel variant requires the guest’s exclusive /proc/trace reader, traces only the selected process, and disables its trace at shutdown. All probes are confined to scratch builds.
