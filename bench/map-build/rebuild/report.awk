# Input from run.rc. Each process has one cold task and four warm tasks.
function median(key,    i,j,n,x) {
    n = count[key]
    for(i = 2; i <= n; i++) {
        x = val[key,i]
        for(j = i; j > 1 && val[key,j-1] > x; j--)
            val[key,j] = val[key,j-1]
        val[key,j] = x
    }
    return (val[key,n/2]+val[key,n/2+1])/2000000
}
NR == 1 { next }
{
    b = $1
    task = $2
    mode = $3
    pair = task "/" b
    k = task "/" mode
    p = pair "/" mode
    if((NF != 15 && NF != 16 && NF != 18) || seen[p]++ || b < 0 || b >= 12 || mode !~ /^[01]$/)
        bad = 1
    if($16>0) tuple=1
    if(!mode && $16>0) term=1
    if($17>0) compared[k]++
    if(($9>0) != ($10>0) || (mode && (!$9 || !$10)) ||
       ($17 && (!mode || task!="mixed")) || $18<$17 || (!$17 && $18))
        bad = 1
    work = $4 "/" $5 "/" $6 "/" $7
    if(task in expected && work != expected[task])
        bad = 1
    expected[task] = work
    if($9 && $10) rebuilt[k]++
    if($16) made[k]++
    native[k] += $8
    total[k] += $5 * 5
    for(i = 12; i <= 15; i++) {
        if($i <= 0) bad = 1
        val[k,++count[k]] = $i
        val[p,++count[p]] = $i
    }
}
END {
    n = split("asc desc mixed replace once full", names, " ")
    if(bad || NR != 145) exit 1
    print "task     off ms    on ms   saved ms   speedup    wins    loop JIT off/on"
    for(i = 1; i <= n; i++) {
        task = names[i]
        a = task "/0"
        c = task "/1"
        if(count[a] != 48 || count[c] != 48 || rebuilt[a] != 12*tuple ||
           made[c] != 12*tuple || made[a] != 12*term ||
           compared[c] != 12*(term && task=="mixed")) exit 1
        x = median(a)
        y = median(c)
        wins = 0
        for(b = 0; b < 12; b++) {
            pair = task "/" b
            if(median(pair "/0") > median(pair "/1")) wins++
        }
        printf "%-7s %7.3f  %7.3f  %8.3f    %5.2fx   %2d/12    %5.2f%% / %5.2f%%\n", task,x,y,x-y,x/y,wins,100*native[a]/total[a],100*native[c]/total[c]
    }
}
