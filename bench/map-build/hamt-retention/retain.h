/* Private, single-scheduler benchmark with one managed actor and no input.
 * Record allocation between collections by subtracting successive bumps.
 * Do not charge the three explicit root-set probes to steady-state GC. */
typedef struct RetainStats RetainStats;
struct RetainStats {
    NvExec *actor;
    int phase;
    uvlong begin, elapsed, startcount, words, last, peak, cap0, cap, stack;
    uvlong collections, gcns, maxns, copied, peaklive, live[3], after[3], probe[3];
};
static RetainStats rs;

static uvlong
retainclock(void)
{
    uvlong t, hz;

    t = fastticks(&hz);
    if(hz == 0 || t == ~(uvlong)0)
        sysfatal("retain clock");
    return t/hz*1000000000ULL + t%hz*1000000000ULL/hz;
}

static void
retainbump(NvExec *e)
{
    if(e->heap.full || e->heap.adopted || e->heap.words < rs.last ||
       e->heap.words != e->heap.cur->top)
        sysfatal("unexpected actor heap");
    rs.words += e->heap.words - rs.last;
    if(e->heap.words > rs.peak)
        rs.peak = e->heap.words;
}

static int
retaingc(NvExec *e, uvlong need)
{
    uvlong t;
    int r;

    if(rs.phase != 1 || e != rs.actor)
        return nvexeccollect(e, need);
    retainbump(e);
    t = retainclock();
    r = nvexeccollect(e, need);
    t = retainclock() - t;
    rs.collections++;
    rs.gcns += t;
    if(t > rs.maxns) rs.maxns = t;
    rs.last = e->heap.words;
    rs.copied += rs.last;
    if(rs.last > rs.peaklive) rs.peaklive = rs.last;
    return r;
}

static void
retainmark(NvExec *e, int phase)
{
    uvlong t;
    int i;

    if(phase == 0){
        memset(&rs, 0, sizeof rs);
        rs.actor = e;
        return;
    }
    if(e != rs.actor || phase != rs.phase+1 || phase > 4)
        sysfatal("invalid benchmark phase");
    rs.phase = phase;
    if(phase == 1){
        rs.startcount = e->collections;
        rs.last = e->heap.words;
        rs.cap0 = e->heap.cur->cap;
        rs.begin = retainclock();
        return;
    }
    if(phase == 2){
        rs.elapsed = retainclock() - rs.begin;
        retainbump(e);
        if(e->collections - rs.startcount != rs.collections)
            sysfatal("collection outside demand path");
        rs.cap = e->heap.cur->cap;
        rs.stack = e->nstack;
    }
    i = phase-2;
    t = retainclock();
    if(nvexeccollect(e, 0) < 0)
        sysfatal("snapshot collection failed");
    rs.probe[i] = retainclock() - t;
    rs.live[i] = e->heap.words;
    rs.after[i] = e->heap.cur->cap;
    if(phase == 4){
        fprint(2, "retain %llud %llud %llud %llud %llud %llud %llud %llud %llud %llud %llud %llud %llud %llud %llud %llud %llud %llud %llud %llud %llud\n",
            rs.elapsed, rs.words, rs.peak, rs.cap0, rs.cap, rs.stack,
            rs.collections, rs.gcns, rs.maxns, rs.copied, rs.peaklive, rs.startcount,
            rs.live[0], rs.live[1], rs.live[2], rs.after[0], rs.after[1], rs.after[2],
            rs.probe[0], rs.probe[1], rs.probe[2]);
        rs.actor = nil;
    }
}
