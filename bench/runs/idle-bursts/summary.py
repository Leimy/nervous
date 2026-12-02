"""Summarize fixed-work rates across paired runs and empirical latency percentiles."""
import csv
from statistics import mean,median
from math import ceil
from random import Random

def read(name):
    with open(name+'.tsv') as f:
        return [{k:(v if k=='build' else int(v)) for k,v in r.items()} for r in csv.DictReader(f,delimiter='\t') if int(r['block']) and int(r['burst'])]
def percentile(v,p):
    return sorted(v)[ceil(len(v)*p)-1]
def stats(v):
    return '/'.join(f'{percentile(v,p):.2f}' for p in (.5,.95,.99))
def delta(r,a,b):
    return [(x[a]-x[b])/1000 for x in r]
bursts=read('bursts')
workers=read('workers')
for laps in (20,500):
    rates={}
    for b in ('stock','proto'):
        r=[x for x in bursts if x['build']==b and x['laps']==laps]
        w=[x for x in workers if x['build']==b and x['laps']==laps]
        if not r: continue
        rates[b]={}
        cycles=[]
        for i in sorted(set(x['block'] for x in r)):
            block=[x for x in r if x['block']==i]
            rates[b][i]=len(block)*80*laps*1000/sum(x['end_ns']-x['release_ns'] for x in block)
            cycles.append(len(block)*80*laps*1000/sum(x['end_ns']-x['arm_ns'] for x in block))
        print(laps,b,'bursts',len(r),'all asleep',sum(x['n_asleep']==4 for x in r),'min asleep',min(x['n_asleep'] for x in r),'active M/s',round(median(rates[b].values()),4),'cycle M/s',round(median(cycles),4))
        print('us p50/95/99: due->release',stats(delta(r,'release_ns','due_ns')),'release->first',stats(delta(r,'first_ns','release_ns')),'due->first',stats(delta(r,'first_ns','due_ns')),'message->worker',stats(delta(w,'begin_ns','send_ns')))
    if len(rates)==2:
        ids=sorted(rates['stock'].keys() & rates['proto'].keys())
        diff=[100*(rates['proto'][i]/rates['stock'][i]-1) for i in ids]
        if diff:
            rng=Random(2908)
            means=sorted(mean(rng.choices(diff,k=len(diff))) for _ in range(10000))
            print('paired active %: wins, n, mean, 95% interval',sum(d>0 for d in diff),len(diff),round(mean(diff),2),round(means[250],2),round(means[9749],2))
for laps in (20,500):
    for b in ('stock','proto'):
        w=[x for x in workers if x['build']==b and x['laps']==laps]
        if not w: continue
        for same in (True,False):
            sub=[x for x in w if (x['sender_sched']==x['receiver_sched'])==same]
            if sub: print(laps,b,'same scheduler' if same else 'different scheduler','count',len(sub),'us',stats(delta(sub,'begin_ns','send_ns')))
