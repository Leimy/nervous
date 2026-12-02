from prepare import edit,replace
import re
from pathlib import Path
s=Path('remainder.nvb').read_text()
p=re.search(r'^func probeprime \d+\n(.*?)^end$',s,re.M|re.S)[1]
ops=[l.split(': ')[1] for l in p.splitlines()]
assert ops[9:12]==['rem 7 1 2','loadk 8 0','testeq 7 8 14']
ops=edit(ops,{9},{6:'testgt 5 1 10',11:'testeq 2 3 14'})
Path('skip.nvb').write_text(replace(s,'probeprime',ops))
