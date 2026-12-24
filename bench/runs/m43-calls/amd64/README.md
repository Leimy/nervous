# M43 callback fallback on zombie

On 9front/amd64 the interpreter can pass explicit arguments and captures
in registers. The [single-scheduler loop JIT](../../../../tools/jit/README.md#guarded-callbacks)
still needs the interpreter for these leaf calls. The AMD64 backend
returns zero from `nvjitcanlink`. The [ARM64 measurements](../README.md)
also include native leaf inlining.

Both full suites passed 555 checks each, first with the interpreter and
then with the loop and AVL JITs enabled. All 132 AMD64 JIT checks passed.
This includes overlapping arguments in a tail call, a short grant after
GC, moving captures, changes of function and environment, peer progress,
arithmetic fallback and forced collection.

## Matched calls

[All 480 samples](calls.tsv) use one scheduler and identical saved
bytecode. Each cell shows the median of 12 runs. Timings are milliseconds.
The last column gives interpreter collections before and after register
entry. The two new JIT columns toggle `nervous_callbackjit` off and on
in the same executable. They exercise the same fallback on AMD64.

| Workload | Old interpreter | Registers | Old JIT | Callback flag off | Callback flag on | GC before / after |
|---|---:|---:|---:|---:|---:|---:|
| Handwritten list loop | 304 | 311.5 | 53 | 54 | 53 | 5 / 5 |
| Direct helper | 1,005 | 1,014.5 | 841 | 846 | 859.5 | 5 / 5 |
| Named fold | 2,007.5 | 1,144 | 2,282 | 1,462.5 | 1,476.5 | 1,234 / 9 |
| Capturing fold | 2,133 | 1,239.5 | 2,362 | 1,556.5 | 1,529 | 1,644 / 11 |
| Map iterator | 470.5 | 500 | 456.5 | 482 | 451 | 230 / 230 |
| Map fold | 418 | 313.5 | 503 | 448 | 395.5 | 144 / 31 |
| Explicit line loop | 117 | 118.5 | 111 | 112.5 | 112 | 1,157 / 1,157 |
| Line fold | 142.5 | 145 | 139 | 137.5 | 138.5 | 1,409 / 1,281 |

Named and capturing folds over 8,388,608 elements sped up by
1.75x and 1.72x in the interpreter, and by
1.55x and 1.54x in the JIT build. The
map fold took 25.0% less time in the interpreter and
21.4% less with the JIT.

The named fold, capturing fold and map fold won all 12 matched pairs
in each build. Both list callbacks still ran faster under the new
interpreter than under the new JIT. All 288 JIT runs reported native
work, with zero callback sites. For either list callback the only
native work was 32,727 setup reductions out of roughly 159 million.
The two JIT settings had identical reduction, dispatch, collection and
native work counts for each case. Reductions and answers matched across
all five configurations.

There were small losses in several controls. The handwritten loop took
2.5% longer in the interpreter, the direct helper took 2.2% longer with
the JIT and the line fold was close to flat. The map iterator took 6.3%
longer in the interpreter. Even the two settings of the *same* new JIT
gave map fold medians of 448 and 395.5 ms.

## Checking the map controls

[Sixteen extra pairs per case](controls.tsv) ran each workload in
isolation with balanced order. The interpreter iterator medians went
from 476 to 483 ms (+1.5%). The new binary won seven pairs. Both
executors used 44,077,602 reductions and 230 collections, with 44,179
and 44,180 dispatches respectively. For the map fold both JIT settings
gave 401 ms, 33,590,818 reductions, 33,607 dispatches and 31 collections.
The larger timing differences did not repeat. These trials cannot
exclude a small interpreter regression.

## Library and application run

[All 264 samples](library.tsv) repeat the [library workloads](../../m43-library/README.md)
using the new runtime. This shorter list case has 1,048,576 visits.
The map and line workloads are the same size as in the first table.
The Warehouse cases process 8,192 copies of `acc = acc + 1`.

| Workload | Interpreter ms | JIT ms | Interpreter GC | JIT GC | Reductions |
|---|---:|---:|---:|---:|---:|
| Handwritten list loop | 40 | 7 | 5 | 5 | 11,570,466 |
| Direct helper | 124.5 | 107 | 5 | 5 | 16,813,346 |
| Named fold | 139 | 176 | 5 | 5 | 19,962,661 |
| Capturing fold | 148.5 | 185 | 5 | 5 | 19,962,666 |
| Map iterator | 488.5 | 457.5 | 230 | 230 | 44,077,602 |
| Map fold | 313 | 402.5 | 31 | 31 | 33,590,818 |
| Explicit line loop | 119 | 111.5 | 1,157 | 1,157 | 6,820,887 |
| Line fold | 145 | 138 | 1,281 | 1,281 | 8,000,558 |
| Warehouse, original reader | 208 | 186.5 | 6,659 | 6,659 | 10,540,653 |
| Warehouse, actor fold | 214 | 191 | 10,754 | 10,754 | 10,851,985 |
| Warehouse, bulk fold | 159.5 | 153 | 1,331 | 1,331 | 8,688,580 |

The bulk Warehouse fold took 23.3% less time than
the original actor loop in the interpreter and 18.0%
less with the JIT. Compare the two actor rows to isolate the effect
of using a fold. The bulk variant also changes input strategy.

## Reproduce

Use a separate checkout at `9a18e936f5a3` for the baseline executables
and original Warehouse source. Build it with `mk jit` on the same
9front/amd64 host. Run from the new tree, with the old checkout at
`../old`.

```rc
mk tests
mk jit-check
rc tests/run.rc
rc bench/runs/m43-calls/run.rc ../old >calls.tsv
rc bench/library.rc ../old/examples/sprawling_warehouse.nv >library.tsv
rc bench/runs/m43-calls/amd64/controls.rc ../old >controls.tsv
```

The [matched driver](../run.rc) compiles the same [source](../../../library.nv)
with both executors, rejects a differing image and checks answers and
reduction counts. Limb also produced that same image. Both main drivers
reverse case and mode order on even trials. The [control driver](controls.rc)
runs two modes at a time. Times include construction
or reading, GC and any compilation during execution. They exclude
launch, source compilation and bytecode loading.
