from pathlib import Path
from random import Random
import subprocess, sys
here=Path(__file__).resolve().parent
bridge, guest=sys.argv[1:]
runs={'limb':[bridge,'-t','15','cd '+guest+'/cpu && ./cpu'], 'mac':[str(here/'mac')]}
order=[('limb','mac'),('mac','limb')]*12
Random(716).shuffle(order)
for b, arms in enumerate([('mac','limb'),*order]):
    for arm in arms:
        rows=subprocess.check_output(runs[arm],text=True).splitlines()
        assert len(rows)==1
        ns,answer=map(int,rows[0].split())
        assert ns>0 and answer==28000000
        print(b,arm,ns,answer,flush=True)
