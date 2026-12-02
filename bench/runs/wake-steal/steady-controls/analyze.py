"""Analyze limb's steady-ring crossover. Run in the unpacked sample directory."""
import csv
from pathlib import Path
from random import Random
import re
from statistics import median
import sys

root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('.')
modes = ['base', 'stamp', 'check', 'gate', 'sender']
fields = ['timed', 'old', 'gate_entries', 'matched', 'moved']
rng = Random(7782)

def read(path, kind, mode):
    s = path.read_text()
    assert f'policy {mode}\n' in s and '440096 sent, 0 dropped' in s and '89 completed, 0 faulted' in s
    ms = round(1000 * float(re.search(r'stats: wall ([.\d]+)s', s)[1]))
    assert ms > 0
    row = {'ms': ms}
    for name, expr in [('sleeps', r'sleeps (\d+) \('), ('remote', r'(\d+) remote, steals')]:
        values = re.findall(expr, s)
        assert len(values) == 4
        row[name] = sum(map(int, values))
    counts = [list(map(int, l.split()[1:])) for l in s.splitlines() if l.startswith('assist ')]
    if kind == 'counts':
        assert sorted(x[0] for x in counts) == list(range(4))
        for _, timed, old, gate, matched, moved in counts:
            assert 0 <= moved <= matched <= gate <= old <= timed
            assert mode == 'sender' or moved == 0
            assert mode in ('gate', 'sender') or gate == 0
            assert mode not in ('base', 'stamp') or timed == 0
        row.update(zip(fields, map(sum, list(zip(*counts))[1:])))
    else:
        assert not counts
    return row

rows = []
data = {}
for kind, blocks in [('timing', 60), ('counts', 20)]:
    orders = [line.split()[1:] for line in (root / (kind+'.orders')).read_text().splitlines()]
    assert len(orders) == blocks + 1
    for index in range(5):
        assert all(sum(order[1:][index] == m for order in orders[1:]) == blocks//5 for m in modes)
    assert len(list((root / kind / 'logs').iterdir())) == (blocks+1) * len(modes)
    for i, (b, *order) in enumerate(orders):
        assert i == int(b) and sorted(order) == sorted(modes)
        for j, m in enumerate(order):
            run = read(root / kind / 'logs' / (b+'.'+m), kind, m)
            data[kind, i, m] = run
            rows.append(dict(kind=kind, block=i, position=j+1, mode=m, **run))

with (root/'runs.tsv').open('w') as out:
    writer = csv.DictWriter(out, list(rows[0])+fields, delimiter='\t', lineterminator='\n')
    writer.writeheader()
    writer.writerows(rows)

for m in modes:
    ms = [data['timing', i, m]['ms'] for i in range(1,61)]
    counts = [data['counts', i, m] for i in range(1,21)]
    print(m, 'median ms', median(ms), 'median M/s', round(median(400/t for t in ms),3))
    print('diagnostic medians', {k:median(r[k] for r in counts) for k in fields+['sleeps','remote']})
    print('diagnostic totals', {k:sum(r[k] for r in counts) for k in fields})
for a,b in [('base','sender'),('base','stamp'),('stamp','check'),('base','check'),('check','gate'),('gate','sender'),('check','sender')]:
    ds = [100*(data['timing',i,a]['ms']/data['timing',i,b]['ms']-1) for i in range(1,61)]
    boot = sorted(median(rng.choices(ds,k=len(ds))) for _ in range(10000))
    print(a, 'to', b, 'median paired throughput %', round(median(ds),2),
          '95% bootstrap', round(boot[250],2), round(boot[9749],2),
          'faster pairs', sum(d>0 for d in ds))

def times_for(root, mode):
    result = {}
    for path in root.glob('*.'+mode):
        block = int(path.name.split('.')[0])
        s = path.read_text()
        code = int(mode == 'sender')
        assert '440096 sent, 0 dropped' in s and '89 completed, 0 faulted' in s and f'policy {code}\n' in s
        result[block] = round(1000*float(re.search(r'stats: wall ([.\d]+)s', s)[1]))
    return result

def summarize_pair(tag, base, sender, blocks):
    assert set(base) == set(sender) == set(range(blocks+1))
    diffs = [100*(base[i]/sender[i]-1) for i in range(1,blocks+1)]
    boot = sorted(median(rng.choices(diffs, k=blocks)) for _ in range(10000))
    print(tag, 'median ms', median(base[i] for i in range(1,blocks+1)),
          median(sender[i] for i in range(1,blocks+1)), 'paired throughput %',
          round(median(diffs),2), '95% bootstrap', round(boot[250],2), round(boot[9749],2),
          'faster pairs', sum(d>0 for d in diffs), '/', blocks)

orig = {'base': {}, 'sender': {}}
for line in (root/'prior-steady').read_text().splitlines():
    b, m, elapsed, sent = line.split()
    assert sent == '440096' and int(b) not in orig[m]
    orig[m][int(b)] = round(1000*float(elapsed[:-1]))
summarize_pair('prior',orig['base'],orig['sender'],24)
order = [line.split() for line in (root/'ref.orders').read_text().splitlines()]
assert len(order) == 61
assert all(r[:2] == ['runpair', str(i)] and sorted(r[2:]) == ['base', 'sender'] for i, r in enumerate(order))
assert sum(r[2] == 'sender' for r in order[1:]) == 30
assert len(list((root/'ref/logs').iterdir())) == 122
summarize_pair('original two-mode build repeat', times_for(root/'ref/logs','base'),
               times_for(root/'ref/logs','sender'), 60)
s = (root/'positive.log').read_text()
assert (root/'positive.answer').read_text().strip() == "'ok"
assert 'policy sender\n' in s and '572312 sent, 0 dropped' in s and '89 completed, 0 faulted' in s
cs = [list(map(int, l.split()[1:])) for l in s.splitlines() if l.startswith('assist ')]
assert sorted(x[0] for x in cs) == list(range(4)) and sum(x[-1] for x in cs)>0
print('positive burst control',dict(zip(fields,map(sum,list(zip(*cs))[1:]))))
