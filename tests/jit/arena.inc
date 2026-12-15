// Combined with loops.nv and lookup.nv. Use both JITs in either order.
fn manyloops() {
    arithmetic() + multiply() + scan() + boundary() + calls()
}

fn loops_first() {
    total = manyloops();
    answer = main();
    ${total, answer}
}

fn avl_first() {
    answer = main();
    total = manyloops();
    ${total, answer}
}
