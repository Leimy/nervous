from pathlib import Path
import sys
p=Path(sys.argv[1])
s=p.read_text()
def edit(a,b):
    global s
    assert s.count(a)==1, a
    s=s.replace(a,b)
edit('/* Both bintime','#include "probe.h"\n\n/* Both bintime')
edit('rc = nvprocrecvwaitdeadline(&s->runtime, pid, now, err, nerr);',
'''{
		NvSched *sc = e->sched;
		uvlong due = nvprocat(&s->runtime, nvpidslot(pid))->deadline;
		rc = nvprocrecvwaitdeadline(&s->runtime, pid, now, err, nerr);
		if(rc == 1)
			timeoutsample(s, sc, pid, now, due);
	}''')
if 'timerproc(NvSched *sc)' in s:
    edit('sc->timerpid = pid;', 'sc->timerpid = pid;\n\tif(pid > 0)\n\t\tsamples[sc->index].helpers++;')
p.write_text(s)
