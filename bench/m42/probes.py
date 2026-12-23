"""Time identical saved images in stock and two opt-in JIT builds."""
import argparse
import os
import random
import re
import statistics
import subprocess
import sys
from pathlib import Path

p = argparse.ArgumentParser()
for arg in ('stock', 'before', 'after', 'cases', 'grid'):
    p.add_argument(arg, type=Path)
p.add_argument('--seed', type=int, default=42)
args = p.parse_args()
cases = [
    ('prime250', 'prime', 'count', [2, 250000, 0], 22044),
    ('prime1m', 'prime', 'count', [2, 1000000, 0], 78498),
    ('one', 'forest', 'main', [], 327),
    ('two', 'forest', 'part2', [], 1242),
    ('arith7', 'arithmetic', 'main', [1, 7000000], 14000000),
    ('rings', 'rings', 'run', [], 400000),
]
engines = [('stock', args.stock, False), ('old-off', args.before, False),
           ('old-on', args.before, True), ('new-off', args.after, False),
           ('new-on', args.after, True)]
counts, samples = {}, {}

def measure(case, engine, block):
    name, image, entry, nums, expected = case
    mode, path, enable = engine
    flag = str(int(enable))
    env = dict(os.environ, nervous_loopjit=flag, nervous_avljit=flag,
               nervous_direct='1', nervous_nested='1', nervous_pairs='1', nervous_child='0')
    cmd = [path.resolve(), '-s', '-p', '1', '-n', '5']
    if image == 'forest':
        cmd.append('-I')
    cmd.extend(['-X', args.cases / (image+'.nvb'), entry, *map(str, nums)])
    with args.grid.open('rb') as grid:
        result = subprocess.run(cmd, stdin=grid, env=env, capture_output=True,
                                text=True, check=True, timeout=90)
    if result.stdout.splitlines() != [str(expected)]*5:
        raise ValueError((case, mode, result.stdout))
    stats = result.stderr
    sites = batches = native = 0
    if mode != 'stock':
        loop = re.findall(r'^stats: loop JIT (\d+) sites, (\d+) batches, (\d+) reductions$', stats, re.M)
        if len(loop)!=1 or 'stats: AVL JIT 0 sites, 0 descents' not in stats:
            raise ValueError(stats)
        sites, batches, native = map(int, loop[0])
        if enable and image == 'forest':
            if not (sites and batches and native):
                raise ValueError(stats)
        elif sites or batches or native:
            raise ValueError(stats)
    rows = re.findall(r'^trial (\d+) ns (\d+) reductions (\d+) dispatches (\d+) sent (\d+) gc (\d+)$', stats, re.M)
    if len(rows) != 5:
        raise ValueError(stats)
    for i, row in enumerate(rows):
        trial, ns, red, disp, sent, gc = map(int, row)
        if i != trial or ns <= 0 or counts.setdefault(name,(red,sent)) != (red,sent):
            raise ValueError((case, mode, row))
        # Compare corresponding cold and warm scheduler/GC outcomes as well.
        key = name, enable and image=='forest', trial
        work = disp, gc, sites, batches, native
        if counts.setdefault(key, work) != work:
            raise ValueError((key, counts[key], work))
        print(name,block,mode,trial,expected,ns,red,disp,sent,gc,sites,batches,native,sep='\t')
        if i:
            samples.setdefault((name,mode), []).append(ns/1e6)

rng = random.Random(args.seed)
print('case block build trial answer ns reductions dispatches sent gc sites block_batches block_native'.replace(' ', '\t'))
for block in range(10):
    order = cases.copy()
    rng.shuffle(order)
    for case in order:
        # Five rotations and their reversals balance order and predecessor.
        offsets = [0, 1, -1, 2, -2]
        if block >= 5:
            offsets.reverse()
        for offset in offsets:
            measure(case, engines[(block+offset)%5], block)
        sys.stdout.flush()

print('case', *(k for k,_,_ in engines), 'matched old/new new/stock', file=sys.stderr)
for name, *_ in cases:
    ms = [statistics.median(samples[name,k]) for k,_,_ in engines]
    byblock = [[statistics.median(samples[name,k][i:i+4]) for k,_,_ in engines]
               for i in range(0, 40, 4)]
    speed = statistics.median(b[2]/b[4] for b in byblock)
    overhead = statistics.median(b[4]/b[0] for b in byblock)
    print(f'{name:9}', *(f'{x:8.3f}' for x in ms), f'{speed:.3f} {overhead:.3f}', file=sys.stderr)
