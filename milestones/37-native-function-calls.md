# M37 Native function calls

## ARM64 integration

The opt-in loop JIT on ARM64 now supports direct leaf calls and a
caller whose child uses inlined checked grid reads. The compiler
retains the VM fallback and the scheduler's original budget. See
[usage and controls](../tools/jit/README.md#direct-calls-on-arm64).

[Integrated timings and reproduction](../bench/runs/m37-integrated/README.md)

On limb, warm Forest Part One fell from 703 to 486 us and the mixed
encoder from 647 to 573 us. The call-heavy fixture fell from 156 to
78 us. The full suite, JIT checks and direct-call grant tests passed.
The earlier scratch studies below used M36 at revision `91bf767`.
Use that source baseline to reproduce their patch-based builds.

## First measurements on limb

[Profile and reproduction](../bench/runs/m37-profile/README.md)

On one ARM64 scheduler, warming the loop JIT reduced median time from
309 to 150 us on `through_fair` and from 969 to 642 us on Forest Part
One in the first interleaved series. Timed compilation accounted for
53 and 99 us of the first runs. In both series the primary shared
opportunity was frame setup and transitions into and out of native loops.
Collection was also substantial on the call benchmark. A slower replay
confirmed the ranking. Absolute timings varied even for the stock control.

## First direct call and return on ARM64

[Scratch patch, tests and measurements](../bench/runs/m37-direct/README.md)

The prototype links an already published leaf to a caller with a checked
constructor path back to its loop header. It committed 919 of 1,000
calls directly when warm. Median time fell from 150 to 75 us, closing
68% of the warm gap with native Mac Erlang. A separate rebuild confirmed
the result. Forest made no direct calls and showed no consistent change.

The full suite and JIT checks passed on limb. A further 1,256 grants
matched the interpreter through moving GC and resumption. Reductions
and peer progress held. That first measurement used only the scratch build.

## Nested grid helpers on ARM64

[Scratch patch, checks and both runs](../bench/runs/m37-nested/README.md)

The second prototype lets a compiled caller reach a later-published
child with inlined checked grid reads. Warm Forest Part One committed
1,255 direct calls. Median time fell from 710 to 495 us, closing 75%
of the gap to native Mac Erlang (424 us). A fresh build confirmed 706
to 492 us. Cold time fell from 1,031 to 810 us. Warm calls stayed near
77 us. The full suite, 221,648 JIT boundaries, the original leaf checks
and 4,480 additional moving-GC grants passed on limb.

## Replay and peer latency on limb

[Measurement and reproduction](../bench/runs/m37-replay/README.md)

Skipping the 485 known discards in warm Forest saved a paired median
6.69 us across 432 pairs, about 1.4%. With a second CPU-bound actor
on the same scheduler, the original nested emitter reduced ready-queue
wait p95 from 625 to 208 ns and p99 from 875 to 292 ns relative to
leaf calls alone. Removing replay showed no clear p99 benefit.

## Transfer to a second caller

[Run-length encoder, tests and measurements](../bench/runs/m37-spans/README.md)

The same scratch patches cut warm encoding time by 12% on mixed
runs and 54% on four-pixel runs. The longer helper stopped completing
directly at the 32-pixel test point. Timed answers and reductions,
10,240 moving-GC comparisons, interleaved actors and the spawned
peer check passed. This is evidence for the checked-grid call shape.

## AMD64 fallback

Zombie passed the full suite and JIT checks. Forcing both switches
left direct completions and retries at zero with ordinary JIT batches
active. Answers and total reductions matched. [Matched trials](../bench/runs/m37-amd64/README.md)
found a cold slowdown of about 1% on Forest and 0.6% on mixed spans.
Warm Forest showed no clear change.

## Open work

Isolate the AMD64 cold slowdown. Native linking on AMD64 and arbitrary
call chains remain out of scope for this integration. Long grid children
can repeatedly exceed the available grant. Consider a way to avoid
speculation where attempts consistently fail.
