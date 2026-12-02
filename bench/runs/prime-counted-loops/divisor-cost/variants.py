from prepare import prime, edit, replace, src
from pathlib import Path
import re
assert prime[8:15]==['rem 6 1 2','loadk 7 1','testeq 6 7 13','loadk 8 2','jump 14','loadk 8 3','testatom 8 2 18']
for arm,op in [('direct','testeq'),('order','testle')]:
    body=edit(prime,range(11,15),{10:'testeq 6 7 18'})
    body[10]=body[10].replace('testeq',op)
    Path(arm+'.nvb').write_text(replace(src,'prime',body))
s=Path('remainder.nvb').read_text()
pat=r'(^func probeprime .*?^9: )rem 7 1 2$'
s,n=re.subn(pat,r'\g<1>sub 7 2 3',s,flags=re.M|re.S)
assert n==1
Path('difference.nvb').write_text(s)
