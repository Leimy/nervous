# M11 — First-class fault reasons

Complete on 9front/arm64. [D091](../docs/decisions.md) defines the representation. A caller can retain the atom for a fault, compare it to an ordinary Nervous atom and inspect it after the originating execution and scheduler have been freed.

## Fault producers and ownership

- Interpreter instructions cover arithmetic, binary and tuple operations, invalid constants and targets, and boundary copies. Reservation failures and failed GC retries reach the same terminal path in `lib/exec.c`. Guard rejection returns to its failure continuation before publishing a reason.
- Bytecode `fail` names an interned module atom. Its full identity survives bounded CLI formatting. Built-in fault atoms use immutable storage outside the dynamic atom budget, including when allocation has already failed.
- Host callbacks cover process context, spawn and send limits, mailbox state, timeout validation and output errors. An embedding may pre-intern its own reason name. An unknown callback diagnostic retains its text and carries the atom `host_error`.
- In the standalone VM, `nvexecutereason` returns an optional reason alongside the existing result and diagnostic. Startup faults and reduction exhaustion also supply reasons. Configuration errors, normal return and explicit exit leave the fault output empty. Existing wrappers retain their signatures.
- On scheduled execution, `faultreason` belongs to the interpreter outcome. The scheduler copies it to `lastfaultreason` and independently to `rootfaultreason` for a faulting root. Failure to copy an explicit root exit during reporting also sets its root fault atom. Machine stops and scheduler protocol errors keep their existing error channel.

## Guest acceptance

From the project root run `mk tests && rc tests/run.rc`. The full checkpoint command is `rc tests/checkpoint.rc`. [Raw acceptance results](../bench/runs/m11-acceptance/summary.txt) include normal, stress-inline and stress-offload suites, shard smoke and benchmark logs.

- The scheduler test faults the root with a 179-byte module atom, reaps it, then faults another process with a different reason. It checks both values, frees the scheduler, compares the standalone result, and reinitializes the scheduler with empty fault fields. It also checks reduction exhaustion and a successful call after a fault.
- The automatic-memory test forces a real collector allocation to fail while servicing a reservation. It inspects the `out_of_memory` atom after freeing the execution and before restoring the allocator. A separate heap-budget case checks `system_limit`.
- The CLI regression runs root match failure, atom and nested-tuple exits, and child isolation at one, two and four schedulers in each of the three GC modes. All pass.
- The small benchmark comparison reported zero count changes across six shapes and 12 timing flags against T01. The M10 acceptance checkpoint also recorded 12. These captures do not isolate M11 timing effects.

M12 subsequently added local monitors using D091 fault atoms. Links and catch remain future work.
