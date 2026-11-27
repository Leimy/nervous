# 50 requests/s across the Mac VM bridge and LAN interface

The continuous two-minute run reproduced 227 dispatch-to-reply stalls of at least 40 ms in 6,000 requests. Eight preceding 480-request trials produced none in 3,840 requests (maximum 20.48 ms). The benchmark used one client, one counter and a single TCP session per run. Only the server port was fixed to 49183 for capture filtering. The runtime and network configuration stayed at their existing settings.

The two Mac captures use the same clock. Request IDs and reply values were decoded from reassembled TCP streams, paired using the node handshake, and checked against the client samples and journal. For each request, the external interval runs from the first complete request observed leaving en0 through the first complete matching reply observed returning on en0. It includes NIC/driver queues on the LAN side of the capture tap, network transit, and the peer's processing. The measurements do not partition that interval further.

| Milliseconds | Ordinary requests under 20 ms, median | Stalls at least 40 ms, median | Slowest request, ID 2021 |
|---|---:|---:|---:|
| Client dispatch through reply | 5.79 | 69.08 | 438.15 |
| Outbound bridge100 to en0 | 0.017 | 0.021 | 0.031 |
| en0 outbound request through inbound reply | 3.79 | 67.04 | 437.35 |
| Inbound en0 to bridge100 | 0.038 | 0.052 | 0.266 |
| Remaining client-side time outside bridge capture | 2.08 | 2.09 | 0.50 |

The en0 interval accounted for at least 95.2% of each stalled request's round trip. Thirteen outgoing requests were observed a second time at the same TCP sequence number on both interfaces. On en0 the second transmission came 255–300 ms after the first. They included the worst stall. Most stalls had no repeated request payload. These observations do not determine which device held a packet, whether a particular packet or ACK was lost, or which direction contributed most to a stall.

All 9,840 scheduled request IDs and matching replies were present on both interfaces and passed the journal audit. The capture processes required forced termination after testing; tcpdump's kernel-drop summaries are unavailable. Complete application-frame matching checks the timing records used here but does not prove every ACK was captured. The short-run files also contain part of the subsequent connection; only the eight complete short-run connections are used for that batch.
