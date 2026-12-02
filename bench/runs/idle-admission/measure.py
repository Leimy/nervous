"""Run from an empty output directory, passing the guest experiment path."""
import csv
import os
import random
import re
import subprocess
import sys

guest=sys.argv[1]
assert re.fullmatch(r'/[a-zA-Z0-9._/-]+',guest)
bridge=os.getenv('VZRUN','/Users/dave/srcs/9vz/vzrun/vzrun')
rng=random.Random(1208)
with open('trials.tsv','w',buffering=1) as f:
    out=csv.writer(f,delimiter='\t',lineterminator='\n')
    out.writerow('block build probe ms global local global_ns local_ns work retry steals'.split())
    for block in range(31):
        probes=['','probe']
        rng.shuffle(probes)
        for probe in probes:
            builds=['stock','proto']
            rng.shuffle(builds)
            for b in builds:
                cmd=(f'cd {guest}/{b}{probe} && ./nervous -s -p 4 -X ../rings.nvb run '
                     '>../out >[2]../stats && cat ../out ../stats')
                s=subprocess.check_output([bridge,'-t','60',cmd],text=True)
                assert s.startswith('400000\n') and '440096 sent, 0 dropped' in s and '89 completed, 0 faulted' in s,s
                locks=re.findall(r'locks \d+: (\d+) local, (\d+) global acquisitions; (\d+) local, (\d+) global ns waited',s)
                assert len(locks)==4
                l,g,lt,gt=map(sum,zip(*(map(int,r) for r in locks)))
                w=re.findall(r'scan \d+: (\d+) work, (\d+) retry',s)
                assert len(w)==(4 if b=='proto' else 0)
                work,retry=map(sum,zip(*(map(int,r) for r in w))) if w else (0,0)
                ms=round(1000*float(re.search(r'wall ([\d.]+)s',s)[1]))
                steals=sum(map(int,re.findall(r'steals (\d+) taken',s)))
                out.writerow([block,b,int(bool(probe)),ms,g,l,gt,lt,work,retry,steals])
