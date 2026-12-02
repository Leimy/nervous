"""Apply after markers.py and trace.py in a scratch copy."""
from pathlib import Path
import sys
p=Path(sys.argv[1])/'lib/sched.c'
s=p.read_text()
def change(a,b,n=1):
    global s
    assert s.count(a)==n,a
    s=s.replace(a,b)
change('typedef struct WorkerTrace WorkerTrace;', '''enum { Other, Actor, Shard, Gate, IdleGate, WakeGate, SleepSem, InlineGC, Nphase };
enum { Nedge = 32768, Nwake = 64 };
typedef struct { vlong at; int old; } PhaseEdge;
typedef struct { vlong start, issued, released, end; int rc; } IdleWait;
static struct {
	int phase, gatekind;
	Along pending; /* bit per tagged worker, writes serialized by its owner shard */
	ulong edges, waits;
	PhaseEdge edge[Nedge]; /* scheduler-private */
	IdleWait wait[Nwake];
	vlong issued, released; /* protected by the destination shard */
} owners[4];

static int
phase(NvSched *sc, int next)
{
	int id, old;
	PhaseEdge *e;

	if(sc == nil) return Other;
	id = sc->index;
	old = owners[id].phase;
	if(agetl(&owners[id].pending)){
		e = &owners[id].edge[owners[id].edges++ % Nedge];
		e->at = clockns();
		e->old = old;
	}
	owners[id].phase = next;
	return old;
}

static void
releasecredit(NvSched *dest)
{
	int id = dest->index;
	owners[id].issued = clockns();
	semrelease(dest->sem, 1);
	owners[id].released = clockns();
}

typedef struct WorkerTrace WorkerTrace;''')
change('int owner, nextowner,', 'vlong part[Nphase], precredit, inrelease, postcredit, unmatched;\n\tint owner, nextowner,')
change('if(t->adds++ == 0){','''int bit = 1 << (p->mailtrace%100-11);
	if(t->nextowner != p->owner)
		aswapl(&owners[t->nextowner].pending, agetl(&owners[t->nextowner].pending) & ~bit);
	aswapl(&owners[p->owner].pending, agetl(&owners[p->owner].pending) | bit);
	if(t->adds++ == 0){''')
change('void\ndumpbursts(void)', '''static vlong
overlap(vlong a, vlong b, vlong c, vlong d)
{
	vlong l = a>c ? a : c, h = b<d ? b : d;
	return h>l ? h-l : 0;
}

static void
finishowner(NvSched *sc, int tag)
{
	WorkerTrace *t = &traces[tag];
	int id = sc->index, kind, i;
	ulong j;
	vlong end, begin, span;
	PhaseEdge *e;
	IdleWait *w;

	aswapl(&owners[id].pending, agetl(&owners[id].pending) & ~(1 << (tag%100-11)));
	if(t->moves) return;
	kind = owners[id].phase;
	end = t->dispatch;
	j = owners[id].edges;
	for(i=0; j && i<Nedge; i++){
		e = &owners[id].edge[--j % Nedge];
		if(e->at <= t->enqueue) break;
		t->part[kind] += end-e->at;
		end = e->at;
		kind = e->old;
	}
	if(i == Nedge) sysfatal("owner edge overflow");
	t->part[kind] += end-t->enqueue;
	j = owners[id].waits;
	for(i=0; j && i<Nwake; i++){
		w = &owners[id].wait[--j % Nwake];
		if(w->end <= t->enqueue) break;
		begin = t->enqueue > w->start ? t->enqueue : w->start;
		span = w->end - begin;
		if(w->rc <= 0 || !w->issued){ t->unmatched += span; continue; }
		t->precredit += overlap(begin,w->end,0,w->issued);
		t->inrelease += overlap(begin,w->end,w->issued,w->released);
		t->postcredit += overlap(begin,w->end,w->released,w->end);
	}
	if(i == Nwake) sysfatal("owner sleep overflow");
}

void
dumpbursts(void)''')
change('if(t->send)\n\t\t\tfprint','''if(t->send){
			fprint(2,"owner %d",i);
			for(j=0;j<Nphase;j++) fprint(2," %lld",t->part[j]);
			fprint(2," %lld %lld %lld %lld\\n",t->precredit,t->inrelease,t->postcredit,t->unmatched);
		}
		if(t->send)
			fprint''')
change('traces[trace].dest = sc->index;', 'traces[trace].dest = sc->index;\n\t\tfinishowner(sc, trace);')
change('int i;\n\n\tif(!s->locking)\n\t\treturn;\n\tstart = sc != nil', 'int i, old;\n\n\tif(!s->locking)\n\t\treturn;\n\told = phase(sc, sc != nil && owners[sc->index].gatekind ? owners[sc->index].gatekind : Gate);\n\tstart = sc != nil')
change('if(sc != nil){\n\t\tsc->lockacq++;','phase(sc, old);\n\tif(sc != nil){\n\t\tsc->lockacq++;')
change('start = sc->profile ? clockns() : 0;\n\tqlock(&dest->lock);','int old = phase(sc, Shard);\n\tstart = sc->profile ? clockns() : 0;\n\tqlock(&dest->lock);\n\tphase(sc, old);')
change('if(trace) traces[trace].run = clockns();','phase(sc, Actor);\n\tif(trace) traces[trace].run = clockns();')
change('state = nvexecrun(e, s->quantum);','state = nvexecrun(e, s->quantum);\n\tphase(sc, Other);')
change('doinline(sc, e, demand);','{ int old = phase(sc, InlineGC); doinline(sc, e, demand); phase(sc, old); }')
change('bit = 1ULL<<sc->index;\n\tlockrt(s, sc);','''bit = 1ULL<<sc->index;
	owners[sc->index].gatekind = IdleGate;
	lockrt(s, sc);
	owners[sc->index].gatekind = 0;''')
change('aswapv(&s->idlemask, agetv(&s->idlemask) | bit);','owners[sc->index].issued = owners[sc->index].released = 0;\n\taswapv(&s->idlemask, agetv(&s->idlemask) | bit);')
change('semrelease(s->sched[owner]->sem, 1);','releasecredit(s->sched[owner]);')
change('semrelease(s->sched[i]->sem, 1);\n\t\t\tsc->wakessent++;','releasecredit(s->sched[i]);\n\t\t\tsc->wakessent++;')
change('start = clockns();\n\trc = tsemacquire(sc->sem, ms);','phase(sc, SleepSem);\n\tstart = clockns();\n\trc = tsemacquire(sc->sem, ms);')
change('sc->sleepns += end-start;','phase(sc, Other);\n\tsc->sleepns += end-start;')
change('lockrt(s, sc);\n\tclearidle(s, sc->index);','''owners[sc->index].gatekind = WakeGate;
	lockrt(s, sc);
	owners[sc->index].gatekind = 0;
	{
		int id = sc->index;
		IdleWait *w = &owners[id].wait[owners[id].waits++ % Nwake];
		w->start=start; w->end=end; w->rc=rc;
		w->issued=owners[id].issued; w->released=owners[id].released;
	}
	clearidle(s, sc->index);''')
p.write_text(s)
