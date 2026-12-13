from pathlib import Path
from statistics import median
from itertools import permutations

root = Path(__file__).parent
rows = [line.split() for line in (root/'limb.tsv').read_text().splitlines()]
mac = [line.split() for line in (root/'mac.tsv').read_text().splitlines()]
assert len(rows) == 150 and len(mac) == 75
modes = ('off', 'before', 'on')
for job, answer in [('main', '327'), ('part2', '1242')]:
    samples, orders = [], []
    for i in range(25):
        run = [r for r in rows if r[:2] == [str(i), job]]
        [ref] = [r for r in mac if r[:2] == [str(i), job]]
        by_mode = {r[2]: r for r in run}
        assert all(r[3] == ref[2] == answer for r in run)
        assert len({r[6] for r in run}) == 1
        assert int(by_mode['off'][10]) == 0 and int(by_mode['on'][10]) > 0
        if i:
            samples.append([int(by_mode[m][4])/1e6 for m in modes] + [int(ref[3])/1e6])
            orders.append(tuple(r[2] for r in run))
    assert all(orders.count(p) == 4 for p in permutations(modes))
    off, before, on, erl = map(median, zip(*samples))
    print(job, 'off, previous, on, Erlang (ms)', off, before, on, erl)
    for j, baseline in enumerate((off, before)):
        print(modes[j], 'speedup', baseline/on, 'gap closed %', 100*(baseline-on)/(baseline-erl),
              'paired savings %', median(100*(1-r[2]/r[j]) for r in samples),
              'wins', sum(r[2] < r[j] for r in samples))
    print('ratio to Erlang', on/erl, 'native %', 100*int(by_mode['on'][10])/int(by_mode['on'][6]))
