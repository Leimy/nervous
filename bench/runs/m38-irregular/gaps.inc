/* Time from returning a peer slice with the root queued until
 * dispatching the peer again, including both scheduler transitions. */
static uvlong stamp, due, gc0, longest, ticks;
static ulong hist[2][4097], intervals, executions, trialno;
static int pending, waiting;
static uvlong maxcharge, extra;

static void
gapin(NvSched *sc, int root)
{
    uvlong now, dt;
    int gc;
    if(!pending)
        return;
    if(root){
        if(sc->dispatches+1!=due)
            sysfatal("peer bypassed");
        return;
    }
    m37clk(&now);
    if(sc->dispatches!=due || now<stamp)
        sysfatal("peer rotation or clock");
    pending = 0;
    if(trialno < 12)
        return;
    dt = now-stamp;
    gc = sc->collections!=gc0;
    hist[gc][dt<4096 ? dt : 4096]++;
    ticks += dt;
    if(dt>longest)
        longest = dt;
    intervals++;
}

static void
gapout(NvSched *sc, int root, int state, int blocked, uvlong charge)
{
    int i, gc;
    if(!root && state==NvYield && sc->runq->nrunnable){
        due = sc->dispatches+2;
        gc0 = sc->collections;
        pending = 1;
        m37clk(&stamp);
    }
    if(charge>maxcharge)
        maxcharge = charge;
    if(charge>1000)
        extra++;
    if(root && blocked)
        waiting = 1;
    if(!root && state==NvDone && !waiting)
        sysfatal("contender finished first");
    if(root && pending && trialno>=12)
        executions++;
    if(root && state==NvDone){
        waiting = 0;
        if(pending || executions!=intervals)
            sysfatal("missing rotation");
        if(++trialno!=16)
            return;
        for(gc=0;gc<2;gc++)
            for(i=0;i<=4096;i++)
                if(hist[gc][i])
                    fprint(2,"gap %d %d %lud\n",gc,i,hist[gc][i]);
        fprint(2,"total %lud %llud %llud %llud %llud\n",intervals,ticks,longest,maxcharge,extra);
    }
}
