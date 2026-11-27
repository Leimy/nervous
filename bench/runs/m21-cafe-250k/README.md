# M21 worker pool across two physical hosts

The local arm64 worker won all 12 pairs through 10,000. Through 250,000, a second worker on amd64 first improved the median at 2,500 candidates per chunk. The strongest measured result was four chunks of 62,500. Elapsed time fell by 24%, from 1.936 to 1.472 seconds.

| Limit | Chunk size | One worker (median s) | Two workers (median s) | Speedup | Two-worker wins |
|---:|---:|---:|---:|---:|---:|
| 10,000 | 25 | 0.134 | 0.338 | 0.40× | 0/3 |
| 10,000 | 250 | 0.074 | 0.295 | 0.25× | 0/3 |
| 10,000 | 1,000 | 0.067 | 0.341 | 0.20× | 0/3 |
| 10,000 | 2,500 | 0.064 | 0.285 | 0.22× | 0/3 |
| 250,000 | 1,000 | 1.986 | 2.038 | 0.97× | 0/5 |
| 250,000 | 2,500 | 1.977 | 1.898 | 1.04× | 3/5 |
| 250,000 | 5,000 | 1.946 | 1.845 | 1.05× | 4/5 |
| 250,000 | 10,000 | 1.969 | 1.831 | 1.08× | 4/5 |
| 250,000 | 25,000 | 1.951 | 1.677 | 1.16× | 4/5 |
| 250,000 | 62,500 | 1.936 | 1.472 | 1.32× | 5/5 |

Speedup is the ratio of medians. At 1,000 through 250,000 one pair tied to the recorded millisecond. At 62,500, two-worker times ranged from 1.442 to 1.542 seconds. At intermediate sizes several wins were small enough to reverse on another repetition. The sampled crossover applies to this workload and network. [Host timings](host-times.txt) · [Guest timings and work split](guest-times.txt)

## Workload and transport

The coordinator and first worker ran on the Mac's arm64 9front guest, limb. The second worker ran natively on zombie, a separate amd64 machine. All processes used one scheduler. The two workers ran identical saved bytecode (SHA-1 f428111bc2fc4e22abddd609b56be71a171263df). The baseline enabled only one worker slot. The same coordinator executable and bytecode ran in both modes. Workers stayed up across trials. The coordinator started fresh each time. One- and two-worker trial order alternated by repetition and size.

The public address and ephemeral worker port did not complete a direct request. For the measured transport, rcpu exported limb's network filesystem to the amd64 worker: in its private namespace, zombie bound /mnt/term/net onto /net. Requests used the M21 framed TCP protocol, with remote worker network-file operations crossing the café connection over authenticated 9P. The computation ran on zombie. A forwarded native TCP data port would need its own measurement.

The Mac sampled monotonic time around guest BEGIN/END markers for each coordinator invocation. Worker startup, build and rcpu authentication were outside the interval. Every trial had to return the exact prime count (1,229 or 22,044), have no retry diagnostics, and use both workers in two-worker mode. The two sweeps account for 6,982 timed local chunks and 132 timed remote chunks. The journals also include 24 local and six remote smoke-test and warmup chunks. In each small two-worker run zombie handled one chunk. [Arm64 journal](arm64-worker.log) · [Amd64 journal](amd64-worker.log)

## Build notes

The stock amd64 build linked, then stalled in scheduler idle inside libc uptime(). A 32-byte request to /dev/bintime returned 24 bytes on zombie and 32 on limb. The temporary amd64 build used fastticks and its frequency to obtain monotonic nanoseconds. The project runtime source was unchanged. The earlier pilot's single-slot adjustment was applied to the temporary coordinator. [Clock adapter diff](../m21-cafe-relayed/amd64-clock.diff) · [Coordinator diff](../m21-cafe-relayed/one-slot.diff)

The archived rc fixtures expect /tmp/nervous as the local run directory, bound as the single address file, pair as the space-separated pair of addresses and local.log as the local worker journal. Use fresh result directories when rerunning. [Small trials](../m21-cafe-relayed/host-times.txt) · [Large fixture](trial250.rc) · [Host runner](host-initial.py) · [Follow-up runner](host-followup.py)
