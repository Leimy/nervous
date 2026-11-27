# M21 — Prime counting across Nervous VMs

One coordinator partitions the inclusive range from 2 through a supplied limit. Each of two configured TCP workers gets at most one chunk at a time. As soon as an answer arrives the coordinator can assign that worker another chunk. A final short chunk is valid. Limits of zero or one return zero.

## Run on 9front

From the project root, run this worker command in each of two terminals. Choose a local numeric IPv4 address for each worker and supply it without a trailing newline. Port zero asks the kernel for a free port. Each worker prints its bound address on stdout and records completed ranges on stderr.

```rc
awk '$3=="4u"{printf "%s!0",$1; exit}' /net/ipselftab |
    ./nervous -I -O -D -L lib -r examples/prime_pool.nv worker
```

From a third terminal, substitute those two bound addresses. Input is two numeric addresses separated by one space. The arguments are the inclusive upper limit, chunk size and network timeout in nanoseconds.

```rc
echo -n 10.0.0.1!50100 10.0.0.2!50101 |
    ./nervous -I -D -L lib -r examples/prime_pool.nv main 10000 250 10000000000
```

The expected root value is `${'ok, 1229}`. Interrupt both workers when finished. For the automated three-VM launch, use the [regression recipe](../tests/README.md#tcp-worker-pool).

## Protocol and recovery

`worker_pool.count(files, address_a, address_b, limit, chunk, ns)` accepts a nonnegative 32-bit limit, a positive 32-bit chunk size and a receive duration from zero through 10¹⁸ ns. The example implements trial division in Nervous. Each attempt uses its own TCP connection. Both frames have a fixed length of ten bytes and use big-endian fields.

| Direction | Byte 0 | Byte 1 | Bytes 2–5 | Bytes 6–9 |
|---|---|---|---|---|
| Request | version 1 | count primes (1) | first candidate | last candidate, inclusive |
| Reply | version 1 | count result (2) | first candidate | prime count |

The first candidate identifies a chunk within a run. The coordinator checks the reply tag, ID and count bound. Only a monitored attempt assigned to that chunk can contribute its count. The attempt owns its local TCP control and data handles. After opening them it starts one timed wait covering the dial, write and complete reply. On timeout it closes both handles and joins the I/O actor. Partial reads do not extend the wait.

An incomplete exchange leaves the outcome unknown. The coordinator logs the range, retires that endpoint for the rest of the run and offers the same chunk to the survivor. Counting primes has no side effects, so repeating the calculation is safe even if the first worker finished just before disconnect. If both endpoints fail while work remains, the result is `${'error, 'no_workers}`. Workers use explicit trusted peer addresses. Node discovery, authentication, remote PIDs, remote monitors and durable coordinator state remain open.

## Evidence

The guest fixture starts three independent Nervous VMs. Both workers contribute in the healthy run. In the interrupt run, a fixture compute actor records acceptance of 2–21 and holds its reply. The harness interrupts that worker VM, checks its exit, and verifies that the survivor counts those eight primes. Five completed chunks give 25 primes through 100. The suite covers source, saved bytecode, a live peer withholding its reply, and refusal from both stopped endpoints. [Checkpoint](../bench/runs/m21-worker-pool/summary.txt)

The 10,000 run returned 1,229. The two workers completed 21 and 19 chunks, respectively. [Run log](../bench/runs/m21-worker-pool/prime-10000.log) · [Interrupted job trace](../bench/runs/m21-worker-pool/worker-interrupt.log)

This checkpoint exercises three VMs on one 9front guest. The subsequent café run compared one and two physical hosts. [Timings and transport](../bench/runs/m21-cafe-250k/README.md).

On the direct home LAN, 100 candidates per chunk was the first tested median win through 250,000. Both worker journals were verified against an independent sieve. [Direct LAN scaling](../bench/runs/m21-home-lan/README.md)

M22 preserves the frame format and reuses each worker connection across jobs. [Current connection lifecycle](22-persistent-connections.md)
