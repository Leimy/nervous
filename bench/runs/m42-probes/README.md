# Prime-count and JIT checks on Apple Silicon

## Diagnosis

A million-candidate run returned 78,498, charged 496,964,366 reductions,
dispatched 496,956 times and collected zero times. All five configurations
agreed. No prime-count run published a native site. The verified divisor
loop still uses the C search path.

In the saved image, `count` makes 999,999 register calls to `prime`.
The callee loads two constants before the loop. Its recur goes to
PC 5 retaining four slots. Native register entry and the call-chain
compiler look for a recur to PC 3 retaining just the two arguments.
The standalone loop also contains a remainder operation that the
emitter cannot lower. The pre-change JIT caches failed attempts, yet
the executor still calls into the JIT at every call, entry, return and
backedge to learn that there is no code to run.

Separate diagnostic builds counted function entries during one task
with a fresh module. Timing builds omit the counters.

| JIT function | Before | After |
|---|---:|---:|
| nvloopcall | 999,999 | 64 |
| nvloopentry | 999,999 | 1 |
| nvloopafter | 999,999 | 64 |
| nvloopready | 1,963,718 | 0 |
| nvlooprun | 1,963,718 | 129 |
| Total | 6,927,433 | 258 |

Both versions made four compilation attempts. In a separate diagnostic
executable, suppressing just the return check moved the median from
103.9 to 97.6 ms. Suppressing both backedge checks gave 98.3 ms.
Suppressing all five gave 87.7 ms. These experiments only skipped work
on this zero-site image. The timings overlap and cannot be added.
The JIT-disabled build also pays for dispatch through a larger executor.
The off control includes code layout, branches and calls into disabled
hooks. It does not isolate any one of those costs.

## Change

A byte per function in the JIT site allocation records which probes
are still useful. Compilation remains subject to the existing guards.
A one-shot rejection retires the corresponding probe. Budget, GC and
runtime type failures leave future attempts available. Published call
chains and paired returns have independent bits. Shutdown drops the
table with the module's sites. No actor, term or bytecode format changes.

The fast interpreter can now stay in its dispatch loop across ordinary
register calls that fit the existing frame stack and across plain returns.
Calls that need growth, collection, limit checks or native dispatch
still go through the general executor. A return to a potential native
continuation does too. Each call and return costs one reduction.
The new checksum test compares frames against a traced interpreter
at 2,336 boundaries, including single reductions and 176 moving
collections. It also runs a competing actor with ordinary, GC stress
and heap-limited execution on limb.

## Matched warm medians in milliseconds

| Workload | Stock | Old off | Old on | New off | New on | Matched old on / new on |
|---|---:|---:|---:|---:|---:|---:|
| Prime-count 1M | 86.679 | 100.724 | 112.314 | 84.618 | 87.501 | 1.287x |
| Prime-count 250k | 17.907 | 20.997 | 23.838 | 16.656 | 17.468 | 1.389x |
| Forest 1 | 5.814 | 5.753 | 0.274 | 5.533 | 0.272 | 1.017x |
| Forest 2 | 68.731 | 72.456 | 4.512 | 67.650 | 4.560 | 1.000x |
| Arithmetic 7M | 5.172 | 5.161 | 5.361 | 5.216 | 5.229 | 1.038x |
| Eight rings | 58.998 | 59.395 | 60.487 | 59.340 | 60.053 | 1.019x |

The Mac varied in speed across blocks. Compare the builds within each
block, especially when relating these runs to the [original 82 vs 104 ms
result](../m42-jit/README.md). For prime-count to one million, the old
binary cost 12.16 ms more than stock with its switches off. Turning them
on added 11.11 ms. Median differences are independent and need not add
exactly. The new enabled build saved 24.29 ms against the old one and
won all 20 blocks. Its median ratio to the interpreter was 0.990.
Treat that as parity. First-task medians were 87.282 ms stock, 110.657
ms old on and 88.106 ms new on.

Both Forest parts retained all five sites. Each block charged 8,655,814
native reductions on Part One and 169,421,446 on Part Two, identical
before and after. Part Two split the blocks ten each. The new JIT was
about 21x and 15x as fast as stock on the two parts respectively.
All 3,000 answers matched.

Apple Silicon Mac, Clang 21 at -O2, one scheduler, inline collection and
1,000 reductions per slice. Each block runs the standalone interpreter
and both JIT executables with compilation off and on. Two passes each use ten balanced
blocks, giving each build two turns at each position per pass. Each process loads
one saved image and starts five fresh schedulers. The first run warms
the JIT. The table pools the other 80 samples per configuration.
The matched column uses the median of 20 ratios of four-trial block
medians. [First pass](mac.tsv) and [repeat](repeat.tsv) include trial zero. Sites, batches and native reductions are
five-run totals repeated for each row of the block.

## 9front cross-check

[Zombie on AMD64](amd64/README.md) ran the same saved images and grid
with 6c builds. The prime-count gain carried over and both Forest parts
kept all five compiled sites.

## Repeat

Keep the preceding M42 JIT executable before rebuilding. The original
M42 port and this follow-up can be in the same working tree. Use the
[Mac instructions](../../../platform/darwin/README.md#arm64-jit) to
export the saved images and the private grid.

```sh
python3 bench/m42/probes.py build/darwin/nv-darwin /path/to/old/nv-darwin-jit \
    build/darwin/nv-darwin-jit cases cases/forest.txt --seed 42 > mac.tsv
python3 bench/m42/probes.py build/darwin/nv-darwin /path/to/old/nv-darwin-jit \
    build/darwin/nv-darwin-jit cases cases/forest.txt --seed 43 > repeat.tsv
```

The [driver](../../m42/probes.py) checks answers, sends, reductions,
dispatches, collections and native activity before reporting results.
