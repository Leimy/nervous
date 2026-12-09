# Foggy Forest after M31: limb versus native Mac Erlang

On the same 141×141 flat grid, the committed Nervous solver took **336.81 ms** on arm64 limb, against **7.12 ms** for the matched Erlang implementation on native macOS (47.3×). The largest incremental difference appeared when checking whether a side fits on the map. A scratch Nervous source rewrite that exposed direct conditional branches saved 16.0% on the full solver. The production compiler and example were unchanged.

## Where the difference appeared

| Search through this stage | Result | Nervous median ms | OTP median ms | Difference ms |
|---|---:|---:|---:|---:|
| Enumerate earlier trees for each tree | 865,270 pairs | 63.43 | 2.17 | 61.26 |
| Apply the geometric bounds | 184,875 candidates | 207.62 | 4.79 | 202.83 |
| Require the first extra tree | 13,425 candidates | 317.85 | 7.03 | 310.82 |
| Require both extra trees | 1,242 squares | 336.81 | 7.12 | 329.69 |

Within matched blocks, adding bounds cost 144.22 ms on limb and 2.64 ms on OTP. Adding the first corner cost 109.69 and 2.19 ms; adding the final corner cost 18.48 and 0.07 ms. These differences compare separately compiled programs; changes to generated code and GC contribute. In particular, the small last OTP increment is a noisy estimate. [Analysis](analysis.txt) · [Limb trials](limb.trials) · [OTP trials](otp.trials)

Both programs scan the flat row-major binary in order, store earlier trees in a chain of triples, and rotate the same side in the same direction. Each checks the first extra corner before attempting the second. The full search makes 19,881 scan reads plus 184,875 first and 13,425 second probes, or 218,181 grid lookups. An untimed Erlang call counter verified the total and 865,270 pair visits. The full Nervous module matches the SHA-1 of the M31 module with the same measured lookup count. [Work check](work-check.txt) · [Module hashes](hashes) · [M31 profiles](../limb/buckets)

## Compiler and representation controls on limb

* Replacing the compound bounds condition with nested integer tests preserved evaluation order and the call to `bytegrid.height`. It cut the bounds-only median from 212.46 to 152.00 ms (28.33% paired), and the full solver from 343.06 to 287.74 ms (16.00% paired). Each won all eight blocks. The listing changes from comparisons producing truth atoms and subsequent atom tests to `testgt`, `testge`, and `testlt` directly. [Bytecode excerpt](branches.txt) · [Branch trials](branches)
* Passing the already-available height through the existing argument slot in the bounds-only variant saved 21.32 ms (10.29%, 10/10). This was a separate comparison.
* Two full-solver controls used the same flat-only corner helper with the same coordinate checks and byte extraction. One returned a tagged byte which its caller compared with a tagged tree byte; the other returned the tree predicate directly. The predicate saved 17.42 ms (5.27%, 10/10). This captures result construction, comparison and associated dispatch and GC together. [Lookup and height trials](probes)

A general next experiment is compiling short-circuit boolean expressions used as conditions directly to branches. The nested-if result estimates its opportunity on this solver. General lowering also has to preserve failure on non-boolean operands, evaluation order and skipped right-hand sides. These diagnostic savings were measured separately.

## Arithmetic cross-check

At 249,999 candidates the current Nervous executable ran the original prime-count module in **29.62 ms** versus **28.93 ms** on Erlang. The parity-only control took **10.40 ms** versus **1.57 ms**. All guest runs returned the expected result with zero managed collections. Both saved modules match the historical control hashes, and the native side ran the original benchmark source. [Limb controls](limb.controls) · [OTP controls](otp.controls) · [Original control study](../../runs/register-calls/reentry/README.md)

## Timing and reproduction

The runner alternated which runtime ran first across 16 blocks. Each stage occupied each timing position four times per runtime. Each runtime warmed all stages before each measured block. The Mac ran native arm64 Erlang/OTP 29.1.2 JIT with `+S 1:1`, using a fresh actor per sample; limb ran native 9front arm64 with one scheduler, inline GC and the default counted loops. Each timed forest invocation began with the immutable grid already present. The scratch Nervous launcher passes it as the root argument before timing `nvmachinerun`; the OTP timer brackets the root search call inside the actor. Outer process startup, compilation, input reading and grid construction are excluded. The full ratio was 47.07× for limb-first blocks and 47.24× for OTP-first blocks. This experiment compares the two deployed stacks and cannot separately assign costs to the interpreter, JIT, OS and virtualization.

1. Use commit `ff1f300c21bee494f10ec2148819392d795533a1` on limb. In fresh host scratch run `python3 make_stages.py /path/to/foggy_forest.nv /path/to/forest.erl.in`. The three shortened stages and the full stage are emitted in both languages. Flatten the input to `forest.bin` by joining the 141 rows without separators. Check its hash against the manifest; keep personal input in scratch.
2. Build the historical prime module with revision `06250a32d95173af7006f9937774a95d9a5c4ef9` from `examples/prime_pool.nv` with `-L lib`. Save it as `stock.nvb`. Run the existing [parity generator](../../runs/register-calls/attribution/per-candidate/prepare.py) beside that file. Use `stock.nvb` and `called.nvb` as `prime.nvb` and `parity.nvb`.
3. In guest scratch place the four .nv files, the two arithmetic modules, `forest.bin`, `setup.rc`, and `block.rc`. Run `rc setup.rc /usr/dave/work/nervous` against the built tree. The launcher change exists only in scratch.
4. Compile the four generated Erlang files, `native_runner.erl`, and the existing [frame_bench.erl](../../runs/register-calls/reentry/frame_bench.erl) into a native scratch directory containing `forest.bin`. Run `python3 compare.py GUEST_RUN_DIR NATIVE_RUN_DIR FRESH_OUTPUT_DIR` on the Mac. For the untimed call counter run `erl +S 1:1 -noshell -eval 'native_runner:verify(),halt().'` in the native directory. Arithmetic uses 24 measured blocks and a discarded warmup on each runtime.
5. Run `diagnostics.py` and `branches.py` beside the generated Nervous sources, copy their extra .nv files and both rc probe scripts to guest scratch, and run `rc probes.rc /usr/dave/work/nervous` followed by `rc branches.rc /usr/dave/work/nervous`. Collect the resulting `probes` and `branches` next to the four primary trial files. Run `python3 audit.py` beside them to reproduce the summary. [Stage generator](make_stages.py) · [Erlang implementation](forest.erl.in) · [Native timer](native_runner.erl) · [Audit script](audit.py)
