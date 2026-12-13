# Forest with register allocation and checked reads

One scheduler, 24 measured rounds after a warmup. Median milliseconds
include input reading, grid construction and search. Limb ran 9front
ARM64 in a VM. The Mac ran native Erlang/OTP 29 with the BEAM JIT.
All three Nervous modes used identical ordinary saved bytecode.

| Entry | Answer | JIT off | Previous tagged JIT | New JIT | Erlang |
|---|---:|---:|---:|---:|---:|
| main | 327 | 13.518 | 13.711 | 3.059 | 0.360 |
| part2 | 1242 | 124.535 | 103.300 | 17.542 | 7.476 |

The new JIT won all 24 rounds against both controls on each part. Compared
with the previous JIT it closed 79.8% and 89.5% of the elapsed-time gap to
Erlang, using (previous - new) / (previous - Erlang). Against JIT off the
figures are 79.5% and 91.4%. The remaining ratios are 8.50 and 2.35.
The measurements include platform and I/O differences.

| Entry | Native / total reductions | Collections off / new | Dispatches off / new |
|---|---:|---:|---:|
| main | 1674703 / 2015493 | 166 / 130 | 2344 / 2326 |
| part2 | 32012013 / 34194560 | 258 / 138 | 34573 / 34509 |

Total reductions matched throughout. Removing temporary allocations
reduces GC requests, which can also reduce scheduler dispatches.
Native reductions measure accounted work rather than elapsed time.

## Reproduction

Use the [timer and input from the original comparison](../README.md#method).
Build the timed launcher once before this change as prior and again
as nervous-jit. Use a fresh directory with both binaries and series.rc.
Put forest.in and the ordinary compiled forest.nvb in the parent directory.
Run rc series.rc. It cycles through all six mode orders four times after
warmup. Save trials as limb.tsv. The columns are round, entry, mode,
answer, ns, dispatches, reductions, collections, sites, batches and
native reductions. The previous tagged JIT uses mode before. Both off
and on use the new binary.

Run the [unchanged Erlang reference](../transfer.erl) with +S 1:1 as in
the original comparison. Save its output as mac.tsv. Run python3 summary.py
to check answers, reductions, activity and order, then print the ratios.
