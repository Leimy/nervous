# AVL slowdown with fixed bytecode on limb

**The regression reproduced.** With the original 256 × 256 Hill Climbing module, the old executor’s median was 2,510.29 ms and the new executor’s median was 2,574.76 ms. The median within-pair penalty was **59.96 ms (+2.40%)**, with an interquartile range of 41.71–73.86 ms. The new executor lost 11 of 12 pairs. Old-first pairs gave a median 59.96 ms penalty and new-first pairs 58.03 ms. The earlier comparison with recompilation found +1.76%. [Production pairs](production.trials) · [Earlier study](../README.md)

Both binaries read the same original saved module (SHA-1 `ffba8dc84cc64b1f4075d4699cbf60bcaa08fcea`) and input file. The module contains no `binskip` instruction. Every trial returned `${510, 255}` with 331,849 dispatches, 326,801,988 reductions, and 6,618 collections with zero failures. The native build used one scheduler, inline GC and the same frontend timer around `nvmachinerun`. Each series had separate warmups. [Inputs](inputs.sha1) · [Executor sources](executors.sha1) · [Executable hashes](executables.sha1)

## Where the time went

Eight additional pairs used the same call and collection probes on each executor. The diagnostic showed a median paired slowdown of 49.06 ms (+1.95%, 7/8 pairs). The table uses **means** so the components add to the measured 39.95 ms mean difference in this series. It does not apportion the full 59.96 ms production median. Library timers include descendants and exclude managed GC.

| Operation | Old mean ms | New mean ms | Change ms |
|---|---:|---:|---:|
| Visited-set insertion | 1,021.60 | 1,038.61 | +17.00 |
| Grid cell lookup, including row-map search | 710.17 | 725.68 | +15.52 |
| Visited-set lookup | 429.78 | 432.33 | +2.55 |
| Neighbor enumeration | 45.38 | 44.82 | −0.57 |
| FIFO | 28.02 | 29.26 | +1.24 |
| Read and build grid | 22.56 | 22.30 | −0.26 |
| Managed GC | 80.22 | 80.90 | +0.69 |
| Remaining solver, scheduler and VM | 196.22 | 200.01 | +3.78 |

AVL insertion and grid cell lookup accounted for 32.52 ms, about 81% of the profiled difference. Every timed call count matched between builds, including 65,536 inserts and 261,118 visited lookups. [Diagnostic pairs](diagnostic.trials)

## Isolating the executor

In scratch, four binaries linked exactly the same new frontend and non-executor objects. Only `lib/exec.7` varied. Eight matched four-way blocks balanced execution positions and predecessor order. The fully new binary matched the primary new baseline byte for byte.

| Executor object linked | Median time | Median paired penalty vs old object | Slower blocks |
|---|---:|---:|---:|
| Old executor | 2,557.89 ms | — | — |
| Refactored legacy size checks, skip case removed | 2,587.03 ms | +27.11 ms | 6/8 |
| New skip case, original legacy extraction code restored | 2,635.59 ms | +84.24 ms | 8/8 |
| Full new executor | 2,599.40 ms | +44.61 ms (+1.74%) | 7/8 |

The unused-handler build retained the size helper for the new opcode only. All executed legacy extraction and reservation paths used their original source. That build still slowed down on old bytecode. The two source edits interact when compiled and linked; their penalties are not additive. The 7c assembly listings show changed registers in the main dispatch loop and different branch displacements. Both builds have a 392-byte `run` frame and table-based dispatch. The experiment identifies sensitivity to generated interpreter code and its layout. It does not distinguish the effects of register allocation, instruction placement, or branch prediction. [Controlled builds](factor.rc) · [Source variants](hybrids.awk) · [Matched trials](factor.trials) · [Assembly excerpts](dispatch.txt)

A separate program replayed the same 65,536 AVL inserts with no binary opcode anywhere in its saved module. Its key-and-distance trace matched the original BFS trace byte for byte. The new executor was slower in 6/8 pairs, with a median penalty of 27.28 ms (+2.44%). The interquartile range crossed zero (−11.75 to +102.80 ms), so this replay is supporting evidence only. [Replay](map-only.nv) · [Trace hash](map.sha1) · [Replay trials](map.trials)

## Reproduction

Use native arm64 source trees for the original revision `06250a32d95173af7006f9937774a95d9a5c4ef9` and the prefix-skip build identified above. In fresh scratch, set `old` and `new` to their absolute paths, and `parent` to the benchmark directory `bench/runs/hill-climbing` containing the prior studies.

```rc
sizes=$parent/visited/sizes
skip=$sizes/prefix-skip
study=$skip/avl-executor
rc $skip/build.rc $old $new $parent $skip || exit build
cp before/avl.nvb avl.nvb && awk -v 'n=256' -f $sizes/fixture.awk >grid.in || exit inputs
sha1sum avl.nvb grid.in >inputs.sha1 && cmp inputs.sha1 $study/inputs.sha1 || exit changed-inputs
rc $study/series.rc production ./before/baseline ./after/baseline || exit timing
rc $study/series.rc diagnostic ./before/diagnostic ./after/diagnostic || exit profile
rc $study/factor.rc $old $new $study || exit factors
rc $study/map.rc $old $sizes $study || exit replay
```

Run `python3 audit.py` alongside the four trial files to check work counters and reproduce the timing summary. [Analysis](analysis.txt) · [Audit script](audit.py)

The [dispatch-loop follow-up](dispatch-loop/README.md) separates placement from register effects and measures the active-frame change on both the original AVL bytecode and the packed-bitset traversal.
