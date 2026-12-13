# Foggy Forest Part Two on limb, 2026-12-12

The [17.54 ms run](../registers/README.md) reproduced at 17.53 ms.
The main cost is finishing a pair in the interpreter when the generated
loop runs out of budget. A scratch experiment yielding at the last
committed header and resuming natively took 6.65 ms. Native Mac Erlang
took 7.46 ms in a fresh run. This is a measurement of one search.
The installed runtime has no such resumption path.

## Time breakdown

The instrumented control took 17.65 ms. Median phase times and approximate
differences of sampled intervals give this breakdown.

| Work | ms | How measured |
|---|---:|---|
| Input, lines and grid construction | 0.95 | Call to bytegrid.read through return |
| Generated loop code | 2.86 | Sampled calls through the published function pointer |
| Loop entry, guards, snapshot, accounting and compilation | 0.48 | 3.33 ms in nvlooprun less 2.86 ms in generated code |
| Remaining executor work | 12.07 | 15.40 ms in nvexecrun less 3.33 ms in nvlooprun |
| Outside executor during search | 1.30 | 16.70 ms search less 15.40 ms in nvexecrun |

The last row includes scheduler and GC time. Setup outside the grid and
search took a few microseconds. Separate medians, sparse sampling and
probe costs limit precision. Loop compilation inside the search took about
0.027 ms. The executor residual includes ordinary interpreted work as
well as fallbacks. The controls below test where that time goes.

## What happens at a slice boundary

The generated code speculates through one pair and checks the work charge
before committing its backedge. An insufficient grant rolls back to the
previous header. Ordinary execution can start that pair with the remaining
grant, then continue it in the interpreter until another backedge. The
normal control hit 33401 such budget exits in tilted. Even though 93.6%
of reductions were native, the remaining instructions were expensive.

| Scratch mode | Median ms | Dispatches | Native reductions |
|---|---:|---:|---:|
| 20 Record budget exits and keep existing behavior | 17.711 | 34509 | 32012013 |
| 21 Yield at that header and resume generated code | 6.652 | 35505 | 33989285 |
| 23 Yield at that header and restart in the interpreter | 20.165 | 35519 | 31935115 |
| 22 Mode 21 without queue round trips on ordinary yields | 5.492 | 712 | 33989285 |

Mode 21 won 32/32 against mode 20. Median paired saving was 11.08 ms
(middle half 10.88 to 11.12). It also beat the timer-only binary in
32/32 rounds (10.75 ms median paired saving). The 1000-reduction cap
and ordinary queue were retained. Each of 34412 pauses resumed and
committed native work, leaving about 29 reductions unused per pause.
GC fell from 138 to 125 collections. The saving includes those effects.
All measured arms returned 1242 and charged 34194560 reductions.

The scratch build gave the six budget checks in this exact tilted leaf a
distinct exit. It recorded the reason in an unused snapshot word. On a
budget exit it could yield with the already committed registers and PC,
then offer the next grant directly to the same compiled loop without
charging the previous recur twice. The diagnostic tracked a single
pending actor and asserted the expected frame, PC and grant. It cannot
be enabled in a normal build. A general implementation needs per-actor
state, GC-safe re-entry, tiny-grant progress, guard fallback and fairness
tests. Early yield changes observable dispatch boundaries. Check that
policy explicitly before adoption.

## Controls

In phase.tsv, mode 0 is instrumented execution. Mode 1 repeatedly calls
nvexecrun on ordinary yields for the running actor after grid construction,
keeping the 1000-reduction slices. This saved 1.75 ms paired. Modes 2 and
3 use a 32000-reduction search grant with and without queue round trips,
respectively (4.88 and 4.82 ms). These diagnostic controls change scheduling
and do not establish fairness. Modes 4, 5 and 6 time the executor, emitted
leaf and enclosing loop routine separately. Resume.tsv repeats modes 0,
1 and 2 alongside the budget-exit experiment. The base arm in both series
only adds the wall timer.

In move.tsv, mode 10 uses the unchanged 259-word tilted leaf. Each variant
required an exact emitted-code match and relocated branches. Mode 11 drops
the one spill with no reload. Mode 12 coalesces tail and coordinate copies
and redundant count moves. Mode 16 defers the two snapshot stores to leaf
exit, updating the two live registers only after each successful charge.
Mode 13 combines all three. It saved 0.041 ms paired (middle half -0.071
to +0.147), too small to separate reliably from noise. Mode 17 replaces
the spill and eliminated moves with NOPs to retain layout. Mode 15 hoists
two invariant integer tests and reuses the checked list header. Mode 14
combines those guard changes with mode 13 and saved 0.197 ms paired.
These deltas estimate removable traffic, not the latency of every load or
move. They overlap the phase timings and should not be added to them.

## Samples

The [input, timer and Erlang harness](../README.md#method) match the
previous comparison. One scheduler, ordinary saved bytecode, AVL JIT off,
loop JIT on, fresh process per limb trial, native OTP 29 JIT with +S 1:1
on the Mac. Saved bytecode SHA-1 7e92c28327cad5d60882ebe22658da360a3a3ff8.
The input was open at timer start. The comparison includes platform and
I/O differences. Each limb series rotated eight modes in balanced order.
Round zero is warmup. Run python3 report.py to check the data and print
medians and paired differences.

The TSV files use whitespace separators. Limb columns are round, mode,
sampling offset, answer, ns, dispatches, reductions, GC count, committed
batches and native reductions. Instrumented rows continue with total,
startup, grid, setup, search and search loop compilation ticks, search
dispatches, extra direct executor calls, collection events, sampled
dispatches, loop offers, commits, leaf calls, sampled loop or leaf calls,
executor ticks, reserved zero, leaf ticks and wrapper ticks. Resume rows
append budget exits, resumed exits, native resumes with progress and
remaining whole reductions. Mac columns are round, entry, answer and ns.

The phase clock was ARM64 cycles (CNTVCT_EL0), checked against nsec at
24 MHz. Search starts at the tail call to forest. Sparse timers sample
one call in eight after this point. Each eight-round block covers all
offsets. Sum the sampled ticks over each block and take the median of
the three block estimates. Phase and intervention estimates use different
builds and have different observer costs.
