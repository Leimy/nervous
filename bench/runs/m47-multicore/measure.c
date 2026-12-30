/* The benchmark root is the only writer. Bracket a complete wave in
 * one running machine, excluding startup, scheduler forks and shutdown. */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include "nvbc.h"
#include "nvvm.h"
#include "nvexec.h"
#include "nvproc.h"
#include "nvsched.h"
#include "nvavljit.h"

enum { Maxtrials = 100 };
static uvlong ticks[2*Maxtrials];
static vlong answer[Maxtrials];
static int marks;

/* Every empty receive in this image executes recvbegin, testatom,
 * recvwait before retrying. Count those attempts independently. */
static int (*waitfn)(NvExec*, char*, int);
static struct {
    uvlong n;
    uchar pad[120];
} waits[NvMaxsched];

static int
waitcount(NvExec *e, char *err, int nerr)
{
    waits[((NvSched*)e->sched)->index].n++;
    return waitfn(e, err, nerr);
}

static int
stamp(NvExec *e, NvTerm value, char *err, int nerr)
{
    uvlong t;

    USED(e, err, nerr);
    t = fastticks(nil);
    if(marks >= nelem(ticks) || nvtermkind(value) != Vint)
        sysfatal("invalid marker");
    if(marks%2)
        answer[marks/2] = nvtermint(value);
    else if(nvtermint(value) != 0)
        sysfatal("expected start");
    ticks[marks++] = t;
    return 0;
}

void
main(int argc, char **argv)
{
    NvLimits lim;
    NvScheduler *s;
    NvModule *m;
    NvTerm v, args, pid;
    NvHeap h;
    Biobuf *in;
    char err[256];
    int n, p, i;
    uvlong hz, dt, work, gc, disp, steals, empty;

#ifdef DIAG
    if(argc != 6 || (n=atoi(argv[4])) < 1 || n>Maxtrials)
#else
    if(argc != 5 || (n=atoi(argv[4])) < 1 || n>Maxtrials)
#endif
        sysfatal("usage: measure image entry schedulers trials");
    p = atoi(argv[3]);
    in = Bopen(argv[1], OREAD);
    if(!in) sysfatal("open: %r");
    m = nvread(in, argv[1], err, sizeof err);
    Bterm(in);
    if(!m || nvverify(m, err, sizeof err)<0) sysfatal("verify: %s", err);
    memset(&lim, 0, sizeof lim);
    lim.maxprocess = 65536;
    lim.maxmailbox = 2*1024*1024;
    lim.maxmessage = 128*1024;
    lim.maxframe = 1024;
    lim.maxtermdepth = NvMaxtermdepth;
    lim.maxduration = NvMaxduration;
    lim.maxatom = 65536;
    s = mallocz(sizeof *s, 1);
    if(!s || nvschedinit(s, m, &lim, 1, 1000, err, sizeof err)<0 ||
       nvschedsetnsched(s, p, err, sizeof err)<0)
        sysfatal("scheduler");
#ifdef DIAG
    if(argc == 6 && strcmp(argv[5], "locks") == 0)
        nvschedsetlocking(s, 1);
    else if(argc == 6 && strcmp(argv[5], "profile") == 0){
        for(i=0; i<p; i++)
            s->sched[i]->profile = 1;
    }else
        sysfatal("expected locks or profile");
#endif
    s->host.print = stamp;
    waitfn = s->host.recvwait;
    s->host.recvwait = waitcount;
    nvheapinit(&h, 0);
    v = nvint(nil, n);
    args = nvtuple(&h, &v, 1);
    if(nvschedspawnroot(s, argv[2], args, &pid, err, sizeof err)<0)
        sysfatal("spawn: %s", err);
    nvheapfree(&h);
    nvavlstart(m, p);
    nvloopstart(m, p);
    fastticks(&hz);
    nvmachineprepare(s);
    if(!hz || nvmachinerun(s, err, sizeof err)!=NvSchedDone ||
       s->rootstate!=NvRootDone || marks!=2*n)
        sysfatal("machine or marker failure");
    nvloopstop(1);
    nvavlstop(1);
    work = gc = disp = steals = empty = 0;
    for(i=0; i<p; i++){
        work += s->sched[i]->reductions;
        gc += s->sched[i]->collections;
        disp += s->sched[i]->dispatches;
        steals += s->sched[i]->stealstaken;
        empty += waits[i].n;
#ifdef DIAG
        print("locks %d %llud %llud %llud %llud %llud %llud %llud %llud\n",
            i,s->sched[i]->localacq,s->sched[i]->globalacq,
            s->sched[i]->localwaitns,s->sched[i]->globalwaitns,
            s->sched[i]->execns,s->sched[i]->gcns,s->sched[i]->sleepns,
            s->sched[i]->reductions);
#endif
    }
    for(i=0; i<n; i++){
        dt = ticks[2*i+1]-ticks[2*i];
        print("%d %s %d %llud %lld\n", p,argv[2],i,
            dt/hz*1000000000ULL+dt%hz*1000000000ULL/hz,answer[i]);
    }
    print("totals %llud %llud %llud %llud %llud %llud\n",work,gc,disp,s->runtime.nsent,steals,empty);
    nvschedfree(s);
    nvmodulefree(m);
    exits(nil);
}
