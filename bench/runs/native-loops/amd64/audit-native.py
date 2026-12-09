#!/usr/bin/env python3
"""Audit the timings and compare executors within the same round."""
import argparse
from pathlib import Path
from statistics import median

ARMS = ('stock', 'native')
JOBS = ('forest', 'sonar')
ANSWERS = {'forest': '1242', 'sonar': '${262144, 264192}'}
# The same canonical module, fixture, scheduler count and ordinary memory limits on limb.
# Each tuple is (reductions, collections, native batches, native iterations).
WORK = {
    ('forest', 'stock'):  (36_254_659, 2053, 0, 0),
    ('forest', 'native'): (36_254_659, 1893, 35_400, 831_892),
    ('sonar', 'stock'):   (21_460_514, 1233, 0, 0),
    ('sonar', 'native'):  (21_460_514, 59, 22_406, 500_079),
}


def schedule(series):
    for rnd in range(13):
        jobs = JOBS[::-1] if rnd in (3, 4, 7, 8, 11, 12) else JOBS
        arms = ARMS[::-1] if rnd and rnd % 2 == 0 else ARMS
        if series == 2:
            jobs, arms = jobs[::-1], arms[::-1]
        for job in jobs:
            for arm in arms:
                yield rnd, job, arm


def load(path, series):
    times = {}
    for number, line in enumerate(path.read_text().splitlines(), 1):
        try:
            s, rnd, job, arm, ms, dispatch, red, gc, batches, iters, answer = line.split(maxsplit=10)
            s, rnd, ms, dispatch, red, gc, batches, iters = map(int, (s, rnd, ms, dispatch, red, gc, batches, iters))
            if s != series or rnd not in range(13) or arm not in ARMS or job not in JOBS:
                raise ValueError('unexpected series, round, arm or job')
            if answer != ANSWERS[job] or ms <= 0 or dispatch <= 0:
                raise ValueError('incorrect answer, time or dispatch count')
            if (red, gc, batches, iters) != WORK[job,arm]:
                raise ValueError('work mismatch: expected %r, got %r' %
                                 (WORK[job,arm], (red, gc, batches, iters)))
            key = rnd, job, arm
            if key in times:
                raise ValueError('duplicate trial')
            times[key] = ms
        except ValueError as e:
            raise ValueError(f'{path}:{number}: {e}') from None
    if list(times) != list(schedule(series)):
        raise ValueError(f'{path}: incomplete or unbalanced schedule')
    return times


def report(label, times):
    """times contains the completed series, excluding round zero from displayed measurements."""
    print(label)
    for job in JOBS:
        pairs = [(series[rnd, job, 'stock'], series[rnd, job, 'native'])
                 for series in times for rnd in range(1, 13)]
        stock, native = zip(*pairs)
        speed = [a/b for a, b in pairs]
        # Values reported by the runtime are floor(elapsed ns/1e6).
        # Either ratio extreme is conservative for a positive true interval.
        lo = median(a/(b+1) for a,b in pairs)
        hi = median((a+1)/b for a,b in pairs)
        wins = sum(a>b for a, b in pairs)
        print(f'  {job}: stock {median(stock):g} ms ({min(stock)}..{max(stock)}), '
              f'native {median(native):g} ms ({min(native)}..{max(native)}), '
              f'median paired {median(speed):.3f}x '
              f'(timer truncation bounds {lo:.3f}..{hi:.3f}x), native wins {wins}/{len(pairs)}')
        for arm in ARMS:
            red, gc, batches, iters = WORK[job,arm]
            print(f'    {arm}: {red:,} reductions, {gc:,} GCs, {batches:,} native batches, {iters:,} native iterations')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('outdir', type=Path, help='directory with series1.trials and series2.trials')
    args = p.parse_args()
    series = [load(args.outdir/f'series{i}.trials', i) for i in (1,2)]
    print('One scheduler, one warmup per arm and workload per series; all work and answers matched.')
    for i, times in enumerate(series, 1):
        report('Series %d' % i, [times])
    report('Pooled', series)
    print('Each range in ms is the min/max of measured trials. Truncation bounds reflect only timer precision.')


if __name__ == '__main__':
    main()
