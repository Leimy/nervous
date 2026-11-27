# M13 — Atomic spawn and monitor

```text
${pid, ref} = spawn_monitor worker(42);
receive {
    ${'down, ref, pid, 'exit, detail} => detail
}
```

Use this form when the parent needs a newly spawned child's outcome. The child may run immediately. D093 specifies the operation; D092 defines the notification kinds and bounded delivery of explicit exit payloads.

## Implementation

The compiler evaluates the arguments once, builds the argument tuple, and emits one scheduler-backed instruction. The interpreter reserves six parent heap words for the result tuple and Ref before invoking the host. The scheduler holds the machine gate and every owner shard across spawn and registration. If registration fails, it removes the provisional child from its queue and frees its execution before releasing the gate. A different scheduler can first acquire the child after the monitor exists.

## Guest regression

In `tests/process/schedtest.c`, a one-reduction quantum ends as soon as the parent executes the instruction. The next dispatch runs the child's sole instruction, an explicit exit. While the parent's reduction count is still one, the test inspects its mailbox for exactly one notification matching the returned PID and Ref, the exit kind and the original tuple payload. A second run limits the mailbox to nine words and checks that registration refusal faults the parent and leaves no runnable child or registration.

`tests/multicore/spawn-monitor.nv` exercises immediate return, division by zero and a nested explicit exit without a handshake, matching the three outcomes in reverse launch order. The aggregate suite runs it at N=1/2/4. From the project root run `mk tests && rc tests/run.rc`. The [guest checkpoint](../bench/runs/m13-acceptance/summary.txt) records normal, stress-inline and stress-offload modes, shard smoke and benchmark results.
