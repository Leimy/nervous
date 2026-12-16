
// One request per actor per round. A new round starts after all replies.
fn serve(xs, parent, seed, n) {
    receive {
        'stop => 0;
        step => {
            k = (seed + step * 5) % 16 + 1;
            result = if n == 0 { k } else { check(search(k, xs, []), 1, 0) };
            parent ! result;
            serve(xs, parent, seed, n)
        }
    }
}
fn server() {
    receive {
        ${parent, seed, n} => {
            xs = if n == 0 { [] } else { shuffle(n, seed % n, n, []) };
            serve(xs, parent, seed, n)
        }
    }
}
fn start(0, _, peers) { peers }
fn start(i, mode, peers) {
    child = spawn server();
    n = if mode == 1 {
        if i <= 32 { 0 } else if i <= 48 { 16 } else if i <= 56 { 64 } else { 128 }
    } else { mode };
    child ! ${self, i, n};
    start(i - 1, mode, [child | peers])
}
fn issue([], _) { 0 }
fn issue([child | more], index) {
    child ! index;
    issue(more, index)
}
fn answers(0, total) { total }
fn answers(n, total) {
    receive { x => answers(n - 1, total + x) }
}
fn requests(257, peers, total) {
    issue(peers, 'stop);
    total
}
fn requests(i, peers, total) {
    issue(peers, i);
    value = answers(64, 0);
    requests(i + 1, peers, total + value)
}
fn services(mode) {
    warm = batches(3, 128, shuffle(128, 0, 128, []), 0);
    requests(1, start(64, mode, []), 0)
}
fn echo_only() { services(0) }
fn tiny_table() { services(16) }
fn small_table() { services(64) }
fn big_table() { services(128) }
fn combined() { services(1) }
