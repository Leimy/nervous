# M43 · Collection and line callbacks on limb

Before register entry on 9front/arm64, the Warehouse bulk fold won all 12 matched trials in
each mode. Keeping the old reader and changing the loop to a callback
made the median slightly slower. The big remaining cost is a tiny
callback repeated in a tight loop.

## Measurements

Each cell is the median of 12 runs on one scheduler. The last three
columns give counts per run. The interpreter and JIT-enabled binary
agreed on reductions and collections in every case. Native reductions
come from the JIT loop counter. [All 264 samples](library.tsv)

| Entry | Stock ms | JIT ms | Reductions | Collections | Native reductions |
|---|---:|---:|---:|---:|---:|
| Inline sum | 17 | 3 | 11,570,466 | 5 | 11,471,202 |
| Direct helper | 48 | 37 | 16,813,346 | 5 | 32,727 |
| Named callback | 99 | 111.5 | 19,962,661 | 158 | 32,727 |
| Capturing callback | 103 | 115 | 19,962,666 | 209 | 32,727 |
| Map iterator | 208.5 | 187.5 | 44,077,602 | 230 | 32,727 |
| Map fold | 179 | 215 | 33,590,818 | 144 | 32,727 |
| Bulk cursor by hand | 54 | 47 | 6,820,887 | 1,157 | 785,826 |
| Bulk line fold | 65 | 59 | 8,000,558 | 1,409 | 785,700 |
| Warehouse original reader loop | 98 | 83 | 10,540,653 | 6,659 | 2,268,533 |
| Warehouse fold, reader actor | 101 | 86 | 10,851,985 | 10,755 | 2,252,179 |
| Warehouse fold, bulk cursor | 72 | 65 | 8,688,580 | 1,354 | 1,053,896 |

## What the comparisons tell us

- **Lists.** Each run builds 1 through 4,096 once and visits them 256
  times. All variants add three times each element to a running sum.
  The direct helper isolates a static call from inline arithmetic. The
  named fold takes 2.06 times the direct helper median in the interpreter
  and 3.01 times with JIT enabled. The closure captures the multiplier
  once. Its further cost is small in time, though it adds 51 collections.
  The inline loop runs about 99% of its reductions natively. The named
  fold runs about 0.16% natively. With a 1 ms display resolution the
  3 ms measurement is coarse.
- **Maps.** Both variants build the same AVL map and sum its values in
  ascending key order. The fold saves 86 collections and about 10.5
  million reductions. Its median improves in the interpreter and regresses
  with JIT enabled. Both paths show the same small native count. These
  data alone cannot separate executable layout, JIT probes and call costs.
- **Input.** Both line-count paths read the same 65,536 four-byte rows
  with a bulk cursor. Folding costs 12 ms extra with JIT enabled. In
  [Warehouse](../../../examples/sprawling_warehouse.nv), 8,192 copies
  of `acc = acc + 1` exercise the real parser and Part One evaluator.
  Comparing the two actor variants isolates the loop rewrite. Comparing
  the two folds changes the input strategy, including the read size and
  actor messaging. Combined, the bulk fold cuts the original median by
  26.5% stock and 21.7% with JIT enabled. Interactive streams still have
  the actor API.

These measurements predate the verified register entry for function
values. [Follow-up on limb](../m43-calls/README.md) separates register entry
from guarded inlining. [Zombie](../m43-calls/amd64/README.md) exercises
the same library with the AMD64 fallback.

## Reproduce

Run in the checkout on limb with the [JIT prerequisites](../../../tools/jit/README.md).
For the original timings, build the executors at `9a18e936f5a3` and run
them with the library and benchmark files from this checkout.
The optional argument supplies only the old application source. The
runner compiles every case against the same current library. It derives
the actor-fold control by replacing the bulk source with an opened
reader and closing it after the fold.

```rc
mk jit
git/fs
old=`{git/query -p 9a18e936f5a3c144356c9141f2e64d76dc872093}
mkdir -p /tmp/nervous
rc bench/library.rc $old/tree/examples/sprawling_warehouse.nv >/tmp/nervous/library-$pid.tsv
```

Without the argument the [driver](../../library.rc) runs the eight
[standalone cases](../../library.nv). It compiles once to saved bytecode,
reverses case order and binary order on alternate trials, and verifies
6,444,023,808 for each collection run, 65,536 lines and final location
10,218. Each launch uses `-p 1 -s -X`. The JIT binary runs with
`nervous_loopjit=1` and `nervous_avljit=1`. Scheduler wall time includes
input construction or reading, GC and any JIT compilation during the
run. Process launch, source compilation and bytecode loading are excluded.
