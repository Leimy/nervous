"""Run in a scratch directory containing the current modules and C sources."""
from pathlib import Path
from hashlib import sha1
import re

def read(name):
    return Path(name).read_text()

def write(name, text):
    Path(name).write_text(text)

def once(text, old, new):
    assert text.count(old) == 1, old
    return text.replace(old, new)

stock = read('stock.nvb')
assert sha1(stock.encode()).hexdigest() == 'dbaecc86f6247a832a5f43d7b47cc521806df45b'

def body(src, fn):
    return re.search(rf'^func {fn} \d+\n(.*?)^end$', src, re.M | re.S)[1]

def variant(name, fn, code, src=stock):
    numbered = ''.join(f'{i}: {op}\n' for i, op in enumerate(code.splitlines()))
    write(name+'.nvb', once(src, body(src, fn), numbered))

prime = body(stock, 'prime')
write('jump.nvb', once(stock, prime, once(prime, '14: recur 5 4', '14: jump 5')))
# recur requires all retained registers to be initialized. Give both arms
# the same three entry moves, then change only how many registers survive.
ops = [line.split(': ')[1] for line in prime.splitlines()]
def padded(keep):
    out = ops[:5] + ['move 6 4','move 8 4','move 9 4'] + ops[5:]
    for i,line in enumerate(out):
        op,*args = line.split()
        if op in ('testarity','testgt','testeq','jump','recur'):
            idx = 0 if op in ('jump','recur') else -1
            target = int(args[idx])
            args[idx] = str(target + 3 if target >= 5 else target)
        if op == 'recur':
            args[1] = str(keep)
        out[i] = ' '.join([op,*args])
    return '\n'.join(out)
variant('padded','prime',padded(4))
variant('keep','prime',padded(9))

# Direct exits and common square-bound path falls through. All jumps use
# the same checks and the same arithmetic as the compiler's output.
variant('layout', 'prime', '''testarity 0 2 13
getelem 1 0 0
getelem 2 0 1
loadk 3 0
loadk 4 1
mul 5 2 2
testle 5 1 12
rem 7 1 2
testeq 7 4 10
return 4
add 2 2 3
recur 5 4
return 3
fail 2''')

variant('stub', 'prime', '''testarity 0 2 6
getelem 1 0 0
getelem 2 0 1
loadk 3 0
loadk 4 1
return 3
fail 2''')
# Inline the same constant result while keeping the tuple and staging.
count = body(stock, 'count')
write('tuple.nvb', once(stock, count, once(count,'13: call 11 4 10','13: loadk 11 0')))
variant('outer', 'count', '''testarity 0 3 13
getelem 1 0 0
getelem 2 0 1
getelem 3 0 2
loadk 4 0
testgt 1 2 7
return 3
add 6 1 4
loadk 11 0
add 3 3 11
move 1 6
recur 5 4
fail 2
fail 2''')

replay = read('replay.nvb')
probe = body(replay, 'probeprime')
assert '10: rem 8 1 2\n11: testeq 8 5 14\n' in probe
write('sub.nvb', once(replay, probe, once(probe,'10: rem 8 1 2','10: sub 8 2 3')))
ops = [line.split(': ')[1] for line in probe.splitlines()]
# Move the comparison to the removed arithmetic site and relocate targets.
ops[11] = 'testeq 2 3 14'
out = []
for i, line in enumerate(ops):
    if i == 10:
        continue
    op,*args = line.split()
    if op in ('testarity','testgt','testeq','jump','recur'):
        idx = 0 if op in ('jump','recur') else -1
        target = int(args[idx])
        args[idx] = str(target - (target > 10))
    out.append(' '.join([op,*args]))
variant('skip', 'probeprime', '\n'.join(out), replay)

root = '/usr/dave/work/nervous'
main = read('main.c').replace('../../include/',root+'/include/')
call = '\tstate = nvmachinerun(sched, err, sizeof err);'
write('probe.c', once(main,call,'\tstart = nsec();\n'+call+'\n\tfprint(2,"elapsed %lld\\n", nsec()-start);'))
src = read('exec.c').replace('../include/',root+'/include/')
write('base-exec.c', src)
anchor = '\tfor(; used < budget; used++){\n\t\tswitch(in->op)'
# Scratch control exclusively for the stock module checked above. Operate
# only on complete continuing iterations. Exit, fault and partial iterations
# and all other functions keep using the ordinary interpreter.
block = '''	if(budget >= 8 && in == f->insn+5 && strcmp(f->name,"prime")==0 &&
	   f->nreg == 10 && (r[1]&NvTagmask)==NvTagint && (r[2]&NvTagmask)==NvTagint){
		vlong n, d, first;
		int visits;
		n = (vlong)r[1] >> 2;
		d = first = (vlong)r[2] >> 2;
		visits = e->work.count;
		if(n >= 2 && n <= 250000 && d >= 2 && d <= 500){
			while(budget-used >= 8 && d*d <= n && n%d != 0){
				d++;
				used += 7;
				if(++visits == NvWorkunit){
					visits = 0;
					used++;
				}
			}
			if(d != first){
				e->work.count = visits;
				r[2] = ((NvTerm)d << 2) | NvTagint;
				r[0] = NvNil;
				for(j=5; j<f->nreg; j++) r[j] = NvNil;
			}
		}
	}
'''
# Use curpc instead of forming an out-of-array pointer in short functions.
block = block.replace('in == f->insn+5','curpc(e) == 5')
write('block-exec.c', once(src,anchor,block+anchor))

# This call site always passes (n,2). Pass n in the existing scalar call
# operand, then initialize d=2 at entry. Keep the loop header at pc 5 so
# the identical C-block probe can run on this module.
scalar = once(stock, prime, once(prime,
    '0: testarity 0 2 18\n1: getelem 1 0 0\n2: getelem 2 0 1',
    '0: move 1 0\n1: loadk 2 3\n2: move 2 2'))
variant('scalar','count','''testarity 0 3 15
getelem 1 0 0
getelem 2 0 1
getelem 3 0 2
loadk 4 0
testgt 1 2 8
move 5 3
jump 13
add 6 1 4
call 11 4 1
add 3 3 11
move 1 6
recur 5 4
return 5
fail 2
fail 2''',scalar)
