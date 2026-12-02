"""Add guest-kernel scheduling correlation to an owner-instrumented scratch build."""
from pathlib import Path
import sys
p=Path(sys.argv[1])/'lib/sched.c'
s=p.read_text()
def ch(a,b):
 global s
 assert s.count(a)==1,a
 s=s.replace(a,b)
ch('enum { Other,', '''/* A single traced scheduler PID per invocation limits kernel tracing overhead. */
#include <trace.h>
enum { Maxke = 16384, Nburst = 13 };
static Traceevent kev[Nburst][Maxke], kdiscard[Maxke];
static int nk[Nburst], krd=-1, kctl=-1, kpid, kid, kb;
static long handlers;
static vlong cal[2][3];

static void
calibrate(int which)
{
	int n, i, count = 0;
	if(read(krd,kdiscard,sizeof kdiscard)<0) sysfatal("kernel trace drain: %r");
	cal[which][0] = clockns();
	if(write(kctl,"event",5)!=5) sysfatal("kernel trace event: %r");
	cal[which][2] = clockns();
	n = read(krd,kdiscard,sizeof kdiscard);
	if(n<0 || n%sizeof(Traceevent)) sysfatal("kernel trace read: %r");
	for(i=0;i<n/sizeof(Traceevent);i++)
		if(kdiscard[i].pid==kpid && kdiscard[i].etype==SUser){
			cal[which][1] = kdiscard[i].time;
			count++;
		}
	if(count!=1) sysfatal("kernel trace sync count %d",count);
}

static int
kernelstart(NvSched *sc)
{
	char buf[64], *s = getenv("nvtraceowner");
	int id = s==nil ? 0 : atoi(s);
	free(s);
	if(sc->index!=id) return 0;
	kid=id; kpid=getpid();
	krd=open("/proc/trace",OREAD);
	if(krd<0) sysfatal("open kernel trace: %r");
	snprint(buf,sizeof buf,"/proc/%d/ctl",kpid);
	kctl=open(buf,OWRITE);
	if(kctl<0 || write(kctl,"trace 1",7)!=7) sysfatal("enable scheduler trace: %r");
	calibrate(0);
	return 1;
}

static void
kernelarm(void)
{
	if(krd<0 || kb>=Nburst || read(krd,kdiscard,sizeof kdiscard)<0)
		sysfatal("kernel trace arm: %r");
	kb++;
	handlers=0;
}

static void
kernelhandler(int tag)
{
	int n;
	if(tag%100<21 || tag%100>28 || ainc(&handlers)!=8) return;
	n=read(krd,kev[kb-1],sizeof kev[0]);
	if(n<0 || n%sizeof(Traceevent) || n==sizeof kev[0]) sysfatal("kernel trace truncated: %d",n);
	nk[kb-1]=n/sizeof(Traceevent);
}

enum { Other,''')
ch('int owner, nextowner,','vlong longest, wstart, wissued, wreleased, wend;\n\tint owner, nextowner,')
ch('span = w->end - begin;','''span = w->end - begin;
		if(span>t->longest && w->rc>0 && w->issued){
			t->longest=span; t->wstart=w->start; t->wissued=w->issued;
			t->wreleased=w->released; t->wend=w->end;
		}''')
ch('for(i=0; i<nelem(traces); i++){','''fprint(2,"kernel %d %d %lld %lld %lld %lld %lld %lld\\n",kid,kpid,
		cal[0][0],cal[0][1],cal[0][2],cal[1][0],cal[1][1],cal[1][2]);
	for(i=0;i<kb;i++)
		for(j=0;j<nk[i];j++)
			if(kev[i][j].pid==kpid)
				fprint(2,"ke %d %lud %lld\\n",i,kev[i][j].etype,kev[i][j].time);
	for(i=0; i<nelem(traces); i++){''')
ch('fprint(2,"owner %d",i);','''fprint(2,"wspan %d %lld %lld %lld %lld\\n",i,t->wstart,t->wissued,t->wreleased,t->wend);
			fprint(2,"owner %d",i);''')
ch('recordburst(e->sched, tag, clockns(), 0);','recordburst(e->sched, tag, clockns(), 0);\n\t\tkernelhandler(tag);')
ch('recordburst(e->sched, -1, now, nvprocat(&s->runtime,nvpidslot(pid))->deadline);','{ kernelarm(); recordburst(e->sched, -1, now, nvprocat(&s->runtime,nvpidslot(pid))->deadline); }')
ch('while(agetl(&s->stopping) == NvStopNone){\n\t\trc = step', 'int traced = kernelstart(sc);\n\twhile(agetl(&s->stopping) == NvStopNone){\n\t\trc = step')
ch('if(gcdrain(s, sc, err, sizeof err) < 0){','''if(traced){
		calibrate(1);
		if(write(kctl,"trace 0",7)!=7) sysfatal("disable trace: %r");
		close(kctl); close(krd);
	}
	if(gcdrain(s, sc, err, sizeof err) < 0){''')
p.write_text(s)
