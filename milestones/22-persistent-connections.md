# M22 — Persistent TCP worker connections

Run the prime example with the M21 worker and coordinator commands. Input may also contain just one address for a genuinely single-worker run. The library accepts `'none` for the omitted endpoint. [Running the example](21-worker-pool.md#run-on-9front)

## Connection lifecycle

The coordinator starts a local actor for each endpoint when it first assigns work. That actor owns the socket for the duration of the run. The first job's deadline covers dialing, writing and waiting for the whole reply. Each subsequent job starts a new deadline on the same socket. Only one job per endpoint can be in flight. The coordinator accepts a result from the actor assigned to the range after checking the echoed range ID and count bound.

After the last reply, the coordinator stops and joins its connection actors; owner exit releases their handles. Each also monitors the coordinator. On a timed-out job the owner closes its control and data handles and drains the outstanding I/O actor. On disconnect or protocol failure the coordinator retires the endpoint and gives the unfinished range to the survivor. Repeating a prime count is safe because it has no side effects. Previously counted jobs stay counted.

A worker serves successive requests until the socket closes. Up to four connection handlers share its compute actor. The listener records one `'connection` event per opened session. The version-1 request and reply byte layouts are unchanged. Upgrade workers before coordinators: an M21 worker closes the socket after a single reply, whereas an M22 worker can also serve an M21 coordinator that disconnects after each request.

## Clock compatibility

The scheduler uses the monotonic tick counter and frequency from `fastticks` to compute nanoseconds. These fields are present in both guest kernels' binary time interfaces. Zombie's 24-byte layout omits the fourth field read by libc `uptime()`. No host-specific patch is needed to build the M22 runtime on either machine.

## Acceptance

The three-VM fixture checks one accepted connection at each worker and exactly one completed record for each of five ranges. In the later-loss case A first returns the eight primes in 2–21. B holds its first reply, forcing A to accept 42–61 on its original connection. The harness interrupts A at that barrier, releases B, and checks the unknown-range diagnostic, B's five-prime answer for the reissued chunk and the final count of 25. Source and saved bytecode cover healthy and interrupted runs; the suite also covers a withheld reply, deadline expiry and both endpoints unavailable. [Regression guide](../tests/README.md#tcp-worker-pool) · [Full guest checkpoint](../bench/runs/m22-persistent-connections/summary.txt)

## LAN measurement

At 25 candidates per chunk, the two-worker median fell from 4.191 to 2.416 seconds. At 62,500 it was 1.520 seconds for M21 and 1.522 for M22. All 60 runs returned 22,044 primes. [Matched comparison](../bench/runs/m22-persistent-connections/lan-summary.md) · [Later-loss trace](../bench/runs/m22-persistent-connections/later-loss.log)

M23 generalizes the coordinator to an endpoint list. [Configurable worker pool](23-configurable-pool.md)
