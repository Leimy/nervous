"""Combine the two logged runs. Recompute one warm median per configuration."""
from collections import defaultdict
from statistics import median
import csv, sys
from pathlib import Path

times=defaultdict(list)
cost={}
runs=sys.argv[1:]
for i,d in enumerate(runs):
    assert (Path(d)/'images.sha256').read_bytes()==(Path(runs[0])/'images.sha256').read_bytes()
    with open(Path(d)/'trials.tsv') as f:
        for row in csv.DictReader(f,delimiter='\t'):
            p,t,m=row['platform'],row['task'],row['mode']
            v=tuple(row[k] for k in ('answer','reductions','dispatches','gc'))
            assert cost.setdefault((t,m),v)==v
            if int(row['trial']): times[t,p,m,i,int(row['block'])].append(int(row['ns'])/1e6)
def series(t,p,m):
    rows=[times[t,p,m,i,b] for i in range(len(runs)) for b in range(18)]
    assert all(len(r)==4 for r in rows)
    return median(x for r in rows for x in r),list(map(median,rows))
out=csv.writer(sys.stdout,delimiter='\t',lineterminator='\n')
out.writerow('task host avl_ms hamt_ms erl_ms speedup hamt_over_erl gap_closed_pct faster_than_avl faster_than_erl avl_gcs hamt_gcs'.split())
for t in ['asc','desc','spread','once','mixed','replace','full']:
    e,er=series(t,'otp','unordered')
    for p in ['mac','limb']:
        a,ar=series(t,p,'avl')
        h,hr=series(t,p,'hamt')
        wins=lambda ref:sum(x<y for x,y in zip(hr,ref))
        out.writerow([t,p,*(f'{x:.5f}' for x in (a,h,e)),f'{a/h:.3f}',f'{h/e:.3f}',
                      f'{100*(a-h)/(a-e):.1f}' if t!='full' and a>e else '-',
                      wins(ar),wins(er),cost[t,'avl'][-1],cost[t,'hamt'][-1]])
