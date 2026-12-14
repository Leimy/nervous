# Collections in Nervous

Use a list for a variable-length sequence, a tuple for a fixed group, a binary for bytes, and `intmap` for lookup by signed integer key. Existing libraries also use chains of two-element tuples with an explicit terminator, including the FIFO representation below.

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

Start with `fifo.new()`. Append any term with `next = fifo.push(queue, item)`. Calling `fifo.pop(next)` returns `${'ok, oldest, rest}` or `'empty`. Pass the returned queue to the next operation. Older versions retain their contents. The queue uses two pair chains. Following one sequence of updates, each item moves to the front chain at most once, giving amortized constant time per operation.
