"""Apply in the instrumented scratch timer tree; adds a benchmark-only switch."""
from pathlib import Path
import sys
r=Path(sys.argv[1])
p=r/'lib/sched.c'
s=p.read_text().replace('static void\nidle(NvScheduler', 'static int usehelper;\nstatic void\nidle(NvScheduler')
s=s.replace('uvlong start, bit, due;','ulong ms;\n\tuvlong start, bit, due;')
s=s.replace('due = 0;\n\tif(sc->wakeatvalid)', 'ms = !usehelper && sc->wakeatvalid ? deadlinems(s, sc->wakeat) : 0;\n\tdue = 0;\n\tif(usehelper && sc->wakeatvalid)')
s=s.replace('rc = semacquire(sc->sem, 1);','rc = ms ? tsemacquire(sc->sem, ms) : semacquire(sc->sem, 1);')
p.write_text(s)
p=r/'bench.c';s=p.read_text().replace('if(argc!=2','if(argc!=3').replace('pr=parseprogram', 'usehelper = atoi(argv[2]);\n\tpr=parseprogram');p.write_text(s)
