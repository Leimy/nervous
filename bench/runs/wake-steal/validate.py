"""Make a same-binary policy control after sender.patch and idle-bursts/markers.py."""
from pathlib import Path
import sys
p=Path(sys.argv[1])/'lib/sched.c';s=p.read_text()
def change(a,b):
 global s
 assert s.count(a)==1,a
 s=s.replace(a,b)
change('static vlong\nclockns(void)', 'static int assiston;\n\nstatic vlong\nclockns(void)')
change('if(m == nil || quantum == 0){','''{
		char *v = getenv("nvwakesteal");
		assiston = v != nil && strcmp(v,"sender")==0;
		free(v);
	}
	if(m == nil || quantum == 0){''')
change('waiting = dest != sc', 'waiting = assiston && dest != sc')
change('aswapv(&sc->idleat, clockns());','if(assiston) aswapv(&sc->idleat, clockns());')
change('aswapv(&sc->idleat, 0);','if(assiston) aswapv(&sc->idleat, 0);')
change('for(i=0; i<4; i++)\n\t\tfor(j=0;', 'fprint(2,"policy %d\\n",assiston);\n\tfor(i=0; i<4; i++)\n\t\tfor(j=0;')
p.write_text(s)
