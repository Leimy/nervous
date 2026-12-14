
// Append to the real Forest source. Every cell is a tree.
fn block() { ${8, 8, "################################################################"} }
fn probe() { scan(block(), 8, 8, 0, 0, [], 0) }
fn broken_grid() { scan(${8, 8, "##"}, 8, 8, 0, 0, [], 0) }
fn contender() { receive { peer => peer ! 'ran } }
fn nested_fair() {
    peer = spawn contender();
    peer ! self;
    answer = probe();
    receive { 'ran => answer; after 0 => exit 'starved }
}

// The first call must exceed the link's budget even with a large grant.
fn long_grid() {
    grid = ${16, 16, "################################################################################################################################################################################################################################################################"};
    scan(grid, 16, 16, 15, 0, [14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0], 0)
}
