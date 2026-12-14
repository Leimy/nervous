
// Force a boxed result, a failing second match, and a child longer than a grant.
fn wide_child() {
    row = ${2305843009213693951, 2, 3, 4, 5, 6};
    produce(4, [row, row, row], [])
}
fn bad_child() {
    row = ${1, 2, 3, 4, 5, 6};
    produce(4, [row, 0], [])
}
fn long_child() {
    row = ${1, 2, 3, 4, 5, 6};
    produce(4, [row, row, row, row, row, row, row, row], [])
}
fn prime_link() {
    row = ${1, 2, 3, 4, 5, 6};
    [${1, value} | _] = produce(100, [row, row, row], []);
    value
}
