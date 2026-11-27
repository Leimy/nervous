# M16 — Source modules

An application can import source libraries and compile them into a self-contained bytecode program. The TCP echo server lives in `examples/echo.nv`, imports `tcp` and `io`, and echoes until its peer closes. The TCP library also imports `io`. Qualified calls resolve to one copy of each module, including when two imports reach the same library.

From the guest project root:

```rc
./nervous -L lib -c examples/echo.nv >/tmp/echo-$pid.nvb
```

Run the saved program with `-I -D -X`, supplying its numeric listen address on stdin without a newline. The source form uses `-L lib -I -D -r examples/echo.nv main`. The tests bind a guest-local address and let the kernel choose the port.

The file and network regressions run at one, two and four schedulers. Before each saved-bytecode execution the harness moves the imported source files aside. The module suite checks private helper names in separate units, qualified spawn, a shared dependency, missing imports, export visibility and cycles. [Acceptance logs](../bench/runs/m16-final/summary.txt)

## External C port

`nvport` starts one external driver per invocation. `port.start(input, output)` creates a Nervous actor which owns the two inherited streams. Callers share its PID. It serializes request/reply exchanges and matches each result to the caller's Ref. The C driver reads its requests on stdin and writes responses on stdout. See [nvport(1)](../man/1/nvport).

The integration suite builds a native C driver on 9front and tests empty, binary, maximum-size and oversized payloads, concurrent clients, a split header, a truncated response, nonempty driver exit status and DEL with a request outstanding.

## Actor-opened ports

Run with `-P` and pass the port-service PID to any actor that should be able to launch a driver. This example returns the driver's last reply and its native exit status. The driver should reply to one request and exit on EOF.

```nervous
import port;

fn exchange(ports, path, args, request) {
    ${'ok, driver, ref} = port.open_port(ports, path, args);
    reply = port.call(driver, request);
    driver ! 'close;
    receive { ${'port_exit, ref, status} => ${reply, status} }
}
```

The opener can share the driver PID with clients. Only the opener receives the exit message. The Ref identifies the driver even if it exited immediately. An empty status binary means success. On failure the binary contains the native wait text. A complete final packet remains available to an outstanding call even when the driver has already exited.

The guest regression covers source and saved bytecode at one, two and four schedulers. It also checks launch failure, a partial exchange, slot reuse, owner exit and DEL during a blocked call. [Checkpoint results](../bench/runs/open-port-verified/summary.txt)
