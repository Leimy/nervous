# Timing an empty 1 ms semaphore wait on 9front

A Nervous client requested a 1 ms timed semaphore wait and received a timeout 18.077 ms later on limb, an arm64 9front VM on Apple hardware. The user-visible consequence was a late pacing deadline. The standalone test below uses one C process, one zero-initialized semaphore and no releaser. It records elapsed monotonic time. Every empty call in the reported runs returned zero.

## Results

The 18 ms tail reproduced on zombie (amd64). These are untraced runs of 4,000 back-to-back calls on each machine. p99 is the nearest-rank percentile.

| Machine | Median | p99 | Maximum | Calls at least 18 ms |
|---|---:|---:|---:|---:|
| limb, arm64 | 9.989 ms | 12.684 ms | 20.014 ms | 2 |
| zombie, amd64 | 10.252 ms | 10.338 ms | 19.874 ms | 6 |

In separate 4,000-call traced runs, limb reached 21.122 ms and zombie reached 19.576 ms. Zombie’s longest call with a complete sleep/ready/run sequence lasted 19.520 ms. The benchmark process slept 19 times, spending 19.390 ms blocked and 0.053 ms ready for CPU. On limb the 21.122 ms call slept 17 times, spending 21.078 ms blocked and 0.014 ms ready. All calls count toward elapsed-time statistics. Only complete ordered traces (3,575 on zombie and 3,991 on limb) count toward the scheduler breakdown.

The back-to-back test tends to start a call just after the tick that ended its predecessor. To vary arrival time, a separate run detected a change in the real-time field of /dev/cputime and started each operation at one of five offsets after the observed tick. It interleaved ordinary sleep(1), an empty semaphore with a 1 ms timeout, a precredited semaphore, and an empty semaphore with a zero timeout. Each offset and operation had 40 observations per run. Printing happened after measurement.

On zombie, starting 0.2, 2.2, 4.2, 6.2 and 8.2 ms after the observed tick gave median empty-semaphore waits of 10.25, 8.21, 6.15, 4.10 and 2.04 ms. The corresponding median sleep counts in the traced run were 10, 8, 6, 4 and 2. Ordinary sleep(1) stayed close to 1.03 ms across the five offsets. Limb showed the same trend, from 10.05 to 2.36 ms for the semaphore, while sleep(1) stayed close to 1.27 ms. Both fast-path controls returned the expected values.

## What the code does

Both machines' installed /sys/src/9/port/sysproc.c files had SHA-1 `4def4acd35bff16135ad704b376c5b10d3502092`. Their arm64 and pc64 headers both define HZ as 100. These identify the inspected sources. The timing measurements are from the running kernels.

In tsemacquire, the uncontended and zero-timeout cases return immediately. On the blocking path the kernel reads CPU 0's tick count, calls tsleep for the remaining milliseconds, then reads that tick count again. It converts the difference to milliseconds and subtracts it from the remaining budget. If a 1 ms sleep falls within a single 10 ms tick, the debit is zero and the loop can ask for the full millisecond again. A tick between two iterations' snapshots can also go uncharged. By comparison, the ordinary sleep syscall calls tsleep once.

A userspace control reads both clocks around the same sleep(1) in both arms. Changing only the loop’s stopping condition from a per-sleep tick debit to total monotonic elapsed time reduced the median from 10.311 to 1.033 ms on zombie and from 9.996 to 1.271 ms on limb (4,000 waits per arm). In zombie’s longest tick-accounted model call, 19.732 ms elapsed over 19 sleeps. The clock advanced 20 ms overall and only 10 ms inside the measured sleep intervals. This shows how the accounting rule can miss a tick. The extra userspace reads affect the windows in which that happens, so the model’s tail frequency cannot be extrapolated to the kernel.

The kernel traces record when the process blocked, became ready, and ran again. They do not expose the kernel's two local tick readings from each iteration. The observed number of sleeps, the start-phase dependence, and the accounting-rule control support the mechanism. The exact sequence of tick readings in the original 18.077 ms call remains unknown.

## A small reproducer

```c
#include <u.h>
#include <libc.h>

void
main(void)
{
	static long sem;
	uvlong a, hz;
	int i;

	a = fastticks(&hz);
	if(hz == 0 || a == ~(uvlong)0)
		sysfatal("fastticks: %r");
	for(i = 0; i < 100; i++)
		if(tsemacquire(&sem, 1) != 0)
			sysfatal("unexpected acquire result: %r");
	print("100 empty 1 ms waits: %llud ms\n", (fastticks(nil)-a)*1000/hz);
	exits(nil);
}
```

This printed 992 ms on limb and 993 ms on zombie.

Save as short.c. Compile with `7c short.c && 7l -o short short.7` on arm64 or `6c short.c && 6l -o short short.6` on amd64, then run `./short`. This reports the total for 100 calls. It makes the common effect visible quickly. Thousands of individual samples were used for the tail measurements.

## Scope of a possible change

A candidate edit is local to the blocking path in tsemacquire in /sys/src/9/port/sysproc.c. Establish one monotonic deadline for the wait. On each retry, derive the remaining sleep from that deadline, rounding a positive fractional millisecond up for tsleep. The kernel already has a monotonic uptime() interface. Widen the millisecond value before converting to nanoseconds. This is on the order of a handful of lines of timing logic, an estimate rather than a tested diff.

The review question is what happens at the boundary: a release can race with expiry, a note can interrupt a sleep, and another waiter may need the existing wake handoff. Preserve the acquire checks, queue cleanup and error handling when considering any edit. Before proposing it, test a release while the waiter is already asleep, a release racing expiry, interruption, zero timeouts, and long timeouts. The precredited control only covers a credit already present at entry. No patched kernel was built or tested for this report.

The question for maintainers is whether millisecond timeouts are intended to have this tick-dependent behavior and whether they would consider elapsed-time accounting here. The measurements and reproducer stand on their own regardless of that design decision.

## Verification

The full benchmark, analyzer and limb measurements are in the [standalone semaphore experiment](../README.md). The [zombie measurements](zombie.tgz) contain the raw syscall results, both accounting-control arms and the inspected kernel function. To recheck, unpack them into a fresh directory and pass that directory to the parent experiment’s analyze.py. Both machines ran their existing kernels. This report was prepared with Codex assistance.
