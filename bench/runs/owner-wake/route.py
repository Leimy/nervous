"""Add only sparse ownership-transfer timestamps to the existing worker trace."""
from pathlib import Path
import sys
p=Path(sys.argv[1])/'lib/sched.c'
s=p.read_text()
def change(a,b):
 global s
 assert s.count(a)==1,a
 s=s.replace(a,b)
change('int owner, nextowner,','vlong transfer[16];\n\tint to[16];\n\tint owner, nextowner,')
change('if(t->nextowner != p->owner)\n\t\tt->moves++;','''if(t->nextowner != p->owner){
		if(t->moves == nelem(t->to)) sysfatal("transfer trace overflow");
		t->transfer[t->moves] = clockns();
		t->to[t->moves++] = p->owner;
	}''')
change('if(t->send)\n\t\t\tfprint','''for(j=0;j<t->moves;j++)
			fprint(2,"transfer %d %lld %d\\n",i,t->transfer[j],t->to[j]);
		if(t->send)
			fprint''')
p.write_text(s)
