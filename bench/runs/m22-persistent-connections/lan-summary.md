# M22 connection reuse on the direct home LAN

For a prime count through 250,000 on two workers, persistent sessions cut median elapsed time by 42% at 25 candidates per chunk and by 10% at 1,000. With just four chunks of 62,500, the two versions took about 1.52 seconds.

| Candidates per chunk | Workers | M21 | M22 | Speedup | M22 wins |
|---:|---:|---:|---:|---:|---:|
| 25 | one | 4.045 s | 2.502 s | 1.62× | 5/5 |
| 25 | two | 4.191 s | 2.416 s | 1.74× | 5/5 |
| 1,000 | one | 2.054 s | 1.999 s | 1.03× | 5/5 |
| 1,000 | two | 1.709 s | 1.541 s | 1.11× | 5/5 |
| 62,500 | one | 1.977 s | 1.982 s | 1.00× | 1/5 |
| 62,500 | two | 1.520 s | 1.522 s | 1.00× | 2/5 |

M21 and M22 ran back-to-back on the same freshly built M22 runtime on both hosts. The coordinator and first worker ran on the arm64 guest, and the second worker ran on amd64 zombie over direct TCP. All processes used one scheduler. M21 used the archived one-slot-capable coordinator and original worker bytecode. M22 used its new bytecode for both roles. Both workers stayed up between trials. Every trial started a fresh coordinator. Version order alternated by pair, with five repetitions per configuration. The Mac sampled monotonic time around guest markers for coordinator invocation; the table reports median seconds and the ratio of those medians.

Each trial returned 22,044 primes without a retry. A sieve independently verified each completed range and its multiplicity in the worker journals. Including two M22 smoke tests, the local M22 worker accepted 31 sessions and zombie accepted 17, exactly one per participating coordinator run. At chunk size 25 the two workers together handled 10,000 requests per timed run over two connections.

The fastest tested M22 two-worker median was 1.522 seconds at 62,500 per chunk, close to 1.541 seconds at 1,000. Reuse substantially reduced the cost of fine-grained jobs, while 25 per chunk still took longer overall than either larger chunk size.

The raw archive contains both worker journals for each version, per-run output and guest timings, binary checksums, the amd64 build log and the rc fixture. Host timing samples, the host runner, the audit script and the later-loss trace are alongside the archive. [Host samples](host.txt) · [Guest logs](lan-run.tgz) · [Recovery trace](later-loss.log) · [Audit result](verified.txt)
