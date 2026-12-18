# Distribution in Nervous

M33 carries a named-node session over an authenticated byte stream. The supported 9front endpoint uses a persistent `aux/listen1` on zombie, a pinned host key on limb and pinned client keys on zombie. SSH requires hybrid ML-KEM768/X25519 key exchange and uses classical RSA for identity. Configure the expected node name at each end. Direct TCP node sessions still assume trusted peers. [Connect two nodes](../milestones/33-authenticated-streams.md#connect-an-actor-service) · [Deploy the listener](../man/1/nvssh-accept)

[Named-node RPC](actor-services.md#named-node-calls) uses `node.call(session, name, request, timeout)` on an existing stream. One deadline covers lookup and reply. A private channel isolates late replies. Calls never reconnect or replay automatically.

A lost stream sends `noconnection` to monitors of the old proxies. The same client actor can open a new stream and look up each service again. Each incoming connection launches its own backend VM. Applications that need state across connections must provide it. [Reconnect regression](../milestones/33-authenticated-streams.md#deploy-a-persistent-endpoint-on-zombie)

The [supervised counter](actor-services.md#a-durable-distributed-counter) replays a journal on zombie. After a lost write reply, limb can restart, recover the pending ID and amount from its local outbox and retry on a fresh session. The stored receipt prevents a second increment. After [retirement](actor-services.md#retiring-acknowledged-operations), a persistent per-client sequence cutoff rejects old requests.

M27 adds atomic lookup and monitoring of a remote actor. A watch survives an individual channel failure and stays bound to the original actor across service replacement. [Process monitor API and regression](../milestones/27-process-monitors.md)

M25 and M26 share one bidirectional connection between a pair of named nodes. A per-host mapper locates the node, and its registry resolves service names to monitored actor proxies. [Node sessions](../milestones/25-node-sessions.md) · [Starting and using the mapper](../milestones/26-node-mapper.md)

## Implemented on 9front

M24 exposes a remote actor through a local proxy. Send with `peer ! value` and monitor the proxy to distinguish a reported actor exit from loss of contact. The wire identity combines an endpoint with a random export incarnation. [API and wire contract](../milestones/24-distributed-messaging.md)

The earlier prime example uses an application-specific protocol. The prime pool connects independent VMs using a versioned TCP request for a numeric range and a reply containing its count. The coordinator takes up to eight configured endpoints, holds one connection per active worker and assigns each one range at a time. If a worker disappears before its reply arrives, another worker can repeat the range. This is safe for prime counting because repeating the computation has no external effect. A job that updates a file or invokes an external service would need its own way to recognize a retry. [Protocol](../milestones/21-worker-pool.md) · [Recovery](../milestones/23-configurable-pool.md)

With one scheduler per VM and chunks of 1,000 candidates, counting through 250,000 took a median 1.999 seconds with one worker and 1.541 seconds with two on the measured arm64/amd64 LAN. In the separate M23 recovery run, an arm64 worker completed the interrupted amd64 worker's assignment and the coordinator returned the correct total. [M22 timings](../bench/runs/m22-persistent-connections/lan-summary.md) · [M23 LAN journals](../bench/runs/m23-configurable-pool/lan-proof.txt)

Open design questions include forwarding arbitrary PIDs and network process migration. [Open questions](questions.md#later) · [Original distribution proposal](history/distribution.md)
