from pathlib import Path
from statistics import mean, median
from collections import defaultdict

def read(name):
    blocks = defaultdict(dict)
    dispatch, gc = set(), set()
    for line in Path(name + '.trials').read_text().splitlines():
        marker, block, arm, elapsed, *counters = line.split()
        assert marker == 'trial' and arm not in blocks[int(block)]
        blocks[int(block)][arm] = int(elapsed) / 1e6
        if counters:
            dispatch.add(int(counters[0]))
            gc.add(int(counters[1]))
    rows = list(blocks.values())
    assert rows and all(row.keys() == rows[0].keys() for row in rows)
    print(name, len(rows), 'blocks; dispatches', sorted(dispatch), 'collections', sorted(gc))
    for arm in rows[0]:
        print(f'  {arm:9s} {median(r[arm] for r in rows):8.2f} ms')
    return rows

def effect(rows, label, before, after):
    base = [mean(r[a] for a in before.split()) for r in rows]
    test = [mean(r[a] for a in after.split()) for r in rows]
    diff = [t-b for b,t in zip(base,test)]
    pct = [(t/b-1)*100 for b,t in zip(base,test)]
    print(f'  {label:34s} {median(diff):+7.2f} ms {median(pct):+6.2f}%  faster {sum(d<0 for d in diff)}/{len(rows)}')

if __name__ == '__main__':
    screen = read('screen')
    for v in ('stock','tail','outline'):
        effect(screen, 'oldexec to '+v,'oldexec',v)
    x = read('crossed')
    for pos in ('end','start32','start96','inner'):
        effect(x, pos+' register rename',pos+'0',pos+'1')
        if pos != 'end':
            effect(x, 'end to '+pos,'end0 end1',pos+'0 '+pos+'1')
    effect(x, 'register rename across placements','end0 start320 start960 inner0','end1 start321 start961 inner1')
    r = read('recovery')
    for a,b in [('oldexec','stock'),('oldexec','old-res'),('stock','new-res'),('old-res','new-res'),('stock','frame'),('oldexec','frame')]:
        effect(r,a+' to '+b,a,b)
    if Path('aligned.trials').exists():
        x = read('aligned')
        for a,b in [('old0','new0'),('old0','new4'),('old96','new96'),('old96','new100'),('new0','new4'),('new96','new100'),('old0','old96'),('new4','new100')]:
            effect(x,a+' to '+b,a,b)
    if Path('packed.trials').exists():
        effect(read('packed'),'stock to frame','stock','frame')
