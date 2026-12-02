from prepare import src, prime, replace, count
from pathlib import Path
# Keep count's r1..r6 intact during the inner loop. Prime's candidate and
# constant one already live in r1 and r4. Relocate the divisor and scratch.
reg={1:1,2:5,3:4,**{i:i+4 for i in range(4,12)}}
code=count[:9]+['loadk 5 5']  # first divisor, 2
def addr(pc): return len(count[:9])+1+pc-4
for pc in range(4,21):
    op,*args=prime[pc].split()
    v=list(map(int,args))
    if op=='recur': line=f'recur {addr(4)} 6'
    elif op=='jump': line=f'jump {addr(v[0])}'
    else:
        # operand kinds follow the applicable opcode, including branch targets
        kinds={'mul':'rrr','testgt':'rrp','move':'rr','rem':'rrr','loadk':'rk',
               'testeq':'rrp','testatom':'rkp','add':'rrr'}[op]
        vals=[reg[x] if k=='r' else addr(x) if k=='p' else x for k,x in zip(kinds,v)]
        line=' '.join(map(str,[op,*vals]))
    assert len(code)==addr(pc)
    code.append(line)
# The two returns from prime converge here, at old PC 21.
code+=['add 3 3 9','move 1 6','recur 5 4',*count[17:]]
# Reuse count's original exit and arity failure paths.
code[0]=f'testarity 0 3 {len(code)-1}'
code[7]=f'jump {len(code)-3}'
out=replace(src,'count',code).replace('func count 13\n','func count 16\n')
Path('inline.nvb').write_text(out)
