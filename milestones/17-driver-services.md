# M17 — Driver services and string literals

A service can keep its Nervous PID while replacing its C driver. Drivers can emit events before their first request or while a request is blocked. Quoted paths and arguments are ordinary binary values.

From the guest project root, run the example:

```rc
mk tests && ./nervous -P -L lib -r examples/driver.nv main
```

The driver sends `"ready"` before reading stdin. The service then sends one zero byte, receives the driver's complemented byte, and closes. The root returns `${'ok, <<255>>}`. [Example source](../examples/driver.nv)

## Calls and recovery

Import `port_service` and `port`. Call `port_service.start(ports, path, args, restarts)` for a request/reply service, or `start_events` in the same module for a driver with an event channel. The returned PID accepts `port.call(service, bytes)`. It serializes requests, and its creating actor owns the service. Each driver instance has an actor that owns its native port.

The initial launch is asynchronous. After a failure the next request starts a replacement, up to the nonnegative lifetime restart budget. A request interrupted after dispatch gets one error. Its bytes may already have reached the driver. The supervisor never submits them again. After the budget is spent, further calls return `${'error, 'restart_limit}`. A request sent during a crash can observe the native packet error or `'driver_exit`, depending on which completion arrives first.

Send `'close` to the service. An idle driver receives EOF and has one second to exit voluntarily. Closing during an exchange answers the waiting caller with `${'error, 'closed}` and cancels the generation. Monitor the service to observe shutdown. Owner death also stops the service and its direct driver.

## Events and flow control

For event-enabled launches, write event frames to fd 3 in the C driver. Stdin and stdout still carry request/reply packets. Each channel uses a two-byte big-endian payload length and 0–4094 data bytes. Stderr remains available for diagnostics.

For direct control, `port.open_events(ports, path, args)` returns `${'ok, driver, ref, events}` and arms one read. The opener receives `${'port_event, ref, result}`. A frame gives `${'ok, binary}`, including an empty binary. EOF between frames gives `'eof`. A partial or oversized frame gives an error. After each good frame call `port.next_event(events, ref)` once to receive another. The VM reserves mailbox capacity before starting that read. EOF and errors retire the event PID. The owner may explicitly close it with `events ! 'close`. Exit status arrives independently, and a direct opener can drain buffered frames after receiving it.

For a supervised driver, the service owner receives `${'service_event, service, generation, ref, result}`. After a good frame, call `port_service.next_event(generation, ref)` for another. Credits address one generation. A replacement automatically arms its first event and supplies a fresh PID and Ref. The service serializes calls while the generation continues to forward armed events. Unarmed data belongs to the retiring driver.

## Guest acceptance

The crash fixture writes to a journal before exiting inside a request. The test checks the error, a successful call through the original service PID, the restart limit, and the exact journal contents. Other cases cover delivery before stdin, events during a blocked call, immediate exit with a final armed event, empty frames, truncation, close during a blocked call, DEL with both channels pending, and string formatting, matching and invalid escapes.

The clean guest run passed all three aggregate regression modes, shard smoke tests and benchmark commands. The historical T01 small comparison reported zero count changes and 12 cost flags across six shapes. [Checkpoint summary](../bench/runs/m17-driver-services/summary.txt) · [Small comparison](../bench/runs/m17-driver-services/small-compare.log)

M19 adds an optional request deadline to both supervised launch functions. [Deadline semantics](19-driver-deadlines.md)
