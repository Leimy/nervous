# Distribution in Nervous

M27 adds atomic lookup and monitoring of a remote actor. A watch survives an individual channel failure and stays bound to the original actor across service replacement. [Process monitor API and regression](../milestones/27-process-monitors.md)

M25 and M26 share one bidirectional connection between a pair of named nodes. A per-host mapper locates the node, and its registry resolves service names to monitored actor proxies. [Node sessions](../milestones/25-node-sessions.md) · [Starting and using the mapper](../milestones/26-node-mapper.md)

## Implemented on 9front

M24 exposes a remote actor through a local proxy. Send with `peer ! value` and monitor the proxy to distinguish a reported actor exit from loss of contact. The wire identity combines an endpoint with a random export incarnation. [API and wire contract](../milestones/24-distributed-messaging.md)

The earlier prime example uses an application-specific protocol. The prime pool connects independent VMs using a versioned TCP request for a numeric range and a reply containing its count. The coordinator takes up to eight configured endpoints, holds one connection per active worker and assigns each one range at a time. If a worker disappears before its reply arrives, another worker can repeat the range. This is safe for prime counting because repeating the computation has no external effect. A job that updates a file or invokes an external service would need its own way to recognize a retry. [Protocol](../milestones/21-worker-pool.md) · [Recovery](../milestones/23-configurable-pool.md)

With one scheduler per VM and chunks of 1,000 candidates, counting through 250,000 took a median 1.999 seconds with one worker and 1.541 seconds with two on the measured arm64/amd64 LAN. In the separate M23 recovery run, an arm64 worker completed the interrupted amd64 worker's assignment and the coordinator returned the correct total. [M22 timings](../bench/runs/m22-persistent-connections/lan-summary.md) · [M23 LAN journals](../bench/runs/m23-configurable-pool/lan-proof.txt)

## Design notes for future work

Sections 40 and 41 below preserve the original design proposal. Forwarding arbitrary PID values, an unrestricted term codec and process migration remain future work. Section numbers refer to the original language design. [Design decisions](decisions.md)

## 40. Distribution

Local and remote messaging share the same syntax and semantics:

```text
pid ! message;
```

Wire representations must not expose local atom IDs, pointers, scheduler identity, or native struct layout.

Rolling upgrades are made practical by keeping dispatch exact (Section 4) and pushing payload evolution into map/record field extraction (Section 7); see "Decoding Is Not Dispatch" there for the full argument.

---

## 41. Process Migration Across Machines

Network process migration is not a v1 promise.

A suspended process is largely language-controlled state and may eventually be serializable.

External resources such as sockets, file descriptors, and OS handles are non-migratable capabilities unless explicitly recreated, renegotiated, delegated, or abandoned.

Stable PID identity across migration may eventually require forwarding or routing semantics.
