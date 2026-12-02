"""Supply the absolute guest experiment directory and run from the output directory."""
import csv
import os
import random
import re
import subprocess
import sys

guest = sys.argv[1]
assert re.fullmatch(r'/[A-Za-z0-9._/-]+', guest)
bridge = os.environ.get('VZRUN','/Users/dave/srcs/9vz/vzrun/vzrun')
rng = random.Random(9380)
with open('runs.tsv','w',buffering=1) as out, open('samples.tsv','w',buffering=1) as raw:
    runs = csv.writer(out,delimiter='\t',lineterminator='\n')
    samples = csv.writer(raw,delimiter='\t',lineterminator='\n')
    runs.writerow('block build ms local global steals stopped gc_pending late_without_enqueue'.split())
    samples.writerow('block scheduler pre post contended count'.split())
    for block in range(31):
        builds = ['stock','observe','recheck']
        rng.shuffle(builds)
        for build in builds:
            cmd = (f'cd {guest}/{build} && ./nervous -s -p 4 -X ../rings.nvb run '
                   '>../out >[2]../stats && cat ../out ../stats')
            s = subprocess.check_output([bridge,'-t','60',cmd],text=True)
            assert s.startswith('400000\n') and '440096 sent, 0 dropped' in s and '89 completed, 0 faulted' in s,s
            locks = re.findall(r'locks \d+: (\d+) local, (\d+) global acquisitions',s)
            assert len(locks)==4
            local,glob = map(sum,zip(*(map(int,row) for row in locks)))
            extra=['']*3
            if build=='observe':
                rows=re.findall(r'^sample (\d+) ([01]) ([01]) ([01]) (\d+)$',s,re.M)
                assert len(set(r[:4] for r in rows))==len(rows)==32
                for row in rows:
                    samples.writerow([block,*row])
                x=re.findall(r'^extra \d+ (\d+) (\d+) (\d+)$',s,re.M)
                assert len(x)==4
                extra=list(map(sum,zip(*(map(int,row) for row in x))))
                assert extra[1:]==[0,0],extra
            ms=round(1000*float(re.search(r'wall ([\d.]+)s',s)[1]))
            steals=sum(map(int,re.findall(r'steals (\d+) taken',s)))
            runs.writerow([block,build,ms,local,glob,steals,*extra])
