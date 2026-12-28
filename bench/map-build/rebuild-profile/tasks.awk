# Collapse warm tasks to one validated row each. Phase columns are samples.
BEGIN {
    OFS="\t"
    print "task","block","mode","trial","ns","gcns","setupns","input","live","words","samples","idle","gcsample","down","up","code","loop","alloc6","allocOther","list","fill","put","helper","balance","rotate","node","rotNode","other","nodeMeta","balMeta","nodeTuple","rotAlloc6","nodeReturn","zero"
}
/^case / {task=$2; b=$3; mode=$4;next}
/^sample / && $2>0 {
    if(NF!=61) bad=1
    n=$4; rot=$5; idle=$6;gc=$7;down=$8;up=$9;code=$10;loop=$11;alloc6=$12+$15;al=$13;list=$14;fill=$16
    tot=0
    for(j=6;j<=NF;j++) tot+=$j
    if(tot!=n)bad=1
    for(j=0;j<9;j++){
        s[j]=0
        for(k=0;k<5;k++)s[j]+=$(17+j*5+k)
    }
    meta=$43+$48; bm=$33; tup=$45+$50; ret=$46+$51
    got=1
}
/^timer / && $2>0 {
    gcns=$4;setns=$8;input=$5;live=$6;words=$7
    seen=$3
}
/^trial / && $2>0 {
    if(mode!="runner" && seen!=$12+1)bad=1
    if(mode!="runner" && mode!="timer" && mode!="census" && !got)bad=1
    if(got)
        print task,b,mode,$2,$4,gcns,setns,input,live,words,n,idle,gc,down,up,code,loop,alloc6,al,list,fill,s[1],s[2],s[3],s[4],s[5],s[6],s[0]+s[7]+s[8],meta,bm,tup,rot,ret,(n==0)
    else {
        printf "%s\t%d\t%s\t%d\t%s\t%d\t%d\t%d\t%d\t%d",task,b,mode,$2,$4,gcns,setns,input,live,words
        for(j=11;j<=34;j++)printf "\t0"
        printf "\n"
    }
    seen=got=gcns=setns=input=live=words=0
}
END { if(bad)exit 1 }
