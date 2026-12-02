from pathlib import Path
import re
from statistics import median
rows={}
for l in Path('trials').read_text().splitlines():
    b,off,w=l.split()[:3]
    k=int(b),int(off),w
    assert k not in rows
    rows[k]=round(float(re.search(r'wall ([\d.]+)s',l)[1])*1000)
    if w=='compute':
        assert 'dispatches 109734, reductions 103770854' in l and 'GC 11904 collections' in l
assert len(rows)==52
for w,file in [('compute','otp.log'),('pool','otp-pool.log')]:
    otp=[int(l.split()[1])/1000 for l in Path(file).read_text().splitlines() if re.match(r'^[1-9]',l)]
    assert len(otp)==12
    pairs=[(rows[b,1,w],rows[b,0,w]) for b in range(1,13)]
    a,c=map(median,zip(*pairs));ds=[y-x for x,y in pairs]
    print(w,'off/on/OTP (ms)',a,c,median(otp),'on/OTP',c/median(otp),'paired diff',median(ds),'wins',sum(x<0 for x in ds),'differences',ds)
