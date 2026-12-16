# Give each leaf its own verified entry. Keep arithmetic within small ints.
BEGIN {
    for(i=1; i<=256; i++){
        print "fn calc" i "([], a) { a }"
        print "fn calc" i "([x | rest], a) {"
        print "    y = x + " i ";"
        print "    calc" i "(rest, a + y * y + x * y + x * x + y + x)"
        print "}"
        if(i%8==0){
            print "fn bank" i "(xs) {"
            for(j=i-7;j<=i;j++)
                print "    v" j " = calc" j "(xs, 0);"
            printf "    v%d", i-7
            for(j=i-6;j<=i;j++)printf " + v%d", j
            print "\n}"
        }
    }
    for(k=32;k<=256;k+=32){
        print "fn scan" k "(0, _, total) { total }"
        print "fn scan" k "(n, xs, total) {"
        for(i=8;i<=k;i+=8)print "    v" i " = bank" i "(xs);"
        printf "    scan%d(n - 1, xs, total", k
        for(i=8;i<=k;i+=8)printf " + v%d", i
        print ")\n}"
        print "fn load" k "() {"
        print "    xs = data128();"
        print "    a = mark(scan" k "(2, xs, 0));"
        print "    b = mark(scan" k "(12, xs, 0));"
        print "    c = mark(repeat_energy(128, xs, 0));"
        print "    d = mark(repeat_energy(8256, xs, 0));"
        print "    a + b + c + d"
        print "}"
    }
}
