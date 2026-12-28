"""Compare the JIT and interpreter, including ordinary and forced GC."""
import re, os, subprocess
from pathlib import Path
bindir=Path('dev/build/darwin')
env={k:v for k,v in os.environ.items() if not k.startswith('nervous_')}
env.update(nervous_loopjit='1',nervous_avljit='1',nervous_child='0',nervous_gcstress='0',nervous_gcoffload='0')
def check(entry, image='check', want="'ok", stress=False, fault=None):
    cost=[]
    for suffix in ('','-jit'):
        p=subprocess.run([bindir/('nv-darwin'+suffix),'-s','-p','1','-n','2',
                         *(['-G'] if stress else []),'-X','images/'+image+'.nvb',*entry.split()],
                         stdin=subprocess.DEVNULL,env=env,capture_output=True,text=True,timeout=90)
        if fault:
            assert p.returncode and 'fault '+fault in p.stderr,(entry,p.stderr)
            continue
        assert not p.returncode and p.stdout.splitlines()==[want,want],(entry,p.stderr,p.stdout)
        stats=re.findall(r'^trial \d+ ns \d+ reductions (\d+) dispatches \d+ sent (\d+) gc (\d+)$',p.stderr,re.M)
        assert len(stats)==2 and stats[0]==stats[1] and (not stress or int(stats[0][-1])>0),stats
        cost.append(stats[0])
    if fault:
        print('ok',entry,fault)
        return
    assert cost[0]==cost[1],(entry,cost)
    if entry=='slot_checks': assert re.search(r'loop JIT [1-9]',p.stderr)
    if image=='hfold': assert re.search(r'JIT callbacks [1-9]',p.stderr)
    print('ok',entry,'-G' if stress else '', 'reductions sends GC',*cost[0])
for key in ['main','random','bucket','versions 512','slot_checks']:
    check(key)
check('folded 4096 256','hfold','6444023808')
check('mixed','hmix','8390656')
check('replace','hother','5241856')
check('limit',want='129')
check('prefixes')
check('heavy')
check('bad',fault='bad_hamt')
check('bad_fork',fault='bad_hamt')
check('main',stress=True)
check('bucket',stress=True)
