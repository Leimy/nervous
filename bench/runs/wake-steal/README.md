# Helping a signalled scheduler on limb

A running sender can get an actor into its handler much sooner after a quiet period by moving the actor to its own run queue. The timing of the transfer matters. Letting an idle scheduler take the last actor from a signalled owner improved throughput but made the large-burst wake tail worse. Neither experiment changes the default runtime.

## Four-scheduler results

Eight persistent ten-node rings wake after 40 ms of quiet. The coordinator releases eight workers, waits for all replies, and checks each hop count. Active throughput excludes the quiet time. Latency runs from the mark immediately before each individual release send to the first mark in that worker's handler.

| Measurement | Useful hops per burst | Active M hops/s, control → prototype | Send-to-handler p95, control → prototype |
|---|---:|---:|---:|
| Idle thief, traced | 40,000 | 1.024 → 1.116 | 3.704 → 5.324 ms |
| Idle thief, traced | 1,600 | 0.300 → 0.322 | 2.093 → 1.516 ms |
| Sending scheduler, traced | 40,000 | 1.032 → 1.148 | 3.585 → 0.041 ms |
| Sending scheduler, traced | 1,600 | 0.290 → 0.357 | 1.755 → 0.067 ms |
| Sender, same binary, sparse probes | 40,000 | 1.124 → 1.299 | 3.457 → 0.028 ms |
| Sender, same binary, sparse probes | 1,600 | 0.245 → 0.314 | 1.913 → 0.060 ms |

On the large bursts the idle-thief policy took 3,221 singleton actors across the measured invocations, including their warm-up burst. None was a worker carrying a marked release. The sender took 10,251 actors, including 986 carrying a marked release. Among workers near p95 (p94–p96), the share of runnable wait overlapping the current owner's long idle semaphore call fell from 90.0% to 3.5%. This follows the worker across ownership transfers. Some of the improvement can also come from the placement of subsequent messages around the ring.

In the traced sender comparison, large-burst p99 fell from 6.213 ms to 0.126 ms. Large-burst p95 improved in all 24 pairs. The median paired throughput gain was 11.4% (95% bootstrap interval 5.3% to 15.4%). The simpler idle thief improved throughput in all 24 large-burst pairs, but its median paired p95 rose 16.4% (interval 2.6% to 39.6%).

The repeat toggled sender assistance in one binary and removed the per-delivery and migration traces. On large bursts, both p95 and throughput improved in every pair. Median paired throughput increased 16.2% (interval 11.8% to 19.2%). Pooled p99 fell from 5.834 ms to 0.056 ms. On small bursts median paired throughput rose 22.6% (interval 4.4% to 38.8%). All four schedulers were in their idle semaphore waits throughout the middle 20 ms of every measured quiet period in all three series.

**Steady traffic exposed a cost.** The same switchable binary ran eight independent continuous rings for 400,000 useful hops per invocation. All 50 runs returned 400,000 and accounted for 440,096 sends. Across the 24 measured pairs, median wall time rose from 350.5 to 364.5 ms (1.141 to 1.097 million hops/s). Paired throughput declined 5.0% (interval −7.3% to −3.0%), with the prototype faster in 6 of 24 pairs. This fixture measures the entire run, including actor setup. It does not isolate the cost of checking sleep eligibility, taking the gate, or changing actor placement. Keep the sender policy experimental. The follow-up isolated each stage and directly repeated the original comparison. The repeat measured −0.4% across 60 pairs (interval −3.3% to +2.1%). The sender moved only nine actors in 20 steady diagnostic runs. [Steady-ring controls, raw samples and reproduction](steady-controls/README.md)

Each comparison used 24 paired blocks, rotating invocation and size order and discarding block zero and the first burst of every invocation. Each row has 2,304 measured worker releases and 288 measured quiet periods per policy. The table uses median per-invocation throughput and pooled nearest-rank latency percentiles. Paired percentages are medians of within-block differences. All invocations returned the expected result, completed 89 actors without a fault, and accounted for 572,312 sends (large) or 23,192 sends (small), with zero drops. The bytecode SHA-1 was `6d70c70bf4b135e81bc5f763146ccaddc15232f8`.

## Transfer and wakeup rules

The idle thief keeps the existing largest-queue victim selection, allowing a queue of one when its owner has committed to the idle wait and the idle bit has already been cleared by a wake. The sender prototype takes a narrower path. When a cross-shard send makes a waiting, off-CPU actor runnable, normal delivery enqueues it and preserves the destination's wake credit. If the observed idle episode started at least 5 ms ago, the sender releases the destination shard and acquires the existing global and shard locks in their normal order. It looks up the PID again, checks generation, owner, the same outstanding idle episode, cleared idle bit, stop state, and that the actor is off CPU. The existing transfer routine checks runnable and GC eligibility and moves the actor exactly once. The original owner can resume and consume its credit independently. The 5 ms cutoff was an experimental choice for this fixture.

Both prototype builds passed the full `rc tests/run.rc` suite on arm64 limb. Their two-scheduler regression holds the original owner between idle commit and semaphore wait, delivers to the waiting actor, and requires the actor to receive on the helper before allowing the original owner to resume. It checks the original credit and the transfer count. The stock runtime passed the original idle/wake test and failed the new forced takeover as expected. The separate sender revalidation test exercised a recycled PID, changed idle episode, resumed owner, missing signal, GC ownership, shutdown, and a duplicate attempt. [Regression and guard logs](samples.tgz)

## Reproduce

Unpack [the results](samples.tgz) in an empty directory on the host. Run [analyze.py](analyze.py) with the directory argument `.`, `second`, and `third` in turn. Each contains one comparison and gets per-run, per-burst and per-worker TSVs. Run [steady.py](steady.py) with `third/steady` for the independent sustained-throughput control.

Use fresh copies of the source for each build. Apply [idle.patch](idle.patch) or [sender.patch](sender.patch) with `patch -p1` at the scratch tree root. The two patches are independent. Run `mk tests && rc tests/run.rc` in each uninstrumented patched tree. For the separate guard check, append [guards.c](guards.c) to a copy of the sender build's lib/sched.c, compile that translation unit with the same flags and link it in place of the scheduler object against the objects listed for iotest in the project mkfile, omitting its test main.

For traced binaries, run [markers.py](../idle-bursts/markers.py), [trace.py](../burst-worker-trace/trace.py), [route.py](../owner-wake/route.py) and [count.py](count.py), in order, passing the scratch tree path to each. Apply the same probes to the stock control. For the same-binary comparison, apply only markers.py and [validate.py](validate.py) to a fresh sender-patched tree. Build each executable with `mk nervous` on limb. Compile [bursts.nv](../idle-bursts/bursts.nv) and [manyrings.nv](../independent-rings/manyrings.nv) once with the stock compiler's `-c` option.

For each traced comparison, put burst.nvb beside base/nervous and either help/nervous or sender/nervous in an empty guest directory. Run [measure.rc](measure.rc) with `help` or `sender`. For the same-binary repeat use `rc measure.rc switch` in a separate directory with nervous and burst.nvb. For steady rings use the same binary, four schedulers, manyrings.nvb and its zero-argument run entry. Alternate the two values of nvwakesteal and check the 400,000-hop result. The mode switch exists only in the validation build.
