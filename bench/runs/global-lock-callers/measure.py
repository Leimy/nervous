"""Run from a host output directory with an absolute guest scratch path."""
import csv
import os
import random
import re
import subprocess
import sys

guest = sys.argv[1]
assert re.fullmatch(r'/[A-Za-z0-9/._-]+', guest)
bridge = os.environ.get('VZRUN', '/Users/dave/srcs/9vz/vzrun/vzrun')
rng = random.Random(2911)
with open('trials.tsv','w', buffering=1) as tf, open('callers.tsv','w', buffering=1) as cf:
    trials = csv.writer(tf, delimiter='\t', lineterminator='\n')
    callers = csv.writer(cf, delimiter='\t', lineterminator='\n')
    trials.writerow('block variant probe ms local_ns global_ns steals'.split())
    callers.writerow('block variant scheduler site calls wait_ns'.split())
    for block in range(21):
        probes = [0,1]
        rng.shuffle(probes)
        for probe in probes:
            variants = ['before','after']
            rng.shuffle(variants)
            for variant in variants:
                cmd = (f'cd {guest}/{variant} && ringprobe={probe} ringplacement=0 ringforce=0 '
                       './nervous -s -p 4 -X ../rings.nvb run >../out >[2]../stats && cat ../out ../stats')
                s = subprocess.check_output([bridge,'-t','60',cmd],text=True)
                assert s.startswith('400000\n') and '440096 sent, 0 dropped' in s and '89 completed, 0 faulted' in s,s
                locks = re.findall(r'locks (\d+): \d+ local, (\d+) global acquisitions; (\d+) local, (\d+) global ns waited',s)
                assert len(locks)==4
                steals = sum(map(int,re.findall(r'steals (\d+) taken',s)))
                times = [0,0]
                stolen = 0
                for idx,n,local,global_ns in locks:
                    times[0] += int(local)
                    times[1] += int(global_ns)
                    rows = re.findall(fr'^caller {idx} (\w+) (\d+) (\d+)$',s,re.M)
                    if probe:
                        assert len(rows)==10 and sum(int(c) for _,c,_ in rows)==int(n)
                        assert sum(int(w) for _,_,w in rows)==int(global_ns)
                    for site,c,w in rows:
                        callers.writerow([block,variant,idx,site,c,w])
                        if site=='steal_won':
                            stolen += int(c)
                assert not probe or stolen==steals
                ms=round(1000*float(re.search(r'wall ([\d.]+)s',s)[1]))
                trials.writerow([block,variant,probe,ms,*times,steals])
