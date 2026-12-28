# One report per workload. Calibrate non-GC phase shares to the stock
# median after taking out the GC-only timer median.
function med(key,    m,i,j,v) {
    m=cnt[key]
    if(m==0)return 0
    for(i=2;i<=m;i++){
        v=obs[key,i]
        for(j=i;j>1 && obs[key,j-1]>v;j--)obs[key,j]=obs[key,j-1]
        obs[key,j]=v
    }
    if(m%2)return obs[key,(m+1)/2]/1000000
    return (obs[key,m/2]+obs[key,m/2+1])/2000000
}
function save(key, v) {obs[key,++cnt[key]]=v+0}
NR==1 {for(j=1;j<=NF;j++)col[j]=$j;next}
{
    if(NF!=34)bad=1
    k=$3
    if($3=="sample" && rate && ($4%2)!=(rate==18))next
    save(k,$5);save(k"-gc",$6);save(k"-setup",$7)
    for(i=11;i<=34;i++)cell[k,i]+=$i
    if($11>$13){
        for(i=12;i<=33;i++)
            save(k"-"i,1000000*$i/($11-$13))
        save(k"-construct",1000000*($18+$19+$20)/($11-$13))
    }
}
END {
    if(bad)exit 1
    if(!cnt["runner"] || !cnt["timer"])exit 1
    ref=med("runner"); gc=med("timer-gc")
    printf "control %.4f ms, GC %.4f ms incl %.4f setup, %.2f%%\n", ref,gc,med("timer-setup"),100*gc/ref
    nm=split("runner timer census sample light detail writes empty",modes," ")
    for(i=1;i<=nm;i++){
        k=modes[i]
        if(cnt[k])
            printf "%-8s n=%d median=%.4f delta=%+.1f%% gc=%.4f samples=%d zero=%d\n", k,cnt[k],med(k),100*(med(k)/ref-1),med(k"-gc"),cell[k,11],cell[k,34]
    }
    printf "%-14s","phases_ms"
    for(i=4;i<=nm;i++)if(cnt[modes[i]])printf " %8s",modes[i]
    print ""
    for(j=12;j<=33;j++){
        if(j==13)continue
        printf "%-14s",col[j]
        for(i=4;i<=nm;i++){
            k=modes[i]
            if(!cnt[k])continue
            if(cell[k,11]<=cell[k,13])exit 1
            scale=(ref-gc)/(cell[k,11]-cell[k,13])
            printf " %8.4f",cell[k,j]*scale
        }
        print ""
    }
    # A long pause while one marker is visible can distort a pooled
    # count. Also report medians of individual task shares.
    print "Per-task median shares, scaled to control ms"
    for(i=4;i<=nm;i++){
        k=modes[i]
        if(!cnt[k])continue
        printf "%s",k
        split("14 15 21 22 23 24 25 26 27",fields," ")
        for(j=1;j<=9;j++){
            m=fields[j]
            printf " %s=%.3f",col[m],(ref-gc)*med(k"-"m)
        }
        printf " constructors=%.3f\n",(ref-gc)*med(k"-construct")
    }
}
