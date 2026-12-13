"""Check the four matched builds and summarize whole-program medians."""
from collections import Counter
from pathlib import Path
from statistics import median, quantiles

root = Path(__file__).parent
limb = [line.split() for line in (root/'limb.tsv').read_text().splitlines()]
mac = [line.split() for line in (root/'mac.tsv').read_text().splitlines()]
modes = ['before', 'resume', 'choose', 'both']
assert len(limb) == 25 * len(modes) * 3
for job, answer in [('main', '327'), ('part2', '1242'), ('sonar', '262144,264192')]:
    orders, samples = [], []
    for i in range(25):
        runs = [r for r in limb if r[:2] == [str(i), job]]
        modeset = {r[2]: r for r in runs}
        assert sorted(modeset) == sorted(modes)
        assert len({r[5] for r in runs}) == 1
        for mode, row in modeset.items():
            native, paused, resumed = map(int, row[-3:])
            compiled = job != 'sonar' or mode in ('choose', 'both')
            assert (native > 0) == compiled
            assert (paused > 0) == (compiled and mode in ('resume', 'both'))
            assert resumed == paused
        [ref] = [r for r in mac if r[:2] == [str(i), job]]
        assert ref[2] == answer
        if i:
            orders.append(tuple(r[2] for r in runs))
            samples.append([int(modeset[m][3])/1e6 for m in modes] + [int(ref[3])/1e6])
    for col in zip(*orders):
        assert Counter(col) == Counter({m: 6 for m in modes})
    before, resume, choose, both, erl = map(median, zip(*samples))
    print(job, 'before, resume, choose, both, Mac (ms)', before, resume, choose, both, erl)
    print('speedup', before/both, 'ratio to Erlang', both/erl)
    for j in range(3):
        saved = [r[j]-r[3] for r in samples]
        print('vs', modes[j], 'paired ms saved', median(saved),
              'quartiles', quantiles(saved), 'wins', sum(s>0 for s in saved))
    print('final counters', modeset['both'][4:])
