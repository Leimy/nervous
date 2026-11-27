# Journaled counter service on limb and zombie

54 fresh trials used one scheduler per VM. The local case used two Nervous VMs over TCP on limb (arm64). The LAN case kept the client on limb and ran the server on zombie (amd64). Every trial lasted 480 scheduled requests plus drain time. Each configuration had three repetitions. The 50/s runs measured the light-load single-client baseline. Both higher rates used all four configurations. Each client allowed one request in flight and kept a FIFO of scheduled work. All clients in a trial used the same node session.

## Throughput and scheduled-to-reply latency

Throughput is the median of three trial rates including drain time. Each latency cell shows pooled read or increment p50 / p95 / p99 in milliseconds. The two-client cases use the same aggregate offered rate as the single-client case. The crash row excludes the interrupted increment and the recovery probe from ordinary replies.

| Hosts | Offered/s | Clients / counters | Replies/s | Read ms | Increment ms |
|---|---:|---|---:|---:|---:|
| LOCAL | 50 | 1 / 1 | 50.1 | 7.3 / 13.8 / 16.3 | 7.5 / 13.8 / 15.5 |
| LOCAL | 150 | 1 / 1 | 150.1 | 6.8 / 13.3 / 15.3 | 6.2 / 12.4 / 15.0 |
| LOCAL | 150 | 2 / 1 | 150.0 | 6.2 / 15.0 / 17.7 | 6.3 / 14.8 / 18.2 |
| LOCAL | 150 | 2 / 2 | 150.0 | 6.2 / 14.5 / 17.5 | 6.4 / 15.2 / 18.3 |
| LOCAL | 150 | 2 / 2, crash | 149.6 | 6.1 / 15.1 / 18.0 | 6.4 / 15.1 / 17.9 |
| LOCAL | 450 | 1 / 1 | 447.5 | 4.5 / 11.0 / 13.9 | 4.4 / 10.8 / 13.4 |
| LOCAL | 450 | 2 / 1 | 449.4 | 4.9 / 11.7 / 14.7 | 5.3 / 12.2 / 14.2 |
| LOCAL | 450 | 2 / 2 | 448.9 | 5.4 / 12.6 / 15.4 | 5.5 / 12.9 / 16.0 |
| LOCAL | 450 | 2 / 2, crash | 448.5 | 5.4 / 12.7 / 14.7 | 5.5 / 12.7 / 15.6 |
| LAN | 50 | 1 / 1 | 50.1 | 11.4 / 61.4 / 75.8 | 10.7 / 60.5 / 76.0 |
| LAN | 150 | 1 / 1 | 135.2 | 196.4 / 343.3 / 380.1 | 197.1 / 342.7 / 380.4 |
| LAN | 150 | 2 / 1 | 149.8 | 9.6 / 67.8 / 77.9 | 9.8 / 66.1 / 77.0 |
| LAN | 150 | 2 / 2 | 149.9 | 9.6 / 66.1 / 76.0 | 9.3 / 64.4 / 74.9 |
| LAN | 150 | 2 / 2, crash | 149.6 | 9.8 / 66.4 / 75.1 | 9.6 / 65.7 / 76.8 |
| LAN | 450 | 1 / 1 | 126.8 | 1,466.1 / 2,627.0 / 2,726.0 | 1,462.3 / 2,620.0 / 2,722.8 |
| LAN | 450 | 2 / 1 | 253.9 | 433.5 / 818.2 / 869.7 | 431.8 / 816.0 / 867.7 |
| LAN | 450 | 2 / 2 | 264.9 | 409.7 / 747.5 / 858.6 | 404.3 / 742.6 / 856.9 |
| LAN | 450 | 2 / 2, crash | 250.8 | 438.2 / 811.2 / 876.8 | 435.8 / 809.8 / 873.7 |

## Recovery and sibling progress

Recovery spans dispatch of the faulting increment through the successful replacement read. The sibling sample includes every healthy request whose scheduled-to-reply interval intersected that window, including queued requests. Control latency uses the same sibling request IDs from the matched split-counter trial. At 450/s on the LAN, the control already had a substantial backlog.

| Hosts | Offered/s | Recovery range, ms | Sibling replies during each recovery | Overlapping requests | Sibling median, ms | Matched control median, ms |
|---|---:|---:|---|---:|---:|---:|
| LOCAL | 150 | 7.5–11.8 | 2, 1, 1 | 5 | 9.1 | 8.9 |
| LAN | 150 | 17.9–19.3 | 2, 2, 1 | 7 | 7.1 | 7.2 |
| LOCAL | 450 | 3.4–4.5 | 1, 0, 1 | 8 | 9.4 | 4.2 |
| LAN | 450 | 18.1–23.6 | 3, 3, 3 | 310 | 630.1 | 584.8 |

The offline audit accounted for all 25,920 scheduled IDs, 25,908 ordinary replies, 12 fault notifications, 12 successful replacement probes and 12,960 distinct journaled increments. Each faulting request committed before the actor died. Independent controls confirm that long tails can occur without a crash. Three incidents per topology and rate support observations about these runs, not a fault-latency percentile estimate.

The client clock also records issue and dispatch times. On the LAN at 450/s with separate counters, read p95 was about 747 ms from its scheduled slot, about 738 ms in the client queue and about 9 ms from dispatch to reply. The individual percentiles describe different samples. Guest pacing and clock I/O contribute to latency, especially on the local runs. These short trials characterize this client concurrency, journal implementation and hardware.

[Per-operation percentiles and pacing](latency.csv) · [Trial throughput](trials.csv) · [Fault and first sibling replies](incidents.csv) · [Matched sibling samples](siblings.csv)
