# Direct TCP worker-pool scaling on the home LAN

For 250,000 candidates, 100 per chunk was the first tested size where adding zombie lowered the median. The gain was 3%, with wins in all five matched pairs. At 25 per chunk the pair won only twice and the median was slightly slower. A chunk of 1,000 gave a clearer gain (1.21×), and 5,000 through 62,500 gave similar median speedups (1.27–1.31×). At 62,500 wall time fell about 24%. For 10,000 candidates, one worker had the lower median at every tested size.

At the café the pair was slightly slower at 1,000 candidates per chunk on the larger workload. The first median gain there was at 2,500 and it won three of five pairs. Both the physical network and transport changed between sessions; these measurements establish the observed difference without isolating its cause.

## Prime count through 250,000

| Chunk size | Local median | LAN pair median | Speedup | Pair wins |
|---:|---:|---:|---:|---:|
| 25 | 4.040 s | 4.088 s | 0.99× | 2/5 |
| 100 | 2.488 s | 2.406 s | 1.03× | 5/5 |
| 250 | 2.169 s | 1.993 s | 1.09× | 5/5 |
| 1,000 | 2.001 s | 1.648 s | 1.21× | 5/5 |
| 2,500 | 2.012 s | 1.563 s | 1.29× | 5/5 |
| 5,000 | 1.980 s | 1.515 s | 1.31× | 5/5 |
| 10,000 | 1.945 s | 1.506 s | 1.29× | 5/5 |
| 25,000 | 1.944 s | 1.530 s | 1.27× | 5/5 |
| 62,500 | 1.942 s | 1.484 s | 1.31× | 5/5 |

## Prime count through 10,000

| Chunk size | Local median | LAN pair median | Speedup | Pair wins |
|---:|---:|---:|---:|---:|
| 25 | 0.105 s | 0.151 s | 0.70× | 2/11 |
| 250 | 0.056 s | 0.063 s | 0.89× | 2/11 |
| 1,000 | 0.053 s | 0.056 s | 0.95× | 4/11 |
| 2,500 | 0.049 s | 0.056 s | 0.88× | 4/11 |

## Method and evidence

The arm64 coordinator on limb ran either one local worker or the same local worker plus zombie on amd64. Each Nervous VM used one scheduler. The remote worker listened on its native 9front TCP stack at 192.168.1.6. The arm64 guest connected directly to that private address. The rcpu connection handled setup and logs. A remote-only smoke test counted the primes through 100 before timing; a second smoke test confirmed participation of both workers.

The coordinator binary, saved bytecode, worker bytecode and chunk-count validation follow the café experiment. The temporary amd64 build used the same monotonic clock adapter for zombie's older kernel. No permanent runtime change was required. Both modes used the same coordinator entry, a single outstanding chunk per worker, a fresh connection per chunk, and identical scheduler settings. A single-worker run enabled exactly one endpoint. Worker startup and transfer were outside the timed interval.

For each limit and chunk size the host used a monotonic clock between guest BEGIN/END markers surrounding the coordinator invocation. Paired runs alternated order by repetition and chunk size. Speedup is the ratio of medians; wins count strictly faster pairs using the recorded millisecond precision. The small jobs are short enough for scheduling jitter to affect the ordering. All timed runs checked the exact prime count, expected worker participation, and an empty retry log. A separate sieve verified every range result in both worker journals and the multiplicity of each range across the sweep.

The local guest saved raw coordinator outputs, diagnostics, host timestamps and guest timings with chunk allocations under the small and large directories. The host runners and guest trial scripts are archived alongside them. The worker logs and independent audit are in the audit directory. The pre-existing café results describe the authenticated 9P transport and the native build adaptation.
