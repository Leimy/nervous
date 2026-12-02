"""Install scratch-only in-memory timestamp markers in a Nervous source copy."""
import sys
from pathlib import Path
root=Path(sys.argv[1])
p=root/'lib/sched.c';s=p.read_text();a=s.index('static void\nlockrt')
s=s[:a]+'''/* One writer per scheduler; dump only after all schedulers join. */
typedef struct BurstEvent BurstEvent;
struct BurstEvent {
	int tag;
	vlong start, end;
};
static BurstEvent events[4][2048];
static int counts[4];

static void
recordburst(NvSched *sc, int tag, vlong start, vlong end)
{
	BurstEvent *ev;
	int id;

	id = sc->index;
	if(id >= 4 || counts[id] >= nelem(events[id]))
		sysfatal("burst event overflow");
	ev = &events[id][counts[id]++];
	ev->tag = tag;
	ev->start = start;
	ev->end = end;
}

void
dumpbursts(void)
{
	int i, j;
	BurstEvent *ev;

	for(i=0; i<4; i++)
		for(j=0; j<counts[i]; j++){
			ev = &events[i][j];
			fprint(2, "event %d %d %lld %lld\\n", i, ev->tag, ev->start, ev->end);
		}
}

'''+s[a:]
a=s.index('hostprint(NvExec');b=s.index('static int\nhosteprint',a)
s=s[:a]+s[a:b].replace('s = e->host->aux;', '''if(nvtermkind(value) == Vint){
		recordburst(e->sched, nvtermint(value), clockns(), 0);
		return 0;
	}
	s = e->host->aux;''')+s[b:]
key='rc = nvprocarmdeadline(&s->runtime, pid, duration, now, err, nerr);'
s=s.replace(key,key+'''
	if(rc == 0 && nvtermkind(duration) == Vint)
		recordburst(e->sched, -1, now, nvprocat(&s->runtime,nvpidslot(pid))->deadline);''')
a=s.index('idle(NvScheduler *s, NvSched *sc)\n{\n\tuvlong start, bit;')
s=s[:a]+s[a:].replace('uvlong start, bit;', 'uvlong start, bit, end;',1).replace('sc->sleepns += clockns()-start;', '''end = clockns();
	sc->sleepns += end-start;
	if(end-start >= 5000000)
		recordburst(sc, -2, start, end);''',1);p.write_text(s)
p=root/'cmd/nervous/main.c';s=p.read_text().replace('static void\nprintstats', 'extern void dumpbursts(void);\n\nstatic void\nprintstats').replace('ns = nsec() - start;', 'ns = nsec() - start;\n\tdumpbursts();',1);p.write_text(s)
