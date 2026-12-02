# Burst traffic compared with native Erlang/OTP

The Mac ran native arm64 OTP 29.1.2 with its JIT and four online schedulers. [The 9front measurements](../idle-bursts/README.md) are from the previous capture on limb on the same laptop. The burst comparisons are across sessions. They use eight persistent ten-node rings, 40 ms receive timeouts, and the same send order and hop counts. The Erlang owner records the first timestamp in its receive clause and returns the timestamps at teardown. Setup, logging and shutdown are outside the active interval.

| Useful hops per burst | Current Nervous | Idle-admission prototype | Native OTP |
|---:|---:|---:|---:|
| 1,600 | 0.321 | 0.328 | 0.966 |
| 40,000 | 1.051 | 1.321 | 1.665 |

Rates are median run-level million hops/s over active bursts. Including the 40 ms quiet period the respective rates for large bursts are 0.508, 0.563 and 0.618 million/s. On large bursts the median release-to-first-handler times were 16.3, 16.3 and 7.9 µs. The per-worker send-to-handler p95 was 3.27 ms, 5.97 ms and 25.4 µs. Small-burst per-worker p95 was 1.58 ms, 2.10 ms and 40.1 µs. Handler time includes queueing and scheduling. These measurements do not isolate the OS, scheduler, JIT or virtualization costs.

The fresh steady four-scheduler 400,000-hop ring medians were 347.5 ms on current Nervous and 199.6 ms on OTP. The prototype recorded 215 ms in the [earlier paired experiment](../idle-admission/README.md). For the single-scheduler 700,000-iteration arithmetic loop, current Nervous took 67 ms and OTP took 1.556 ms. The Nervous measurement includes worker launch and reply. The OTP measurement calls the arithmetic function directly. Each value discards one warm-up and takes the median of twelve samples. Both arithmetic fixtures returned 1,400,000.

Run erlc bursts.erl, python3 run.py and python3 summary.py on the host. The collector launches a fresh VM per size and block. It discards block zero and the first burst per invocation when summarizing, yielding 240 bursts and 1,920 worker deliveries per size. The extra OTP comparisons use manyrings.erl from ../independent-rings and extra.py. The current Nervous samples use -s on saved bytecode from bench/cpubound.nv and ../independent-rings/manyrings.nv with one and four schedulers respectively.

Next trace the start message at mailbox append, runnable enqueue, first owner dispatch and receive-handler entry. Record queue depth, work ahead, owner and migration for each start. Compare the slowest workers with the median on the same burst size before changing policy.
