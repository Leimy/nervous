# Examples

M28 demonstrates local one-for-one supervision with a remote observer. [Experiment and regression](../milestones/28-local-supervision.md)

Keep examples small and assign each to the earliest milestone that can execute it. Each one should demonstrate a stated runtime goal, not just syntax; the comment at the top of the file says which goal and what output to expect.

Current examples, roughly in reading order:

- `arithmetic.nv` - checked integer arithmetic; root value 51.
- `pingpong.nv` - `self`, `spawn`, `!`, selective receive, `exit`; root value 42.
- `rpc.nv` - Ref-correlated request/reply that skips an earlier unmatched message; root value 42.
- `hello.nv` - host output with `print`.
- `sieve.nv` - processes as data: a prime sieve built from a chain of filter processes, each a tail-recursive receive loop whose three candidate cases are guarded receive clauses (`when`, D060). Sieves to 10000 by default (1229 primes); `main 1023` or any integer argument sets the limit.
- `ring.nv` - message passing: a token circulates a ring of ten processes for 2000 laps; root value 20000. Every node handles 2000 messages in one frame. `main nodes laps` sets the size; `main 65535 2000` is the benchmark that motivated D059's run queue.
- `isolation.nv` - fault isolation: one of three workers faults (`divide_by_zero`); its siblings and the root are unaffected, and the root detects the missing reply with `after`. For the monitored form, `spawn_monitor` registers for the child’s actual outcome even if it faults immediately (D093).
- `protocol.nv` - binaries (milestone 09 exit criterion): a length-prefixed protocol. Frames `<<length:16, payload/binary>>` are sent to a consumer in chunks that split frames; the consumer buffers and decodes every complete frame, waiting when one is incomplete. Root value `${<<104, 105>>, <<1, 2, 3>>, <<>>, 3}`.
- `ioserver.nv` - I/O as messages: clients send Ref-correlated requests to a device process and receive completions, never calling `print` themselves. The device calls synchronous host output. The M15 pipe-read fixture in `tests/io/` exercises helper-backed completion separately.

Every example runs unchanged under `-p N` (milestone 10); `sieve.nv` and `ring.nv` are the two used to accept multicore correctness (`nervous -s -p 4 -r examples/sieve.nv main 5000`, `nervous -s -p 2 -r examples/ring.nv main 1000 2000`). `bench/cpubound.nv` is the CPU-bound shape and lives under `bench/` because its purpose is measurement.

Still wanted (in the order the language will be able to express them):

- a receive-timeout example on its own;
- a registry/key-value server (wants lists or maps to be interesting);
- a multicore fan-out example whose output demonstrates, rather than merely tolerates, several schedulers -- something with observable per-scheduler behaviour (`self` distribution, `-s` rows), once `tests/multicore/` has settled the shapes.

`sieve.nv`, `ring.nv`, `isolation.nv`, `ioserver.nv`, and `protocol.nv` are run by `tests/run.rc` (`isolation`/`ioserver` against goldens under `tests/process/cli/`, `protocol` against `tests/frontend/protocol.out`, both from source and from saved bytecode), so changing their output means updating the check. Edge cases and malformed programs belong under `tests/` instead.

`echo.nv` imports the TCP and I/O libraries and serves one connection. Compile it from the project root with `./nervous -L lib -c examples/echo.nv`. Its main entry takes inherited stdin and the file service (`-I -D`). Supply a numeric listen address on stdin without a trailing newline.

From the guest project root, run `mk tests && ./nervous -P -L lib -r examples/driver.nv main`. The example waits for an unsolicited startup event, sends one binary request through the stable service PID and observes shutdown. [Driver example](driver.nv)

`tcp_driver.nv` serves up to four clients on one listener. Its `demo` entry uses the native test driver, and `main` uses an executable named `./driver`. [Guest command and wire format](../milestones/18-supervised-tcp.md)

The `timed` entry of `tcp_driver.nv` takes a restart budget and a per-dispatch driver timeout in nanoseconds. [Run the timed server](../milestones/19-driver-deadlines.md#running-the-tcp-server)

The TCP server accepts an additional whole-frame timeout after the driver timeout. Each handler starts a fresh wait when ready for its next header. [TCP frame deadlines](../milestones/20-frame-deadlines.md)

`prime_pool.nv` has a coordinator and a TCP worker entry. [Run the three-VM example](../milestones/21-worker-pool.md#run-on-9front)

The coordinator keeps one session per active worker, with one job outstanding on each. The fixture interrupts a worker on its second job and checks every completed range and accepted connection. [M22](../milestones/22-persistent-connections.md)

M23 accepts up to eight worker addresses. The aggregate checks multiple losses with a busy survivor. The optional LAN fixture starts three workers across two hosts and interrupts the remote VM after acceptance. [API and rerun instructions](../milestones/23-configurable-pool.md)

### Named node mapper

`nodemap.nv` runs a per-host mapper. Supply its numeric listening address on standard input. [Node sessions](../milestones/25-node-sessions.md) · [Starting and using the mapper](../milestones/26-node-mapper.md)
