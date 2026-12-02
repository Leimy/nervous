"""Summarize paired steady-ring wall times from the guest's steady table."""
from pathlib import Path
from random import Random
from statistics import median
import sys

runs = {}
sends = set()
for line in Path(sys.argv[1]).read_text().splitlines():
    block, policy, elapsed, sent = line.split()
    key = int(block), policy
    assert key not in runs and elapsed.endswith('s')
    runs[key] = float(elapsed[:-1])
    sends.add(int(sent))
assert len(sends) == 1
assert set(runs) == {(i, policy) for i in range(25) for policy in ('base', 'sender')}
for policy in ('base', 'sender'):
    times = [runs[i, policy] for i in range(1, 25)]
    print(policy, 'median ms', 1000 * median(times), 'median M hops/s',
          median(0.4 / elapsed for elapsed in times))
changes = [100 * (runs[i, 'base'] / runs[i, 'sender'] - 1) for i in range(1, 25)]
rng = Random(912)
boot = sorted(median(rng.choices(changes, k=len(changes))) for _ in range(10000))
print('paired throughput change %', median(changes), 'bootstrap 95%', boot[250],
      boot[9749], 'positive pairs', sum(x > 0 for x in changes), 'sends', sends.pop())
