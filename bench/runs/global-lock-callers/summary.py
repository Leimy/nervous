import csv
from collections import defaultdict
from statistics import mean, median

def read(name):
    with open(name+'.tsv') as f:
        return [r for r in csv.DictReader(f, delimiter='\t') if int(r['block'])]
data=defaultdict(lambda:[0,0])
for r in read('callers'):
    v=data[int(r['block']),r['variant'],r['site']]
    v[0]+=int(r['calls'])
    v[1]+=int(r['wait_ns'])/1e6
trials=read('trials')
blocks=sorted(set(int(r['block']) for r in trials))
def pair(site,k):
    return [mean(data[i,b,site][k] for i in blocks) for b in ('before','after')]
print('| Caller or idle-entry outcome | Before calls | After calls | Before ms | After ms | Change ms |')
print('|---|---:|---:|---:|---:|---:|')
for site in ['idle_recheck','steal_won','steal_missed','idle_return','kick','send','spawn','reap','stopping','other']:
    ca,cb=pair(site,0)
    a,b=pair(site,1)
    print(f'| {site} | {ca:,.0f} | {cb:,.0f} | {a:.2f} | {b:.2f} | {b-a:+.2f} |')
for probe,k in [(0,'ms'),(1,'global_ns'),(1,'local_ns')]:
    for b in ('before','after'):
        x=[int(r[k])/(1e6 if k.endswith('ns') else 1) for r in trials if int(r['probe'])==probe and r['variant']==b]
        print(probe,k,b,'mean',mean(x),'median',median(x))
