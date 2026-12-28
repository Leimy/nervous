# Collections in Nervous

Use [lists](#lists) for sequences, [maps](#maps) for ordered lookup,
[hashmap](#unordered-hash-maps) for unordered lookup by any term,
[sets](#sets) for unique elements and [intmap](#integer-maps) for
integer-only keys. Use a [deque](#fifo-queues) for arrival order or a
[priority queue](#priority-queues) to choose the next job by cost. Import the modules you need and compile with `-L lib`.
All updates leave earlier versions usable. Some older APIs, including
the FIFO implementation, also use explicit tuple chains.

## Lists

```nv
import lists;

fn main() {
    tail = [2, 3];
    xs = [1 | tail];
    [first | rest] = xs;
    ${first, rest, lists.reverse(xs)}
}
```

This returns `${1, [2, 3], [3, 2, 1]}`. Prepending takes constant time and retains the original tail. Reversal takes linear time. `[x, y]` matches exactly two elements, while `[x, y | _]` accepts more. `is_list(x)` works in guards and returns true for the empty list. Local actors can send lists and pass them as spawn arguments.

For chunks of bytes, `binary_join(["ab", "", "c"])` returns the binary `"abc"`. The older pair-chain input remains supported. Perilous Pier prepends each line, reverses once, and joins the chunks at EOF. [Day 4 solver](../examples/perilous_pier.nv)

The [lists module](../lib/lists.nv) takes the sequence first. All linear
walks use tail calls. [Pass a function](#list-callbacks) to transform
elements, select a subset or compute a running result.

| Operation | Result |
|---|---|
| `length(xs)`, `member(xs, x)`, `delete(xs, x)` | Count, exact membership, or a list with the first matching element removed |
| `reverse(xs)`, `reverse(xs, tail)` | Reversed elements followed by the optional list tail |
| `append(xs, ys)`, `concat(xss)` | Join two lists, or concatenate one level of a list of lists |
| `at(xs, i)` | Zero-based `${'ok, value}` or `'none` for an out-of-range integer |
| `split(xs, n)`, `take(xs, n)`, `drop(xs, n)` | `${prefix, suffix}`, just the prefix, or just the suffix. Nonnegative counts clamp at the end. |
| `zip(xs, ys)`, `unzip(pairs)` | List of pairs, or a pair of lists. Unequal lengths exit with `'length_mismatch`. |
| `seq(lo, hi)`, `sum(xs)` | Inclusive ascending integer range (empty if reversed), or checked numeric sum starting at zero |
| `min(xs)`, `max(xs)` | `${'ok, element}` or `'none` on an empty list |
| `sort(xs)`, `usort(xs)`, `merge(xs, ys)` | Stable merge sort, sorted distinct terms, or a stable merge of two already sorted lists |

Sorting uses O(n log n) comparisons and O(log n) nested calls.
`lists.usort([2, 1.0, 1, 2])` returns `[1, 1.0, 2]`.

## List callbacks

Filter a sequence, square the selected numbers and add the results.

```nv
import lists;

fn square(x) { x * x }

fn main() {
    limit = 3;
    keep = fn(x) { x >= limit };
    xs = lists.filter([1, 2, 3, 4, 5], keep);
    squares = lists.map(xs, fn square);
    lists.foldl(squares, 0, fn(x, sum) { sum + x })
}
```

Here `keep` captures `limit`. You can also call it directly as `keep.(4)`.
The [runnable example](../examples/callbacks.nv) returns the predicate
from a helper. Run `./nervous -L lib -r examples/callbacks.nv main` to get `50`.

| Operation | Behavior |
|---|---|
| `lists.map(xs, f)` | Return a list of `f.(x)` results in input order. |
| `lists.filter(xs, f)` | Keep `x` if `f.(x)` returns `'true`. Drop it on `'false`. Any other result faults `match_fail`. |
| `lists.foldl(xs, initial, f)` | Replace the accumulator with `f.(x, acc)` for each element and return the final value. |

Each operation checks that `f` is a function, even on an empty list.
With no elements, map and filter return `[]` and fold returns `initial`.
No callback runs in that case. Otherwise callbacks run once per element,
left to right, in the calling actor. They can send, receive or fault.
The traversal uses constant frame depth. The callback can use its own frames.
[Function values and capture rules](semantics.md#function-values)

The executor can pass arguments and captures in registers. On ARM64 and
AMD64, the opt-in JIT can compile a simple arithmetic callback into a
hot loop. If the callback changes, the VM checks the new function
before using compiled code. Keep callback order and side effects in
mind when choosing an operation.
[Call measurements](../bench/runs/m43-calls/README.md)

### More list operations

| Operation | Behavior |
|---|---|
| `lists.any(xs, p)`, `lists.all(xs, p)` | Stop at the first decisive boolean. On `[]` return `'false` and `'true`, respectively. |
| `lists.find(xs, p)` | Stop at the first true predicate and return `${'ok, x}`. Return `'none` if none matches. |
| `lists.partition(xs, p)` | Return `${matching, other}`, preserving input order in both lists. |
| `lists.flatmap(xs, f)` | Concatenate the proper lists returned by `f.(x)`, one level deep. |
| `lists.foreach(xs, f)` | Call for effects in order. Ignore results and return `'ok`. |
| `lists.foldr(xs, initial, f)` | Call `f.(x, acc)` from last to first, using a reversed list and bounded stack space. |
| `lists.sort_by(xs, key)` | Stable ascending order by `key.(x)`. Equal keys retain arrival order. |
| `lists.group_by(xs, key)` | Return a map of key to matching items in arrival order. |

Predicates must return `'true` or `'false`. Callbacks run in the caller
and faults propagate. Both key operations evaluate each key once in
input order, even if the function sends a message. The sorter uses the
original position to break ties. The grouping operation uses exact map
keys. Keep `maps.nv` alongside `lists.nv` when copying the library.

## Maps

`maps` accepts any Nervous term as a key or value. This example records a
service on two different nodes. For an example that also uses sets, run
[service_counts.nv](../examples/service_counts.nv) with `./nervous -L lib -r examples/service_counts.nv main`.

```nv
import maps;

fn main() {
    a = maps.put(maps.new(), ${'limb, 'counter}, 7);
    b = maps.put(a, ${'zombie, 'counter}, 42);
    'none = maps.get(a, ${'zombie, 'counter});
    ${'ok, 42} = maps.get(b, ${'zombie, 'counter});
    maps.values(b)
}
```

The result is `[7, 42]`. Updates return new values and share the
unchanged subtrees of an AVL tree. Lookup, insertion and deletion use
O(log n) key comparisons. A comparison can itself walk a long key.

On the way back from an insertion, `maps.put` checks the updated child's
height. If it is still below the old parent height, the parent stays
balanced at that height. The update copies the parent, recomputes its
size and shares the unchanged sibling. Replacing a value keeps the size
unchanged. Deletion can shorten a subtree, so `maps.remove` checks the
balance at every ancestor. Existing maps and iterators keep their
original contents.

Use [intmap](#integer-maps) for integer-only workloads that need floor
lookup or the specialized AVL JIT.

| Operation | Result |
|---|---|
| `maps.new()`, `maps.size(m)`, `maps.is_empty(m)` | Empty map, cached entry count, or boolean |
| `maps.put(m, key, value)`, `maps.remove(m, key)` | Updated map. Removing a missing key is harmless. |
| `maps.has(m, key)`, `maps.get(m, key)` | Boolean membership, or `${'ok, value}` on a hit and `'none` on a miss |
| `maps.get(m, key, default)` | Unwrapped value or the supplied default. The default is evaluated even on a hit. |
| `maps.from_list(pairs)`, `maps.merge(a, b)` | Last pair for each key wins. In a merge, `b` wins. |
| `maps.to_list(m)`, `maps.keys(m)`, `maps.values(m)` | Proper lists of `${key, value}` pairs, keys or values, all in key order |
| `maps.iterator(m)`, `maps.next(it)` | Snapshot cursor, then `${key, value, next_cursor}` or `'end` |
| `maps.equal(a, b)` | Same keys and structurally equal values, independent of tree shape |

### Updating and traversing maps

`maps.update_with` is handy for counting without a separate missing-key
case in the caller.

```nv
import lists;
import maps;

fn frequencies(words) {
    lists.foldl(words, maps.new(), fn(word, counts) {
        maps.update_with(counts, word, fn(n) { n + 1 }, 1)
    })
}
```

| Operation | Result |
|---|---|
| `maps.update(m, k, v)` | Replace an existing value. Return `${'ok, updated}` or `'none`. |
| `maps.update_with(m, k, f)` | Same result shape, computing `f.(old)` on a hit only. |
| `maps.update_with(m, k, f, initial)` | Return the new map directly. Insert `initial` on a miss and call `f.(old)` on a hit. The argument `initial` is evaluated in either case. |
| `maps.take(m, k)` | Return `${'ok, value, remaining_map}` or `'none`. |
| `maps.fold(m, initial, f)` | Call `f.(key, value, acc)` in key order and return the final accumulator. |
| `maps.map(m, f)` | Keep the keys and replace each value with `f.(key, value)`. |
| `maps.filter(m, p)` | Keep entries where `p.(key, value)` returns `'true`. |
| `maps.merge_with(a, b, f)` | Keep one-sided entries. For shared keys use `f.(key, left_value, right_value)`. |

Callbacks in `maps` and `sets` run in ascending key order. `maps.fold` walks
the tree directly with O(log n) pending frames. `maps.map` preserves
the tree shape. Filtering rebuilds the selected bindings, with up to
O(n log n) comparisons. Keep an iterator for partial or resumable scans.

## Unordered hash maps

Use [hashmap](../lib/hashmap.nv) for immutable dictionaries when traversal
order does not matter. Import it explicitly with `-L lib`. This example
returns 7 and the old snapshot still reports 5 successes.

```nv
import hashmap;

fn main() {
    counts = hashmap.from_list([${'ok, 5}, ${'retry, 1}]);
    next = hashmap.put(counts, 'ok, hashmap.get(counts, 'ok, 0) + 1);
    ${'ok, 5} = hashmap.get(counts, 'ok);
    hashmap.fold(next, 0, fn(_, n, total) { total + n })
}
```

| Operation | Result |
|---|---|
| `hashmap.new()`, `hashmap.size(m)`, `hashmap.is_empty(m)` | Empty map, cached count or boolean |
| `hashmap.get(m, k)`, `hashmap.has(m, k)` | `${'ok, value}` or `'none`, and boolean membership |
| `hashmap.get(m, k, default)` | Value or the eagerly evaluated default |
| `hashmap.put(m, k, v)`, `hashmap.remove(m, k)` | Updated map. A missing removal returns the original map. |
| `hashmap.from_list(pairs)`, `hashmap.to_list(m)` | Build from a proper list of `${key, value}` pairs, last value wins. Export in unspecified order. |
| `hashmap.fold(m, initial, f)` | Visit each binding once with `f.(key, value, accumulator)` in unspecified order |
| `hashmap.equal(a, b)` | Compare bindings using exact term equality for keys and values |

The [hash array mapped trie](../lib/hashmap.h) shares unchanged subtrees
with earlier versions in the same actor. Updates copy only the affected
path. Four bits of hash select a branch at each of up to eight levels.
Distinct keys with equal hashes share a balanced tree. Comparisons still
use the complete keys. The hash is deterministic and unkeyed.

Keep the representation private. Send a map in a local message like any
other term. The receiving actor gets a copy. Use pairs to cross a storage
or protocol boundary. Convert with `maps.from_list(hashmap.to_list(m))`
when you want sorted traversal or an ordered cursor. The reverse conversion
is `hashmap.from_list(maps.to_list(m))`.

Retaining old versions keeps the shared nodes live. Releasing the last
reference lets the collector reclaim them, though the actor can keep
its heap capacity. [Memory and GC comparison](../bench/map-build/hamt-retention/README.md)

## Sets

`sets.from_list(["west", "east", "east"])` contains two distinct binaries.
`sets.to_list` returns them in order. The [set module](../lib/sets.nv)
uses a map with one fixed value per key.

| Operation | Result |
|---|---|
| `sets.new()`, `sets.from_list(xs)`, `sets.to_list(s)` | Empty set, distinct elements, or sorted proper list |
| `sets.add(s, x)`, `sets.remove(s, x)` | New set with or without `x` |
| `sets.size(s)`, `sets.is_empty(s)`, `sets.member(s, x)` | Count, emptiness or membership |
| `sets.union(a, b)`, `sets.intersection(a, b)`, `sets.difference(a, b)` | Either input, both inputs, or elements in `a` absent from `b` |
| `sets.is_subset(a, b)`, `sets.is_disjoint(a, b)`, `sets.equal(a, b)` | All of `a` in `b`, no shared element, or identical members |
| `sets.iterator(s)`, `sets.next(it)` | Snapshot cursor, then `${element, next_cursor}` or `'end` |

`sets.fold(s, initial, f)` passes `f.(element, acc)` each member once.
`sets.filter(s, p)` keeps members with true predicates. `sets.map(s, f)`
returns a new set of `f.(element)` results. Equal results collapse to
one member, so the new set can be smaller.

## Key equality and order

Keys use ordinary exact equality. `1` and `1.0` are different keys,
while `-0.0` and `0.0` refer to the same one. Binary keys compare all
bytes, including embedded zeroes. Atoms compare by name. Local PIDs
and references compare by identity and stay opaque. The [total order](semantics.md#collection-order)
also drives `lists.sort` and both iterators.

Treat map and set representations as private. Ordinary `==` compares
the actual tuple tree, so two insertion orders can produce different
terms for the same bindings. Compare contents with `maps.equal`,
`hashmap.equal` or `sets.equal` for two values of the same collection
type. For a collection used as a key, convert to a canonical ordered list
if equivalent contents should match. For hash maps, sort the pairs from
`hashmap.to_list` first. Apply the same rule to nested collections.

A local message copies the data it carries. Send only the keys or
values the receiver needs. Cursors retain part of a tree and are
intended for local traversal. Existing term-depth, message-size and
wire-codec limits still apply.

## Integer maps

Import `intmap` and compile with `-L lib`. Values can be any Nervous term. The public operations are:

| Operation | Result |
|---|---|
| `intmap.new()` | An empty map |
| `intmap.get(map, key)` | `${'ok, value}` when present, or `'none` when absent |
| `intmap.put(map, key, value)` | A new map with the key inserted or its value replaced |
| `intmap.floor(map, key)` | `${k, value}` for the greatest key `k <= key`, or `'none` |
| `intmap.remove(map, key)` | A map without that key, including when it was already absent |
| `intmap.iterator(map)` | A cursor at the lowest key in this version of the map |
| `intmap.next(cursor)` | `${key, value, next_cursor}` in ascending key order, or `'end` |

A stored value of `'none` is distinguishable from a missing entry because a successful lookup wraps the value in a tuple. Bind the result of `put` to a fresh name or pass it into the next recursive call. Earlier versions remain usable. The implementation is an AVL tree. Lookup and update take O(log n) key comparisons, and an update shares untouched subtrees with the earlier map.

### Counting and membership

A frequency table needs one lookup and one update per input ID:

```nv
import intmap;

fn bump(counts, id) {
    match intmap.get(counts, id) {
        'none => intmap.put(counts, id, 1);
        ${'ok, count} => intmap.put(counts, id, count + 1)
    }
}
```

For a visited set of integer IDs, store `'true` at each ID and test for `${'ok, 'true}`. To visit every key in ascending order, pass the cursor returned by each `next` to the next call. The traversal takes O(n) time and O(log n) cursor space. Dusty Shed prepends each newly seen ID to a list and keeps its frequency in the map. At EOF it walks the IDs in reverse order of first appearance, so equal counts keep the same tie order. [Implementation](../lib/intmap.nv) · [Dusty Shed](../examples/dusty_shed.nv) · [Collection regression](../tests/puzzles/helpers.nv)

## Feeding a collection from input

Open a reader with `reader = lines.open(input)` and use the same PID for each `lines.readline(reader)`. On `${'ok, line}`, update the collection and continue. Close the reader when the loop returns, including after an error. For numeric IDs, pass each line to `decimal.parse` before updating the map. Codes such as `"007"` and `"7"` then designate the same integer key. Sonar Sweep uses these input helpers with only a sliding window. [Input helper contract and examples](../examples/README.md#puzzle-input-and-collections)

For a single consumer reading through EOF, `lines.bulk(input)` creates
a local cursor. Call `lines.next(cursor)` and pass the returned cursor
to the next call. It requests up to 4,096 bytes at a time and retains
a chunk and offset between rows. A short read can be followed by more
data. LF, CR and CRLF end a line, including when CRLF spans two reads.
The final unterminated line is delivered once. The 4 KiB refill size
does not limit the length of a line.

The cursor borrows the device. Discarding the cursor leaves the
device open but loses any unread bytes already buffered. Use one
reader per stream. `lines.reader(input)` remains the 256-byte cursor.
For a reader PID with a close request and owner monitoring, use
`lines.open(input)`.

### Folding lines

Pass a `lines.reader(input)` or `lines.bulk(input)` cursor, or the PID
returned by `lines.open(input)`. The callback runs in the consumer.
The caller still owns the source and closes a reader PID with `lines.close`.

- `lines.fold(source, initial, f)` calls `f.(line, acc)`. Every return
  value becomes the next accumulator. EOF returns `${'ok, acc}`.
- `lines.foreach(source, f)` calls `f.(line)` for effects and returns
  `'ok` at EOF. An I/O error propagates from all three operations.
- `lines.fold_while(source, initial, f)` expects `${'cont, acc}` to keep
  reading, `${'error, reason}` to return an error immediately or
  `${'halt, acc}` to pause after this line. EOF returns `${'ok, acc}`.
  A pause returns `${'halt, acc, rest}`. Resume from `rest` to preserve
  unread bytes, including the second half of a CRLF across chunks.

```nv
import lines;
import lists;

fn headers(source) {
    result = lines.fold_while(source, [], fn(line, acc) {
        if line == "" { ${'halt, lists.reverse(acc)} }
        else { ${'cont, [line | acc]} }
    });
    match result {
        ${'ok, reversed} => ${'ok, lists.reverse(reversed)};
        other => other
    }
}
```

After `${'halt, headers, rest}`, `lines.fold(rest, 0, fn(_, n) { n + 1 })`
counts the body lines. The reader requests no further line after a halt.
A device read may already have buffered more data. See the
[reader actor](../examples/password_philosophy.nv) and
[bulk cursor](../examples/sprawling_warehouse.nv) examples.

## Byte grids

`bytegrid.read(input)` reads a nonempty rectangle of bytes through a local `lines.bulk` cursor. It stops at EOF or the first error and leaves the device open. On malformed input, read-ahead may already have consumed bytes after the bad row. It returns `${'ok, grid}`, an I/O error, or a shape error (`'empty_grid`, `'empty_row`, or `'ragged_row` wrapped in an error tuple). To build a grid one row at a time, start with `bytegrid.new()` and keep the grid returned by each `bytegrid.add_row(grid, binary)`. A grid returned by `read` stores a flat immutable binary. The reader validates each line and joins the rows once at EOF. Lookup at either a cell ID or an (x, y) coordinate takes constant time. The returned byte is an unsigned integer from 0 through 255. Repeated `add_row` calls starting from `new()` use an integer map of rows, with logarithmic row lookup and insertion. Appending to a grid returned by `read` copies its flat binary. In both cases older grid values stay usable.

Coordinates start at zero in the upper left. `bytegrid.width(grid)` and `bytegrid.height(grid)` give the dimensions.

For a sequential scan, `bytegrid.cells(grid)` returns one binary in row-major order, with no line separators. A grid returned by `read` shares its existing immutable binary. For an incrementally constructed grid, `cells` traverses the rows in order and joins them once per call. An empty grid returns `<<>>`. Keep the returned binary while scanning.

`bytegrid.get(grid, x, y)` and `bytegrid.get(grid, cell)` return `${'ok, byte}` for a valid position and `'none` otherwise. The row-major cell ID is `y * width + x`, so it also works as an integer-map key. `bytegrid.neighbors_list(grid, cell)` returns a proper list of in-bounds IDs in left, right, up, down order. An invalid or isolated cell yields `[]`. The original `bytegrid.neighbors(grid, cell)` returns the same IDs in a pair chain ending in `'end`.

An ordinary binary supports the same indexed read that the grid uses internally. A match can supply its own fallback.

```nervous
fn byte_at(bytes, offset) {
    match bytes {
        <<_:offset/binary, byte:8, _/binary>> => ${'ok, byte};
        _ => 'none
    }
}
```

## Choosing storage for a search

Use a **byte grid** when each position contains a byte, such as a tree marker or elevation. Use **bitseen** for membership over a dense range of integer cell IDs (`0` through `n - 1`). It stores eight flags per byte. Start with `bitseen.new(n)`; `get(set, cell)` returns `'none` or `'true`, and `put(set, cell, value)` marks membership and returns the new set. Supply in-range cell IDs. Marking a previously clear bit copies the immutable bitmap, so frequent updates on a large sparse domain can be costly. Use an **integer map** for sparse keys or to associate a value such as a distance with each key. Use a **FIFO** for the order in which a breadth-first search visits cells. [Grid measurements](../bench/m31-grid/README.md)

## FIFO queues

Start with `fifo.new()`. Append any term with `next = fifo.push(queue, item)`. Calling `fifo.pop(next)` returns `${'ok, oldest, rest}` or `'empty`. Pass the returned queue to the next operation. Older versions retain their contents. `fifo.push_front(q, x)` and `fifo.pop_back(q)` give the same operations
at the opposite ends. `fifo.is_empty(q)` takes constant time.
`fifo.size(q)`, `fifo.from_list(xs)` and `fifo.to_list(q)` take linear time.
List order is front to back.

The existing two-chain representation is unchanged. When the requested
end is empty, split the other side roughly in half. Along a single
sequence of updates this gives amortized constant time at either end.
Repeatedly popping the same saved version can repeat the split.

## Priority queues

Use the persistent [heap](../lib/heap.nv) when a lower priority key
should run first. Equal priorities are served in insertion order. The
queue compares only priority keys and a local insertion number.

```nv
import heap;

fn main() {
    a = heap.push(heap.new(), 5, 'report);
    b = heap.push(a, 1, 'retry);
    c = heap.push(b, 1, 'ack);
    ${'ok, 1, 'retry, rest} = heap.pop(c);
    heap.peek(rest)
}
```

This returns `${'ok, 1, 'ack}`. `heap.peek(a)` still yields
`${'ok, 5, 'report}`. Empty queues return `'empty` from both operations.
`heap.size`, `heap.is_empty` and `heap.peek` take constant time. Push and
pop use O(log n) comparisons along the short right spines of a leftist
heap. Its left spine can be deep. For large queues, keep the structure
in the owning actor and exchange jobs through messages. Copies of whole
queues are subject to term depth and message limits.
