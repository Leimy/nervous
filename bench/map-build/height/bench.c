/* Measurement driver only. Use the real 9front machine and its input actor. */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include "nvbc.h"
#include "nvvm.h"
#include "nvexec.h"
#include "nvproc.h"
#include "nvsched.h"
#include "nvavljit.h"

static void
run(NvModule *m, int index, int input, int argc, char **argv)
{
    NvLimits lim;
    NvScheduler *s;
    NvSched *sc;
    NvHeap h;
    NvTerm *v, args, root;
    NvIO io;
    Biobuf out, diag;
    char err[256];
    uvlong t, hz, ns;
    int rc, n, i;

    memset(&lim, 0, sizeof lim);
    lim.maxprocess = 65536;
    lim.maxmailbox = 2*1024*1024;
    lim.maxmessage = 128*1024;
    lim.maxframe = 1024;
    lim.maxtermdepth = NvMaxtermdepth;
    lim.maxduration = NvMaxduration;
    lim.maxatom = 65536;
    s = mallocz(sizeof *s, 1);
    if(!s || nvschedinit(s, m, &lim, 1, 1000, err, sizeof err) < 0)
        sysfatal("scheduler init");
    if(index == 0){
        nvavlstart(m, 1);
        nvloopstart(m, 1);
    }
    Binit(&out, 1, OWRITE);
    Binit(&diag, 2, OWRITE);
    io.out = &out;
    io.err = &diag;
    nvschedsetio(s, &io);
    nvheapinit(&h, 0);
    n = argc-1+input;
    v = mallocz((n+1)*sizeof *v, 1);
    if(!v)
        sysfatal("args");
    if(input && nvschedinput(s, 0, v, err, sizeof err) < 0)
        sysfatal("input: %s", err);
    for(i=1; i<argc; i++){
        v[i-1+input] = nvint(&h, atoll(argv[i]));
        if(v[i-1+input] == NvNil)
            sysfatal("argument");
    }
    args = nvtuple(&h, v, n);
    free(v);
    if(args == NvNil)
        sysfatal("tuple");
    t = fastticks(&hz);
    if(nvschedspawnroot(s, argv[0], args, &root, err, sizeof err) < 0)
        sysfatal("spawn: %s", err);
    nvheapfree(&h);
    nvmachineprepare(s);
    rc = nvmachinerun(s, err, sizeof err);
    t = fastticks(nil) - t;
    if(!hz)
        sysfatal("clock");
    ns = t/hz*1000000000ULL + t%hz*1000000000ULL/hz;
    if(rc != NvSchedDone || s->rootstate != NvRootDone || s->rootvalue == nil)
        sysfatal("failed scheduler %d root %d", rc, s->rootstate);
    nvtermprint(&out, s->rootvalue->root);
    Bputc(&out, '\n');
    Bterm(&out);
    Bterm(&diag);
    sc = s->sched[0];
    fprint(2, "trial %d ns %llud reductions %llud dispatches %llud sent %llud gc %llud\n",
        index, ns, sc->reductions, sc->dispatches, s->runtime.nsent, sc->collections);
    nvschedfree(s);
    free(s);
}

void
main(int argc, char **argv)
{
    NvModule *m;
    Biobuf *b;
    int n, i, input;
    char err[256];

    if(argc < 5)
        sysfatal("usage: nv-nine runs input image entry [numbers]");
    n = atoi(argv[1]);
    input = atoi(argv[2]);
    b = Bopen(argv[3], OREAD);
    if(!b)
        sysfatal("open: %r");
    m = nvread(b,argv[3],err,sizeof err);
    Bterm(b);
    if(!m)
        sysfatal("module: %s", err);
    for(i=0; i<n; i++){
        if(input && i && seek(0,0,0)<0)
            sysfatal("rewind: %r");
        run(m, i, input, argc-4, argv+4);
    }
    nvloopstop(1);
    nvavlstop(1);
    nvmodulefree(m);
    exits(nil);
}
