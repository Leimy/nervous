"""Reuse the M39 reference, scheduler, GC and timing checks on the M40 runs."""
import gzip
from pathlib import Path
from runpy import run_path
import sys

if not __debug__:
    sys.exit("Run with assertions enabled")
folder = Path(sys.argv[1] if len(sys.argv) > 1 else 'saved')
previous = Path(__file__).resolve().parent.parent/'m39-integrated'/'report.py'
checks = (folder/'checks').read_text()
assert 'limb arm64' in checks and checks.count('ok - paired calls') == 2
refs = run_path(str(previous))['report'](folder, rounds=16)
assert set(refs) == {'panel_short', 'panel_long', 'small', 'combined', 'echo_only',
                     'peer_panel_short', 'peer_panel_long'}
warm = []
with gzip.open(folder/'runs.gz', 'rt') as rows:
    for row in rows:
        op, *args = row.split()
        if op == 'run':
            job, number, child, version = args
            times = []
        elif op == 't':
            times.append(int(args[2])*1e6/int(args[1]))
        elif op == 'ans' and (job, child, version) == ('panel_short', '0', 'current'):
            warm.append(sum(times[-4:])/4)
print('Default short launches below 100 us', sum(x < 100 for x in warm), 'of', len(warm))
print('Sorted warm us', ' '.join('%.2f' % t for t in sorted(warm)))
print('Same M40 executable, grouping disabled/enabled')
assert run_path(str(previous))['report'](folder, 'control.gz', rounds=16) == {
    'panel_short': refs['panel_short']}
assert sum('consumer stops' in line and 'moving GCs' in line for line in checks.splitlines()) == 2
activity = (folder/'activity').read_text().splitlines()
for i, line in enumerate(activity):
    if line.startswith('small '):
        assert line.split()[-1] == refs['panel_short'][0]
        assert int(activity[i+1].split()[3]) > 0
assert run_path(str(previous))['report'](folder, 'fallback.gz', rounds=16) == {
    key: refs[key] for key in ('panel_long', 'echo_only')}
