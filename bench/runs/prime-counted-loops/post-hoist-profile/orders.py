from pathlib import Path

lines = []
for names in ['stock padded keep jump layout stub tuple outer block', 'replay sub skip c-real c-oracle']:
    arms = names.split()
    lines.append('trial 0 ' + names + ' || exit warmup')
    for i in range(2*len(arms)):
        offset = i % len(arms)
        row = arms[offset:] + arms[:offset]
        if i >= len(arms):
            row.reverse()
        lines.append(f'trial {i+1} ' + ' '.join(row) + ' || exit block')
Path('orders.rc').write_text('\n'.join(lines)+'\n')
