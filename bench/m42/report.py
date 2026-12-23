"""Check cross-platform results and compare warm medians from a run directory."""
import csv
import sys
from pathlib import Path
from statistics import median

def load(name):
    with (Path(sys.argv[1])/name).open() as f:
        return list(csv.DictReader(f,delimiter='\t'))

guest, mac = load('limb.tsv'), load('mac.tsv')
print('case         limb ms    mac ms    OTP ms    mac/OTP   limb/mac')
for name in ('arith7','arith70','prime250','prime1m','one','two','ring','rings'):
    g = [x for x in guest if x['case']==name]
    n = [x for x in mac if x['case']==name and x['engine']=='darwin']
    e = [x for x in mac if x['case']==name and x['engine']=='otp']
    if {int(x['trial']) for x in g} != set(range(9)) or len(g)!=9:
        sys.exit('incomplete limb run '+name)
    for rows in n,e:
        if len(rows)!=20 or len({(x['block'],x['trial']) for x in rows})!=20:
            sys.exit('incomplete Mac run '+name)
    if len({x['answer'] for x in g+n+e})!=1:
        sys.exit('answer mismatch '+name)
    if len({(x['reductions'],x['sent']) for x in g+n})!=1:
        sys.exit('accounting mismatch '+name)
    limb = median(float(x['seconds'])*1000 for x in g if int(x['trial']))
    darwin,otp = [median(int(x['ns'])/1e6 for x in r if int(x['trial'])) for r in (n,e)]
    print(f'{name:10} {limb:9.1f} {darwin:9.3f} {otp:9.3f} {darwin/otp:9.2f} {limb/darwin:9.2f}')
