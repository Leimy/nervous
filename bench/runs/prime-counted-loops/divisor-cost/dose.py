from prepare import prime,replace,src
from pathlib import Path
# Eight discarded operations on the actual n,d inputs; the real remainder
# still supplies the branch outcome. All incoming edges to PC 8 execute them.
for arm,op in [('extra_rem','rem'),('extra_sub','sub')]:
    body=[]
    for i,line in enumerate(prime):
        if i==8:
            body += [f'{op} 6 1 2']*8
        x,*args=line.split()
        if x in ('jump','recur','testarity','testgt','testeq','testatom'):
            j=0 if x in ('jump','recur') else -1
            pc=int(args[j])
            if pc>8:
                args[j]=str(pc+8)
        body.append(' '.join([x,*args]))
    Path(arm+'.nvb').write_text(replace(src,'prime',body))
# Keep the zero load and all labels fixed. testint takes the zero constant index.
direct=Path('direct.nvb').read_text()
needle='10: testeq 6 7 14\n'
assert direct.count(needle)==1
Path('immediate.nvb').write_text(direct.replace(needle,'10: testint 6 1 14\n'))
