"""Validate and summarize the standalone timing tables in a run directory."""
from pathlib import Path
from math import ceil
from statistics import median
import csv
import sys

root = Path(sys.argv[1]) if len(sys.argv) == 2 else Path('.')

def read(path):
    with path.open() as f:
        return [{k: (v if k in ('mode', 'op') else int(v)) for k,v in row.items()}
                for row in csv.DictReader(f,delimiter=' ')]

def timings(rows):
    ms = sorted(r['elapsed_ns']/1e6 for r in rows)
    return dict(n=len(ms), median_ms=round(median(ms),4),
                p99_ms=round(ms[ceil(.99*len(ms))-1],4), max_ms=round(ms[-1],4),
                at_least_18_ms=sum(x>=18 for x in ms))

for shape in ('natural','phase'):
    for tracing in ('plain','trace'):
        rs=read(root/'raw'/f'{shape}-{tracing}.txt')
        assert all(r['rc']==int(r['op']=='credit') and r['elapsed_ns']>=0 for r in rs)
        assert all((r['ticks_after_ms']-r['ticks_before_ms'])%10==0 for r in rs)
        assert all(r['ticks_after_ms']>r['ticks_before_ms'] for r in rs if r['op']=='empty')
        if shape=='natural':
            assert [r['block'] for r in rs]==list(range(4000)) and all(r['op']=='empty' for r in rs)
            print(shape,tracing,timings(rs))
            if tracing=='trace':
                valid=[r for r in rs if r['valid']]
                print('usable scheduler traces',len(valid),'longest valid call',max(valid,key=lambda r:r['elapsed_ns']))
        else:
            assert len(rs)==800 and {(r['block'],r['phase'],r['op']) for r in rs}=={
                (b,p,op) for b in range(40) for p in range(5) for op in ('credit','empty','sleep','zero')}
            for op in ('empty','sleep','credit','zero'):
                selected=[r for r in rs if r['op']==op]
                print(shape,tracing,op,timings(selected),'median ms by phase',
                      [round(median(r['elapsed_ns'] for r in selected if r['phase']==p)/1e6,4) for p in range(5)])
                if tracing=='trace':
                    print('median sleep count by phase',
                          [median(r['sleeps'] for r in selected if r['phase']==p and r['valid']) for p in range(5)])

for mode in ('tick','elapsed'):
    rs=[]
    for i in (1,2):
        group=read(root/'controls'/f'{mode}{i}.txt')
        assert [r['id'] for r in group]==list(range(2000))
        rs.extend(group)
    assert all(r['mode']==mode and r['charged_ms']+r['outside_ms']==r['observed_ms'] for r in rs)
    if mode=='tick':
        assert all(r['steps']==r['zero_steps']+1 and r['charged_ms']>=10 for r in rs)
    else:
        assert all(r['elapsed_ns']>=1000000 for r in rs)
    print(mode,timings(rs),'sleeps',sum(r['steps'] for r in rs),'zero-debit sleeps',sum(r['zero_steps'] for r in rs),
          'median sleeps',median(r['steps'] for r in rs))
    print('longest call',max(rs,key=lambda r:r['elapsed_ns']))
