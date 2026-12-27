# Read stock -s, stock output, clock output and sorted latency samples.
/^stats: wall/ { ms = int(1000 * $3 + 0.5) }
/^stats: host allocation/ { mem = $4 }
/^stats: processes/ { live = $5; if ($8 != $3 || $10 != 0 || $12 != 0) bad=1 }
/^stats: GC/ { gc = $3; if ($5 != 0) bad=1 }
/summary,/ {
    if ($2+0 + $3+0 != lanes*waves || $4+0 > 32) bad=1
    if (lanes <= 36 && $3+0 != 0) bad=1
    if (lanes > 36 && ($4+0 != 32 || $3+0 == 0)) bad=1
    if (++summaries == 1) {
        done=$2+0; busy=$3+0; high=$4+0
    } else {
        tok=$2+0; tbusy=$3+0
    }
}
NF==3 && $2~/^[01]$/ {
    if ($1 != ++samples || $3 <= 0) bad=1
}
NF==2 && $2~/^[01]$/ {
    if ($1 < prev) bad=1
    prev=$1
    if ($2 == 0) accepted[++n]=$1
    else rejected[++m]=$1
}
END {
    if (ms<=0 || mem<=0 || live<=0 || summaries < 1 || bad) exit 1
    pa=pb="-"
    if (trial != "long") {
        if (summaries != 2 || samples!=lanes*waves || n!=tok || m!=tbusy) exit 1
        pa=accepted[int((99*n+99)/100)]
        if (m) pb=rejected[int((99*m+99)/100)]
    }
    print host,trial,lanes,waves,done,busy,high,ms,mem,live,gc,n+0,m+0,pa,pb
}
