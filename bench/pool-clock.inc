// Included only by the disposable measurement executable. One writer
// per index. The parent flushes after all replies, outside the sample.
static int
poolclock(NvScheduler *s, NvTerm value)
{
    enum { Max = 32768 };
    static vlong start[Max+1], finish[Max+1];
    static int busy[Max+1];
    int code, i;

    code = nvtermint(value);
    if(code == 0){
        for(i=1; i<=Max; i++){
            if(start[i] == 0)
                continue;
            if(finish[i] < start[i])
                sysfatal("incomplete pool sample %d", i);
            Bprint(s->io.out, "%d %d %lld\n", i, busy[i], finish[i]-start[i]);
        }
        Bflush(s->io.out);
        return 0;
    }
    i = code/3;
    if(i < 1 || i > Max)
        sysfatal("bad pool sample %d", i);
    if(code%3 == 0)
        start[i] = clockns();
    else{
        finish[i] = clockns();
        busy[i] = code%3 == 2;
    }
    return 0;
}
