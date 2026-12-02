"""Compare diagnostic builds in guest DIR/before and DIR/after using DIR/rings.nvb."""
import csv
import itertools
import os
import random
import re
import subprocess
import sys

bridge = os.environ.get('VZRUN', '/Users/dave/srcs/9vz/vzrun/vzrun')
directory = sys.argv[1]
if not re.fullmatch(r'/[a-zA-Z0-9._/-]+', directory):
    raise ValueError('expected a simple absolute guest scratch path')
columns = ['round','build','schedulers','placement','probe','ms','remote_wakes',
           'cross_sends','steals','local_acq','global_acq','local_miss','global_miss',
           'local_wait_ns','global_wait_ns']
with open('trials.tsv','w',buffering=1) as output:
    writer = csv.writer(output,delimiter='\t',lineterminator='\n')
    writer.writerow(columns)
    for block in range(10):
        rng = random.Random(715 + block)
        settings = list(itertools.product((1,2,4), (0,1), (0,1)))
        settings.extend(itertools.product((2,4), (2,), (0,1)))
        rng.shuffle(settings)
        for n,placement,probe in settings:
            builds = ['before','after']
            if rng.randrange(2):
                builds.reverse()
            for build in builds:
                cmd = (f'cd {directory}/{build} && ringplacement={placement} ringprobe={probe} '
                       f'ringforce=0 ./nervous -s -p {n} -X ../rings.nvb run >../out >[2]../stats '
                       '&& cat ../out ../stats')
                s = subprocess.check_output([bridge,'-t','90',cmd], text=True, timeout=100)
                assert s.startswith('400000\n') and '440096 sent, 0 dropped' in s and '89 completed, 0 faulted' in s,s
                locks = re.findall(r'locks \d+: (\d+) local, (\d+) global acquisitions; (\d+) local, (\d+) global ns waited',s)
                counts = re.findall(r'ringcounts \d+ (\d+) (\d+) (\d+)', s)
                assert len(locks)==len(counts)==n
                la,ga,lt,gt = map(sum,zip(*(map(int,row) for row in locks)))
                lm,gm,cross = map(sum,zip(*(map(int,row) for row in counts)))
                steals = sum(map(int,re.findall(r'steals (\d+) taken',s)))
                remote = sum(map(int,re.findall(r'own, (\d+) remote',s)))
                if placement:
                    assert steals == 0,s
                    if probe and placement == 1:
                        assert cross == 8-8//n,s
                    if probe and placement == 2:
                        assert cross >= 400000,s
                ms = round(1000*float(re.search(r'wall ([\d.]+)s',s)[1]))
                writer.writerow([block,build,n,placement,probe,ms,remote,cross,steals,la,ga,lm,gm,lt,gt])
