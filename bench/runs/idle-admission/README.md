# Returning to dispatch during idle admission

On limb, eight normally placed rings at four schedulers took 370.0 ms on the current destination-shard runtime and 215.0 ms with one idle scheduler at a time acquiring the global lock set. Throughput went from 1.08 to 1.86 million useful hops/s (+72.1%). The prototype won 30 of 30 paired runs. Mean paired wall-time change was -147.0 ms. In separate missed-lock timing runs the median sum across all four schedulers fell from 1286.2 to 304.5 scheduler-ms (-76.3%).

| Per-run median | Stock | Prototype |
|---|---:|---:|
| Global acquisitions | 112,161.5 | 29,928.5 |
| Standalone shard acquisitions | 3,965,070.5 | 3,744,792.0 |
| Successful steals | 338.5 | 1,352.5 |
| Registered waiters signalled by work | 0.0 | 1,457.0 |
| Registered waiters released by scanner | 0.0 | 1,110.5 |
| Wait on global acquisitions, scheduler-ms | 957.3 | 45.4 |
| Wait on standalone shards, scheduler-ms | 340.8 | 254.9 |

The global wait includes acquiring all shards behind the gate. The probe times failed QLock tries and includes time to be scheduled again. The sum of component medians can differ from the median per-run sum. Probe-off wall times and probe-on wait totals come from separate runs. The experiment changes competition for the gate and the resulting pattern of steals and cross-shard sends. The whole speedup cannot be assigned to individual wake notifications.

## Protocol and validation

An idle scheduler elects itself with a CAS before blocking on the machine gate and all shards. When another scheduler finds a scanner already elected, it takes its own shard, checks stop and local dispatchability, and retries the election. If the scanner is still active it registers under the shard, releases the shard, and waits on its existing semaphore. A remote runnable enqueue can clear the registration and give one credit. A scanner holding all shards can do the same for followers still registered. A credit survives delivery before the waiter actually enters the kernel. The follower resumes the scheduler loop after consuming a credit. The elected scanner itself still makes a blocking acquisition.

These registrations are separate from the committed idle bitmap. Steal, stale-credit drain, deadline refresh, final queue recheck, sleep publication and termination detection are still performed under all shards. Ordinary shutdown also wakes the scheduler semaphores. Single-scheduler and unsharded controls use their original lock path.

The full limb regression suite passed on the scratch prototype. The extended two-scheduler wake regression reserves the scanner role to simulate delayed acquisition, delivers a real remote send after the receiver registers but before it waits, checks for exactly one credit and requires the receiver to consume the message before releasing the scanner role. The original committed-idle race also runs in both lock modes. Each benchmark returned 400,000 hops, delivered 440,096 messages with zero drops and completed 89 processes without a fault.

## Reproduction

Use scratch copies of the destination-shard runtime for stock and prototype. Apply [prototype.patch](prototype.patch) with `patch -p1` to the prototype, then clean-build both on limb with `mk nervous`. On the prototype run `mk tests` and `rc tests/run.rc`. Create separate stockprobe and protoprobe copies and apply [the missed-acquisition probe](add-probe.py) to each copy's lib/sched.c before compiling. Put the four executables at stock/nervous, proto/nervous, stockprobe/nervous and protoprobe/nervous in a guest directory. Compile `./nervous -c bench/runs/independent-rings/manyrings.nv` once and save stdout as rings.nvb in that directory.

Run [measure.py](measure.py) on the host with the absolute guest directory as its argument. One warm-up and 30 measured blocks shuffle probe order and pair the two builds in randomized order within each condition. [Raw trials](trials.tsv) include the warm-up. Run [summary.py](summary.py) from the output directory for medians and paired differences.
