"""Check both AMD64 series using the M39 worker and peer timing rules."""
from collections import Counter, defaultdict
from statistics import median
import gzip
from pathlib import Path
from runpy import run_path
import sys

if not __debug__:
    sys.exit("Run with assertions enabled")
here = Path(__file__).resolve().parent
saved = Path(sys.argv[1]) if len(sys.argv) > 1 else here / 'saved'
for name in ('inputs', 'source'):
    assert (saved/name).read_bytes() == (here.parent/'saved'/name).read_bytes()
checks = (saved/'checks').read_text()
assert 'zombie amd64' in checks
assert checks.count('paired calls, 0 entries, 0 resumed, 0 consumer stops') == 2
assert checks.count('0 actor caches,') == 2
activity = (saved/'activity').read_text()
assert activity.count('JIT direct 0 completed') == 6
assert activity.count('JIT child 0 saved, 0 suffix') == 6
assert 'JIT pairs' not in activity
assert activity.count('JIT calls ') == 6 and 'JIT calls 0 returned' not in activity
rules = run_path(str(here.parents[1]/'m39-integrated'/'report.py'))
report = rules['report']
refs = report(saved, rounds=16)
assert report(saved, 'repeat.gz', rounds=24) == refs
assert set(refs) == {'panel_short', 'panel_long', 'small', 'combined', 'echo_only',
                     'peer_panel_short', 'peer_panel_long'}
for line in activity.splitlines():
    if not line.startswith('stats:'):
        job, child, result = line.split()
        key = {'small': 'panel_short', 'large': 'panel_long'}.get(job, job)
        assert refs[key][0] == result

# Pool launches only after checking the two series independently.
print('Pooled M39 / M40 warm times in us and paired throughput changes')
times = defaultdict(lambda: [[], []])
gaps = defaultdict(Counter)
per_launch = defaultdict(list)
for filename in ('runs.gz', 'repeat.gz'):
    with gzip.open(saved/filename, 'rt') as rows:
        for line in rows:
            op, *x = line.split()
            if op == 'run':
                job, number, child, build = x
                index = int(build == 'current')
                worker = []
                hist = Counter()
            elif op == 't':
                worker.append(int(x[2])*1e6/int(x[1]))
            elif op == 'ans' and not job.startswith('peer_'):
                times[job][index].append(sum(worker[-4:])/4)
            elif op == 'gap':
                hist[int(x[1])] += int(x[2])
            elif op == 'ans' and hist:
                gaps[job, index].update(hist)
                per_launch[job, index].append(rules['percentile'](hist)*.05)
for job, (a, b) in times.items():
    print(job, '%.2f / %.2f' % (median(a), median(b)), rules['change'](a, b))
for job in ('peer_panel_short', 'peer_panel_long'):
    print(job, 'p99 us', ' / '.join('%.2f' % (rules['percentile'](gaps[job, i])*.05)
                                    for i in (0, 1)))
    a, b = per_launch[job, 0], per_launch[job, 1]
    print('  median launch p99 us %.3f / %.3f, paired change %+.3f' %
          (median(a), median(b), median(y-x for x,y in zip(a,b))))
