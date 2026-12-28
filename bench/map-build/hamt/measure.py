"""Matched one-scheduler maps, macOS / 9front / OTP. See README.md."""
import os, sys, csv, re, subprocess, hashlib
from pathlib import Path
from collections import defaultdict
from statistics import median
from itertools import permutations

# Each tuple holds the bytecode stem, arguments and answer.
jobs = {
    'asc': ('fold','folded 4096 0',0),
    'mixed': ('mix','mixed',8390656),
    'full': ('fold','folded 4096 256',6444023808),
    'desc': ('other','reverse 4096',4096),
    'replace': ('other','replace',5241856),
    'once': ('fold','folded 4096 1',25171968),
    'spread': ('spread','spread 4096',4096),
}
env={k:v for k,v in os.environ.items() if not k.startswith('nervous_')}
opts='nervous_loopjit=1 nervous_avljit=1 nervous_direct=1 nervous_gcoffload=0 nervous_gcstress=0 nervous_child=0'
env.update(dict(i.split('=') for i in opts.split()))
vz=os.environ.get('VZRUN',str(Path.home()/'srcs/9vz/vzrun/vzrun'))
count=5
def run(cmd):
    p=subprocess.run(cmd,capture_output=True,env=env,stdin=subprocess.DEVNULL,timeout=140,text=True)
    if p.returncode: raise RuntimeError((p.returncode,p.stdout[-500:],p.stderr[-500:]))
    return p.stdout+p.stderr
def launch(p,order,w):
    if p=='otp':
        args=','.join('{'+n.split('-')[0]+',unordered}' for n in order)
        return run(['erl','+S','1:1','-pa','.', '-noshell','-eval',f'map_ref:run([{args}],{count}),halt().'])
    out=[]
    if p=='limb':
        out=['rfork en','cd '+w+'/tree || exit tree','for(f in /env/nervous_*) rm -f $f',*opts.split()]
    for label in order:
        key,mode=label.split('-')
        stem,cmd,_=jobs[key]
        f=('h' if mode=='hamt' else '')+stem+'.nvb'
        if p=='mac':
            out+=['BEGIN '+label,run(['dev/build/darwin/nv-darwin-jit','-s','-p','1','-n',str(count),
                                      '-X','images/'+f,*cmd.split()])]
        else:
            out+=['echo BEGIN '+label,f'./runner {count} 0 ../images/{f} {cmd} >../out >[2]../stats || exit {label}',
                  'cat ../out ../stats']
    if p=='limb': return run([vz,'-t','130','\n'.join(out+['echo COMPLETE'])])
    return '\n'.join(out+['COMPLETE'])
def check(p,b,order,log,expected):
    assert log.strip().endswith('COMPLETE')
    names=[]
    for part in re.split('^BEGIN ',log,flags=re.M)[1:]:
        label,rest=part.split('\n',1)
        names.append(label)
        key,mode=label.split('-')
        answer=jobs[key][-1]
        if p=='otp':
            rows=re.findall(r'^(\d+) (\d+) (\d+)$',rest,re.M)
            assert len(rows)==count
            for i,(trial,ans,ns) in enumerate(rows):
                assert int(trial)==i and int(ans)==answer and int(ns)>0
                yield b,p,key,mode,i,answer,int(ns),'-','-','-','-','-'
            continue
        results=list(map(int,re.findall(r'^\d+$',rest,re.M)))
        assert results==[answer]*count,(label,results)
        rows=re.findall(r'^trial (\d+) ns (\d+) reductions (\d+) dispatches (\d+) sent (\d+) gc (\d+)$',rest,re.M)
        assert len(rows)==count,(label,rest[-600:])
        sites,native=map(int,re.search(r'loop JIT (\d+) sites, \d+ batches, (\d+) reductions',rest).groups())
        if mode=='avl': assert sites>0 and native>0, (p,label,sites,native)
        if key=='full': assert re.search(r'JIT callbacks [1-9]',rest)
        for i,row in enumerate(rows):
            trial,ns,r,d,s,g=map(int,row)
            assert trial==i and ns>0 and s==0
            assert expected.setdefault((key,mode),(r,d,g))==(r,d,g),(p,label,row)
            yield b,p,key,mode,i,answer,ns,r,d,g,sites,native
    assert names==order,(p,names)
def main(w,dest,blocks=18,replay=False):
    raw=Path(dest)
    assert re.fullmatch('/tmp/nervous/[A-Za-z0-9_-]+(?:/pr)?',w)
    if not replay:
        raw.mkdir()
        run(['erlc','-o','.',Path(__file__).with_name('map_ref.erl')])
        sums=run([vz,'-t','15',f'cd {w}/images && sha1sum -2 256 *.nvb'])
        assert {s.split()[1]:s.split()[0] for s in sums.splitlines()}=={
            x.name:hashlib.sha256(x.read_bytes()).hexdigest() for x in Path('images').glob('*.nvb')}
        (raw/'images.sha256').write_text(sums)
    times=defaultdict(list)
    expected={}
    table=['block platform task mode trial answer ns reductions dispatches gc sites process_native'.split()]
    platforms=list(permutations(('mac','limb','otp')))
    for b in range(blocks):
        tasks=list(jobs)
        tasks=tasks[b%len(tasks):]+tasks[:b%len(tasks)]
        if b%2: tasks.reverse()
        for p in platforms[b%6]:
            order=[k+'-unordered' for k in tasks] if p=='otp' else [
                k+'-'+mode for k in tasks for mode in
                (('avl','hamt') if (b+list(jobs).index(k))%2==0 else ('hamt','avl'))]
            f=raw/f'{b}-{p}.log'
            if not replay: f.write_text(launch(p,order,w))
            for row in check(p,b,order,f.read_text(),expected):
                table.append(row)
                if row[4]: times[row[2],p,row[3],b].append(row[6])
        if not replay: print('verified round',b+1,flush=True)
    stats=['task mac_avl mac_hamt limb_avl limb_hamt otp mac_gap_closed_pct limb_gap_closed_pct mac_wins_vs_otp limb_wins_vs_otp'.split()]
    for key in jobs:
        def sequence(p,mode): return [times[key,p,mode,b] for b in range(blocks)]
        def ms(p,mode): return median(x for block in sequence(p,mode) for x in block)/1e6
        otp=ms('otp','unordered')
        times_ms=[]; gaps=[]; wins=[]
        for p in ('mac','limb'):
            a,h=ms(p,'avl'),ms(p,'hamt')
            times_ms += [a,h]
            gaps.append('%.1f'%(100*(a-h)/(a-otp)) if a>otp else '-')
            wins.append(sum(median(x)<median(y) for x,y in zip(sequence(p,'hamt'),sequence('otp','unordered'))))
        stats.append([key,*['%.5f'%x for x in times_ms+[otp]],*gaps,*wins])
    for name,rows in [('trials.tsv',table),('summary.tsv',stats)]:
        data=''.join('\t'.join(map(str,row))+'\n' for row in rows)
        if replay: assert (raw/name).read_text()==data
        else: (raw/name).write_text(data)
        if name=='summary.tsv': print(data,end='')
if __name__=='__main__':
    if sys.argv[1]=='--verify': main('/tmp/nervous/verify',sys.argv[2],int(sys.argv[3]),True)
    else: main(sys.argv[1],sys.argv[2],int(sys.argv[3]))
