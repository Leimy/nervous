"""Instrument a scratch copy of either scheduler, keeping the timeout path intact."""
from pathlib import Path
import sys

p = Path(sys.argv[1])
s = p.read_text()
def edit(old, new):
    global s
    if s.count(old) != 1:
        raise ValueError(old)
    s = s.replace(old,new)
edit('/* Both bintime', '''#include <tos.h>
enum { Nactors = 4, Nrounds = 128 };
static uvlong dueat[Nactors][Nrounds], entered[Nactors][Nrounds];
static int observations[Nactors], servicecount[Nactors];
static uvlong cpu[Nactors][2], hz[Nactors][2];

static uvlong
cpustamp(void)
{
	/* kexit updates Tos after this syscall. No alarms are used here. */
	alarm(0);
	return _tos->pcycles;
}

/* Both bintime''')
edit('rc = nvprocrecvwaitdeadline(&s->runtime, pid, now, err, nerr);','''{
		uvlong due = nvprocat(&s->runtime, nvpidslot(pid))->deadline;
		NvSched *ownerproc = e->sched;
		int owner = ownerproc->index;
		rc = nvprocrecvwaitdeadline(&s->runtime, pid, now, err, nerr);
		if(rc == 1){
			int i = observations[owner]++;
			if(i >= Nrounds || due == 0 || now < due)
				sysfatal("bad timeout observation");
			dueat[owner][i] = due;
			entered[owner][i] = now;
		}
	}''')
a=s.index('static void\nschedproc(')
t=s[a:].replace('int rc;', 'int rc;\n\tuvlong begin = cpustamp();',1)
t=t.replace('if(sc->index != 0)\n\t\tchildfinished','cpu[sc->index][0] = cpustamp() - begin;\n\thz[sc->index][0] = _tos->cyclefreq;\n\tif(sc->index != 0)\n\t\tchildfinished',1)
s=s[:a]+t
if 'timerproc(NvSched *sc)' in s:
    edit('uvlong due, now, ms;\n\n\t*timerlabel','uvlong due, now, ms;\n\tuvlong begin = cpustamp();\n\n\tservicecount[sc->index]++;\n\t*timerlabel')
    edit('semrelease(&sc->timerdone, 1);','cpu[sc->index][1] = cpustamp() - begin;\n\thz[sc->index][1] = _tos->cyclefreq;\n\tsemrelease(&sc->timerdone, 1);')
p.write_text(s)
