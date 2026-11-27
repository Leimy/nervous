# M15 — Message-based host I/O

Complete on 9front/arm64. Programs perform blocking file and TCP operations by sending ordinary messages and receiving Ref-correlated completions. The opt-in CLI services cover stdin (`-I`), stdout (`-O`) and files in the guest namespace (`-D`). The source library implements TCP using files in `/net/tcp`. [Full guest checkpoint](../bench/runs/m15-final/summary.txt)

## What has run on 9front/arm64

The test embedding gives the source program in `tests/io/read.nv` a local device PID. The program sends `${'read, self, ref, 4}` and selectively receives `${ref, result}`. The embedding dequeues the copied request, holds its fragment while the operation is outstanding, and starts a helper with a private address space and descriptor group. The helper reads an inherited pipe and returns a byte count and bytes through another pipe. Only the embedding constructs VM terms and enqueues the reply.

The embedding intentionally drives one scheduler between quanta. After the helper announces that it is about to read, the embedding waits for an unrelated Nervous actor to finish and the client to block. Only then does it supply data or EOF. This ordering makes progress independent of sleeps or pipe timing. At that point the ordinary scheduler reports idle despite the outstanding read. The embedding knows to collect the helper result, join it and wake the client by sending its completion.

Three cases run in the aggregate suite:

| Pipe outcome | Result matched by the client | Evidence |
|---|---|---|
| Three bytes returned for a four-byte request | `${'ok, binary}` | Exact bytes 0, 255 and 65 survive freeing the request fragment and completion heap |
| Writer closes | `'eof` | The peer finished while the writer was still open |
| Invalid read descriptor | `${'error, 'io_error}` | The helper is reaped and the client handles the error as a value |

Run `mk tests && rc tests/run.rc`. The fixture forces inline collection on its client and uses one helper per case. The [guest acceptance logs](../bench/runs/m15-read-proof/summary.txt) record the aggregate runs. These cases established the initial read protocol. D097 records the subsequent file service.

## Inherited stdin in the standard CLI

`-I` gives the entry function a device PID before its ordinary arguments under `-r` and `-X`. One host read of 1–4096 bytes can be outstanding. A reader helper waits in the host syscall. Scheduler zero publishes its result through the requester’s ordinary mailbox. Outstanding work prevents idle termination and a ready result wakes scheduler zero even at N=1. The requester prepays its maximum reply before the helper consumes bytes. See [D095](../docs/decisions.md) for close and error behavior.

On 9front/arm64 the CLI probe held its writer open, waited for a peer to run, then supplied the three bytes 0, 255 and 65. The client received those exact bytes and EOF on its next read. Source and saved bytecode passed at N=1/2/4. Explicit close returned a correlated closed error and DEL terminated the machine with its input still blocked. A separate native test exhausted reply capacity and recovered the original unread byte. These cases run in the aggregate suite. [Guest checkpoint](../bench/runs/m15-stdin-acceptance/summary.txt)

## Inherited stdout in the standard CLI

`-O` supplies a stdout device PID. Send `${'write, self, ref, binary}` and match `${ref, ${'ok, count}}`. Count is the number of bytes accepted by one host write. The CLI sends its final root value to stderr under this flag. See [D096](../docs/decisions.md).

The guest probe prefilled a kernel pipe and set its capacity to one byte. After the write reached the full pipe, the harness supplied input to a separate actor and observed its stderr marker before draining any bytes. It then checked every output byte and the correlated count. Both source and saved bytecode passed at N=1/2/4. Additional cases covered close and DEL with the sink still full, and an error when the reader had gone away. A private 9P sink acknowledged two of three bytes and verified it received exactly one write. [Guest checkpoint](../bench/runs/m15-stdout-acceptance/summary.txt)

## Opened files and TCP

Send `${'open, self, ref, path, mode}` to the file service. A successful reply is `${ref, ${'ok, handle}}`. A handle is a generation-checked local PID. Send read and write requests as for stdin and stdout. Send `${'close, self, ref}` and wait for `${ref, 'ok}` to observe host close. Paths are binary bytes in the guest namespace. Modes are `'read`, `'write`, `'rdwr` and `'create`. Create truncates an existing file. [Full contract (D097)](../docs/decisions.md)

The opening actor owns the handle and may share it for reads and writes. Its exit retires the handle. Up to sixteen opens or opened handles can occupy slots concurrently. Sequential close and reopen reuse slots with fresh PIDs. A busy handle faults a competing sender with `io_busy`. A timeout ends a receive and the original Ref still identifies the eventual reply.

The source libraries are [io.nv](../lib/io.nv) and [tcp.nv](../lib/tcp.nv). TCP accepts a binary numeric address in 9front's `host!port` form. The announcing actor owns the listener and serializes accepts and close. Each accepted connection has an independent data PID. The network regression binds a guest-local address on a kernel-selected port and verifies two successive connections through that listener.

## Acceptance on 9front

| Case | Observation |
|---|---|
| Lifetime and contention | A second requester faulted with `io_busy` while the first received its bytes. A read completed after a real receive deadline. Exiting during a blocked read retired the device and woke its monitor. |
| Files and ownership | Create, binary write, reopen, short read, EOF and acknowledged close passed. A foreign close faulted with `not_owner`. Closing or losing the owner made an old handle report `closed`. |
| Capacity and reuse | Sixteen live handles exhausted the pool. A seventeenth open faulted its caller. The fixture then closed the handles and reopened the same file forty times. |
| TCP | A malformed destination returned an error. Both connections exchanged the expected bytes and observed EOF. The library rejected a foreign accept and a stale listener. |
| Shutdown | DEL terminated pending accepts at N=1/2/4. At N=1 the probe observed the helper inside the kernel open and verified that its PID disappeared. |

Source and saved-bytecode file and TCP runs passed at N=1/2/4 under normal, inline-GC stress and offloaded-GC stress settings. The clean checkpoint also passed the inherited I/O regressions, shard smoke tests and benchmark count checks. Historical small-benchmark comparison reported zero count changes and eleven timing flags. [Checkpoint logs](../bench/runs/m15-final/summary.txt)

Run `mk tests && rc tests/run.rc` from the guest project root. The [test guide](../tests/README.md) gives the focused invocation.
