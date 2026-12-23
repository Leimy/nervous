"""Check each 9front timing series and compare four-trial warm medians."""
import csv
from pathlib import Path
from statistics import median
import sys

builds = ['stock', 'old-off', 'old-on', 'new-off', 'new-on']
# Answer, reductions, plain and JIT collections, warm dispatches and native work (five runs).
cases = {
    'prime250': (22044, 73238495, 0, 0, 73238, 73238, 0),
    'prime1m': (78498, 496964366, 0, 0, 496956, 496956, 0),
    'one': (327, 1748415, 50, 10, 1779, 1811, 8595782),
    'two': (1242, 33927482, 142, 9, 34001, 34937, 169422765),
}


def read(path):
    rows = {}
    with path.open() as f:
        for row in csv.DictReader(f, delimiter='\t'):
            case, build = row.pop('case'), row.pop('build')
            r = {k: int(v) for k, v in row.items()}
            key = (case, r['block'], build, r['trial'])
            answer, reds, plain_gc, jit_gc, plain_d, jit_d, native = cases[case]
            emits = case in ('one', 'two') and build.endswith('-on')
            if (key in rows or r['ns'] <= 0 or r['dispatches'] <= 0 or
                    r['sent'] or r['answer'] != answer or r['reductions'] != reds or
                    r['gc'] != (jit_gc if emits else plain_gc) or
                    r['sites'] != (5 if emits else 0) or
                    r['native'] != (native if emits else 0) or
                    (r['batches'] > 0) != emits or
                    (r['trial'] and r['dispatches'] != (jit_d if emits else plain_d))):
                raise ValueError((path, key, r))
            rows[key] = r
    expected = {(c, i, b, t) for c in cases for i in range(10)
                for b in builds for t in range(5)}
    if rows.keys() != expected:
        raise ValueError((path, 'missing or extra rows', rows.keys() ^ expected))
    for c, i, b, t in rows:
        if rows[c, i, b, t]['batches'] != rows[c, i, b, 0]['batches']:
            raise ValueError((path, 'inconsistent block totals', c, i, b, t))
    return rows


def report(series):
    print('warm ms', *builds, 'old/new new/stock stock/new saved-ms wins')
    for case in cases:
        blocks = [{b: [rows[case, i, b, t] for t in range(5)] for b in builds}
                  for rows in series for i in range(10)]
        warm = [[median(r['ns'] for r in block[b][1:]) / 1e6 for b in builds]
                for block in blocks]
        pooled = [median(r['ns'] for block in blocks for r in block[b][1:]) / 1e6
                  for b in builds]
        cold = [median(block[b][0]['ns'] for block in blocks) / 1e6 for b in builds]
        changes = [median(w[i] / w[j] for w in warm) for i, j in [(2, 4), (4, 0), (0, 4)]]
        saved = median(w[2] - w[4] for w in warm)
        print(case, *(f'{n:.3f}' for n in pooled + changes + [saved]),
              sum(w[2] > w[4] for w in warm), '/', len(warm))
        print('  cold ms', *(f'{n:.3f}' for n in cold))
        for b in ['stock', 'old-on', 'new-on']:
            stats = [block[b] for block in blocks]
            print(' ', b, 'dispatches', sorted({r['dispatches'] for runs in stats for r in runs}),
                  'batches', sorted({runs[0]['batches'] for runs in stats}),
                  'native', sorted({runs[0]['native'] for runs in stats}))


def cli(path):
    samples = {}
    with path.open() as f:
        for r in csv.DictReader(f, delimiter='\t'):
            case = r['case']
            key = case, int(r['pair']), r['build']
            if (key in samples or (int(r['answer']), int(r['reductions'])) != cases[case][:2]
                    or int(r['sites']) != (0 if case == 'prime1m' else 5)
                    or int(r['attempts']) <= 0 or float(r['seconds']) <= 0):
                raise ValueError((path, r))
            samples[key] = float(r['seconds']) * 1000
    if len(samples) != 60:
        raise ValueError((path, len(samples)))
    for case in ('prime1m', 'one', 'two'):
        ms = [median(samples[case, i, build] for i in range(1, 11)) for build in ('old', 'new')]
        print('CLI ms', case, *ms)


if __name__ == '__main__':
    paths = list(map(Path, sys.argv[1:])) or [
        Path(__file__).parent / 'saved' / name for name in ('first.tsv', 'repeat.tsv')]
    report([read(path) for path in paths])
    if not sys.argv[1:]:
        cli(paths[0].with_name('cli.tsv'))
