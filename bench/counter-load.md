# Journaled counter load benchmark

This workload asks how many replies a client receives, how long a scheduled request waits, and whether a counter restarting on a shared node connection delays another counter. Run it from the built Nervous checkout on the ARM guest. Each command requires a new results directory.

```rc
rc bench/counter-load.rc /tmp/nervous-counter-local 150 480 3
rc bench/counter-load.rc /tmp/nervous-counter-lan 150 480 3 192.168.1.6
```

The arguments are aggregate requests per second, requests per trial (a multiple of eight), repetitions and an optional 9front CPU host. Without a host, two separate Nervous VMs communicate by TCP inside the ARM guest. With a host, the wrapper builds a native peer and runs the same saved program there. The client opens one node session and each client actor opens one channel on it. Each VM uses one scheduler. The copy of the peer binary is removed after the batch. Result directories retain the samples, both journals, configuration and diagnostic logs.

Each repetition starts fresh servers for four cases. One client addresses one counter, two clients share one counter, two clients address distinct counters, then one of those distinct counters faults. Even repetitions reverse the order. Pass -1 before the result directory to run only the single-client case. Reads and increments alternate per client. Each counter owns its state. A separate writer per counter appends a four-byte request ID and acknowledges the file write before the increment replies. The benchmark checks file contents at the end of the run. It does not test persistence through a system or power failure.

A producer computes every deadline in advance from the start time and fixed interval. It enqueues all requests, even when a client is busy. Each client serializes its own calls. A slow service can therefore build a client backlog while the producer continues offering load. Every successful request records its ID, due time, actual enqueue time, send time, completion time, generation and returned count. Timestamps come from the client's /dev/bintime and include sampling overhead. Connection establishment and initial registration finish before the schedule starts. The first request to each fresh service is included.

The faulting request writes its ID, then the counter divides by zero before replying. Its local supervisor starts the replacement, which replays the journal one record per read and republishes. The client receives the original channel's fault notification, looks up the new actor on the existing session, and sends a read. The recovery interval starts at dispatch of the interrupted increment and ends at the first successful replacement reply. The probe is excluded from offered load and ordinary operation latency.

Copy the result directories to a host with Python 3, then run the standard-library audit:

```sh
python3 counter-load-report.py summaries local150 lan150
```

Use distinct directory basenames for different batches. The audit rejects missing or duplicated request IDs, mistimed schedule slots, unexpected generations, incorrect increment counts, and missing, misplaced or duplicated journal records. It compares each crash trial with the split-counter control in the same repetition. A healthy sibling request overlaps recovery if its scheduled-to-completed interval intersects the crash dispatch through replacement reply, including requests already pending at the fault.

The output includes per-trial completed replies per elapsed second, pooled nearest-rank p50/p95/p99 scheduled-to-reply times by operation, p95 enqueue lag, client queueing, and send-to-reply time. Those component percentiles cannot be added. The incident table records fault detection and replacement latency. The sibling table pairs individual overlapping requests with the same request IDs in the control. The interrupted request has an observed actor fault and no ordinary reply. Only the offline journal audit establishes whether its update took effect.

[Measured results on limb and zombie](runs/m28-counter-load/results.md) · [Four-scheduler server with sender assistance on and off](runs/wake-steal/counter/README.md)
