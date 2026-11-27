# 50 requests/s LAN latency diagnosis

One client, one journaled counter, one scheduler per Nervous VM. The original M28 workload, runtime, offered rate, TCP settings and VM configuration were kept intact. All three packet-traced trials passed the existing request-ID, generation and journal audit.

## Archived runs

Across the original three ARM-to-AMD64 runs, 121 of 1,440 requests took at least 50 ms from scheduled time to reply. Fifty-five had a dispatch-to-reply time of at least 40 ms (28 reads and 27 increments). Their median round trip was 66.81 ms. Successive long round trips in the same run were 26 or 27 IDs apart, with a median of 522 ms between dispatches. The other 66 slow requests were the next request (51 cases) or the one after that (15). They spent a median 46.24 ms queued at the client, then 5.78 ms from dispatch to reply. The same-guest TCP control had zero dispatch-to-reply times over 40 ms in 1,440 requests.

## Matched packet captures

Three fresh runs of 480 requests used the stock client and server. A wrapper recorded only the benchmark TCP port on each guest's Ethernet interface. The analysis reassembled the application stream independently at each interface, decoded request and reply IDs and matched all 1,440 pairs to the client's samples. It used the first captured copy of each TCP payload byte. Packet timestamps come from the guest capture process reading the Ethernet stream. They are software observations and can lag actual transmission or receipt.

Thirteen fresh round trips exceeded 40 ms, all in the first run. Eight were 60–76 ms, comparable to the earlier stalls, and five were 140–406 ms. For the eight comparable cases the median client dispatch-to-reply was 73.24 ms. Median time from dispatch to client-interface request was 1.00 ms, server-interface request to server-interface reply 0.67 ms, and client-interface reply to caller completion 0.05 ms. The remaining median was 71.41 ms between the interface observations. Across all 13 slow requests, the server interval was 0.63–0.71 ms. Median component values are computed separately.

The residual is the client-interface round trip minus the server-interface turnaround, each measured on its own clock. To estimate direction, compare each directional timestamp difference with its median among adjacent ordinary requests (within ten request IDs, round trip below 20 ms). This cancels an unknown, locally stable clock offset. Five of the eight comparable stalls showed the excess on the outbound leg and three on the return leg. All five larger stalls showed predominantly outbound excess. This does not separate the Mac virtualization/network stack, link, and peer NIC queues. Absolute one-way times cannot be read from these clocks. On a few fast requests the capture observer lagged the application substantially, making their individual component splits unreliable. The client capture and application boundaries agreed within about 1.1 ms on the slow requests.

The second and third traced runs had no 40 ms round trips. Separate, later ICMP controls were also quiet. Guest to its VM gateway had median 0.17 ms and maximum 0.31 ms (300 probes). Guest to zombie had median 5.21 ms and maximum 12.09 ms (300). The Mac directly to zombie had median 5.60 ms and maximum 14.40 ms (120). These controls sampled different times and cannot identify the cause of an earlier spike.

## Evidence

[Per-request breakdown](requests.csv). Durations are in milliseconds. The forward and reverse columns include the inter-host clock offset; use the excess columns for directional comparisons. The original baseline is in the project's m28-counter-load/light.tgz. flows.tgz contains the three benchmark-port Ethernet captures from each endpoint, application samples and journals. To reanalyze, extract flows.tgz into a directory named measured beside analyse.py and counter-load-report.py, then run python3 analyse.py.
