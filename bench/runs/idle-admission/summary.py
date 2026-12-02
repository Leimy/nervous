import csv
from statistics import mean,median
from random import Random
with open('trials.tsv') as f:
    rows=[r for r in csv.DictReader(f,delimiter='\t') if int(r['block'])]
def series(build,probe,col):
    rr=sorted((r for r in rows if r['build']==build and int(r['probe'])==probe),key=lambda r:int(r['block']))
    return [int(r[col])/(1e6 if col.endswith('_ns') else 1) for r in rr]
for p in (0,1):
    for b in ('stock','proto'):
        fields=('ms','global','local','global_ns','local_ns','work','retry','steals')
        vals=[series(b,p,c) for c in fields]
        if all(vals):
            print(b,p,*[f'{c}={median(v):.2f}' for c,v in zip(fields,vals)],
                  f'totalwait={median(x+y for x,y in zip(vals[3],vals[4])):.2f}')
a=series('stock',0,'ms')
b=series('proto',0,'ms')
d=[y-x for x,y in zip(a,b)]
if d:
    rng=Random(1208)
    dist=sorted(mean(rng.choices(d,k=len(d))) for _ in range(10000))
    print('pairs',len(d),'proto wins',sum(x<0 for x in d),'ties',d.count(0),
          'delta ms (mean, median, boot 95% interval for mean)',mean(d),median(d),dist[250],dist[9749])
