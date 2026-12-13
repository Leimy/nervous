"""Check the Forest profile samples and print medians and paired differences."""
from collections import Counter, defaultdict
from pathlib import Path
from statistics import median, quantiles

root = Path(__file__).parent


def load(name, modes, rounds):
    groups = defaultdict(list)
    orders = defaultdict(list)
    for line in (root / (name + '.tsv')).read_text().splitlines():
        i, mode, offset, answer, *counters = line.split()
        i = int(i)
        row = list(map(int, counters))
        assert answer == '1242' and row[2] == 34194560 and row[5] > 0
        assert len(row) == (6 if mode == 'base' else 28 if name == 'resume' else 24)
        if not i:
            continue
        assert int(offset) == i % 8 and i == len(groups[mode]) + 1
        groups[mode].append(row)
        orders[i].append(mode)
    assert len(orders) == rounds and set(groups) == set(modes)
    assert all(sorted(order) == sorted(modes) for order in orders.values())
    expected = Counter({m: rounds // 8 for m in modes})
    assert all(Counter(column) == expected for column in zip(*orders.values()))
    for rows in groups.values():
        assert len({tuple(row[1:6]) for row in rows}) == 1
    return groups


def compare(groups, control):
    print('mode   total ms   paired saving ms [middle half]   wins')
    for mode, rows in groups.items():
        deltas = [(a[0]-b[0])/1e6 for a, b in zip(groups[control], rows)]
        lo, _, hi = quantiles(deltas)
        ms = median(r[0] for r in rows) / 1e6
        print(f'{mode:5} {ms:9.4f}   {median(deltas):8.4f} [{lo:8.4f}, {hi:8.4f}]'
              f'  {sum(x > 0 for x in deltas)}/{len(rows)}')


phase = load('phase', ['base', *map(str, range(7))], 24)
moves = load('move', list(map(str, range(10, 18))), 32)
resume = load('resume', 'base 0 1 2 20 21 22 23'.split(), 32)
for rows in moves.values():
    assert rows[0][1:6] == moves['10'][0][1:6]
for row in resume['21']:
    assert row[24] == row[25] == row[26] == 34412
compare(phase, '0')
hz = median(r[6]*1e9/r[0] for r in phase['0'])
assert abs(hz/24e6 - 1) < 0.01
print('counter Hz', round(hz))
for label, index in [('read', 8), ('search', 10), ('compile', 11)]:
    print(label, median(r[index] for r in phase['0'])/24000)
# Each eight-round block covers every sampling offset once.
for mode, index in [('4', 20), ('5', 22), ('6', 23)]:
    rows = phase[mode]
    ms = [sum(r[index] for r in rows[j:j+8])/24000 for j in range(0, 24, 8)]
    print('sampled mode', mode, 'median ms', median(ms), 'blocks', ms)
compare(moves, '10')
compare(resume, '20')
mac = [r.split() for r in (root/'mac.tsv').read_text().splitlines()]
forest = [int(ns)/1e6 for i, entry, ans, ns in mac
          if entry == 'part2' and i != '0' and ans == '1242']
assert len(forest) == 24
print('Mac Erlang part2 ms', median(forest))
