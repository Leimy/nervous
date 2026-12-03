# Dispatch-loop verification on amd64 zombie

Reading the active frame once per general dispatch iteration cut elapsed time by **8.05% on AVL** and **8.84% on the packed bitset**. The frame change won every pair on both workloads. The corresponding arm64 limb savings were 13.21% and 13.04%. These are within-machine comparisons with identical saved bytecode and grid contents. [Limb study](../README.md)

| 256 × 256 Hill Climbing | Pre-change median | Post-change median | Median paired saving | Paired saving IQR | Faster pairs |
|---|---:|---:|---:|---:|---:|
| Original AVL | 5,054.76 ms | 4,653.42 ms | 403.88 ms (8.05%) | 7.06–9.76% | 12/12 |
| Packed bitset using `binskip` | 2,444.95 ms | 2,222.25 ms | 211.13 ms (8.84%) | 7.58–9.88% | 12/12 |

Each pair measures a pre-change and post-change execution of the same module. Both executors include `binskip`. Each workload ran first in six blocks, and each executor ran first in six pairs per workload. AVL savings were 7.49% with pre first and 9.52% with post first. The packed-bitset figures were 8.07% and 9.65%. The table reports medians of paired differences and percentages separately from the two executor medians. [Trial data](trials) · [Analysis](analysis.txt)

## Correctness and controls

Zombie clean-built the post-change tree with 6c and passed the full normal regression suite (`mk clean`, `mk -a tests`, then `rc tests/run.rc` with inline GC). Checks included frame re-entry across GC and yields at quanta 1–32 and verifier rejection of invalid `binskip` operands. The saved skip fixture also matched its expected output with forced inline and offloaded GC. [Validation](validation.txt)

The timed executables shared the timer, frontend and all non-executor objects. Only the executor object changed. The runner verifies both executor sources and all three inputs against the hashes from limb. It takes time around `nvmachinerun` on zombie, with one scheduler, inline GC and counted loops enabled. Each executable warmed up once on each workload before the twelve measured pairs. Grid input and both modules resided on zombie throughout. [Hashes](hashes) · [Runner](measure.rc)

All timed runs produced `${510, 255}`, sent 516 messages with zero drops, and had zero GC failures. Collections remained exactly 6,618 for AVL and 11,165 for the packed bitset. An initial run stopped before the first measured pair completed: the answer was correct but the reduction count was three below limb's. The complete series allowed a deviation of 100 reductions from the limb reference, recorded every count, and omitted only the designated warmups from the timing summary. Actual counts took just two values per workload, three reductions and one dispatch apart. [Pilot diagnostic](pilot-stop.stats) · [Audit script](audit.py)

To reproduce, copy the three hash-checked inputs into an empty scratch directory. Use the pre-prefix-skip compiler at revision `06250a32d95173af7006f9937774a95d9a5c4ef9` for the original AVL module and the prefix-skip compiler for the packed-bitset solver, as in the parent studies. Generate the grid with the sizes study's `fixture.awk` at `n=256`. Build the post-frame tree natively on amd64, then run `rc /path/to/measure.rc /absolute/path/to/post-frame/tree` from the scratch directory. Run `python3 audit.py` beside the resulting `trials`.
