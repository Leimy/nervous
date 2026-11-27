# M28 · Local one-for-one supervision

The counter and logger run on the same node. The supervisor uses atomic monitored spawn, waits for each child's ready message, and then publishes its PID. A faulted counter gets one replacement per restart period. A timer restores the permit. A second failure before renewal stops the logger and exits the supervisor with `restart_limit`. A logger failure shuts down the counter. [Example](../examples/supervised_counter.nv)

The logger owns the fresh journal file for the duration of the experiment. It appends a plus sign for each committed increment. The injected counter fault occurs after the logger confirms the write and before the counter replies. A replacement reads the journal to reconstruct its value. The client observes the old actor's fault and the surviving logger's state. One journal byte proves that this run wrote the update once. Retrying a request with an unknown outcome would require an application policy. The file is created anew at logger startup, so this recovery covers counter failure within a running service.

## Owner death and network loss

For intentional shutdown, the supervisor requests a stop and waits for each child's monitor notification. If the supervisor itself faults, both children have their own monitors on it and process the notification in their receive loops. Both children exited normally in the regression. A looping child or a child stuck inside an operation could take arbitrarily long to handle that notice. Forced termination remains a separate runtime question.

The remote client watches the replacement counter and the harness hangs up its established TCP connection. After the client receives `noconnection`, the harness signals the server through a separate control path. The server queries the saved counter and logger PIDs locally, checks generation 1, recovered value 1, and logger count 1, and joins the children before reporting success. This check also works when the application connection stays unavailable.

## Reproducing the experiment

Run from the built guest checkout. Each invocation needs a fresh directory.

```rc
rc tests/io/supervision.rc /tmp/nervous-supervision-local
rc tests/io/supervision.rc /tmp/nervous-supervision-lan 192.168.1.6
```

The optional host runs the server using a native build via the authenticated CPU connection. The observer uses direct TCP. The fixture also runs initialization failure, budget renewal and exhaustion, shutdown, and unexpected supervisor failure at one, two, and four schedulers. The normal aggregate includes the local fixture. [Regression](../tests/io/supervision.nv)

The mixed arm64/amd64 run and the local inline and offloaded GC stress runs passed. An earlier loopback fixture attempted immediate reconnection after hangup. The observer received `noconnection` and did not report reconnect success within the harness timeout. The cause is open. [Guest evidence](../bench/runs/m28-supervision/summary.txt)

Keep supervision policy local and the two application receive loops explicit for now. The experiment needed a restart permit, readiness, and child joins. Each child still needed its own rule for state recovery and for responding to owner death.

The full normal regression suite passed from the installed guest checkout.
