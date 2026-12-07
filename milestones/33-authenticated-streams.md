# M33 · Authenticated node streams

## Acceptance

On 2026-12-07, limb (arm64) and zombie (amd64) each built the tests natively and passed `rc tests/run.rc`, including the inherited-stream regression. The receiver passed `go test ./...` and `go vet ./...`. The separate limb-to-zombie LAN regression passed client and host key rollover, forced disconnect, same-VM reconnect and the persistent-listener process checks.

To reproduce the full suite at base revision `7e3cc37`, also supply `examples/obscured_airfield.nv` and `tests/puzzles/airfield.in`. That revision already invokes the Day 6 regression. The two working-tree files were supplied to both test checkouts separately from M33.

## Connect an actor service

Two peers can run the existing node session protocol over an externally authenticated byte stream. The launcher passes `-O -D` so the service can open its stream paths and the root result goes to stderr. Each endpoint supplies its own name, its expected peer name, and a list of local services to publish before lookup begins.

```nv
${'ok, session} = node.stream(files, "/fd/0", "/fd/1",
    "client@limb", "jobs@zombie", []);
${'ok, counter, watch} = node.lookup(session, "counter", self);
counter ! ${"add", 37};
receive {
    ${'remote, counter, n} => n;
    ${'down, watch, counter, _, reason} => exit reason
}
```

On the server reverse the names and pass `[${"counter", pid}]` as the final argument. The transport must authenticate the endpoints and bind their keys to those names using trusted local configuration. The inner NVS1 hello checks both names. A mapper address can guide dialing but cannot grant a peer identity. The ordinary `node.start` and `node.connect` TCP APIs still assume trusted peers.

The stream actor opens and owns separate read and write handles. When it exits, pending I/O is canceled. The process that calls `node.stream` owns the session lifetime. Each stream starts a fresh service directory and session. Lookup, data, per-channel credit and monitor traffic all reuse the M27 implementation. Both participants can open channels. A disconnect or lost transport retires outstanding proxies. A new connection requires a new lookup.

## Reproduce

The ordinary suite includes the local pipe regression with two service actors, source and saved bytecode, and a mismatched peer name.

```rc
cd /usr/dave/work/nervous
rc tests/io/node-stream.rc `{pwd} /tmp/nervous-stream-$pid
```

The opt-in two-host regression uses the checked-in Go SSH receiver on amd64 and a private build of the 9front SSH client on arm64. The receiver accepts one connection, one configured peer user and its pinned public keys, and the fixed `nervous` command. Both ends require `mlkem768x25519-sha256`. Host-key pins come through the separately authenticated CPU connection. Identity signatures in this fixture are classical RSA. The fixture generates disposable keys, uses a private factotum on limb and exercises both one-shot receivers and a persistent listener on zombie. Neither guest needs a system SSH service.

From a host copy of `tests/io/hybrid-peer`, cross-build with Python 3 and Go 1.26.4:

```sh
go test ./...
go vet ./...
python3 build-receiver.py nvssh-accept
```

Copy that binary to limb, then run the following on limb with zombie's directly reachable numeric address and the absolute path to the binary. Both hosts need an existing `/tmp/nervous` directory and the native 9front compiler. The setup uses `rcpu` to build the server VM and exchange public keys. The trial sends application data directly over the LAN.

```rc
cd /usr/dave/work/nervous
rc tests/io/hybrid-peer/lan.rc 192.168.1.6 /tmp/nervous/nvssh-accept
```

## Results

On limb (arm64) and zombie (amd64), two independently registered counters returned 37 and 101 over one established connection. Hanging up that connection produced one observed `noconnection` for each tested proxy. The LAN regression now keeps one client VM on limb across successive SSH connections. Its root actor matches the down messages by the original monitor reference, proxy PID and reason. Only then does the driver start the replacement receiver and dial again using the overlap pin file. The actor opens a new session, looks up both names, checks that the new proxies are distinct from both old proxies, and sends additional updates. The counters return 42 and 109 on the fresh session. Zombie starts a fresh one-shot server for each connection. The actor requests reconnection explicitly, with the launcher supplying each SSH transport. Two consecutive complete LAN runs passed, including the pre-cleanup worker checks after the forced drop and the normal close.

The server recorded hybrid key exchange and `rsa-sha2-256` host authentication. A wrong host-key pin and an untrusted client key both prevented a service session. An authenticated session with the wrong configured node name failed the inner handshake. An independent classical-only SSH client could not negotiate with the fixture server. The private limb client also refused a classical-only server on the Mac.

In two direct LAN trials the elapsed time from the client actor starting its open to session readiness was 161.9 and 161.7 ms. Fifty sequential warm counter round trips took 246.0 and 237.2 ms total (4.92 and 4.74 ms per request). This is an end-to-end observation with process startup overlapping the SSH handshake. A matched classical control would be needed to isolate the cost of ML-KEM.

### Receiver shutdown on zombie

In the original build, the server log recorded `sys: floating point in note handler` after both a normal disconnect and a TCP hangup. The faulting instruction was `XORPS X15, X15` in Go's generated entry wrapper for `runtime.sighandler`. Go sends its other workers a private `go: exit ` note carrying the exit status. The wrapper could fault before the handler reached the call to `exits`.

The receiver build applies a temporary Go assembly overlay for plan9/amd64. Its trampoline recognizes that exact prefix using integer instructions and passes the status suffix to Go's existing `exits` syscall stub. Other notes follow the installed runtime's handler. The overlay applies only to this executable and is pinned to Go 1.26.4 for review on upgrade. [Receiver build](../tests/io/hybrid-peer/build-receiver.py)

The two-host regression checks zombie's process table before cleanup on pin rejection, a TCP hangup and a fresh session closed with `node.disconnect`. Each run gives the SSH receiver and Nervous backend distinct executable names. The hangup trial first locates both live on zombie. After each trial, either a Broken worker or a worker that fails to exit within the grace period fails the test. Server stderr is checked for note faults as well. A normal disconnect must also return success from both the backend and the receiver.

Three independent limb-to-zombie runs passed. Immediately before the TCP cut, zombie showed 8, 7 and 8 SSH receiver processes respectively, each with 4 Nervous backend processes. All nine post-trial snapshots (three exits of each kind) showed zero of either executable before cleanup. Each established session returned 37 and 101 and both proxies reported `noconnection`.

### Rotate the client key

The receiver's third argument is a local pin file for the user in its fourth argument. Each nonblank, noncomment line is a public key in OpenSSH format. An empty file, a malformed key line, or a key with authorization options makes startup fail. A single-key file remains valid. The receiver reads the file once, before publishing its address.

For a planned rotation, deliver the replacement public key over the authenticated configuration channel. Between receiver launches, install a file containing both public keys. Switch the client's private factotum to the replacement, verify a fresh authenticated session, then install a file containing only the replacement before the next launch. Keep the host pin and configured node names fixed. Removing a client pin takes effect on a newly started receiver. An established session retains its authentication until it closes.

The LAN regression generates two distinct client RSA keys. With the original pin, zombie accepts the old key and rejects the replacement. During overlap, the persistent limb actor uses the old key, observes the TCP cut and both proxy-down messages, and looks up its counters again using the replacement key. After retirement, a fresh receiver rejects the old key before starting a service session and accepts the replacement. The fixture checks the SHA-256 fingerprints on the accepted and rejected attempts, the hybrid key exchange on accepted sessions, and the receiver and backend process counts before cleanup. Two full LAN runs with independently generated keys passed all seven connection attempts per run, including wrong-host-pin rejection. All fourteen post-trial checks found zero receiver and backend processes on zombie.

### Rotate the server host key

The private SSH client on limb uses `-t` to read zombie's thumbprint file on each dial. Keep a separate file for each expected peer. Generate the replacement host key on zombie and transfer its public key over the authenticated CPU connection. Compute the SHA-256 thumbprint from the decoded SSH public key blob, just as for initial enrollment. While both keys are valid, put both `ssh sha256=…` entries in zombie's file. Switch the next receiver to the replacement signing key. After confirming a successful reconnect, retain only the replacement thumbprint for subsequent dials. Existing SSH connections keep their negotiated identity until they close.

The LAN regression first checks that limb rejects the replacement before enrollment. With both pins installed, one Nervous actor uses the original host, observes both proxy monitors report `noconnection` after a forced TCP hangup, and reconnects to the replacement host. Its fresh counter proxies return 42 and 109. After retiring the old pin, the same actor tries both hosts again using the same client key and pin file. The SSH client rejects the original host during host-key verification, the actor observes `noconnection`, and the replacement host then serves both counters. The driver checks the presented fingerprints against successful single-pin handshakes and audits receiver and backend processes after every trial.

Two independent host-key rollover runs passed on limb and zombie. All ten connection attempts in each run left zero receiver and backend processes on zombie before cleanup.

### Deploy a persistent endpoint on zombie

Run native `aux/listen1` on a fixed TCP address with `nvssh-accept -i` as its connection handler. The listener owns the address. Each accepted TCP call gets a fresh receiver, which loads its host key and peer pins and launches the configured Nervous backend after SSH authentication. An idle listener holds no Nervous backend. Connections share the address and trust policy. The example counter state belongs to each backend VM. [Invocation and service lifetime](../man/1/nvssh-accept)

For the documented example, build the receiver as above, build `nervous` on zombie, and compile `tests/io/node-stream.nv` with `-L lib -c` to produce `stream.nvb`. Provision the same pinned peer identity on both ends as in the one-shot setup. Start the listener under the intended service account. The regression uses a disposable port and service directory.

The additional LAN case starts the listener once and waits for the startup CPU command to return. With no control-plane calls between dials, the same limb actor exchanges messages on the original connection, observes both monitors after a TCP hangup, then opens a new connection and looks up both counters again. A deliberately wrong host pin is refused between those calls. The driver verifies the original listener PID and address, counts three incoming calls and two authenticated sessions, and checks for leftover receiver and backend processes before and after stopping the listener. Two full LAN runs passed. In the second run, listener PID 2522408 held port 56851 throughout all three attempts. The actor received 42 and 109 after reconnecting, and both process audits found zero session workers.

[Stream regression](../tests/io/node-stream.rc) · [Two-host driver](../tests/io/hybrid-peer/lan.rc) · [SSH receiver fixture](../tests/io/hybrid-peer/main.go)
