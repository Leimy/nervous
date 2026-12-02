from pathlib import Path
import re
src=Path('full.nvb').read_text()
assert src.startswith("module\nconst int 1\nconst int 0\n") and 'const func prime' in src
def get(name):
    block=re.search(rf'^func {name} \d+\n(.*?)^end$',src,re.M|re.S)[1]
    return [l.split(': ')[1] for l in block.splitlines()]
count=get('count')
prime=get('prime')
assert count[9:14]==['loadk 7 5','move 8 1','move 9 7','tuple 10 8 2','call 11 6 10']
assert prime[:5]==['testarity 0 2 23','getelem 1 0 0','getelem 2 0 1','loadk 3 0','mul 4 2 2']
def edit(code,drop,repl):
    keep=[i for i in range(len(code)) if i not in drop]
    out=[]
    for i in keep:
        op,*args=repl.get(i,code[i]).split()
        if op in ('jump','recur','testarity','testgt','testeq','testatom'):
            n=0 if op in ('jump','recur') else -1
            args[n]=str(keep.index(int(args[n])))
        out.append(' '.join([op,*args]))
    return out
def replace(text,name,code):
    header=re.search(rf'^func {name} \d+\n',text,re.M)[0]
    return re.sub(header+r'.*?^end$',header+''.join(f'{i}: {op}\n' for i,op in enumerate(code))+'end',text,flags=re.M|re.S)
for arm in ('stub','tuple','staged','outer','scalar'):
    cp=prime[:];ct=count[:]
    if arm=='stub':
        cp=edit(prime,set(range(5,23)),{4:'return 3'})
    if arm in ('tuple','staged','outer'):
        drop={'tuple':[], 'staged':[12], 'outer':range(9,13)}[arm]
        ct=edit(count,drop,{13:'loadk 11 0'})
    if arm=='scalar':
        ct=edit(count,range(9,13),{13:'call 11 6 1'})
        cp=edit(prime,{2},{0:'move 1 0',1:'loadk 2 5'})
    Path(arm+'.nvb').write_text(replace(replace(src,'prime',cp),'count',ct))
p=Path('main.orig').read_text()
p=p.replace('../../include/','/usr/dave/work/nervous/include/')
anchor='\tstate = nvmachinerun(sched, err, sizeof err);'
assert p.count(anchor)==1
p=p.replace(anchor,'''	{
		char *mode = getenv("prime_probe");
		if(mode != nil && strcmp(mode,"room")==0){
			NvExec *e = nvprocat(&sched->runtime,nvpidslot(rootpid))->exec;
			if(nvexeccollect(e, 1100000)<0) sysfatal("pre-size failed");
		}
		sched->sched[0]->profile = mode != nil && strcmp(mode,"profile")==0;
		free(mode);
		start = nsec();
		state = nvmachinerun(sched, err, sizeof err);
		fprint(2,"measure %lld %llud %llud\\n", nsec()-start,
			sched->sched[0]->gcns, sched->sched[0]->execns);
	}''')
Path('probe.c').write_text(p)
