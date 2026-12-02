# M30 · An interactive actor shell

Run `./nervous -i` from the project root on 9front. Each input line is one expression or binding. The shell prints its value. A console gets an `nv> ` prompt on standard error. Redirected input uses the same evaluator and prints just the results on standard output.

```
:load examples/repl_counter.nv
p = spawn counter(10)
p ! ${'add, self, 2}
receive { ${'count, n} => n }
p ! ${'add, self, 5}
receive { ${'count, n} => n }
:quit
```

The two receives return 12 and 17 from the same worker. The shell keeps its own PID, bindings and mailbox for the session. `:load` makes the source file's functions available at the prompt. A later load replaces the function scope for new expressions. Already-running workers keep their original code. Imported modules use the ordinary source search path, including `-L`, and must remain readable for subsequent prompts. EOF also ends the session.

## Failure semantics

A successful prompt commits changes to the local actor system. A syntax error, an unbound name, or a runtime fault discards the attempted line. A failed receive body restores the message to its original position and discards messages it sent. Earlier bindings remain available, including the old value of a name the failed prompt tried to rebind. An indefinitely blocked receive with no runnable actor or timer reports an error.

The session uses one scheduler and collects garbage inline. Between input lines it runs ready actors and services timers. For each line, a 9front copy-on-write process inherits the VM. Its predecessor retains the last committed VM until the line succeeds. This costs a process creation and expression compilation per prompt. Output already written by `print` or `eprint` stays visible even if the expression later faults. Native device servers, driver ports and collector offload are unavailable in this mode.

## Regression

`mk tests && rc tests/run.rc` includes `tests/repl/run.rc`. Its transcript loads the counter, talks to it across prompts, and triggers syntax, name-resolution and divide-by-zero errors. The failing receive sends an extra message before it faults. The transcript checks the old binding, the shell identity, exact mailbox order and the absence of that extra message. It then uses the original worker PID again and checks the cumulative count.

## Two-host acceptance

The full regression suite passed on limb (arm64) and zombie (amd64). Queue job `j000000008` built and tested validation revision `09974820589f014fe03400f44a399c5d42710225` on zombie and recorded `succeeded`. On limb a separate delayed-input check saw a timer-driven worker print before the next input line, then received its reply. Loading `lib/dist_wire.nv` and evaluating `port.packet_size(encode(37))` also returned 9 through its imported port module.
