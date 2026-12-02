from pathlib import Path
from statistics import median

def summarize(path):
    data = {}
    for row in Path(path).read_text().splitlines():
        name, block, arm, ns, dispatches, reductions, collections = row.split()
        block = int(block)
        sample = (int(ns) / 1e6, int(dispatches), int(reductions), int(collections))
        assert sample[0] > 0
        group = data.setdefault((name, arm), {})
        assert block not in group
        group[block] = sample
    for name, n, arms in [('prime', 16, ['old', 'disabled', 'integrated', 'probe']),
                          ('square', 18, ['old', 'disabled', 'integrated']),
                          ('accumulate', 12, ['old', 'integrated'])]:
        baseline = data[name, 'old']
        for arm in arms:
            sample = data[name, arm]
            assert set(sample) == set(range(n + 1))
            assert all(sample[i][1:] == baseline[i][1:] == baseline[0][1:] for i in sample)
            print(f'{name} {arm}: {median(sample[i][0] for i in range(1,n+1)):.3f} ms')
        print(f'{name} dispatches / reductions / GC: {baseline[0][1:]}')
        fast = data[name, 'integrated']
        for arm in arms:
            if arm == 'integrated':
                continue
            delta = [data[name,arm][i][0] - fast[i][0] for i in range(1,n+1)]
            print(f'{arm} minus integrated: {median(delta):.3f} ms paired, '
                  f'{sum(d > 0 for d in delta)}/{n} positive')

if __name__ == '__main__':
    summarize('trials')
