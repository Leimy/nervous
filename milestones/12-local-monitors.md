# M12 — One-shot local process monitors

M11 made process fault reasons durable. M12 lets another local process observe death by receiving a message. The public contract is D092. The source fixture in `tests/multicore/monitor.nv` exercises the complete interface.

```text
ref = monitor(child);
receive {
    ${'down, ref, child, 'fault, reason} => reason;
    ${'down, ref, child, kind, detail} => ${kind, detail}
}
```

Register before releasing a child if its actual outcome matters. A child that exits between spawn and registration is already a stale PID and yields `'noproc`. Each successful registration returns a fresh ref. Registration order among several watches has no delivery guarantee. Select on the ref.

## Runtime protocol

Registration and retirement take the machine gate and every owner shard. A live registration owns a self-contained notification fragment and prepays ten words in the watcher's mailbox budget. It retains generation-tagged PIDs and the fragment's copy of the ref. The watcher may collect, block or migrate. Failed registration publishes no record or mailbox charge.

At retirement the runtime removes each matching record before delivery. Watcher exit discards its own watches, including self-watches. Target exit moves the reserved fragment to the watcher's FIFO and uses the ordinary wake path. Immediate outcomes need no allocation. A boxed explicit-exit payload needs a separate budget- and depth-checked copy. Failure to deliver that payload uses the prepaid fallback. Whole-machine teardown releases outstanding registrations and notices. Runtime snapshots include the reservation storage in `monitorbytes`; ordinary send counts exclude generated notifications.

The initial implementation scans the list of active registrations on process exit. Large fan-out and boxed exit reasons can extend time under the machine gate. The acceptance checkpoint covers correctness and existing workloads; it does not characterize monitor-heavy throughput.

## Acceptance on 9front/arm64

- The source fixture checks FIFO order after a final send, independent refs, normal return, a divide-by-zero fault, a nested explicit exit, stale registration and duplicate delivery at one, two and four schedulers.
- The core fixture fills the mailbox reservation exactly, rejects a second watch and an ordinary send, injects registration allocation failure and retries. It places the target on a different owner, parks the watcher and verifies exactly one remote wake. It checks oversized exit fallback, both PID reuse paths and balanced notice allocation/free counts after teardown with a pending self-watch.
- Bytecode tests cover canonical disassembly, uninitialized input, forbidden guard use and execution without a scheduler host.
- Run `mk tests && rc tests/run.rc` from the guest project root. The [acceptance checkpoint](../bench/runs/m12-acceptance/summary.txt) contains the three GC modes, shard smoke and repeated benchmark captures.

M13 added atomic spawn-and-monitor. M14 added owner-only cancellation of pending monitors. Links require a separate propagation contract.
