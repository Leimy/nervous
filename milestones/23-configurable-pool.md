# M23 — Configurable TCP worker pool

The prime coordinator accepts up to eight numeric TCP worker addresses on stdin. Separate addresses with spaces, tabs or newlines. Input order determines the initial assignments. Repeating an identical address uses one connection. Each worker stays connected and gets at most one outstanding range. Start the workers as in [M21](21-worker-pool.md#run-on-9front), then pass their bound addresses to the same coordinator entry:

```rc
echo '192.168.1.10!5101 192.168.1.10!5102 192.168.1.6!5103' |
    ./nervous -I -D -L lib -r examples/prime_pool.nv main 1000 20 30000000000
```

The expected result is `${'ok,168}`. The three arguments are the inclusive upper limit, chunk size and per-job network deadline in nanoseconds. The coordinator reads addresses across input-buffer boundaries. Each token may contain up to 127 bytes. A ninth entry or an oversized token returns `${'error,'bad_endpoints}` before dispatch. The eight-entry limit follows from two handles per connection and the native file service's 16-handle pool.

## Library and recovery

`worker_pool.count_many(files,endpoints,limit,step,ns)` accepts a chain of pairs, terminated by `'none`. For example, three workers are represented by `${a,${b,${c,'none}}}`. The six-argument `count(files,a,b,limit,step,ns)` entry remains available. An empty pool returns zero for an empty range and `${'error,'no_workers}` if work remains.

The coordinator tracks ready connections, in-flight assignments and ranges awaiting retry. A reply must match the assigned actor and first candidate. On loss it retires the connection and saves its exact unfinished range. Multiple losses can accumulate while the survivors are busy. A free worker takes a pending retry before a fresh chunk. Once the work is counted, the coordinator stops and joins the remaining connection actors. The wire frames and the worker entry are unchanged from M22.

## Verification

The guest suite covers three and eight active workers, duplicate entries, the ninth-entry error, an empty pool and the existing library API. A deterministic failure case interrupts two workers after each accepts a different range, holds the third until both loss reports arrive, then checks all five range results. The fixture runs from source and from saved bytecode.

All 13 worker-pool checks passed in each GC mode on limb. A further normal run passed from the installed checkout. [Normal](../bench/runs/m23-configurable-pool/focused.log) · [Inline stress](../bench/runs/m23-configurable-pool/pool-inline.log) · [Offloaded stress](../bench/runs/m23-configurable-pool/pool-offload.log) · [Installed tree](../bench/runs/m23-configurable-pool/installed.log)

The direct-LAN fixture runs two worker VMs on arm64 limb and one on amd64 zombie, all with one scheduler. In the healthy case all three contribute. In the loss case the amd64 fixture acknowledges 2–21 and withholds its reply until the harness interrupts that VM. A surviving arm64 worker counts the eight primes in that range. Both cases check all 50 inclusive ranges and every per-range count against an independent oracle, one accepted connection per participating VM, and the total of 168. [LAN evidence](../bench/runs/m23-configurable-pool/lan-proof.txt) · [Full guest checkpoint](../bench/runs/m23-configurable-pool/summary.txt)

The original full checkpoint stopped at frame expiry. In two runs, the M20 TCP frame test still saw all four original workers at its 2.6-second observation. Moving the probe clock to the first write also reproduced it, so the timing experiment was reverted. M29 later verified exactly one surviving worker in the observation window on both limb and zombie and exercised a deliberately late deadline as a negative control. [Two-host follow-up](29-build-queue.md#whole-frame-expiry-follow-up-2026-11-28) The deliberately held worker in the pool recovery fixture also gets a 120-second deadline so it can wait for the failure barrier. The dedicated timeout case keeps its original deadline. [Initial diagnostics](../bench/runs/m23-configurable-pool/initial-attempts.txt)

To repeat the LAN test, run it from the built project root on limb with zombie's current numeric address and a fresh absolute output directory. Both hosts need a configured 9front network; zombie needs native build tools and working noninteractive rcpu access. The runner builds zombie's binary from the current source, copies the saved bytecode, starts the workers and collects their journals. TCP work travels directly to the remote listener. A successful test removes its remote work directory and leaves the requested local evidence directory.

```rc
mk nervous && rc tests/io/pool-lan.rc 192.168.1.6 /tmp/nervous-three-$pid
```
