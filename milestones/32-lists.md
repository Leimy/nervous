# M32 · Immutable proper lists

M32 gives local actors a variable-length sequence that can cross a mailbox or spawn boundary. `[]`, `[a, b]` and `[head | tail]` work in expressions, clause heads, direct bindings and selective receive. The REPL retains list bindings across prompts. The formatter and symbolic bytecode reader round-trip list programs. Remote distribution retains its existing bounded wire vocabulary. [Language contract](../docs/decisions.md#d106---proper-lists-and-the-traversal-budget) · [Library examples](../docs/collections.md#lists)

## Acceptance

The full aggregate passed on limb (arm64) and zombie (amd64) in three modes each: ordinary, forced inline GC, and forced offload GC. The two-host test trees included the four existing `tests/frontend/if-and*` fixtures from limb. The parent revision `3e9eadd` references those fixtures in its frontend runner but omits them from Git.

On limb (arm64) and zombie (amd64), a sender built the integers 1 through 10,000. A receiver checked every element in order. A competing actor had to reply before the receiver finished its scan. With one scheduler and forced inline GC the saved program returned 10,000 on each machine, with 10,011 collections and zero collection failures. A four-scheduler source run also returned 10,000 on both hosts. The fixture checks spawn argument copying and equality, nested-list depth, visit ceilings and rejection of an improper tail. [Fixture](../tests/process/list_terms.nv) · [Regression driver](../tests/process/list_terms.rc)

Perilous Pier now calls `lists.reverse` and `binary_join` on its input lines. Both Day 4 samples return 16. The saved Part 2 bytecode compiled on limb returned 1855 for `input4` on both architectures. [Puzzle commands](../examples/README.md#2026-day-4--perilous-pier)

Run the focused regression from the project root on either host:

```rc
mk nervous && rc tests/process/list_terms.rc `{pwd} /tmp/nervous-lists-$pid
```
