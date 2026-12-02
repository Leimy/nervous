# Sender assistance on a four-scheduler journaled-counter server

At 150 offered requests/s, sender assistance had little effect on end-to-end p95. Pooled p99 improved by 0.632 ms (4.6%), with a paired interval just below zero. The server made 307 successful assists across the 24 measured runs. The large synthetic burst benefit translated into a much smaller change for clients of this service.

## Client-observed latency at 150 requests/s

| Scheduled slot to reply | Assistance off | Assistance on | Change (on − off) | 95% paired interval |
|---|---:|---:|---:|---:|
| p95, all operations | 11.186 ms | 11.092 ms | −0.094 ms (−0.8%) | −0.325 to +0.124 ms |
| p99, all operations | 13.673 ms | 13.041 ms | −0.632 ms (−4.6%) | −1.349 to −0.036 ms |

Each arm contributed 11,520 measured replies, half reads and half increments. Median throughput was 150.13 replies/s with assistance off and 150.12 with it on. Each percentile improved in 15 of 24 individual pairs. The per-operation pooled p95/p99 values were 11.098/13.623 ms off and 10.930/12.906 ms on for reads, and 11.253/13.823 ms off and 11.233/13.269 ms on for increments.

The primary endpoint is the time from a request's scheduled slot to the client's receipt of its reply. It includes late issue, waiting behind an earlier request on the same lane, TCP, actor scheduling and journal I/O. Percentiles use pooled nearest ranks. The 95% intervals for enabled minus disabled resample the 24 matched pairs 4,000 times, keeping each trial's requests together.

In the slowest 5% of replies, 75.2% of elapsed time with assistance off and 72.5% with it on accrued between the scheduled slot and the client issuing the request. The pooled p99 from dispatch to reply was 3.923 ms off and 3.877 ms on. Those times include TCP and client processing. The experiment measures the overall effect of toggling the server policy and cannot attribute the full p99 difference to faster handling on the server.

## Repeat at 450 requests/s

The p99 gain did not reproduce at the higher offered load. Pooled end-to-end p99 increased by 0.235 ms (1.75%) with assistance on, and p99 improved in 12 of 24 individual pairs. The interval spans both an improvement and a substantial regression. At 150/s the corresponding change was −0.632 ms (−4.6%).

| Scheduled slot to reply | Assistance off | Assistance on | Change (on − off) | 95% paired interval |
|---|---:|---:|---:|---:|
| p95, all operations | 10.970 ms | 11.115 ms | +0.145 ms | −0.168 to +0.569 ms |
| p99, all operations | 13.460 ms | 13.696 ms | +0.235 ms | −0.516 to +18.485 ms |

The client executable, saved bytecode and pair order matched the 150/s series byte for byte. The server was rebuilt from the same experimental patch. Both arms at 450/s used that one binary with four schedulers. Each arm had 11,520 measured replies. Median throughput was 449.56 replies/s off and 448.86 on. The enabled server made 199 assists across the measured trials, ranging from 2 to 14 per run.

Two enabled runs explain the wide p99 interval. Their individual p99s were 39.29 and 70.25 ms. In blocks 12 and 23 respectively, 16 and 39 requests exceeded 20 ms with assistance on, compared with zero in their matched controls. Most of those requests' aggregate elapsed time accrued before dispatch from the client (87.4% and 96.5%). This locates the delay observed by the client. The logs do not establish its cause. Both pairs are included in the pooled estimates and paired bootstrap. [Raw 450/s samples and journals](samples-450.tgz) · [Late issue and earlier replies in blocks 12 and 23](client-tail.md) · [Producer pacing timer, bintime helper and kernel traces](producer/README.md)

## Workload and checks

Both Nervous VMs ran on arm64 limb, using the guest's own TCP stack. The stock client ran with one scheduler. Two client actors shared one node connection and alternated reads and journaled increments on two separate counters. Each actor had at most one call in flight. The two series offered 150 and 450 requests/s, with 480 scheduled slots per trial and no injected fault. The four-scheduler server used one scratch executable in both arms. The switch enabled or disabled the 5 ms sender-assistance prototype. A per-scheduler counter increments on a successful assist, and the server reports the total after join. It covers the whole server lifetime, including setup and disconnect.

Each trial started fresh client and server processes and two empty journals. Block zero warmed both policies. Each of the following 24 blocks ran both policies, with enabled first in 12 and disabled first in 12. The saved client and server program was identical throughout. At each rate, all 24,000 requests including warm-up passed the journal audit, accounting for 12,000 increments. The M28 audit checked the offered slots, every reply ID, generation, observed counter values, and the exact increment IDs in both journals. [Workload and audit contract](../../../counter-load.md)

## Reproduce

Build the stock checkout on limb. In a separate scratch source copy apply [sender.patch](../sender.patch) with `patch -p1`, then run [switch.py](switch.py) with the scratch tree path and clean-build it with `mk nervous` on the guest. The switch applies to this benchmark binary. In a fresh measurement directory put the stock executable at client and the patched executable at server. Use the stock compiler to compile bench/counter-load.nv once with its `-L` option pointing to the project's lib directory and save the output as program.nvb. Copy [measure.rc](measure.rc) and [orders.rc](orders.rc) alongside the binaries and run `rc measure.rc 150` or `rc measure.rc 450`. Each series needs its own fresh directory.

To audit the saved run, unpack the [150/s samples](samples.tgz) or the [450/s samples](samples-450.tgz) into an empty directory. Run [analyze.py](analyze.py) with that directory as the first argument and the checkout's [counter-load-report.py](../../../counter-load-report.py) as the second. Pass the offered rate as the third argument (default 150). It writes trials.csv and prints the pooled latencies, paired uncertainty, throughput and assist counts. The archive includes both journals, the client samples and logs, server statistics, policy order, and executable and bytecode hashes.
