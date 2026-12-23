"""Run warm saved bytecode and native OTP sequentially. Emit every trial."""
import argparse
import os
import random
import re
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

p = argparse.ArgumentParser()
p.add_argument('runner', type=Path)
p.add_argument('cases', type=Path)
p.add_argument('grid', type=Path)
p.add_argument('--jit', type=Path, help='also run this executable with JIT disabled and enabled')
p.add_argument('--seed', type=int, default=42, help='shuffle workloads within each block')
args = p.parse_args()

# name, image, entry, integer arguments, expected answer for the original grid
cases = [
    ('arith7', 'arithmetic', 'main', [1, 7000000], 14000000),
    ('arith70', 'arithmetic', 'main', [1, 70000000], 140000000),
    ('prime250', 'prime', 'count', [2, 250000, 0], 22044),
    ('prime1m', 'prime', 'count', [2, 1000000, 0], 78498),
    ('one', 'forest', 'main', [], 327),
    ('two', 'forest', 'part2', [], 1242),
    ('ring', 'ring', 'main', [10, 40000], 400000),
    ('rings', 'rings', 'run', [], 400000),
]
def command(cmd, **kw):
    return subprocess.run(cmd, check=True, capture_output=True, text=True, timeout=90, **kw)

def nervous(case, engine, block):
    name, image, entry, nums, _ = case
    binary = args.runner if engine == 'darwin' else args.jit
    enabled = str(int(engine == 'jit'))
    env = dict(os.environ, nervous_loopjit=enabled, nervous_avljit=enabled,
               nervous_direct='1', nervous_nested='1', nervous_pairs='1', nervous_child='0')
    cmd = [binary.resolve(), '-p', '1', '-n', '5', '-s']
    if image == 'forest':
        cmd.append('-I')
    cmd.extend(['-X', args.cases / (image+'.nvb'), entry, *map(str, nums)])
    with args.grid.open('rb') as grid:
        r = command(cmd, stdin=grid, env=env)
    answers = list(map(int, r.stdout.splitlines()))
    if len(answers) != 5:
        raise ValueError(r.stdout)
    if engine != 'darwin':
        loops = re.findall(r'^stats: loop JIT (\d+) sites, (\d+) batches, (\d+) reductions$', r.stderr, re.M)
        avl = re.findall(r'^stats: AVL JIT (\d+) sites, (\d+) descents$', r.stderr, re.M)
        if len(loops) != 1 or len(avl) != 1:
            raise ValueError(r.stderr)
        counts = tuple(map(int, loops[0] + avl[0]))
        if (engine == 'off' and any(counts)) or (
                engine == 'jit' and image == 'forest' and not all(counts[:3])):
            raise ValueError((case, engine, counts))
        activity[name, block, engine] = counts
    for line in r.stderr.splitlines():
        if engine != 'darwin' and line.startswith('stats: '):
            continue
        m = re.fullmatch(r'trial (\d+) ns (\d+) reductions (\d+) dispatches (\d+) sent (\d+) gc (\d+)', line)
        if not m:
            raise ValueError(line)
        i, ns, red, disp, sent, gc = map(int, m.groups())
        yield i, answers[i], ns, red, disp, sent, gc

def erlang(case, tmp):
    name, image, _, nums, _ = case
    atom = name if image == 'forest' else image
    arg = 'hd(init:get_plain_arguments())' if image == 'forest' else str(max(nums, default=0))
    expr = f'darwin_ref:run({atom},{arg},5),halt().'
    r = command(['erl', '+S', '1:1', '-pa', tmp, '-noshell', '-eval', expr, '-extra', args.grid.resolve()])
    for line in r.stdout.splitlines():
        i, answer, ns = map(int, line.split())
        yield i, answer, ns, '-', '-', '-', '-'

# Balance position and immediate predecessor across four blocks.
engines = ['darwin', 'off', 'jit', 'otp'] if args.jit else ['darwin', 'otp']
def order_for(index):
    if args.jit:
        return [engines[(index+k)%4] for k in (0, 1, 3, 2)]
    return engines[::(-1 if index%2 else 1)]

activity = {}
samples = {}
counts = {}
rng = random.Random(args.seed)
with tempfile.TemporaryDirectory() as tmp:
    subprocess.run(['erlc', '-o', tmp, args.cases/'manyrings.erl',
                    Path(__file__).with_name('darwin_ref.erl')], check=True)
    print('case block engine trial answer ns reductions dispatches sent collections'.replace(' ', '\t'))
    for b in range(4):
        order = cases.copy()
        rng.shuffle(order)
        for case in order:
            name = case[0]
            for e in order_for(b+cases.index(case)):
                rows = list(nervous(case, e, b) if e != 'otp' else erlang(case, tmp))
                if [r[0] for r in rows] != list(range(5)):
                    raise ValueError(rows)
                for row in rows:
                    i, answer, ns, *rest = row
                    if answer != case[4] or ns <= 0:
                        raise ValueError((case, row))
                    # Native code can yield early and allocate different temporaries.
                    if e in ('darwin', 'off') and counts.setdefault((name, 'stock'), rest) != rest:
                        raise ValueError((name, 'interpreter mismatch', rows))
                    accounting = (rest[0], rest[2])  # reductions and sends
                    if e != 'otp' and counts.setdefault(name, accounting) != accounting:
                        raise ValueError((name, 'inconsistent accounting', rows))
                    print(name, b, e, *row, sep='\t', flush=True)
                    if i:
                        samples.setdefault((name,e), []).append(ns)
if activity:
    print('case block engine sites batches native_reductions avl_sites descents', file=sys.stderr)
    for key, counters in sorted(activity.items()):
        print(*key, *counters, file=sys.stderr)
print('case', *engines, 'last_nervous/otp', file=sys.stderr)
for name, *_ in cases:
    ms = [statistics.median(samples[name,k])/1e6 for k in engines]
    print(f'{name:10}', *(f'{x:8.3f}' for x in ms), f'{ms[-2]/ms[-1]:5.2f}x', file=sys.stderr)
