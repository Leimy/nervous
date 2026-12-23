# Saved Nervous bytecode on macOS

This experimental runner uses Clang and a built Plan 9 from User Space
installation. Set `PLAN9` to its root. The tested host is Apple Silicon.
The normal 9front build still uses `mk` and needs no Mac libraries.

## From a 9vz guest

Run the following on the Mac from a copy of this script. Supply the
optional private Day 3 grid to reproduce the full comparison. The script
requires a fresh output directory and copies only the build subset and
fixtures. It runs the smoke tests and removes its temporary guest files.

```sh
export PLAN9="$HOME/srcs/plan9port"
sh platform/darwin/pull.sh /tmp/nv-mac-$$ /usr/dave/work/nervous/input
cd /tmp/nv-mac-$$
build/darwin/nv-darwin -s -X cases/rings.nvb run
build/darwin/nv-darwin -I -X cases/forest.nvb part2 < cases/forest.txt
python3 bench/m42/compare.py build/darwin/nv-darwin cases cases/forest.txt > trials.tsv
```

Override `NVROOT`, `VZRUN` and `VZGET` for different guest roots or
bridge locations. Only the comparison requires Erlang with its JIT and
Python 3. The Forest answer checks in the comparison use the original
private input. The smoke tests use a tiny generated grid.

## With separate checkouts

On 9front, run `mk nervous` and
`rc tests/darwin/save.rc /tmp/nv-cases-$pid` from the project root.
Transfer the resulting directory to the Mac as `cases`. From the same
revision on macOS, run the following commands.

```sh
make -f platform/darwin/Makefile PLAN9="$HOME/srcs/plan9port" CASES=cases check
build/darwin/nv-darwin -X cases/prime.nvb count 2 1000000 0
build/darwin/nv-darwin -s -n 5 -X cases/arithmetic.nvb main 1 70000000
```

Use `-X file entry [integer ...]` for verified saved code. A leading
`-I` supplies a regular file on stdin as the first actor argument. Reads
are synchronous and can stall the sole scheduler. No pipe or terminal
input, file service, external drivers, network, source parser, REPL
or offloaded collection is available. `-p 1` is the only supported
scheduler count. `-G` stresses inline collection. `-n` starts fresh
runtimes sharing one loaded module, rewinding any input between runs.
`-s` emits one timing and accounting record per run to stderr.

## ARM64 JIT

The default binary has no JIT. Use a fresh export for the extra headers
and test images. Run these commands from the exported directory with
`PLAN9` set as above.

```sh
make -f platform/darwin/Makefile CASES=cases jit-check
nervous_loopjit=1 nervous_avljit=1 build/darwin/nv-darwin-jit -s -n 2 -X cases/lookup.nvb deep
nervous_loopjit=1 build/darwin/nv-darwin-jit -s -n 5 -I -X cases/forest.nvb part2 < cases/forest.txt
python3 bench/m42/compare.py build/darwin/nv-darwin cases cases/forest.txt \
    --jit build/darwin/nv-darwin-jit > mac.tsv 2> summary.txt
```

Use `jit` to build just the second executable. Both switches default
to off in that binary. Set `nervous_loopjit=1` for loops and calls,
`nervous_avljit=1` for AVL lookup or both to share one arena.
The first example prints `${'ok, 3999}` twice and exercises both.
Look for nonzero batches in `stats: loop JIT` and descents in
`stats: AVL JIT`. The counters cover all runs. Fresh schedulers
reuse generated code for the same verified module with `-n`.
Trial zero includes on-demand compilation. `-G` forces interpreter
execution. The comparison checks that Forest actually used native code.

The Apple arm64 build uses the existing emitter. It requests one
96 KiB MAP_JIT region on first publication. The scheduler switches
its thread into write mode for the copy, restores execute mode and
invalidates the instruction cache before exposing the entry point.
Allocation failure or unavailable per-thread protection leaves sites
interpreted. The last release unmaps the arena. This path uses macOS
facilities throughout and has no 9front kernel dependency.

## Host integration

The port links lib9 and libbio for formatting, allocation, locks and
buffered bytecode I/O. The existing VM verifies each module during
scheduler initialization. It dispatches actors via `nvschedstep` with
the usual 1,000 reductions, monitors, mailbox delivery and copying GC.
A monotonic clock drives deadlines. The runner grants no port capability.
The 9front process-based scheduler, device helpers and asynchronous
timer service remain on 9front. A future concurrent Mac backend needs
real host waits and I/O completion handling before adding workers.
