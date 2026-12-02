"""Add counters to both scratch benchmark builds, read them after join."""
from pathlib import Path
import sys
p=Path(sys.argv[1])/'lib/sched.c';s=p.read_text()
s=s.replace('void\ndumpbursts(void)','static uvlong taken[4], startups[4];\n\nvoid\ndumpbursts(void)')
i=s.index('for(i=0;',s.index('dumpbursts(void)'))
s=s[:i]+'for(i=0;i<4;i++) fprint(2,"single %d %llud %llud\\n",i,taken[i],startups[i]);\n\t'+s[i:]
a='sc->stealstaken++;';assert s.count(a)==1
s=s.replace(a,'''if(r->runq[victim]->nrunnable==0){
		taken[sc->index]++;
		if(nvprocat(r,head)->mailtrace) startups[sc->index]++;
	}
	'''+a)
if 'helpsignalled(' in s:
 a='dest->stealsgiven++;';assert s.count(a)==1
 s=s.replace(a,'taken[sc->index]++;\n\t\tif(p->mailtrace) startups[sc->index]++;\n\t\t'+a)
p.write_text(s)
