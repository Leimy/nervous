from pathlib import Path
from statistics import median
from random import Random

def load(path, groups):
    rows = {name: {} for names, _ in groups for name in names.split()}
    for line in Path(path).read_text().splitlines():
        block, name, ns, dispatch, reductions, gc = line.split()
        row = tuple(map(int, (ns, dispatch, reductions, gc)))
        assert int(block) not in rows[name] and row[0] > 0
        rows[name][int(block)] = row
    for names, n in groups:
        for name in names.split():
            assert set(rows[name]) == set(range(n + 1)), name
            del rows[name][0]
            assert len({r[1:] for r in rows[name].values()}) == 1
    return rows

main = load('trials', [('stock padded keep jump layout stub tuple outer block',18),
                       ('replay sub skip c-real c-oracle',10)])
call = load('call.trials', [('stock scalar block blockscalar',16)])
for rows, a, b in [(main,'stock','block'), (main,'padded','keep'),
                   (main,'stock','jump'), (main,'replay','sub'),
                   (call,'stock','block'), (call,'scalar','blockscalar')]:
    for i, r in rows[a].items():
        assert r[1:] == rows[b][i][1:], (a,b,i)
for rows in (main,call):
    for name, blocks in rows.items():
        div = 4 if name.startswith('c-') else 1
        t = median(r[0] for r in blocks.values())/1e6/div
        print(f'{name:12} {t:8.3f} ms   dispatches/reductions/GC {blocks[1][1:]}')

def difference(rows,a,b,div=1):
    changes = [(r[0]-rows[b][i][0])/1e6/div for i,r in rows[a].items()]
    rng = Random(714)
    bs = sorted(median(rng.choices(changes,k=len(changes))) for _ in range(10000))
    print(f'{a:10} minus {b:12} {median(changes):8.3f} ms  '
          f'[{bs[249]:.3f}, {bs[9749]:.3f}]  '
          f'{sum(v>0 for v in changes)}/{len(changes)} positive')
for a,b in [('stock','stub'),('stub','tuple'),('tuple','outer'),('stock','jump'),
            ('padded','keep'),('stock','layout'),('stock','block')]:
    difference(main,a,b)
for a,b in [('replay','sub'),('sub','skip'),('replay','skip'),('c-real','c-oracle')]:
    difference(main,a,b,4)
for a,b in [('stock','scalar'),('block','blockscalar'),('stock','blockscalar'),('stock','block')]:
    difference(call,a,b)
otp = [(int(i),int(us)) for line in Path('otp.log').read_text().splitlines()[1:] for i,us in [line.split()]]
assert [i for i,_ in otp]==list(range(13))
print('Mac Erlang median ms',median(us for i,us in otp if i)/1000)
