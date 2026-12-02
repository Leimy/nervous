"""Apply after instrument.py for the second matched series."""
from pathlib import Path
import sys
p=Path(sys.argv[1])/'lib/sched.c'
s=p.read_text()
a='rc = tsemacquire(sc->sem, ms);'
assert s.count(a)==1
p.write_text(s.replace(a,'if(pactive) pevent(7,ms);\n\t'+a+'\n\tif(pactive) pevent(8,rc);'))
