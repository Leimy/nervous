# M40 Paired register calls

Completed on limb and zombie. Paired calls require the experimental ARM64 loop JIT.

## Initial profile

Started on limb at M39 revision 8450f9cb. The [profile and replay
scripts](../bench/runs/m40-panel/README.md) measure a warm actor
running five reports, including allocation, collection, scheduler
turns and the transitions between generated code and the interpreter.
The ordinary executable remains unchanged.

The worker took 146.41 us on limb and 46.34 us in native Mac OTP 29.
Generated code accounted for about 37 us in separate probes. The
outer function still prepares 720 register calls and 1468 moves.
Grouping moves alone saved about 8 us in scratch. The initial heap
sweep changed where calls ran short of budget and whether a helper
stayed direct. A larger heap did not consistently help.

## Acceptance

The [compiler](../tools/jit/README.md#paired-register-calls) joins eligible
producer and consumer calls. It stages arguments in the live caller,
checks available space and restores incomplete calls as normal frames.
The 1,000-reduction turn and the five-entry selector remain in place.

Limb passed the full ordinary and JIT-enabled suites and `mk jit-check`.
The grant test compared live frames with the interpreter through both
callees, including 266 moving collections per child setting. A second
runnable actor replied during the job. AMD64 does not generate these
blocks. Zombie passed both suites and the JIT checks with zero paired
entries, zero selector caches and 252 moving collections per child
setting. [AMD64 fallback and timing](../bench/runs/m40-calls/amd64/README.md)

[Matched timings, controls and raw samples](../bench/runs/m40-calls/README.md)

On limb, warm five-report time fell from 140.98 to 95.36 us. Cold startup
and long reports cost more. Mixed service throughput changed by
less than 1%. Treat this as a gain for repeated calls.
