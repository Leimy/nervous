# Experimental ARM64 AVL lookup JIT

From the project root on 9front:

```rc
mk jit
nervous_avljit=1 ./nervous-jit -s -p 1 -L lib -r tests/jit/boxed.nv main
mk jit-check
```

The example prints 1920 on stdout. On the supported configuration, stderr includes a line beginning with `stats: AVL JIT` and positive site and descent counts. A site is a verified lookup loop with published ARM64 code. A descent advances one tree edge in that code. The switch applies only to that rc command. Leave it unset or set it to 0 to interpret the same program. Source and saved bytecode use the same scheduled executor, for example:

```rc
./nervous -L lib -c tests/jit/boxed.nv >/tmp/boxed.nvb
nervous_avljit=1 ./nervous-jit -s -p 1 -X /tmp/boxed.nvb main
```

## Where it runs

The regular build and install produce the standard interpreter. On ARM64 the separate `nervous-jit` executable requires all of the following before it publishes code:

- The environment value `nervous_avljit=1`.
- One Nervous scheduler and the tested disposable kernel exposing the direct kernel device `#c/jitprobe` with its `jitlab1` response. A kernel with only the segflush correction still uses the interpreter.
- A hot verified bytecode shape matching the two-child lookup recurrence. No function name selects it.

Other architectures build an interpreter-only `nervous-jit`. On ARM64, zero sites and zero descents mean that execution stayed interpreted. Tracing, forced GC and finite work limits bypass the native walk. Boxed keys, tuple mismatches, hits, misses and short remaining budgets return control to the interpreter. Ordinary GC and scheduler yields see the committed VM registers and the original reduction charge.

The disposable kernel supports executable segment publication through segflush. The code mapping remains writable and is treated as immutable once published. This experimental target neither builds nor installs a kernel. The optional prelinked build remains available separately via `mk native`.

## Verification

`mk jit-check` compares the stock interpreter and both settings of the optional executable using identical saved bytecode. It checks integer-key hits and misses, boxed keys, forced collections, reduction counts, single-scheduler peer progress during a deep traversal, and fallback with two schedulers. On an eligible guest it requires positive native activity; on an ordinary ARM64 guest it requires zero. The annotated ARM64 template is in `walk.s`. The emitter specializes its tuple field offsets after validating the instruction sequence.
