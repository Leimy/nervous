# M26 — Per-host node discovery

Run one mapper on a configured TCP port on each participating host. It maps a short node name to the listener's port and its current 16-byte incarnation. The node itself owns the service registry. Once a session is established, application messages go directly between the nodes. [Mapper library](../lib/node_map.nv) · [Runnable mapper](../examples/nodemap.nv)

## Starting and using the mapper

On zombie, bind the mapper to its LAN address. Nervous uses TCP port 7510 by default. Append `!port` to choose another port. The VM and its libraries must include M26.

```rc
cd /usr/dave/work/nervous
mk nervous
echo -n '192.168.1.6' | ./nervous -I -O -D -L lib -r examples/nodemap.nv main
```

In the service VM, start a node and publish its actor as in M25. Register the node with the mapper on the same host.

```nervous
h=node.start(files,"jobs@zombie","192.168.1.6!0",output);
'ok=node.publish(h,"counter",counter);
${'ok,lease,watch}=node_map.announce(files,h)
```

In a client VM with its own started node, connect by full name and look up a service.

```nervous
${'ok,s,id}=node_map.connect(files,h,"jobs@zombie");
${'ok,p,w}=node.lookup(s,"counter",self)
```

The client resolves the host component through 9front's `/net/cs`. It queries the mapper for the short name, then dials that host at the returned port and checks both the full node name and the expected incarnation. Host names require a working local name service. Numeric host components work as well. For a different port use `node_map.announce_via(files,h,mapper_address)` and `node_map.connect_port(files,h,full,mapper_port)`. `node_map.connect` reuses a live session. `node_map.connect_via(files,h,full,mapper_address)` explicitly queries a numeric mapper endpoint and checks its answer even when a session exists.

## Registration lifetime

Registration uses a held connection. The mapper compares the accepted TCP conversation's kernel-reported local and remote IP addresses before allowing registration. Queries can arrive from another host. Duplicate live names return `in_use`. Each mapper reserves capacity for queries by admitting at most three simultaneous registrations on its four-session M24 listener. The record contains only a port and incarnation; the client supplies the mapper host.

The registrar monitors its owner and node manager. Their exit or an explicit `lease ! 'stop` releases registration. Mapper loss leaves existing node traffic running. After a successful initial registration, the registrar retries on loss with a half-second delay. Initial announcement reports failure to its caller if the mapper is unavailable. A VM restart creates a new incarnation, including when a node reuses its previous name or port. This is a trusted-LAN service with its own protocol. Erlang EPMD clients require the Erlang protocol.

## Regression

The local and mixed-architecture runs check duplicate registration, lookup through the connection server, data traffic while the mapper is stopped, re-registration after its restart, two loss notifications when the node stops, removal of its name and fresh lookup after replacement. The LAN run also checks rejection of a registration attempted from the other physical host.

```rc
rc tests/io/node-map.rc /tmp/nervous-map-$pid
rc tests/io/node-map.rc /tmp/nervous-map-lan-$pid 192.168.1.6
```

The optional host argument uses an authenticated CPU connection for native build and process control. Mapper queries and actor messages use direct TCP. [Results](../bench/runs/m25-m26-nodes/results.txt) · [Shared sessions](25-node-sessions.md)
