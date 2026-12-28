"""Measure a rolling window of prior versions on one scheduler. See README."""
import hashlib, os, re, subprocess, sys
from collections import defaultdict
from pathlib import Path
from statistics import median

keys = ['dense','spread','mixed','collision','prefix']
cases = [(i,k,d) for i in range(len(keys)) for k,d in
         ([(0,1),(16,1),(256,1),(16,64),(64,64),(16,256)] if i==1 else [(0,1),(16,64)])]
modes = dict(avl='retain', hamt='hretain')
fields = ('ns allocated peak start_cap cap stack gcs gc_ns max_gc_ns copied peak_live warm_gcs '
          'held current empty held_cap current_cap empty_cap held_ns current_ns empty_ns').split()
cols = 'round host kind keep stride mode trial answer reductions dispatches all_gc'.split()+fields
opts = 'nervous_loopjit=1 nervous_avljit=1 nervous_direct=1 nervous_child=0 nervous_gcoffload=0 nervous_gcstress=0'
env = {k:v for k,v in os.environ.items() if not k.startswith('nervous_')}
env.update(dict(x.split('=') for x in opts.split()))
vz = env.get('VZRUN',str(Path.home()/'srcs/9vz/vzrun/vzrun'))
count = 4
rounds = 8

def run(cmd):
    p = subprocess.run(cmd,capture_output=True,stdin=subprocess.DEVNULL,env=env,text=True,timeout=175)
    if p.returncode: raise RuntimeError((p.returncode,p.stdout[-420:],p.stderr[-450:]))
    return p.stdout+p.stderr

def order(b):
    tasks=cases[b:]+cases[:b]
    if b%2: tasks.reverse()
    return [(i,k,d,m) for i,k,d in tasks for m in
            (list(modes) if (b+cases.index((i,k,d)))%2 else list(reversed(modes)))]

def launch(host,w,items):
    guest=host=='limb'
    out=['rfork en','cd '+w+'/tree || exit tree','for(f in /env/nervous_*) rm -f $f',*opts.split()] if guest else []
    if guest:
        out+=['fn measure {echo BEGIN $1; ./profiler '+str(count)+' 0 ../images/$2.nvb run $3 $4 $5 >../out >[2]../stats || {cat ../stats;exit failed}; cat ../out ../stats}']
    for i,k,d,m in items:
        name=f'{i}-{k}-{d}-{m}'
        if guest: out.append(f'measure {name} {modes[m]} {i} {k} {d}')
        else:
            out+=['BEGIN '+name, run([('dev/build/equal/' if equal else 'dev/build/darwin/')+'nv-darwin-jit','-p','1','-s','-n',str(count),
                                      '-X','images/'+modes[m]+'.nvb','run',str(i),str(k),str(d)])]
    if equal:
        out=[s.replace('./profiler ', './equal ') for s in out]
    if guest: return run([vz,'-t','160','\n'.join(out+['echo COMPLETE'])])
    return '\n'.join(out+['COMPLETE'])

def verify(log,b,host,expected):
    assert log.strip().endswith('COMPLETE')
    parts=re.split('^BEGIN ',log,flags=re.M)[1:]
    assert len(parts)==len(order(b))
    for part,(i,k,d,m) in zip(parts,order(b)):
        name,s=part.split('\n',1)
        assert name==f'{i}-{k}-{d}-{m}'
        answer=sum((2*(40960-j*d)-4095)*2048 for j in range(k+1))
        assert re.findall(r'^\d+$',s,re.M)==[str(answer)]*count,(name,s[:300])
        rows=re.findall(r'^retain ([0-9 ]+)$',s,re.M)
        stats=re.findall(r'^trial (\d+) ns \d+ reductions (\d+) dispatches (\d+) sent 0 gc (\d+)$',s,re.M)
        assert len(rows)==len(stats)==count and re.search(r'loop JIT [1-9]',s),name
        for j,(r,t) in enumerate(zip(rows,stats)):
            v=list(map(int,r.split()))
            assert len(v)==len(fields)
            q=dict(zip(fields,v))
            trial,red,disp,gc=map(int,t)
            assert trial==j and q['ns']>q['gc_ns']>=q['max_gc_ns']>0
            assert q['warm_gcs']+q['gcs']<=gc and q['held']>=q['current']>q['empty']
            assert q['peak']<=q['cap'] and q['start_cap']<=q['cap']<=q['held_cap']<=q['empty_cap']
            if equal: assert q['start_cap']==q['cap']==524288
            assert q['empty']<=8 and (k==0 or q['held']>q['current'])
            stable=(red,disp,gc,*(q[f] for f in fields if not f.endswith('ns')))
            # Warm code can change allocation and dispatch timing. Match cold separately.
            key=(name,j==0)
            assert expected.setdefault(key,stable)==stable,(host,name,j,stable,expected[key])
            assert expected.setdefault(name,(red,q['held'],q['current'],q['empty']))==(red,q['held'],q['current'],q['empty'])
            yield [b,host,keys[i],k,d,m,j,answer,red,disp,gc,*v]

def summary(rows):
    sample=defaultdict(list)
    for row in rows:
        r=dict(zip(cols,row))
        if r['trial']: sample[r['host'],r['kind'],r['keep'],r['stride'],r['mode']].append(r)
    yield ('host kind keep stride mode live_KiB current_KiB empty_words capacity_KiB after_drop_KiB '
           'peak_KiB stack_KiB alloc_B_per_write gcs copied_MiB gc_ms wall_ms gc_pct max_gc_us held_gc_us').split()
    for i,k,d in cases:
        for m in modes:
            for p in ('limb','mac'):
                part=sample[p,keys[i],k,d,m]
                assert len(part)==(count-1)*rounds
                def med(f): return median(r[f] for r in part)
                yield [p,keys[i],k,d,m,*[f'{x:.3f}' for x in (
                    med('held')/128,med('current')/128,med('empty'),med('cap')/128,
                    med('empty_cap')/128,med('peak')/128,med('stack')/128,med('allocated')/4096,
                    med('gcs'),med('copied')/131072,med('gc_ns')/1e6,med('ns')/1e6,
                    100*med('gc_ns')/med('ns'),med('max_gc_ns')/1e3,med('held_ns')/1e3)]]

def main(w,path):
    replay=w=='--verify'
    raw=Path(path)
    if not replay:
        assert re.fullmatch('/tmp/nervous/[a-zA-Z0-9_-]+(?:/run)?',w)
        raw.mkdir()
        sums=run([vz,'-t','15',f'cd {w}/images && sha1sum -2 256 *retain.nvb'])
        (raw/'images.sha256').write_text(sums)
    sums=(raw/'images.sha256').read_text()
    assert {s.split()[1]:s.split()[0] for s in sums.splitlines()}=={
        f.name:hashlib.sha256(f.read_bytes()).hexdigest() for f in Path('images').glob('*retain.nvb')}
    expected={}
    rows=[]
    for b in range(rounds):
        for host in (('limb','mac') if b%2==0 else ('mac','limb')):
            f=raw/f'{host}-{b}.log'
            if not replay: f.write_text(launch(host,w,order(b)))
            rows.extend(verify(f.read_text(),b,host,expected))
            if not replay: print('verified',b+1,host,flush=True)
    for name,data in [('trials.tsv',[cols,*rows]),('summary.tsv',summary(rows))]:
        s=''.join('\t'.join(map(str,r))+'\n' for r in data)
        if replay: assert (raw/name).read_text()==s
        else: (raw/name).write_text(s)
    print('verified',len(rows),'trials')
if __name__=='__main__':
    equal=sys.argv[-1]=='--equal'
    if equal: cases=[(1,64,64),(4,16,64)]
    main(*sys.argv[1:3])
