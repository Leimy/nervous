"""Apply only to a scratch benchmark copy of lib/sched.c."""
import sys
from pathlib import Path
p=Path(sys.argv[1])
s=p.read_text()
start=s.index('static void\nlockrt(')
s=s[:start]+'''/* Diagnostic only. Count time after a failed try, including rescheduling. */
static void
misslock(QLock *l, NvSched *sc, int global)
{
	uvlong start, elapsed;
	if(sc == nil || sc->profile){
		qlock(l);
		return;
	}
	if(canqlock(l))
		return;
	start = clockns();
	qlock(l);
	elapsed = clockns()-start;
	if(global)
		sc->globalwaitns += elapsed;
	else
		sc->localwaitns += elapsed;
	sc->lockwaitns += elapsed;
}

'''+s[start:]
for a,b in [('qlock(&s->lock);','misslock(&s->lock, sc, 1);'),('qlock(&s->sched[i]->lock);','misslock(&s->sched[i]->lock, sc, 1);'),('qlock(&dest->lock);','misslock(&dest->lock, sc, 0);')]:
    assert s.count(a)==1
    s=s.replace(a,b)
p.write_text(s)
