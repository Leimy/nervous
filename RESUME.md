# Nervous handoff

M29 is complete. On limb, use `/usr/dave/nervous-jobs` to inspect prior jobs and set `nqhost` to zombie’s reachable CPU address for new runs. [Queue commands and two-host results](milestones/29-build-queue.md)

M28 demonstrates local one-for-one supervision with a remote observer. [Experiment and regression](milestones/28-local-supervision.md)

M27 adds atomic lookup and monitoring of a remote actor. A watch survives an individual channel failure and stays bound to the original actor across service replacement. [Process monitor API and regression](milestones/27-process-monitors.md)

M25 and M26 share one bidirectional connection between a pair of named nodes. A per-host mapper locates the node, and its registry resolves service names to monitored actor proxies. [Node sessions](milestones/25-node-sessions.md) · [Starting and using the mapper](milestones/26-node-mapper.md)

The full guest regression suite passed in normal and inline-GC modes. One offloaded-GC run stopped in the supervised TCP test with a collector still outstanding. The full offload rerun passed. The first run and its server diagnostic are retained. [Verification record](bench/runs/m25-m26-nodes/results.txt)

M24 adds explicitly connected remote actors. The arm64/amd64 regression distinguishes loss of contact from actor exit and rejects an old identity after a same-address restart. [API, limits and regression](milestones/24-distributed-messaging.md)

M23 is installed. The pool regressions and mixed-architecture LAN recovery passed. Full checkpoint acceptance is open. [M23 verification](milestones/23-configurable-pool.md#verification)

## Resume at the TCP frame-expiry failure

In the M20 supervised TCP test, three connections stall during frame assembly while a fourth stays active. The probe expected only the active connection's original worker to remain at 2.6 seconds. All four were still present. Moving the observation clock to the first partial write reproduced the failure, and that experiment was reverted. [Failed checkpoint](bench/runs/m23-configurable-pool/summary.txt) · [Attempt logs](bench/runs/m23-configurable-pool/initial-attempts.txt)

Trace the first partial write, deadline delivery, socket close and native worker exit for each connection. Those timestamps should distinguish late expiry from delayed cleanup. After resolving the cause, rerun the full checkpoint from the guest project root with `rc tests/checkpoint.rc`. [Current state](docs/CURRENT-STATE.md) · [Pool regression guide](tests/README.md#tcp-worker-pool)

