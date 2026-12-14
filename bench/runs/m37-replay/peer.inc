
fn spin(0) { 0 }
fn spin(n) { spin(n - 1) }
fn contender() { spin(600000) }

fn race(input) {
    match bytegrid.read(input) {
        ${'ok, grid} => {
            peer = spawn contender();
            scan(grid, bytegrid.width(grid), bytegrid.height(grid), 0, 0, [], 0)
        };
        err => err
    }
}
