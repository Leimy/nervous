# Build an executable with native list loops

`mk native` produces `./nervous-native`. Select one or more complete Nervous programs as source (`.nv`) or saved bytecode (`.nvb`). The build compiler identifies eligible recursive list loops and emits C. The 9front C compiler links that C into the executable. `mk`, `mk install` and `./nervous` continue to use the ordinary executor.

## Build for limb from the Mac

Put `vzrun` and `vzput.sh` on your Mac PATH, or set `VZRUN` and `VZPUT` to their absolute paths. With the project checked out on the guest, run these commands on the Mac:

```sh
export PATH="$HOME/srcs/9vz/vzrun:$HOME/srcs/gcc-9front/scripts:$PATH"
vzrun 'cd /usr/dave/work/nervous && cat tools/native/build-limb.sh' > /tmp/build-nervous-native.sh
sh /tmp/build-nervous-native.sh /usr/dave/work/nervous examples/foggy_forest.nv bench/sonar-list.nv
```

Limb's stock compiler resolves imports with `-L lib` and verifies the complete module. The wrapper runs the checkout's Python 3 generator on the Mac, then invokes `mk native` on limb. Python is a build-time dependency. To use a different library directory, compile with your usual `-L` and pass the resulting `.nvb`. Run the output with ordinary Nervous flags in guest rc:

```rc
cd /usr/dave/work/nervous
./nervous-native -p 1 -s -I -L lib -r examples/foggy_forest.nv part2 <input
./nervous-native -p 1 -s -r bench/sonar-list.nv main
./nervous -c bench/sonar-list.nv > /tmp/sonar-list.nvb
./nervous-native -p 1 -s -X /tmp/sonar-list.nvb main
```

The `stats: native loops` line reports batches and completed iterations across schedulers. Source and saved bytecode have the same eligibility. A verified module with different constants, functions or instructions runs under the interpreter. Rebuild with the new selection to accelerate it. A module can contribute zero loops.

## Limb results

On limb, resuming budget-limited native iterations at the next scheduler dispatch brought whole Forest from 37.02 to 22.12 ms. All 865,270 tree pairs now execute in generated code. The program still charges 36,254,659 reductions. The matched median saving was 14.88 ms across 24 paired runs. [Budget-resume measurements and replay](../../bench/runs/native-loops/budget-resume/README.md)

On zombie (9front/amd64), the native Forest solve fell from **82.84 ms to 49.54 ms**, a **1.67×** paired median speedup. Its full suite, reduction oracle and single-scheduler fairness checks passed. [Amd64 verification and timings](../../bench/runs/native-loops/budget-resume/amd64/README.md)

### Initial native build

With one scheduler, the median of ten paired saved-bytecode runs was 244 ms for stock Forest and 37 ms for the native build, including reading the puzzle input. Both returned 1,242 squares and charged 36,254,659 reductions. The native build completed 831,892 iterations in its compiled loops. Stock and native Sonar returned 262,144 and 264,192 at 21,460,514 reductions. Their displayed medians were 123 ms and 8 ms, with 500,079 native iterations. The launcher's wall timer truncates to whole milliseconds, which is material for the short Sonar run. [Individual trials](../../bench/runs/native-loops/limb.txt)

Zombie’s integrated amd64 build also passed the full suite and native checks. It sped up whole Forest by 6.5× and Sonar by about 14× against stock. On the same physical M5, limb’s native Forest and Sonar took about 4.7× and 1.5× native Erlang’s time respectively. [Two-host verification, Erlang reference and replay](../../bench/runs/native-loops/amd64/README.md)

## Other build environments

On arm64 or amd64 9front with Python 3.7 or later available, run the full build in the checkout. Give multiple inputs in one quoted mk assignment. `NATIVEPYTHON` can name the local Python executable.

```rc
mk native 'NATIVESRC=examples/foggy_forest.nv bench/sonar-list.nv'
```

For a split build without the 9vz wrapper, produce one verified image per program using `rc tools/native/bytecode.rc path/to/program.nv` on 9front. On the build host, run `python3 tools/native/generate.py -o loops.c forest.nvb sonar.nvb` from the matching source revision. Transfer the C file to 9front and run `mk native 'NATIVEPACK=/tmp/loops.c'`. The C file is a build artifact that can be regenerated whenever the inputs or compiler change.

## How the runtime uses a loop

The loader verifies the module first, then compares its complete image to the prelinked tables. A matching list-test backedge can enter a generated leaf from ordinary dispatch. The leaf carries arguments in locals, checks term representation and bounds, and commits only complete iterations within the remaining reduction budget. When the next iteration exceeds the remaining reductions but fits a fresh slice, the actor yields at its loop header. It retains the arguments and traversal-work remainder from completed iterations. The scheduler can run another actor and retry the saved header on its next dispatch. Only completed work is charged. An iteration too expensive for the full grant can progress instruction by instruction. Unsupported paths also continue in ordinary dispatch. A pending collector request, forced collection, or explicit heap or work limit also returns control to the interpreter. The stock bytecode format and calling convention apply throughout. Regenerate previously emitted C packs for native ABI 3. [Generator](generate.py) · [Runtime entry](../../lib/native.c)

## Reproduce the regression

On the Mac, add the existing competing-actor fixture and request the build and focused checks:

```sh
sh /tmp/build-nervous-native.sh --check /usr/dave/work/nervous \
    examples/foggy_forest.nv bench/sonar-list.nv tests/process/list_terms.nv
```

The equivalent guest target is `mk native-check` with the same `NATIVESRC` or `NATIVEPACK`. It checks Forest and Sonar from source and saved bytecode, changes a helper while retaining its name, runs constrained executions, and checks a competing actor on one scheduler. A differential test compares PCs, registers, roots and reduction charges at 24 budget boundaries. It also exercises a zero-commit decline, eight resumes across moving GC, one-reduction slices and forced GC. [CLI regression](../../tests/native/run.rc) · [Differential test](../../tests/native/oracle.c)

The differential test also checks every opcode, including those absent
from the selected programs. It recompiles the pack with `NV_NATIVE_CHECK`
to expose the generator's names and operand counts indexed by C opcode.
It compares these with `nvdisasm` and reads the synthetic image back with
`nvread`. The test never executes that image. Regenerate older C packs
before running `mk native-check` so they include the test table.

The generator must read a complete image even when it compiles just
one loop. Hashmap and deadline instructions can appear elsewhere in
the program and run in the interpreter. To exercise both sets of
instructions in a pack, append `tests/process/hashmap.nv` and
`tests/service/pool.nv` to the command above.

To run the ordinary suite against the native CLI in a private namespace:

```rc
mk tests && @{rfork n; bind nervous-native nervous && rc tests/run.rc}
```

The full ordinary suite passed on limb using both the stock and native launchers. The native checks passed all 24 budget boundaries and handled 49 forced collector requests. A separate rebuild selecting only the arithmetic example produced zero native iterations on Sonar and preserved its answer. `mk clean` removes both executables and their object files.

## Checked grid reads in source packs

Both native build routes first compile each selected source to ordinary verified
bytecode. They ask the native loop generator which functions it recognizes,
then compile the source again with those functions excluded from grid-read
specialization. The pack accepts the second image only if all original
generated leaves, including their metadata and inlined helper code, still
match. The compiler specializes eligible three-argument bytegrid.get calls
against the linked helper definitions. Guard failures call the original
helper, including for row-backed grids and short storage.

The native launcher recognizes the original image from source or saved
bytecode, applies the selected function bodies before execution, and verifies
the result. Use nervous-native -L lib -c examples/soft_serve.nv to export the
selected bytecode for another executor. Saved modules supplied directly to
the pack builder retain their bytecode. The ordinary compiler emits its usual
image. Regenerate C registries for native ABI 3.

Include examples/soft_serve.nv alongside the Forest, Sonar and fairness inputs
when running the native checks to exercise automatic selection, saved-image
replay and repeated loading. Forest preserves corners and tilted and
specializes scan. Soft Serve specializes tile even though it has no prelinked
loop.

[ARM64 acceptance measurements and individual trials](../../bench/runs/native-loops/checked-grid/README.md)

When a checked bytegrid.get result feeds a recognized ok-pattern match,
the successful flat-grid read supplies the byte directly to its arm.
A literal-byte arm may precede the general byte arm. The compiler keeps
the result tuple when the arm can observe it or the continuation is
unsupported. Bounds and representation failures still take the library path.

Direct-byte matching reduced Day 9 launch-to-exit time by 4.0–4.4% on limb
and 2.7–2.9% on zombie. [Paired measurements](../../bench/runs/native-loops/direct-byte/README.md)
