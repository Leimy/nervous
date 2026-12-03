# M31 · Grid collections for search puzzles

Foggy Forest and Hill Climbing share the public `bytegrid` API. A grid loaded from a device now stores one immutable binary in row-major order. Reading a cell uses its byte offset directly. Building a grid with repeated `add_row` calls retains an integer map of rows, so each append shares the previous rows. Either kind of grid supports both forms of lookup and the same neighbor order. [Collection contracts](../docs/collections.md#byte-grids)

The Day 3 example counts aligned squares with `main` and squares at every rotation with `part2`. All 10 published Part 1 and eight Part 2 examples run from source and saved bytecode in the aggregate suite. The grid fixtures exercise errors, arbitrary byte values, boundary coordinates, neighbor order, extending a loaded grid, and preservation of older grid values. [Run Foggy Forest](../examples/README.md#2026-day-3--foggy-forest) · [Sample cases](../tests/puzzles/forest.cases)

The native arm64 and amd64 suites passed. Flat storage reduced median paired elapsed time on limb by 31.4% for Foggy Forest and 22.4% for Hill Climbing. On zombie the savings were 29.8% and 21.5%. The solvers, inputs, traversal and answers were the same for each pair. The comparison uses the original AVL visited map in Hill Climbing. [Measurements, method and reproduction](../bench/m31-grid/README.md)
