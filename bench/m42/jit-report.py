"""Check two matched Mac runs and report median task times in milliseconds."""
import csv
import sys
from pathlib import Path
from statistics import median

folder = Path(sys.argv[1])
cases = ('arith7', 'arith70', 'prime250', 'prime1m', 'one', 'two', 'ring', 'rings')
engines = ('darwin', 'off', 'jit', 'otp')
rows = {}
for seed, file in enumerate(('mac.tsv', 'repeat.tsv')):
    with (folder / file).open() as f:
        for r in csv.DictReader(f, delimiter='\t'):
            key = seed, r['case'], r['engine'], int(r['block']), int(r['trial'])
            if key in rows or int(r['ns']) <= 0:
                sys.exit(f'bad timing or duplicate trial {key}')
            rows[key] = r
if len(rows) != len(cases)*len(engines)*2*4*5:
    sys.exit('unexpected row count')

print('case        stock      off      jit      OTP  JIT first  OTP first  stock/jit  OTP/jit  wins')
for case in cases:
    answers = set()
    counts = set()
    warm, first = {}, {}
    blocks = {}
    for engine in engines:
        cold, hot = [], []
        for seed in range(2):
            for b in range(4):
                batch = []
                for i in range(5):
                    r = rows[seed, case, engine, b, i]
                    answers.add(r['answer'])
                    if engine != 'otp':
                        counts.add((int(r['reductions']), int(r['sent'])))
                    (batch if i else cold).append(int(r['ns']) / 1e6)
                blocks[engine, seed, b] = median(batch)
                hot.extend(batch)
        warm[engine], first[engine] = median(hot), median(cold)
    if len(answers) != 1 or len(counts) != 1:
        sys.exit(f'{case} answer or accounting mismatch')
    wins = sum(blocks['jit', s, b] < blocks['otp', s, b] for s in range(2) for b in range(4))
    print(f'{case:8}', *(f'{warm[e]:8.3f}' for e in engines),
          f"{first['jit']:10.3f} {first['otp']:10.3f}",
          f"{warm['darwin']/warm['jit']:10.2f} {warm['otp']/warm['jit']:8.2f} {wins:4}/8")
