# Contributing

Follow ordinary Plan 9 C conventions:

- include `<u.h>` before `<libc.h>`;
- use tabs for indentation and brace style consistent with the existing source;
- prefer small modules with explicit ownership over premature framework layers;
- report errors with useful context and return controlled failure rather than aborting;
- keep public interfaces narrow and place shared declarations in a header only when a second module needs them;
- do not add portability wrappers for systems Nervous does not yet target.

From the project root, use the focused regression while iterating, then `mk tests && rc tests/run.rc` for the aggregate. The three-mode checkpoint and queued two-host builds cover different acceptance needs. [Test guide](tests/README.md) · [Build queue](milestones/29-build-queue.md)

Update the contract alongside the test that demonstrates a behavior change. Record milestone state once in the [ledger](STATUS.md#milestone-ledger), and benchmark evidence in the [benchmark guide](bench/README.md#current-performance-work). Link handoffs to those records so a later result can supersede an earlier one in one place.

For Nervous source, put a space after commas and on each side of binary operators, including in nested calls and tuple patterns. See the [canonical source style](docs/format.md#spacing-in-nervous-source). Use `nervous -f` for current syntax or `nervous -F` to rewrite the previous (v2) syntax to current syntax; do not introduce formatter style options. Formatting is stdout-only. It preserves comment text and order, though trailing comments may move to standalone lines; redirect to a new file and inspect it.

Follow `COORDINATION.md` when more than one agent or developer is active. In particular, never edit outside an assigned exclusive write set.
