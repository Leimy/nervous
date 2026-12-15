// Append to the span encoder with intmap imported.
fn histogram([], counts) { counts }
fn histogram([${_, x, len} | rest], counts) {
    prior = match intmap.get(counts, x) {
        'none => 0;
        ${'ok, n} => n
    };
    histogram(rest, intmap.put(counts, x, prior + len))
}
fn weight([], _, total) { total }
fn weight([${_, x, len} | rest], counts, total) {
    ${'ok, all} = intmap.get(counts, x);
    weight(rest, counts, total + len * all)
}
fn hist(input) {
    ${'ok, grid} = bytegrid.read(input);
    runs = spans(grid);
    sum = checksum(runs, 0);
    counts = histogram(runs, intmap.new());
    ${sum, weight(runs, counts, 0)}
}
