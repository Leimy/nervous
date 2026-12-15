// Both solvers see the same grid. Keep the result tuple in part order.
fn both(input) {
    ${'ok, grid} = bytegrid.read(input);
    w = bytegrid.width(grid);
    h = bytegrid.height(grid);
    a = scan(grid, w, h, 0, 0, [], 0);
    b = forest(grid, bytegrid.cells(grid), w, h, 0, 0, 0, [], 0);
    ${a, b}
}
fn reverse(input) {
    ${'ok, grid} = bytegrid.read(input);
    w = bytegrid.width(grid);
    h = bytegrid.height(grid);
    b = forest(grid, bytegrid.cells(grid), w, h, 0, 0, 0, [], 0);
    a = scan(grid, w, h, 0, 0, [], 0);
    ${a, b}
}
