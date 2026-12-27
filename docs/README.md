# Documentation index

New to Nervous? [Build and run an example](../README.md#try-it). Returning to the project? [Resume from the latest acceptance](../RESUME.md).

[Build the macOS saved-bytecode runner](../platform/darwin/README.md) · [M42 interpreter](../bench/runs/m42-darwin/README.md) · [Apple Silicon JIT](../bench/runs/m42-jit/README.md)

## Normative

The numbered [design decisions](decisions.md) settle conflicts between contracts. Use the document for the interface you are changing.

| Interface | Contract |
|---|---|
| Values, matching, processes, monitors and I/O | [Language semantics](semantics.md) |
| Instructions, verification and execution | [Bytecode](bytecode.md) |
| Canonical source style | [Source format](format.md) |
| Byte formatting and device writes | [Formatted output](formatted-output.md) |
| Map, set and list callbacks, streaming folds, grids, deques and priority queues | [Collections](collections.md) |
| Local and named-node calls, replies and service lifetimes | [Actor services](actor-services.md) |
| Building on ARM64 and AMD64 | [Submit from limb](jobs.md#paired-builds-from-limb) · [Results](../bench/runs/m46-jobs/paired.md) |
| Keeping jobs running across disconnects | [Start a resident service](jobs.md#keeping-a-writer-online) · [Test the handoff](../milestones/46-resident-jobs.md) |
| Limiting durable jobs, setting worker deadlines and reconciling results | [Durable jobs](jobs.md) · [LAN check](../milestones/45-durable-jobs.md) |
| Admission limits, queue expiry and worker replacement | [Bounded workers](pool.md) · [Remote reservations](pool.md#distributed-admission) |
| Durable RPC and retrying an operation ID | [Distributed counter](actor-services.md#a-durable-distributed-counter) |
| Child readiness, shutdown and restart budgets | [One-for-one supervision](supervision.md) |
| Serving a flat 9P2000 file tree | [9P services](ninep.md) |

## Active operational

- [Handoff](../RESUME.md) for validation commands, host evidence and open work.
- [Status ledger](../STATUS.md) for milestones and assignments. [Coordination](../COORDINATION.md) defines ownership and handoff.
- [Open questions](questions.md) and [review findings](review-findings.md) for outstanding decisions and gate records.
- [Regression guide](../tests/README.md) and [benchmark guide](../bench/README.md) for fixtures and measurements.

## Active overview

- [How actors share a scheduler](reductions.md) explains reductions, dispatches, GC and the `-s` counters.
- [Accepted baseline](CURRENT-STATE.md) for shipped behavior and its evidence.
- [Architecture](architecture.md) and [scheduler lock map](sharding.md) for runtime design and ownership.
- [Distribution](distribution.md) for node sessions, discovery and remote actors.
- [Examples](../examples/README.md) and [command manual](../man/1/nervous) for running programs. The [loop and AVL JIT guide](../tools/jit/README.md) covers the experimental ARM64 and AMD64 builds.

## History

[Historical documents](history/README.md) collect original proposals, checkpoint journals and closed reviews. [Milestone records](../milestones/) retain their acceptance criteria and evidence.
