# M42 Native macOS runner

The [Darwin port](../platform/darwin/README.md) runs saved bytecode
compiled on 9front. The [first comparison](../bench/runs/m42-darwin/README.md)
covers arithmetic, prime-count, both parts of Foggy Forest and local
actor rings with one scheduler.

Clang builds the existing loader, verifier, executor, copying collector,
process table and scheduler. The native entry point supplies integer
arguments and an optional regular-file input capability. Plan9port
provides the C and buffered I/O interfaces. There is no OS thread per
actor. The scheduler runs on the caller and performs GC inline.
The 32-bit PID generation limit now follows the tagged layout on
both 32-bit and 64-bit unsigned long hosts.

## Validation

The [smoke tests](../tests/darwin/check.sh) passed in the optimized
build and with Clang AddressSanitizer and UndefinedBehaviorSanitizer.
They cover malformed and invalid bytecode, overflow, boxed integers,
floats, monitored child exit, deadlines, deadlock, GC stress, ring
traffic, repeated input and rejected capabilities.

Limb built the shared changes with 7c. Its unmodified regression run
stopped at counter-both. The immediate /srv board check raced with
cleanup on both the existing M41 binary and the new one. The full
suite passed in a scratch tree allowing up to 180 ms for boards to
disappear before the existing assertions in counter-client.rc and
counter-restart.rc. No repository regression timeout was changed.

## Apple Silicon JIT

The [opt-in build](../platform/darwin/README.md#arm64-jit) uses the
shared ARM64 emitter and substitutes Darwin memory publication.
The [Mac checks](../tests/darwin/jit.sh) passed optimized and under
Clang AddressSanitizer and UndefinedBehaviorSanitizer. They compare
cold and warm answers, sends and reductions with the interpreter,
check peer progress, allocation, GC, nested calls, child suspension,
paired calls, boxed keys, binary bounds and stress fallback. The
pressure fixture published 25 loops, hit the 512-attempt limit and
still admitted a late AVL site. A clean `mk jit-check` passed on limb
with the shared emitter change.

The [same-host comparison](../bench/runs/m42-jit/README.md) measures
both binaries and separates enabling compilation from the cost of
building JIT support into the executor.

## Rejected sites

The executor skips probes once a function has used its compilation
attempt without publishing code. It can follow a plain register call
or return in the fast interpreter when no native continuation, growth
or GC handling is needed. The [matched comparison](../bench/runs/m42-probes/README.md)
includes runs with compilation disabled in both executables.
The optimized and sanitizer Mac checks and limb's `mk jit-check` passed.
The checksum regression checks fallback, actor progress and exact frame
state over 2,336 scheduler boundaries and 176 moving collections.
The full JIT-enabled suite stopped twice at counter-both on unmodified
limb tests. Both generations finished and their journals matched.
It passed with the same scratch-only 180 ms cleanup allowance described
above. One board required a single 10 ms retry. Repository counter tests
are unchanged.

## AMD64 verification

[Zombie](../bench/runs/m42-probes/amd64/README.md) passed the ordinary
and JIT-enabled suites and `mk jit-check` with the unmodified tests.
With 6c and one scheduler, warm prime-count to one million fell from
410.401 to 307.743 ms, winning all 20 matched blocks without publishing
a site. Both Forest parts retained five sites at 1.622 and 13.166 ms.

## Open

Before adding multiple schedulers, replace synchronous file reads with
asynchronous completion, add native wakeups, and verify cancellation,
GC ownership, deadline races and shutdown. No network or driver capability
is granted by the current Mac launcher.
