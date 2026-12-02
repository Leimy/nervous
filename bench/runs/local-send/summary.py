import csv, statistics
from collections import defaultdict

groups = defaultdict(list)
with open('trials.tsv') as f:
    for row in csv.DictReader(f, delimiter='\t'):
        if row['round'] != '0':
            groups[int(row['schedulers']),int(row['pinned']),int(row['probe']),row['build']].append(row)
def median(rows,key):
    return statistics.median(int(row[key]) for row in rows)
for n in (1,2,4):
    for p in (0,1):
        for build in ('before','after'):
            wall=groups[n,p,0,build]
            wait=groups[n,p,1,build]
            if not wall or not wait:
                continue
            ns=statistics.median(int(r['local_wait_ns'])+int(r['global_wait_ns']) for r in wait)
            ms=median(wall,'ms')
            print(n,p,build,len(wall),ms,'Mhop/s',round(400/ms,3),'wait ms',round(ns/1e6,1),
                  'local/global ms',round(median(wait,'local_wait_ns')/1e6,1),round(median(wait,'global_wait_ns')/1e6,1),
                  'gate acq', median(wall,'global_acq'),'cross',median(wait,'cross_sends'),'range', min(int(r['ms']) for r in wall),max(int(r['ms']) for r in wall))
