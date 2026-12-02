# Collections in Nervous

Use a tuple for a fixed group of values, a binary for bytes, and the `intmap` library for lookup by signed integer key. These are immutable values. A common variable-length sequence is a chain of pairs such as `${head, tail}` terminated by an atom such as `'end`. The program chooses its terminator and traverses the chain by pattern matching. Dusty Shed uses this representation for a bounded ranking of three IDs.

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

For a visited set of integer IDs, store `'true` at each ID and test for `${'ok, 'true}`. To visit every key in ascending order, pass the cursor returned by each `next` to the next call. The traversal takes O(n) time and O(log n) cursor space. To retain insertion order, record distinct IDs as they arrive. Dusty Shed keeps a second map from index to ID and walks those indices after EOF. This uses only the public map operations. [Implementation](../lib/intmap.nv) · [Dusty Shed](../examples/dusty_shed.nv) · [Collection regression](../tests/puzzles/helpers.nv)

## Feeding a collection from input

Pass the reader returned by `lines.next` into the next iteration to retain buffered bytes. For numeric IDs, pass each line to `decimal.parse` before updating the map. Codes such as `"007"` and `"7"` then designate the same integer key. Sonar Sweep uses these input helpers with only a sliding window. [Input helper contract and examples](../examples/README.md#puzzle-input-and-collections)
