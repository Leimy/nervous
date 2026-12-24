# M43 callback execution on limb

One 9front/arm64 scheduler, 12 matched trials per cell, 480 fresh
processes. The [driver](run.rc) runs the same [library program](../../library.nv)
with five executor configurations. Times are medians of the VM wall
statistic in milliseconds, including input construction and JIT warmup.
[Raw samples](results.tsv) · [AMD64 inlining](amd64-inline/README.md) · [Earlier AMD64 fallback and Warehouse](amd64/README.md)

| Workload | Interpreter before | Registers | JIT before | JIT with registers | JIT with inlining |
|---|---:|---:|---:|---:|---:|
| List, arithmetic in the loop | 133 | 137 | 21 | 21 | 21 |
| List, direct helper | 371.5 | 367 | 298.5 | 314.5 | 18 |
| List, named function | 788.5 | 421 | 890 | 527 | 21 |
| List, captured factor | 816 | 431.5 | 905.5 | 544.5 | 21 |
| Map iterator | 203 | 209 | 185.5 | 186 | 187 |
| Map fold | 175.5 | 137.5 | 212.5 | 169 | 169 |
| Lines, explicit loop | 53 | 55 | 48 | 49 | 49 |
| Lines, fold | 65 | 66 | 60 | 59 | 59 |

For the same 8,388,608 list visits, register entry alone sped up the
named fold by 1.9x and the capturing fold by 1.9x in the interpreter.
Inside the opt-in loop JIT, enabling guarded inlining on top of register
entry gave another 25.1x and 25.9x respectively. Relative to the
previous JIT these folds ran 42.4x and 43.1x faster. These callbacks
compute a multiply and an addition. The handwritten loop gives a
reference for the cost of the traversal and arithmetic.

| Workload | Old GC | Register GC | Inline JIT GC | Inline JIT native reductions | All reductions |
|---|---:|---:|---:|---:|---:|
| List, arithmetic in the loop | 5 | 5 | 5 | 91,326,992 | 92,330,530 |
| List, direct helper | 5 | 5 | 5 | 134,252,231 | 134,273,570 |
| List, named function | 1,234 | 9 | 5 | 159,418,418 | 159,468,069 |
| List, captured factor | 1,644 | 11 | 5 | 159,418,418 | 159,468,074 |
| Map iterator | 230 | 230 | 230 | 32,727 | 44,077,602 |
| Map fold | 144 | 31 | 31 | 32,727 | 33,590,818 |
| Lines, explicit loop | 1,157 | 1,157 | 1,157 | 785,826 | 6,820,887 |
| Lines, fold | 1,409 | 1,281 | 1,281 | 786,078 | 8,000,558 |

The first three count columns are median collections per run. The
last two are native loop work and total work in the final configuration.
Native reductions include setup. Only the two arithmetic folds published
callback sites. All five configurations agreed on the answer and
total reductions for every entry. Separate invocations of a function
can still use tuple dispatch near the end of a scheduler slice.

A direct helper and a callback can share a leaf body. When only the
indirect call used this compiler path, the direct control still ran its
loop through dispatch. In an exploratory run its JIT median went from
290 to 330.5 ms. The final compiler also handles a verified direct
target in a tagged loop. It needs no identity guard and uses the
original, shorter `callregs` charge. The direct row in the table shows
a 16.6x speedup over the earlier JIT. The `regsjit` column
disables both kinds of leaf inlining.

The map traversal calls itself recursively for the left subtree, then
applies the callback and recurs into the right subtree. It kept the
full improvement with leaf inlining disabled. The line counter has a
binary pattern and includes the full cost of reading and splitting lines.
Neither workload published an inlined callback.

The [JIT guide](../../../tools/jit/README.md#guarded-callbacks)
lists the current restrictions.

Across all 12 pairs, the new JIT beat the old one for the direct
helper, both list callbacks and the map fold. Both list callbacks
finished at the handwritten median, about 2.50 ns per element, with
99.97% of reductions in generated loops. The line fold changed by
only 1 ms with the JIT, winning four pairs. The handwritten list and
map iterator controls each slowed by about 3% in the interpreter.
The explicit line loop rose from 53 to 55 ms there. These runs do
not isolate the cause of the control regressions.

## Reproduce

Build the earlier executors with `mk jit` at `9a18e936f5a3` and pass
the directory containing both binaries as the sole argument. Run from
the new checkout on a fixed ARM64 kernel suitable for the [optional
JIT](../../../tools/jit/README.md). Both compilers use the current
library files and must produce identical bytecode before timing starts.

```rc
mk jit
rc bench/runs/m43-calls/run.rc /path/to/old >results.tsv
```

The driver reverses workload and mode order on even trials. The TSV
labels are `old`, `regs`, `oldjit`, `regsjit` and `native` in table
order. The last two use the same executable with `nervous_callbackjit`
set to 0 and 1. Both JITs enable loop and AVL compilation.

- Lists traverse 4,096 elements 2,048 times, expecting 51,552,190,464.
- Maps visit 4,096 bindings 256 times, expecting 6,444,023,808.
- Line readers consume 65,536 copies of `log` followed by a newline.

The list workload runs eight times as many passes as the [earlier
library measurements](../m43-library/README.md) for better resolution.
Compare columns within this run.
