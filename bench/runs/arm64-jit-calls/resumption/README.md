# Resuming standalone ARM64 loops on limb

One scheduler, one warmup round, 24 measured rounds, medians in ms.
The previous JIT already supported register allocation and checked grid
reads. Resume adds early yield and native re-entry. Choose enables
two-argument comparison helpers with early yielding disabled. Both
is the integrated build. The last column is native macOS Erlang/OTP 29
with the BEAM JIT and +S 1:1.

| Job | Previous | Resume | Choose | Both | Erlang |
|---|---:|---:|---:|---:|---:|
| Forest main | 3.153 | 2.609 | 3.152 | 2.633 | 0.368 |
| Forest part2 | 17.903 | 6.704 | 17.949 | 6.806 | 7.445 |
| Sonar list | 56.695 | 57.750 | 5.161 | 2.716 | 5.256 |

Both beat the previous JIT in all 24 rounds of every job. Forest Part
Two improved 2.63x. Its median paired saving was 11.09 ms. The middle
half of savings ranged from 10.98 to 11.26 ms. The resume-only build
was slightly faster on both Forest entries. Inlining unlocked Sonar's
list scan, which previously charged zero native reductions. Resumption
saved a further 2.44 ms paired over inlining alone, for a combined 20.88x
speedup over the previous build.

| Job | Answer | Reductions, all modes | Native, both | Pauses / resumes |
|---|---|---:|---:|---:|
| Forest main | 327 | 2015493 | 1758066 | 1561 / 1561 |
| Forest part2 | 1242 | 34194560 | 33987904 | 34787 / 34787 |
| Sonar list | 262144, 264192 | 17279517 | 17166240 | 17303 / 17303 |

The early yield changes dispatch boundaries. Forest Part Two went from
34509 to 35500 dispatches and 138 to 125 collections. The grant ceiling
stayed at 1000 reductions. The Mac median was higher on Part Two and
Sonar. Forest Part One still took 7.16x the Mac time on limb. These
measurements cover these specific programs in different environments.

## Method

Start in a fresh scratch directory. Pass the absolute paths of the
[previous version](../transfer/registers/README.md) and the integrated
tree to rc build.rc, in that order. It creates a run subdirectory
and copies the previous sources there for the four builds. It brackets
nvmachinerun with nsec and produces four timed launchers. The intermediate
builds use source edits specific to these revisions. The script expects
the previous version to have the register allocator and grid matcher.

Use the normal compiler with -L lib -c examples/foggy_forest.nv and
-c bench/sonar-list.nv. Place the resulting forest.nvb and sonar.nvb,
plus the Forest input named input, one directory above the four
launchers. From run, use rc ../series.rc and save trials
as limb.tsv. Input and bytecode SHA-1 values follow.

- input 175c67530eaec99dc01a07505d768d4e6a7bfb01
- forest.nvb 7e92c28327cad5d60882ebe22658da360a3a3ff8
- sonar.nvb 540590b30237fbbc7c49efb86ce74ccb6bdb0195

Run the [existing Forest harness](../transfer/transfer.erl) and sonar_ref.erl
on the Mac with the same input saved as forest.in. Compile both with erlc,
then run `erl +S 1:1 -noshell -s transfer run -s sonar_ref run -s init stop`
and save stdout as mac.tsv. Forest includes reading the open input,
building the grid and searching. Sonar includes generating 512 readings
and scanning the list 1024 times for both totals. VM startup and module
compilation are excluded. Erlang uses a fresh monitored process per trial.

Run python3 report.py here. The limb data columns are round, job, mode,
ns, dispatches, reductions, collections, sites, batches, native reductions,
pauses and successful resumes. The harness requires the exact answer
before recording a row. The Mac columns are round, job, answer and ns.
Round zero is warmup. The four modes each occupy each position six times.
