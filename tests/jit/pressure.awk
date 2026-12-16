# Keep each generated function within the source register limit.
function group(name, prefix, lo, hi,   i) {
    printf "fn %s(x) { ", name
    for(i=lo; i<=hi; i++)
        printf "%s%d(x)%s", prefix, i, (i==hi ? " }\n" : " + ")
}
BEGIN {
    print "fn ones(0, xs) { xs }"
    print "fn ones(n, xs) { ones(n - 1, [1 | xs]) }"
    for(i=1; i<=24; i++){
        print "fn sum" i "([], a) { a }"
        print "fn sum" i "([x | xs], a) { sum" i "(xs, a + x) }"
        print "fn hot" i "(xs) { sum" i "(xs, 0) }"
    }
    for(i=1; i<=3; i++)
        group("warm" i, "hot", i*8-7, i*8)
    group("warmup", "warm", 1, 3)
    for(i=1; i<=576; i++)
        print "fn cold" i "(x) { x }"
    for(i=1; i<=72; i++)
        group("batch" i, "cold", i*8-7, i*8)
    for(i=1; i<=9; i++)
        group("bank" i, "batch", i*8-7, i*8)
    group("visit", "bank", 1, 9)
    print "fn repeat(0, sum) { sum }"
    print "fn repeat(n, sum) { v = visit(1); repeat(n - 1, sum + v) }"
    print "fn pressure() { a = warmup(ones(128, [])); b = repeat(64, 0); ${a, b, main()} }"
}
