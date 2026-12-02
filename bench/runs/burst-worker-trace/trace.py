"""After idle-bursts/markers.py, add sparse stage probes to a scratch source tree."""
from pathlib import Path
import sys
root=Path(sys.argv[1])
def edit(file,a,b,count=1):
 p=root/file;s=p.read_text();assert s.count(a)==count,(file,a,s.count(a));p.write_text(s.replace(a,b))
for file,typ,field in [('include/nvexec.h','NvExec','sendtrace'),('include/nvproc.h','NvProcess','mailtrace')]:
 edit(file,'struct '+typ+' {','struct '+typ+' {\n\tint '+field+';')
sched='lib/sched.c'
proc='lib/process.c'
edit(sched,'void\ndumpbursts(void)', '''typedef struct WorkerTrace WorkerTrace;
struct WorkerTrace {
	vlong send, append, enqueue, dispatch, run;
	int owner, nextowner, dest, ahead, moves, adds, state, oncpu;
};
static WorkerTrace traces[1400];

void
traceappend(NvProcess *p)
{
	WorkerTrace *t = &traces[p->mailtrace];
	t->append = clockns();
	t->owner = t->nextowner = p->owner;
	t->state = p->state;
	t->oncpu = p->oncpu;
}

void
traceenqueue(NvProcess *p, NvRunq *q)
{
	WorkerTrace *t = &traces[p->mailtrace];
	if(t->adds++ == 0){
		t->enqueue = clockns();
		t->ahead = q->nrunnable-1;
	}
	if(t->nextowner != p->owner)
		t->moves++;
	t->nextowner = p->owner;
}

void
dumpbursts(void)''')
edit(sched,'BurstEvent *ev;\n\n\tfor(i=0;', '''BurstEvent *ev;
	WorkerTrace *t;

	for(i=0; i<nelem(traces); i++){
		t = &traces[i];
		if(t->send)
			fprint(2,"worker %d %lld %lld %lld %lld %lld %d %d %d %d %d %d %d\\n",
				i,t->send,t->append,t->enqueue,t->dispatch,t->run,t->owner,t->dest,t->ahead,t->moves,t->adds,t->state,t->oncpu);
	}
	for(i=0;''')
edit(sched,'recordburst(e->sched, nvtermint(value), clockns(), 0);','''int tag = nvtermint(value);
		recordburst(e->sched, tag, clockns(), 0);
		if(tag%100 >= 11 && tag%100 <= 18)
			e->sendtrace = tag;''')
edit(sched,'sc = e->sched;\n\t/* Any held shard','''sc = e->sched;
	if(e->sendtrace)
		traces[e->sendtrace].send = clockns();
	/* Any held shard''')
assign='''if(e->sendtrace){
					p->mailtrace = e->sendtrace;
					e->sendtrace = 0;
				}
				'''
edit(sched,'\t\t\t\trc = nvprocsendfrom','\t\t\t\t'+assign+'rc = nvprocsendfrom')
edit(sched,'\telse\n\t\trc = nvprocsendfrom(&s->runtime, sc == nil ? -1 : sc->index, pid, value, err, nerr);','''	else{
		if(e->sendtrace){
			if(!nvprocalive(&s->runtime,pid)) sysfatal("trace target dead");
			nvprocat(&s->runtime,nvpidslot(pid))->mailtrace = e->sendtrace;
			e->sendtrace = 0;
		}
		rc = nvprocsendfrom(&s->runtime, sc == nil ? -1 : sc->index, pid, value, err, nerr);
	}''')
edit(proc,'static void monitorexit','extern void traceappend(NvProcess *);\nextern void traceenqueue(NvProcess *, NvRunq *);\n\nstatic void monitorexit')
edit(proc,'q->enqueues++;','q->enqueues++;\n\tif(p->mailtrace) traceenqueue(p, q);')
edit(proc,'p->tail = f;\n\tp->mailboxwords += nvfragwords(f);','p->tail = f;\n\tif(p->mailtrace) traceappend(p);\n\tp->mailboxwords += nvfragwords(f);')
edit(sched,'int state, isroot, woke, kick, i;', 'int state, isroot, woke, kick, i, trace;')
edit(sched,'sc->dispatches++;','''trace = p->mailtrace;
	if(trace){
		traces[trace].dispatch = clockns();
		traces[trace].dest = sc->index;
		p->mailtrace = 0;
	}
	sc->dispatches++;''')
edit(sched,'state = nvexecrun(e, s->quantum);','if(trace) traces[trace].run = clockns();\n\tstate = nvexecrun(e, s->quantum);')
