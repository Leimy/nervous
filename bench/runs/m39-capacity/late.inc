
// Distinct leaf introduced after the fitting workload. No call into fit.
fn energy([], total) { total }
fn energy([x | rest], total) {
    energy(rest, total + x * x)
}
fn repeat_energy(0, _, sum) { sum }
fn repeat_energy(n, xs, sum) {
    v = energy(xs, 0);
    repeat_energy(n - 1, xs, sum + v)
}

fn phases(k, xs, ys) {
    t = erra(data128(), 1, 0);
    pa = fita(0 - 100, xs, xs, []);
    pb = fitb(0 - 100, xs, xs, []);
    pc = fitc(0 - 100, xs, xs, []);
    pd = fitd(0 - 100, xs, xs, []);
    pe = fite(0 - 100, xs, xs, []);
    pf = if k == 6 { fitf(0 - 100, xs, xs, []) } else { [] };
    w = if k == 6 { spin6(144, 1, xs, ys, 0) } else { spin5(144, 1, xs, ys, 0) };
    a = mark(w);
    b = mark(if k == 6 { spin6(120, 1, xs, ys, 0) } else { spin5(144, 1, xs, ys, 0) });
    data = data128();
    c = mark(repeat_energy(128, data, 0));
    d = mark(repeat_energy(8192, data, 0));
    e = mark(0);
    f = mark(if k == 6 { spin6(120, 1, xs, ys, 0) } else { spin5(144, 1, xs, ys, 0) });
    a + b + c + d + e + f
}
fn afterfive() { phases(5, data128(), data128()) }
fn aftersix() { phases(6, data128(), data128()) }
fn aftershort() { phases(6, data16(), data16()) }
fn aftermixed() { phases(5, data128(), data16()) }
