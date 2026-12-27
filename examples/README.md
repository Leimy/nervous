# Examples

[Run a resident job service](../docs/jobs.md#keeping-a-writer-online) to submit a square operation, disconnect and retrieve the result later. The [host](jobhost.rc) and [SSH gate](jobgate.rc) let the same writer serve successive sessions.

[Durable jobs](durable_jobs.nv) save an intent and recover a stable receipt after disconnect. The [launcher](durable_jobs.rc) locks each state directory. [Try a submission](../docs/jobs.md#try-it-on-9front)

[Bounded workers](pool.nv) run a square callback. `./nervous -L lib -p 4 -r examples/pool.nv main` prints 144. [Queue limits, timeouts and failures](../docs/pool.md)

Load `examples/repl_counter.nv` at the prompt to exchange messages with a stateful counter. [M30 transcript and semantics](../milestones/30-repl.md)

M28 demonstrates local one-for-one supervision with a remote observer. [Experiment and regression](../milestones/28-local-supervision.md)

Keep examples small and assign each to the earliest milestone that can execute it. Each one should demonstrate a stated runtime goal, not just syntax; the comment at the top of the file says which goal and what output to expect.

## Passing functions to list operations

[Callbacks](callbacks.nv) captures a threshold in a predicate, passes
a named function to `lists.map` and folds the squares of 3, 4 and 5
into `50`. [List callbacks](../docs/collections.md#list-callbacks)

```rc
./nervous -L lib -r examples/callbacks.nv main
```

## Counting distinct services

[Service counts](service_counts.nv) groups announcements by service name
with `lists.foldl` and `maps.update_with`. Each service has a set of nodes.
`maps.map` converts those sets to counts. It prints
`[${'counter, 2}, ${'logger, 1}]` in name order. [Collections](../docs/collections.md)

```rc
./nervous -L lib -r examples/service_counts.nv main
```

## Calling a stateful actor

[M41 meter](meter.nv) starts a monitored actor, sends an update, reads
the result with a one-second timeout and waits for shutdown. It prints
`42`. [How calls, casts and late replies work](../docs/actor-services.md)

```rc
./nervous -L lib -r examples/meter.nv main
```

## Supervising two meters

```rc
./nervous -L lib -r examples/supervised_meter.nv main
```

The [supervised meter](supervised_meter.nv) prints 42 after replacing
one actor and checking that its sibling kept its state. The [journaled
counter](supervised_counter.nv) uses the same library to start two
different services. [Supervisor API and restart policy](../docs/supervision.md)

## Durable RPC counter

The [distributed counter](durable_counter.nv) has a [server launcher](durable_counter.rc)
and a [client launcher](durable_client.rc). Each uses its own locked state
directory. Use `add N` for a new operation, `status` to inspect the outbox
and `resume` for a pending write. A new add retires the previous confirmed
operation. Use `compact` to retire the last one and shrink the outbox. [Run the example](../docs/actor-services.md#a-durable-distributed-counter)

## Streams and duplex peers

### Standard input and output

The shell connects stdin and stdout with pipes or file redirection. For source runs (`-r`) and saved bytecode runs (`-X`), `-I` and `-O` give the entry actor device PIDs for those streams. Both flags stand alone. To pass one read/write descriptor, use `-U` followed by its number. With no other services or arguments, the launcher calls the entry as shown below.

| Flags | Entry called | Where the CLI prints the returned value |
|---|---|---|
| None | `main()` | stdout |
| `-I` | `main(input)` | stdout |
| `-O` | `main(output)` | stderr |
| `-I -O` | `main(input, output)` | stderr |
| `-U fd` | `main(peer)` | stderr |

The caller chooses the devices. Actors can pass their PIDs to workers. For example, this rc command lets Dusty Shed read from a file and write just the two labeled answers to another:

```rc
./nervous -I -O -L lib -r examples/dusty_shed.nv main <day1.in >answers.txt
```

Here `<day1.in` supplies stdin and `>answers.txt` captures stdout. Dusty Shed writes the answer bytes with `fmt.write(output, ...)` and returns `'ok`, which the CLI displays on stderr. The built-ins `print(value)` and `eprint(value)` display a term directly on host stdout and stderr without a device argument. An explicit `print` in this example would also go into `answers.txt`. [Formatted output](../docs/formatted-output.md)

### Talking to one peer over a pipe

Use `-U fd` to give an actor one device PID for both directions of an inherited read/write descriptor. In rc, this command connects descriptor 3 on each side to opposite ends of one pipe:

```rc
@{echo ping >[1=3]; read <[0=3]} |[3=3] ./nervous -U 3 -L lib -r examples/pipe_peer.nv main
```

The left side writes `ping` and reads `pong` back on fd 3. The peer example reads one line with `lines.readline`, closes the reader, then writes `pong` with `io.iowriteall` on the same duplex device. The request can arrive over several writes. The left side displays the reply on stdout. Nervous reports its return value `'ok` on stderr. Use `-I -O` for a filter that reads from one stream and writes to another. [Pipe peer source](pipe_peer.nv)

### Publishing a peer in /srv

`srv -e` runs its first argument as an rc command. It creates one pipe, connects the command's fd 0 and fd 1 to the same end, and posts the other end under the supplied service name. Nervous uses `-U 0` to read and write through fd 0. Keep diagnostics on stderr because anything written to stdout also reaches the client.

Run this from the project root on 9front. The outer block holds a lease on a fresh service directory. The inner shell binds it over its own `/srv`, so the example can always use the name `nervous-ping`.

```rc
<[4]/srv/clone {
    board=`{read <[0=4]}
    <[4=]@{
        rfork n || exit namespace
        bind -c /srv/$board /srv || exit bind
        srv -e 'exec ./nervous -U 0 -L lib -r examples/pipe_peer.nv main' nervous-ping || exit post
        <>[3]/srv/nervous-ping {
            echo ping >[1=3]
            read <[0=3]
        }
    }
}
```

The client opens the name once for reading and writing and receives `pong`. The actor's return value `'ok` goes to stderr. When the outer block ends, fd 4 closes and 9front drops the posting. Other opens of the same name share the posted endpoint, so independent clients could consume one another's replies. Mounting a service requires a peer that speaks 9P. [Regression](../tests/io/srv-peer.rc) · [srv(3)](https://man.aiju.de/3/srv) · [srv(4)](https://man.aiju.de/4/srv)

## Puzzle input and collections

From the project root, run the 2021 Day 1 Sonar Sweep example on the published sample:

```rc
./nervous -I -L lib -r examples/sonar.nv main <tests/puzzles/sonar.in
```

The result is `${7, 5}`. The first count compares consecutive depths. The second compares the entering and leaving depths of consecutive three-reading windows. The example skips empty lines and returns a parsing error for a malformed reading. [Source](sonar.nv) · [Original puzzle](https://adventofcode.com/2021/day/1)

- For line-oriented input, use `reader = lines.open(input)`. Call `lines.readline(reader)` for each line and `lines.close(reader)` when finished, including on a parse error. Each read returns `${'ok, line}`, `'eof`, or an I/O error. The same reader PID holds any unread bytes. EOF and I/O errors repeat on subsequent calls.
- Lines are binaries with LF, CRLF, or CR removed. Empty lines are preserved, and EOF delivers a final unterminated line once. The reader refills on demand in 256-byte chunks. A complete line must fit in memory.
- Use one reader per stream. The caller manages the underlying device. Closing an idle reader leaves the device open, so a duplex caller can write its reply on the same endpoint. The reader stops when its creator exits. Stopping during a pending native read cancels the read and retires that endpoint.
- For an explicit cursor in the calling process, start with `r = lines.reader(input)`. Each successful `lines.next(r)` returns `${'ok, line, next}`. Pass `next` to the following call.
- For a single consumer reading a file to EOF, `lines.bulk(input)` uses the same `lines.next` protocol with 4 KiB refills. Keep the returned cursor so you retain buffered bytes. `bytegrid.read(input)` uses this internally. The caller owns the device. [Grid and cursor details](../docs/collections.md#byte-grids)
- Import `decimal` and call `decimal.parse(line)` for a signed 64-bit decimal. It accepts ASCII digits with an optional leading plus or minus, including the minimum signed value. Results are `${'ok, integer}`, `${'error, 'invalid_integer}`, or `${'error, 'overflow}`. Surrounding whitespace must be handled by the caller.
- Import `intmap` for an immutable integer-keyed map. `m = intmap.put(intmap.new(), 17, 1)` creates a one-entry map. `intmap.get(m, 17)` returns `${'ok, 1}` and a missing key returns `'none`. Keep the map returned by each insertion or replacement. For a visited set, store `'true` at each visited integer key. The AVL tree gives logarithmic lookup and update and shares unchanged branches between versions.

### Byte parsing

- `byteparse.split_once(bytes, separator)` returns `${'ok, left, right}` at the first complete delimiter, `'none` if absent, and `${'error, 'empty_separator}` for an empty delimiter. Either side can be empty.
- `byteparse.fields_list(bytes)` splits on ASCII space and bytes 9 through 13. It returns nonempty binaries in input order, or `[]` when there are no fields. The original `byteparse.fields(bytes)` returns the same fields as a pair chain ending in `'end`.
- `decimal.prefix("-12,y")` returns `${'ok, -12, ",y"}`. Parsing starts at byte zero, accepts an optional sign and at least one ASCII digit, and preserves the suffix verbatim. Invalid input and signed 64-bit overflow use the same error tuples as `decimal.parse`. Use `parse` when the entire input must be numeric.

### 2020 Day 2 · Password Philosophy

```rc
./nervous -I -L lib -r examples/password_philosophy.nv main <tests/puzzles/passwords.in
```

The sample returns `${2, 1}`. The parser splits each line at the first colon, extracts the policy fields, and reads the lower bound together with the remaining range text. The solver checks both the occurrence count and the two one-based positions. [`lines.fold_while`](../docs/collections.md#folding-lines) stops at the first malformed policy and the caller closes the reader actor. [Source](password_philosophy.nv) · [Puzzle](https://adventofcode.com/2020/day/2)

### 2026 Day 2 · Fulminating Farmland

```rc
./nervous -I -L lib -r examples/fulminating_farmland.nv main <tests/puzzles/farmland.in
./nervous -L lib -c examples/fulminating_farmland.nv >/tmp/farmland-$pid.nvb
./nervous -I -X /tmp/farmland-$pid.nvb main <tests/puzzles/farmland.in
```

The `main` entry runs part 1. It starts at red and carries the current color and total distance across input chunks. Repeating a color advances a full six waypoints. The sample `obbvb` returns `16`.

For part 2, give the same input to the `part2` entry:

```rc
./nervous -I -L lib -r examples/fulminating_farmland.nv part2 <day2.in
./nervous -I -X /tmp/farmland-$pid.nvb part2 <day2.in
```

The solver counts the colors in one pass. Each remaining copy of the current color travels six waypoints. Once those copies are exhausted, the furthest move is to the first available color scanning backward around the cycle. The sample `rybryb` therefore runs as `rrbbyy` and returns `32`. [Source](fulminating_farmland.nv) · [Puzzle](https://adventofcode.com/2026/day/2)

### 2026 Day 3 · Foggy Forest

Run from the project root with the forest map on standard input.

```rc
./nervous -I -L lib -r examples/foggy_forest.nv main <input
./nervous -I -L lib -r examples/foggy_forest.nv part2 <input
```

`main` counts grid-aligned squares. `part2` counts squares at every angle by rotating a candidate side (dx, dy) to (−dy, dx) and looking up the other two trees. Each entry returns one integer. To save the program use `./nervous -L lib -c examples/foggy_forest.nv >forest.nvb`, then run `./nervous -I -X forest.nvb part2 <input`. [Puzzle](https://adventofcode.com/2026/day/3) · [Source](foggy_forest.nv)

### 2026 Day 4 · Perilous Pier

`main` finds the shortest repeating printer program for each line and sums the lengths. `part2` collects the lines in a list, reverses it once, joins the binaries in input order, and finds one program for the entire barcode. For a candidate length `k`, positions one or more multiples of `k` apart share a printer instruction. All known colors in that slot must agree. A `?` leaves the slot unconstrained, and the final repetition may end partway through.

Run these from the project root. Each published sample returns `16`. Use `<input4` to run either entry on your own barcode.

```rc
./nervous -I -L lib -r examples/perilous_pier.nv main <tests/puzzles/pier1.in
./nervous -I -L lib -r examples/perilous_pier.nv part2 <tests/puzzles/pier2.in
./nervous -L lib -c examples/perilous_pier.nv >/tmp/pier-$pid.nvb
./nervous -I -X /tmp/pier-$pid.nvb main <tests/puzzles/pier1.in
./nervous -I -X /tmp/pier-$pid.nvb part2 <tests/puzzles/pier2.in
rm /tmp/pier-$pid.nvb
```

[Solution](perilous_pier.nv) · [Puzzle](https://adventofcode.com/2026/day/4)

### 2026 Day 5 · Rhythmic Factory

Part 1 sums the distinct numbers a microwave can display in at most three button presses. The search keeps a list of newly reached displays for each depth and an integer map of all displays seen so far. The public sample gives `4268`.

Part 2 allows any number of presses on a four-digit display. A button that would display more than 9999 leaves the current value in place. The search finishes when a whole round discovers no new values. The sample sum is `35332647`.

```rc
./nervous -I -L lib -r examples/rhythmic_factory.nv main <tests/puzzles/factory.in
./nervous -I -L lib -r examples/rhythmic_factory.nv part2 <tests/puzzles/factory.in
```

[Solution](rhythmic_factory.nv) · [Puzzle](https://adventofcode.com/2026/day/5)

### 2026 Day 6 · Obscured Airfield

Part 1 finds the center of an odd square from its wire connections. Start at every light with fewer than four neighbors and follow wires one layer at a time. The center is the last light reached. The public sample returns `6`.

Part 2 uses the known coordinates of lights 1, 2 and 3 to orient the grid. Distances from two of the corners give the sum and difference of the target's coordinate offsets from light 1. The sample uses its own anchors and asks for light 7, giving `${12, 22}`. The `part2` entry uses the puzzle anchors and finds light 2026.

```rc
./nervous -I -L lib -r examples/obscured_airfield.nv main <tests/puzzles/airfield.in
./nervous -I -O -L lib -r examples/obscured_airfield.nv part2_sample <tests/puzzles/airfield.in
./nervous -I -O -L lib -r examples/obscured_airfield.nv part2 <input6
```

With `-O`, Part 2 writes one line in the puzzle's `x,y` format to stdout. The launcher reports the return value `'ok` on stderr. Omit `-O` to get the coordinate tuple.

[Solution](obscured_airfield.nv) · [Puzzle](https://adventofcode.com/2026/day/6)

### 2026 Day 7 · Backup shovel

Start at `SHOVEL` and follow its references. Each resolved location is cached for other branches. The sample includes an unrelated reference to an undefined location and prints `10185,13797`.

```rc
./nervous -I -O -L lib -r examples/backup_shovel.nv main <input7
```


Part 2 treats every instruction as an equation and eliminates other names before `X`. This also works when two instructions give the same midpoint but its coordinates are unknown. Run `./nervous -I -O -L lib -r examples/backup_shovel.nv part2 <input7` for the barrel coordinates. The [Part 2 regression](../tests/puzzles/barrel.in) is a constructed example with an undetermined midpoint.

[Solution](backup_shovel.nv) · [Sample](../tests/puzzles/shovel.in)

### 2026 Day 8 · Word Pass

Each step appends a reversed slice of the growing string. The solver traces each requested letter back to the seed. Part 1 reads the sample at position 60 and prints `dceacbed`. Part 2 adds `100000000000000` to the one-based start and prints `edebcaac` for the same sample.

```rc
./nervous -I -O -L lib -r examples/word_pass.nv main <tests/puzzles/word_pass.in
./nervous -I -O -L lib -r examples/word_pass.nv part2 <tests/puzzles/word_pass.in
```

Use `<input8` for your own password. [Solution](word_pass.nv) · [Sample](../tests/puzzles/word_pass.in) · [Puzzle](https://adventofcode.com/2026/day/8)

### 2026 Day 11 · Sprawling Warehouse

Part One starts the accumulator at item number 2026 and reads one instruction at a time. Both parts use a [bulk line fold](../docs/collections.md#folding-lines) with a callback capturing the selected mode. Each comparison uses the accumulator value before that instruction. The sample ends at location 3545.

```rc
./nervous -I -L lib -r examples/sprawling_warehouse.nv main <input11
```

Part Two counts the starting locations that finish at item 2026. Initially every integer has one origin. Each instruction moves ranges of equal counts and adds their counts wherever the ranges overlap. A strict guard introduces at most two new boundaries, so the solver can cover negative and positive locations in a single pass through the program. The sample has 40 locations.

```rc
./nervous -I -L lib -r examples/sprawling_warehouse.nv part2 <input11
```

### 2026 Day 12 · Unfathomable Workshop

Each room records the shortest paths between its exterior doors. Combining these distances across adjacent rooms costs one extra step per crossing. The solver builds the mundane rooms first, then combines nine layers of plans for the initial deployment and eight recursive expansions. The sample takes 19472200 steps.

```rc
./nervous -I -L lib -r examples/unfathomable_workshop.nv main <input12
```

[Solution](unfathomable_workshop.nv) · [Sample](../tests/puzzles/workshop.in) · [Puzzle](https://adventofcode.com/2026/day/12)

### 2022 Day 12 · Hill Climbing Algorithm

```rc
./nervous -I -L lib -r examples/hill_climbing.nv main <tests/puzzles/hill.in
./nervous -L lib -c examples/hill_climbing.nv >/tmp/hill-$pid.nvb
./nervous -I -X /tmp/hill-$pid.nvb main <tests/puzzles/hill.in
```

Both runs return `${31, 29}`. A single breadth-first search starts at `E` and follows each permitted climb in reverse. The first lowest-elevation cell dequeued gives part 2. Reaching `S` gives part 1. Each cell is marked visited when enqueued. An unreachable answer is the atom `'unreachable`. [Puzzle](https://adventofcode.com/2022/day/12) · [Solution](hill_climbing.nv) · [Grid and queue APIs](../docs/collections.md#byte-grids)

### 2026 Day 1 · Dusty Shed

```rc
./nervous -I -O -L lib -r examples/dusty_shed.nv main <day1.in
```

The solver counts IDs with `intmap` and returns the products for the three most frequent and three least frequent IDs. With the stdout device enabled, the public sample prints two lines:

```text
Part 1: 186276
Part 2: 193050
```

The CLI reports the root result on stderr. Omit `-O` to get the original answer tuple `${186276, 193050}`. Supply your input as `day1.in`. [Solution](dusty_shed.nv) · [Collection API and idioms](../docs/collections.md) · [Puzzle](https://adventofcode.com/2026/day/1)

## Examples

Current examples, roughly in reading order:

- `arithmetic.nv` - checked integer arithmetic; root value 51.
- `pingpong.nv` - `self`, `spawn`, `!`, selective receive, `exit`; root value 42.
- `rpc.nv` - Ref-correlated request/reply that skips an earlier unmatched message; root value 42.
- `hello.nv` - host output with `print`.
- `sieve.nv` - processes as data: a prime sieve built from a chain of filter processes, each a tail-recursive receive loop whose three candidate cases are guarded receive clauses (`when`, D060). Sieves to 10000 by default (1229 primes); `main 1023` or any integer argument sets the limit.
- `ring.nv` - message passing: a token circulates a ring of ten processes for 2000 laps; root value 20000. Every node handles 2000 messages in one frame. `main nodes laps` sets the size; `main 65535 2000` is the benchmark that motivated D059's run queue.
- `isolation.nv` - fault isolation: one of three workers faults (`divide_by_zero`); its siblings and the root are unaffected, and the root detects the missing reply with `after`. For the monitored form, `spawn_monitor` registers for the child’s actual outcome even if it faults immediately (D093).
- `protocol.nv` - binaries (milestone 09 exit criterion): a length-prefixed protocol. Frames `<<length:16, payload/binary>>` are sent to a consumer in chunks that split frames; the consumer buffers and decodes every complete frame, waiting when one is incomplete. Root value `${<<104, 105>>, <<1, 2, 3>>, <<>>, 3}`.
- `ioserver.nv` - a printer actor formats terms with `print` and acknowledges writes by Ref. For byte-oriented device I/O, see [the io module](../lib/io.nv) and [the TCP echo example](echo.nv).

Every example runs unchanged under `-p N` (milestone 10); `sieve.nv` and `ring.nv` are the two used to accept multicore correctness (`nervous -s -p 4 -r examples/sieve.nv main 5000`, `nervous -s -p 2 -r examples/ring.nv main 1000 2000`). `bench/cpubound.nv` is the CPU-bound shape and lives under `bench/` because its purpose is measurement.

Still wanted (in the order the language will be able to express them):

- a receive-timeout example on its own;
- a registry/key-value server using a collection of entries;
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

### Mount a Nervous 9P file server

`hello9p.nv` serves a root directory containing one file, `hello` (mode `0444`). The example handles a single 9P2000 connection serially, negotiates a maximum 2048-byte message, and accepts an unauthenticated attach to the default tree. The example supplies the name and bytes to the shared `ninep` module, which implements the wire protocol and file handles.

From the project root in rc, use a fresh service name and an empty mount point:

```rc
@{
    rfork n || exit namespace
    name=hello9p-$pid
    mnt=/tmp/$name
    mkdir $mnt || exit mkdir
    srv -e 'exec ./nervous -U 0 -L lib -r examples/hello9p.nv main' $name || exit post
    @{rfork n && mount /srv/$name $mnt && cat $mnt/hello && unmount $mnt}
    rm /srv/$name
    rm $mnt
}
```

`cat` prints `Hello from Nervous on 9front!` followed by a newline. After unmount and removal of the posting, the server receives EOF and returns `'ok` on stderr. The regression exercises the same kernel mount in a disposable service directory, checks directory and offset reads, and attempts to overwrite the file. [Server source](hello9p.nv) · [Mount regression](../tests/io/hello9p.rc)

### Mount an actor-backed counter

`counter9p.nv` exports `value` (0444) and `ctl` (0222) at the root of the mount. Read `value` and send commands to `ctl`. Both files use one actor, which owns the signed 64-bit value, which starts at zero in a fresh state directory. An integer sets it, and `add N` applies a signed delta. Each successful write is one complete command at offset zero. A trailing newline is optional. Opening with `>` leaves the value intact until the actor accepts the command.

Run these lines in rc from the project root. Keep the shell open to use the mount:

```rc
name=nervous-counter-$pid
mnt=/tmp/$name
mkdir $mnt
# Pick a stable directory on a writable 9front filesystem.
state=$home/counter-state
if(! test -d $state) mkdir $state
srv -e 'exec rc examples/counter9p.rc $state' $name
rfork n
mount /srv/$name $mnt

cat $mnt/value
echo 41 >$mnt/ctl
echo add 1 >$mnt/ctl
cat $mnt/value
```

The reads print `0` and `42`. Each new open sees the latest committed value. A reader already partway through a number finishes its original snapshot. Malformed commands and overflow fail the write and preserve the value. The new namespace keeps the mount out of the server's own namespace. When finished, run:

```rc
unmount $mnt
rm /srv/$name
rm $mnt
```

To give separate TCP clients their own 9P sessions, run the persistent counter from the project root with `-tcp`. The launcher reads a numeric listen address on stdin and prints its bound address on stdout. Use a state directory belonging to this server. For example, this runs until DEL:

```rc
state=$home/counter-tcp-state
if(! test -d $state) mkdir $state
awk '$3=="4u"{printf "%s!0",$1; exit}' /net/ipselftab |
    rc examples/counter9p.rc -tcp $state
```

From a client rc, use the printed address for `address` and an existing mount point for `mnt`. Each separate dial gets its own session. All mounts see the same counter. Each of the four TCP slots allows two seconds to finish a started frame. An established mount may stay idle between requests. The example gives the dial and mount a single 1.5-second client deadline, including time in the TCP backlog. When all four slots are occupied, the listener holds the next connection for up to three seconds and immediately closes further accepted connections while that place is taken. If the mount fails at capacity, retry with a fresh dial. The server accepts unauthenticated 9P2000 clients. [Session deadlines](../docs/ninep.md#independent-tcp-sessions)

```rc
rfork n
if(alarm 1.5 aux/dial tcp!^$address /bin/mount -n /fd/0 $mnt){
    cat $mnt/value
    echo add 1 >$mnt/ctl
    unmount $mnt
}
```

For clients with independent sequences, use `op CLIENT:SEQ COMMAND`. Assign each writer a distinct, stable numeric client ID (1–2147483647). Each client allocates its own increasing sequence numbers (1–4294967295) and retains the ID, sequence and command across reconnects. Requests may arrive out of order. Any writer with access to `ctl` can supply a client ID, so cooperating writers must agree on ownership.

```rc
echo op 17:1 add 1 >$mnt/ctl
echo op 18:1 add 10 >$mnt/ctl
echo done 17 through 1 >$mnt/ctl
```

`done CLIENT through N` permanently closes that client's sequence numbers 1 through N, including gaps that never arrived. Send it once every operation in that prefix has a known outcome or may be abandoned. Later writes in the closed prefix receive `operation ID retired`. Repeating the declaration or sending a lower cutoff succeeds without another journal write. Higher numbers and other clients remain usable. After a client restart, resume its saved sequence or allocate a fresh client ID. Use a fresh client ID when its sequence space is exhausted.

#### A restartable rc client

Use the same local state directory every time you run this client. Assign client 17 to one writer and reconnect it to the same logical counter after a disconnect. Run these commands from the repository root, using the mounted counter directory for `$mnt`.

```rc
client=examples/counter-client.rc
state=$home/counter-client-17
rc $client $state init 17
rc $client $state $mnt add 1
# After a lost reply, remount the counter and start a fresh client process.
rc $client $state $mnt resume
# This is a new request, with the next sequence number.
rc $client $state $mnt add 0
```

`init` creates a new private state directory and refuses to replace an existing one. `add N` and `set N` take canonical signed decimal integers. Before sending an update, the client saves its ID, sequence, operation and operand. An uncertain write leaves that command pending. A new submission is refused until `resume` replays it. Calling `resume` with a settled state reports the saved result locally. Arithmetic overflow is a settled rejection and is reported again on resume.

The state is a single empty directory named for the pending command or last settled result. Under 9front's `lock`, each transition uses a same-directory rename. A client process that exits on either side of the rename leaves one complete state. Keep the state on a filesystem supporting same-directory rename and exclusive locks. The `wire` and `reply.err` files are scratch. A new submission sends `done CLIENT through LAST` only after the previous outcome has been recorded locally. If that retirement fails, the new operation has no sequence yet. Submit it again after reconnecting. Keep the state directory when restarting; initializing another writer with the same ID can reuse sequences.

If both processes stop with a write pending, restart and mount the server with its original state directory, then run `resume` with the original client state directory. The server reads its journal before serving. The client resends the saved ID and command. A matching receipt supplies the reply without advancing the value or file version. The joint restart regression exercises this sequence after withholding the first write reply. [Client and joint restart regression](../tests/io/counter-client.rc)

If the reply to `done 17 through 1` is lost while submitting sequence 2, the client still records sequence 1 as settled. After reconnecting to the recovered server, submit the intended update again. The client repeats the same retirement and assigns sequence 2 after its acknowledgement. Calling `resume` at this point only reports the saved result for sequence 1.

#### Global operation IDs

The original global-ID form also accepts a positive signed 64-bit number, shared across all clients. For example, if this client allocated ID `701`, its first attempt and every retry use the same line:

```rc
echo op 701 add 1 >$mnt/ctl
```

The counter keeps a **receipt** for each live ID: the command and its original outcome. Retrying the same assignment or addition returns that outcome, including an arithmetic overflow, without changing the value or qid version. A different operation or operand under that ID fails with `operation ID conflict`. Numeric operands are compared as integers. Malformed commands do not reserve an ID. Plain integers and `add N` still apply once per write and are unsafe to automatically retry after a lost reply.

Once the client knows the outcome and will no longer need it, it can retire that exact ID:

```rc
echo retire 701 >$mnt/ctl
```

A repeat retirement succeeds, so the client can repeat this command if its reply is lost. A later `op 701 ...` fails with `operation ID retired` and leaves the value and qid version unchanged. The original outcome is gone. Retiring an unknown ID fails with `unknown operation ID` and leaves it available for a future operation. IDs are shared across writers, so clients retire only their own IDs and never reuse them. The server merges adjacent retired IDs and preserves the gaps for other writers.

Restart with the same state directory to recover the value, qid version, live receipts, retired IDs and each client’s cutoff. The launcher uses 9front's `lock` to hold the directory for one running counter. Choose a different directory for an independent counter. The one-argument Nervous entry (`-U 0` alone) remains available for a deliberately memory-only instance.

The **journal** is the counter's on-disk history. The actor appends a 25-byte record to `counter.journal` before acknowledging a new keyed command, successful unkeyed write, or retirement that advances the recorded state. Repeated retirements, retries and conflicts add no records. On restart the actor replays complete commands, ignores a torn final append, and rejects an invalid complete record.

To compact a mounted, persistent counter, issue one control write:

```rc
echo checkpoint >$mnt/ctl
```

The write returns when the live actor has replaced the journal. Other counter requests wait during compaction. The **checkpoint** replaces that history with the value, qid version, live receipts and retired ID ranges. Later writes append to it. A fresh checkpoint occupies 42 bytes plus 17 per live receipt, 9 per client with a cutoff, 9 per isolated retired global ID, and 17 per contiguous range of two or more retired global IDs. Consecutive IDs from a client-owned block can collapse to one range. Scattered random IDs can still require one marker apiece.

The counter example implements these rules in Nervous. The language provides actors, messages and binary matching. The `io` and `ninep` modules provide file access and the 9P interface. Other actors and 9P services choose their own persistence and retry rules.

The actor first writes a complete image to `counter.pending`, sealed with a receipt count and checksum. It then copies that image over the journal and clears the pending file before serving another request. If the server stops during preparation, it recovers from the existing journal. If it stops during replacement, startup reinstalls the sealed image. Keep both files together in the state directory. This protocol covers a server process restart on a filesystem that retains completed writes. Power-loss durability depends on the backing filesystem.

[Counter source](counter9p.nv) · [9P file API](../docs/ninep.md) · [Mount regression](../tests/io/counter9p.rc) · [Restart regression](../tests/io/counter-restart.rc)

### Named node mapper

`nodemap.nv` runs a per-host mapper. Supply its numeric listening address on standard input. [Node sessions](../milestones/25-node-sessions.md) · [Starting and using the mapper](../milestones/26-node-mapper.md)
