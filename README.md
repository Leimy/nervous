# Nervous

Nervous is a concurrent language and portable 64-bit virtual machine for 9front. Lightweight actors exchange messages, selectively receive them, and monitor each other. Actors can use files and TCP through device processes, supervise external C drivers, or exchange messages across named nodes.

## Try it

From the project root on 9front, build the interpreter with `mk nervous` if needed. Run the arithmetic example:

```rc
./nervous -r examples/arithmetic.nv main
```

It prints `51`. Start `./nervous -i` for an interactive actor shell. [REPL walkthrough](milestones/30-repl.md) · [Command manual](man/1/nervous) · [Runnable examples](examples/README.md)

Build your first [stateful actor service](docs/actor-services.md) with calls, casts, deadlines and monitored shutdown. [Runnable meter](examples/meter.nv)

For compute-heavy list traversals, the optional native build precompiles eligible loops in selected modules. [Build and run native loops](tools/native/README.md)

The [experimental JIT](tools/jit/README.md) supports ARM64 and AMD64. On 9front, check the ARM64 kernel prerequisite before running it or its tests.

On Apple Silicon, the experimental [macOS runner](platform/darwin/README.md) executes saved bytecode on a single scheduler with an [optional JIT](platform/darwin/README.md#arm64-jit). [Comparison with Erlang](bench/runs/m42-jit/README.md)

## Find your way

- **Resume development.** Start with the last verified runs, validation commands, and open work. [Handoff](RESUME.md)
- **Understand the system.** The documentation index leads to the language, bytecode, collections, distribution, and scheduler documents. [Documentation index](docs/README.md) · [Accepted baseline](docs/CURRENT-STATE.md)
- **Find the code.** `cmd/` holds the launcher and tools, `lib/` the compiler, runtime and Nervous modules, and `include/` the shared C interfaces. Regression drivers live in `tests/`. Measurements live in `bench/`. [Implementation map](STATUS.md#current-implementation-map)
- **Plan a change.** The ledger records milestone order and assignments. [Milestone ledger](STATUS.md#milestone-ledger) · [Coordination](COORDINATION.md) · [Contributing](CONTRIBUTING.md)
