# How far the ARM64 call JIT carries over

Limb ran the normal verified prime_pool and foggy_forest modules with one
scheduler and the same experimental launcher, toggling nervous_loopjit.
The Mac ran native Erlang/OTP 29 JIT with +S 1:1. The table gives medians
in milliseconds after one warmup and 24 measured rounds. Limb alternated
off/on order in each pair. Each invocation checked the answer.

| Work | Answer | Off | On | Mac Erlang |
|---|---:|---:|---:|---:|
| count(2,250000,0) | 22044 | 28.025 | 29.070 | 29.802 |
| Forest main | 327 | 14.208 | 14.251 | 0.376 |
| Forest part2 | 1242 | 133.055 | 133.951 | 8.009 |

All JIT-enabled trials charged zero native reductions. The median paired
time changes were +3.78%, +0.16% and +0.95%, respectively. Prime already
entered the executor's divisor search. Both count and prime load constants
between argument unpacking and the loop header. The JIT call path requires
the header at register entry, and the loop emitter lacks rem.

An untimed diagnostic build logged the published function name. Forest
Part Two published forest at PC 10 with an integer-only entry guard. Its
first argument is a grid tuple, its binary is in register 2, and its earlier
trees form a list. The pair loop tilted starts by inspecting a list and
unpacking a coordinate tuple. Part One published no sites. A separate
read-and-build control that returned width times height took 3.508 ms on
limb and 0.046 ms on the Mac. These controls are independent runs.

## Method

In a scratch checkout, bracket nvmachinerun in cmd/nervous/main.c with
start = nsec() immediately before and fprint(2, "elapsed %lld\\n", nsec()-start)
immediately after. Build with mk jit. Compile the examples with
./nervous -L lib -c examples/prime_pool.nv >prime_pool.nvb and likewise
for foggy_forest. Put the Forest input at mac/forest.in and run rc series.rc
in fresh scratch. The input SHA-1 is 175c67530eaec99dc01a07505d768d4e6a7bfb01.

On the Mac put the same input at forest.in and run erlc transfer.erl then
erl +S 1:1 -noshell -s transfer run -s init stop. The reference uses the
prime-counted-loops trial division and the native-loops Erlang grid reader
and tilted search, with the current linear scan for Part Two and a per-row
tree list for Part One. Erlang times spawning a fresh monitored actor through
its exit. Both Forest measurements start with the input open and include
reading, grid construction and the search. Neither includes VM startup or
module compilation. Native macOS and virtualized 9front differ in file I/O
and runtime environment.

limb.tsv (series.rc output named trials) has space-separated round, entry,
switch, answer, ns, dispatches, reductions, collections, sites, batches,
native reductions, completed calls and suspended calls. mac.tsv has round,
entry, answer and ns. Round zero is warmup. Use python3 summary.py for
paired changes and medians.

## Tagged loops

The table above predates tagged registers. The following rerun used the
same input, timer, trial order, standard bytecode and one scheduler. It
includes reading and grid construction. Each median excludes round zero.

| Work | Answer | Off (ms) | On (ms) | Mac Erlang (ms) | On wins |
|---|---:|---:|---:|---:|---:|
| Forest main | 327 | 13.774 | 13.823 | 0.375 | 10/24 |
| Forest part2 | 1242 | 126.512 | 104.709 | 7.581 | 24/24 |

Part Two saved 21.80 ms by difference of medians. The median paired
saving was 21.93 ms (middle half 21.56 to 22.12 ms). That closes 18.3%
of the original elapsed-time gap, computed as (off - on) / (off - Erlang)
using the medians in this run. The ratio went from 16.69 to 13.81.
The two native sites charged 19037165 of 34194560 reductions (55.7%).
This measures accounted work, not the fraction of wall time in the JIT.
The path that checks grid cells still returns to the executor.

Part One changed by +0.17% in the median pair, with zero native work.
In an earlier trial admitting prefixes of five instructions, scan
crossed the native boundary 19850 times for 104190 reductions. Its two
guards and three moves before allocating call arguments gave a 1.42%
paired slowdown (13.736 to 13.934 ms, one win). Raising Minprefix to
eight avoided that cost. Part Two's paired saving held at 17.31% versus
17.44% in that earlier trial. Both modes had identical dispatch counts,
reductions and collections in each pair for each part.

To repeat, follow the method above and change the trial list in series.rc
from (count main part2) to (main part2). Save the fresh trials file as
tagged.limb. Run the unchanged Erlang harness as above, saving tagged.mac.
Run python3 summary.py --tagged from this directory. The earlier trial
used Minprefix = 5 and the same Mac reference. Its raw output is
short.limb, summarized with python3 summary.py --short.
