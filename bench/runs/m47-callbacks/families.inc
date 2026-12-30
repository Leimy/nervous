
// Append to M47 many.nv. One start barrier, no barriers across families.
// Negative print markers go to a single-writer timeline per parent.
fn wait_for_start(root, marker) {
    root ! 'ready;
    receive { 'go => print(marker) }
}

fn accept(0, _) { 'ok }
fn accept(k, expect) {
    receive {
        msg when msg == expect => accept(k - 1, expect);
        _ => exit 'wrong_signal
    }
}

fn signal([]) { 'ok }
fn signal([pid | rest]) { pid ! 'go; signal(rest) }

// The client carries its running total. Private and shared servers
// perform the same operation and clients check every returned value.
fn serve(_, _, 0) { 'ok }
fn serve(xs, f, k) {
    receive {
        ${'add, pid, total} => {
            pid ! ${'sum, lists.foldl(xs, total, f)};
            serve(xs, f, k - 1)
        };
        _ => exit 'wrong_request
    }
}
fn start_server(k) { serve(lists.seq(1, 256), add(3), k) }

fn converse(_, 0, x) { x }
fn converse(pid, k, x) {
    pid ! ${'add, self, x};
    receive {
        ${'sum, y} when y == x + 98688 => converse(pid, k - 1, y);
        _ => exit 'wrong_answer
    }
}

fn session(_, _, 0) { 'ok }
fn session(parent, pid, n) {
    receive {
        'go => {
            12632064 = converse(pid, 128, 0);
            parent ! 'checked;
            session(parent, pid, n - 1)
        }
    }
}

fn start_client(parent, 'private, n) { session(parent, spawn start_server(128 * n), n) }
fn start_client(parent, pid, n) { session(parent, pid, n) }
fn connect(0, _, _, pids) { pids }
fn connect(k, pid, n, pids) {
    c = spawn start_client(self, pid, n);
    connect(k - 1, pid, n, [c | pids])
}
fn exchange(clients) { signal(clients); accept(8, 'checked) }
fn sessions(_, _, 0) { 'ok }
fn sessions(clients, marker, n) {
    exchange(clients);
    print(marker);
    sessions(clients, marker, n - 1)
}

fn resident(root, n) {
    wait_for_start(root, -1);
    sessions(connect(8, 'private, n, []), -1, n);
    root ! 'finished
}
fn fresh() { exchange(connect(8, 'private, 1, [])) }
fn work('renew, _) { fresh() }
fn work('flip, k) when k % 8 < 4 { fresh() }
fn work('flip, k) when k % 16 < 8 {
    launch(8, 'fold); 3222011904 = collect(8, 402751488, 0)
}
fn work('flip, _) { launch(8, 'map); 32768 = collect(8, 4096, 0) }
fn batches(_, _, 0) { 'ok }
fn batches(mode, k, n) {
    work(mode, k);
    print(-2);
    batches(mode, k + 1, n - 1)
}
fn other('twins, n) { sessions(connect(8, 'private, n, []), -2, n) }
fn other('shared, n) {
    pid = spawn start_server(n * 1024);
    sessions(connect(8, pid, n, []), -2, n)
}
fn other(mode, n) { batches(mode, 0, n) }
fn second(root, mode, n) {
    wait_for_start(root, -2);
    other(mode, n);
    root ! 'finished
}

// Two independent map builders and two independent folds per batch.
fn compute(0) { 'ok }
fn compute(n) {
    launch(2, 'fold);
    launch(2, 'map);
    805511168 = products(4, 0);
    print(-3);
    compute(n - 1)
}
fn products(0, sum) { sum }
fn products(k, sum) {
    receive {
        ${'done, x} => products(k - 1, sum + x);
        _ => exit 'bad_product
    }
}
fn maker(root, n) {
    wait_for_start(root, -3);
    compute(n);
    root ! 'finished
}

fn witness_steps(_, _, 0) { 'ok }
fn witness_steps(xs, f, n) {
    805502976 = passes(xs, f, 32, 0);
    print(-4);
    witness_steps(xs, f, n - 1)
}
fn witness(root, n) {
    wait_for_start(root, -4);
    witness_steps(lists.seq(1, 4096), add(3), n);
    root ! 'finished
}

fn together(pids) {
    accept(4, 'ready);
    print(0);
    signal(pids);
    accept(4, 'finished);
    print(4)
}
fn arena(mode, n) {
    a = spawn resident(self, n);
    b = spawn second(self, mode, n);
    c = spawn maker(self, n);
    d = spawn witness(self, n);
    together([a, b, c, d])
}
fn backward(mode, n) {
    d = spawn witness(self, n);
    c = spawn maker(self, n);
    b = spawn second(self, mode, n);
    a = spawn resident(self, n);
    together([d, c, b, a])
}
fn twins(n) { arena('twins, n) }
fn renew(n) { arena('renew, n) }
fn flip(n) { arena('flip, n) }
fn shared(n) { arena('shared, n) }
fn rtwins(n) { backward('twins, n) }
fn rrenew(n) { backward('renew, n) }
fn rflip(n) { backward('flip, n) }
fn rshared(n) { backward('shared, n) }

// Run the same two verified helpers in opposite orders before the barrier.
fn sum_first() { 402751488 = calculate(); 4096 = build() }
fn map_first() { 4096 = build(); 402751488 = calculate() }
fn sum_twins(n) { sum_first(); twins(n) }
fn sum_rtwins(n) { sum_first(); rtwins(n) }
fn sum_renew(n) { sum_first(); renew(n) }
fn sum_rrenew(n) { sum_first(); rrenew(n) }
fn sum_shared(n) { sum_first(); shared(n) }
fn sum_rshared(n) { sum_first(); rshared(n) }
fn sum_flip(n) { sum_first(); flip(n) }
fn sum_rflip(n) { sum_first(); rflip(n) }
fn map_twins(n) { map_first(); twins(n) }
fn map_rtwins(n) { map_first(); rtwins(n) }
fn map_renew(n) { map_first(); renew(n) }
fn map_rrenew(n) { map_first(); rrenew(n) }
fn map_shared(n) { map_first(); shared(n) }
fn map_rshared(n) { map_first(); rshared(n) }
fn map_flip(n) { map_first(); flip(n) }
fn map_rflip(n) { map_first(); rflip(n) }
