fn probe([], _, total) { total }
fn probe([x | rest], key, total) {
    if x == key { total } else { probe(rest, key, total + x * x) }
}

fn search(0, _, out) { out }
fn search(key, xs, out) {
    score = probe(xs, key, 0);
    search(key - 1, xs, [score | out])
}
fn shuffle(0, _, _, xs) { xs }
fn shuffle(n, key, size, xs) {
    shuffle(n - 1, (key * 5 + 1) % size, size, [key + 1 | xs])
}

// Place the last two keys far beyond the rest of this 32-key table.
fn pad(0, xs) { xs }
fn pad(n, xs) { pad(n - 1, [0 | xs]) }
fn table(1, _) { [3, 27, 14, 21, 6, 10, 8, 17, 5, 22, 30, 7, 12, 11, 20,
    16, 28, 26, 19, 29, 23, 13, 4, 9, 1, 24, 31, 15, 18, 32 | pad(128, [2, 25])] }
fn table(2, n) { samples(n, []) }
fn table(_, n) { shuffle(n, 0, n, []) }
fn batches(0, _, _, sum) { sum }
fn batches(count, n, xs, sum) {
    value = check(search(n, xs, []), 1, 0);
    batches(count - 1, n, xs, sum + value)
}
fn contender() {
    receive { parent => parent ! spin(500000, 0) }
}
fn run(kind, n, times, paired) {
    xs = table(kind, n);
    if paired == 0 { batches(times, n, xs, 0) } else {
        peer = spawn contender();
        peer ! self;
        total = batches(times, n, xs, 0);
        receive { 500000 => total }
    }
}

fn light() { run(0, 32, 32, 0) }
fn rare() { run(1, 32, 32, 0) }
fn random() { run(0, 128, 8, 0) }
fn grouped() { run(2, 128, 8, 0) }
fn heavy() { run(0, 256, 4, 0) }
fn peer_light() { run(0, 32, 32, 1) }
fn peer_rare() { run(1, 32, 32, 1) }
fn peer_random() { run(0, 128, 8, 1) }
fn peer_grouped() { run(2, 128, 8, 1) }
fn peer_heavy() { run(0, 256, 4, 1) }
