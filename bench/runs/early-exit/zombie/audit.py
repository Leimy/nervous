from pathlib import Path
from statistics import median

rows = {}
for line in Path('trials').read_text().splitlines():
    name, b, arm, *values = line.split()
    key = (name, int(b), arm)
    assert key not in rows and len(values) == 4
    row = tuple(map(int, values))
    assert all(x > 0 for x in row)
    rows[key] = row

wanted = set()
for name, n in [('prime', 16), ('square', 18)]:
    times = {}
    reference = rows[name, 0, 'disabled'][1:]
    for arm in ('disabled', 'integrated'):
        for block in range(n+1):
            key = (name, block, arm)
            wanted.add(key)
            assert rows[key][1:] == reference, key
        times[arm] = [rows[name, i, arm][0]/1e6 for i in range(1,n+1)]
    a,b = times.values()
    gain = [x-y for x,y in zip(a,b)]
    print(f'{name}: disabled {median(a):.3f} ms, enabled {median(b):.3f} ms, speedup {median(a)/median(b):.3f}x')
    print(f'paired saving {median(gain):.3f} ms; wins {sum(x>0 for x in gain)}/{n}')
    print(f'enabled range {min(b):.3f} to {max(b):.3f} ms; disabled range {min(a):.3f} to {max(a):.3f} ms')
    print(f'dispatches/reductions/collections {reference}')
assert rows.keys() == wanted
