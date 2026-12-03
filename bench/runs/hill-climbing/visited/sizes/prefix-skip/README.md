# Skipping discarded binary prefixes on limb

Recompiling a sized wildcard such as `<<_:offset/binary, byte:8, _/binary>>` emits `binskip`. The executor checks the subject, integer type and remaining length, then advances the match cursor. Named segments still use `binbinget` and copy the selected bytes. Existing saved modules retain their original instructions. [Bytecode semantics](../../../../../../docs/bytecode.md)

## Whole program

The previous production build ran the previous saved modules. The changed production build ran recompiled modules. Six matched blocks used every representation order, alternating which version ran first. Times below are milliseconds on limb, one scheduler. Savings are median within-block differences. Independent before/after medians need not subtract to exactly the paired saving.

| Grid | Visited set | Before | After | Paired time saved | Paired % saved |
|---|---|---:|---:|---:|---:|
| 128 × 128 | AVL | 568.04 | 575.71 | −5.91 | −1.04% |
| | Byte | 342.96 | 322.01 | 23.14 | 6.75% |
| | Packed | 288.76 | 281.06 | 7.32 | 2.54% |
| 256 × 256 | AVL | 2,527.07 | 2,568.98 | −44.26 | −1.76% |
| | Byte | 2,259.54 | 1,828.96 | 426.35 | 18.92% |
| | Packed | 1,378.97 | 1,289.58 | 87.23 | 6.36% |

Both dense representations improved in all six blocks at both sizes. The AVL version lost five of six at 128 and all six at 256. The packed bitset remains the fastest of the three. [128 trials](trials-128) · [256 trials](trials-256)

## Lookup and collection

A separate six matched blocks timed every solver-to-library call and each managed collection. Grid lookup includes the grid’s internal AVL row lookup. Visited lookup includes only the solver’s membership test. GC is excluded from both call timers. Entries are paired milliseconds saved. Negative entries mean longer elapsed time. These timings come from diagnostic builds, so they do not partition the production timing differences exactly.

| Grid | Visited set | Grid lookups | Visited lookups | GC | Fewer collections |
|---|---|---:|---:|---:|---:|
| 128 × 128 | AVL | 1.30 | 0.71 | 1.75 | 57 |
| | Byte | 0.41 | 17.30 | 10.12 | 560 |
| | Packed | −0.68 | 2.28 | 5.90 | 792 |
| 256 × 256 | AVL | 4.67 | 0.63 | 9.17 | 102 |
| | Byte | 7.17 | 179.59 | 269.98 | 9,994 |
| | Packed | 6.70 | 41.86 | 52.52 | 2,844 |

At 256 × 256 the byte set’s visited lookup median fell from 216.30 to 36.72 ms, and GC fell from 755.59 to 485.37 ms. The packed set’s corresponding medians fell from 136.97 to 94.86 ms and from 143.84 to 91.33 ms. Both dense membership functions skip a prefix. AVL membership works on tree nodes and the common grid library benefits independently. Inserts into the dense sets still bind left and right slices and rebuild the binary. [All instrumented times and counts](analysis.txt)

## Same-executor control

A further six matched blocks per size ran the original and recompiled saved modules on the same new production executor. At 128, recompilation saved a median paired 29.46 ms for the byte set, 10.35 ms for the packed set, and 3.04 ms for AVL. At 256 the dense sets saved 463.79 and 104.70 ms, winning all six pairs. AVL split the 256 pairs three apiece with a median paired saving of 3.70 ms. The whole-build AVL slowdown did not reproduce as a consistent penalty for recompiling AVL on the same executor. Its cause remains open. Absolute times varied between the two series, so compare within each pair. [128 control](control-128) · [256 control](control-256)

## Verification and reproduction

The aggregate limb suite passed, including the new source/saved-bytecode bounds cases and invalid-bytecode checks. The focused match also passed under forced inline and forced offloaded GC. The new executor ran the prior saved Hill Climbing modules. All measured runs returned `${254, 127}` or `${510, 255}` as appropriate. Each size and representation reproduced the input and full dequeue trace hashes from the previous study. The audit checked diagnostic call counts, including one insert per cell and 65,022 or 261,118 membership tests. [Suite record](validation.txt) · [Prior traversal study](../README.md) · [Module hashes before](before-modules.sha1) · [Module hashes after](after-modules.sha1)

Use an arm64 guest, a source tree at `06250a32d95173af7006f9937774a95d9a5c4ef9`, a tree with this change, and the benchmark studies. Run from a fresh scratch directory. In the example below `old` and `new` are the absolute source paths. The timed interval brackets `nvmachinerun` with the regular scheduler, inline GC, and the same file supplied via `-I`.

```rc
parent=$new/bench/runs/hill-climbing
sizes=$parent/visited/sizes
study=$sizes/prefix-skip
work=`{pwd}
rc $study/build.rc $old $new $parent $study || exit build
for(n in 128 256){
    rc $study/series.rc $n $work/before $work/after $sizes || exit run
    cp size-$n/trials trials-$n && cp size-$n/before.sha1 before-$n.sha1 &&
        cp size-$n/after.sha1 after-$n.sha1 || exit capture
}
mkdir control && @{cd control && rc $study/control.rc $work/before $work/after $sizes $study} || exit control
cp control/control-* .
```

Copy the resulting trials, control records and per-size hashes to a host with Python 3, then run `python3 audit.py` beside them. [Build](build.rc) · [Runner](series.rc) · [Control runner](control.rc) · [Audit](audit.py)
