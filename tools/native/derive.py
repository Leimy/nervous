#!/usr/bin/env python3
"""Lower complete paths through a verified list loop to batched, restartable C.

Values are immutable during symbolic traversal. A tuple is a vector of compiler
values until an operation would make it observable. Such paths side-exit.
Only completed recurrences commit term roots, reductions and visit accounting.
"""
from dataclasses import dataclass, replace
import re
import sys

sys.setrecursionlimit(5000)


@dataclass(frozen=True)
class Function:
    name: str
    index: int
    nreg: int
    code: tuple


@dataclass(frozen=True)
class V:
    kind: str
    val: object


@dataclass(frozen=True)
class Frame:
    fn: Function
    pc: int
    regs: tuple
    dest: int = -1
    guard: bool = False


@dataclass(frozen=True)
class PathState:
    cost: int = 0
    visits: int = 0
    stack: int = 0
    depth: int = 0


class SideExit(Exception):
    """This path must restart its current iteration at the interpreter."""


class TooLarge(Exception):
    pass


def st(regs, dest, val):
    return regs[:dest] + (val,) + regs[dest+1:]


def branch(pred, yes, no):
    if not yes and not no:
        return []
    if not yes:
        return [f'if({pred}) goto out;'] + no
    if not no:
        return [f'if(!({pred})) goto out;'] + yes
    return [f'if({pred})'+'{'] + ['    '+s for s in yes] + ['}else{'] + ['    '+s for s in no] + ['}']


class Compiler:
    def __init__(self, constants, functions, root, entry, arity, symbol):
        self.pool, self.functions = constants, functions
        self.root, self.entry, self.arity, self.symbol = root, entry, arity, symbol
        self.names = {}
        self.steps = 0
        self.stack = 0
        self.depth = 0

    def temp(self, ctype):
        name = 'v' + str(len(self.names))
        self.names[name] = ctype
        return name

    def atom(self, value):
        return V('atom',value)

    def term(self, v):
        if v is None: raise SideExit
        if v.kind == 'term':
            return v.val
        if v.kind == 'int':
            return f'PACK({v.val}LL)'
        if v.kind == 'small':
            return f'PACK({v.val})'
        if v.kind == 'atom':
            return f'm->konst[{v.val}].atom'
        raise SideExit

    def small(self, v, lines, facts):
        if v is None: raise SideExit
        # Keep literal width explicit in comparisons as well as arithmetic.
        # Both supported Plan 9 ports have 32-bit int and long.
        if v.kind == 'int':
            return f'{v.val}LL'
        if v.kind == 'small':
            return v.val
        if v.kind != 'term':
            raise SideExit
        if (v,'int') not in facts:
            lines.append(f'if(!SMALL({v.val})) goto out;')
            facts.add((v,'int'))
        return f'UNPACK({v.val})'

    def emit(self, fs, p, inherited):
        self.steps += 1
        if self.steps > 8000:
            raise TooLarge
        if p.cost >= 400 or len(fs)>4 or not 0 <= fs[-1].pc < len(fs[-1].fn.code):
            return []
        try:
            return self.instruction(fs, p, set(inherited))
        except SideExit:
            return []

    def instruction(self, fs, p, facts):
        f = fs[-1]
        op,a = f.fn.code[f.pc]
        r = f.regs
        lines = []
        ordering = {'testlt':'<','testgt':'>','testle':'<=','testge':'>=',
                    'guardlt':'<','guardgt':'>','guardle':'<=','guardge':'>='}
        p = replace(p,cost=p.cost+(2 if op in ordering else 1))

        def nextcode(pc=None, regs=r, guard=f.guard):
            pc=f.pc+1 if pc is None else pc
            if pc<=f.pc: return []
            return self.emit(fs[:-1]+(replace(f,pc=pc,regs=regs,guard=guard),),p,facts)

        def project(dest, val):
            return nextcode(regs=st(r,dest,val))

        def test(pred, failure, *, fast_only=False, yesfact=None):
            if isinstance(pred,bool):
                return nextcode() if pred else nextcode(failure)
            no=[] if fast_only else nextcode(failure)
            if yesfact and yesfact[0].kind == 'term': facts.add(yesfact)
            yes=nextcode()
            return branch(pred,yes,no)

        def valtmp(ctype,kind,expr):
            n=self.temp(ctype)
            lines.append(f'{n} = {expr};')
            return V(kind,n)

        def atomtest(v, k):
            if v is None: raise SideExit
            if self.pool[k][0]!='atom': raise SideExit
            target=self.pool[k][1]
            if v.kind=='atom': return self.pool[v.val][1]==target
            if v.kind=='bool':
                if target=='true': return v.val
                if target=='false': return '!('+v.val+')'
                return False
            if v.kind=='term': return f'{v.val}==m->konst[{k}].atom'
            return False

        reads = {'move':[1], 'testarity':[0], 'testlist':[0], 'getelem':[1], 'listget':[1],
                 'istype':[1], 'testatom':[0], 'binbyteat':[1], 'eqpair':[0], 'return':[0]}
        if any(r[a[i]] is None for i in reads.get(op,())):
            raise SideExit
        if op=='jump':
            out=nextcode(a[0])
        elif op=='move':
            out=project(a[0],r[a[1]])
        elif op=='loadk':
            k,v=self.pool[a[1]]
            if k=='int' and -(1<<61)<=int(v)<1<<61: val=V('int',int(v))
            elif k=='atom': val=self.atom(a[1])
            else: raise SideExit
            out=project(a[0],val)
        elif op in ('testarity','testlist'):
            v=r[a[0]]; kind='Btuple' if op=='testarity' else 'Blist'
            if v.kind=='tuple': pred=op=='testarity' and len(v.val)==a[1]
            elif v.kind=='term': pred=f'FORM({v.val},{kind},{a[1]})'
            else: pred=False
            out=test(pred,a[2],fast_only=len(fs)>1,yesfact=(v,kind,a[1]))
        elif op in ('getelem','listget'):
            v=r[a[1]]; idx=a[2]
            if v.kind=='tuple':
                if op!='getelem' or not 0<=idx<len(v.val): raise SideExit
                val=v.val[idx]
            elif v.kind=='term':
                box='Blist' if op=='listget' else 'Btuple'
                if not any(len(x)==3 and x[:2]==(v,box) and x[2]>idx for x in facts):
                    guard=f'FORM({v.val},Blist,2)' if op=='listget' else f'(BOX({v.val},Btuple) && NvHdrlen(NvBoxptr({v.val})[0])>{idx})'
                    lines.append(f'if(!{guard}) goto out;')
                val=valtmp('NvTerm','term',f'NvBoxptr({v.val})[{1+idx}]')
            else: raise SideExit
            out=project(a[0],val)
        elif op=='tuple':
            fields=r[a[1]:a[1]+a[2]]
            if None in fields: raise SideExit
            out=project(a[0],V('tuple',fields))
        elif op in ('add','sub','mul','div','rem'):
            x=self.small(r[a[1]],lines,facts); y=self.small(r[a[2]],lines,facts)
            if r[a[2]].kind == 'int' and r[a[2]].val == 0 and op in ('rem', 'div'):
                raise SideExit
            if op == 'mul' and any(v.kind == 'int' and not -(1<<31) <= v.val < 1<<31
                                   for v in (r[a[1]], r[a[2]])):
                raise SideExit
            if op=='mul': lines.append(f'if({x}!=(int)({x}) || {y}!=(int)({y})) goto out;')
            if op in ('rem','div'): lines.append(f'if({y}==0) goto out;')
            symbol={'add':'+','sub':'-','mul':'*','rem':'%','div':'/'}[op]
            val=valtmp('vlong','small',f'({x}) {symbol} ({y})')
            lines.append(f'if({val.val}<NvMinsmall || {val.val}>NvMaxsmall) goto out;')
            out=project(a[0],val)
        elif op in ordering:
            x=self.small(r[a[0]],lines,facts); y=self.small(r[a[1]],lines,facts)
            out=test(f'({x}) {ordering[op]} ({y})',a[2],fast_only=f.guard)
        elif op in ('testeq','guardeq','guardne'):
            x=self.small(r[a[0]],lines,facts); y=self.small(r[a[1]],lines,facts)
            p=replace(p,visits=p.visits+1)
            symbol = '!=' if op == 'guardne' else '=='
            out=test(f'({x}){symbol}({y})',a[2])
        elif op=='testint':
            x=self.small(r[a[0]],lines,facts); k,num=self.pool[a[1]]
            if k!='int': raise SideExit
            num=int(num)
            pred=f'({x})==({num}LL)' if -(1<<61)<=num<1<<61 else False
            out=test(pred,a[2])
        elif op=='guard' or op=='guardend':
            out=nextcode(guard=op=='guard')
        elif op=='istype':
            v=r[a[1]]
            if v.kind=='term':
                pred=f'nvtermkind({v.val})=={a[2]}'
                if a[2]==0: pred=f'(SMALL({v.val}) || BOX({v.val},Bint))'
                elif a[2]==5: pred=f'BOX({v.val},Bbin)'
                val=V('bool',pred)
            else:
                tag={'int':0,'small':0,'tuple':2,'atom':1,'bool':1}[v.kind]
                val=V('bool','1' if tag==a[2] else '0')
            out=project(a[0],val)
        elif op=='testatom':
            pred=atomtest(r[a[0]],a[1])
            # A failed speculative test in a helper can always replay the
            # original call. Plain ordering branches still support both arms.
            out=test(pred,a[2],fast_only=len(fs)>1)
        elif op=='binbyteat':
            v=r[a[1]]
            if v.kind!='term': raise SideExit
            idx=self.small(r[a[2]],lines,facts)
            lines.append(f'if(!BOX({v.val},Bbin) || (uvlong)({idx})>=NvBoxptr({v.val})[1]) goto out;')
            val=valtmp('vlong','small',f'((uchar*)(NvBoxptr({v.val})+2))[{idx}]')
            out=project(a[0],val)
        elif op=='eqpair':
            v=r[a[0]]
            if v.kind!='tuple' or len(v.val)!=2: raise SideExit
            head, tail=v.val
            match=atomtest(head,a[1])
            if not isinstance(match,bool): raise SideExit
            p=replace(p,visits=p.visits+(3 if match else 2))
            if match:
                k,num=self.pool[a[2]]
                if k!='int': raise SideExit
                value=self.small(tail,lines,facts)
                pred=f'({value})==({int(num)}LL)'
            else: pred='0'
            out=project(a[0],V('bool',pred))
        elif op in ('call','tailcall','callregs'):
            if op=='callregs':
                dest,k,start,n=a
                ktype,kname=self.pool[k]
                callee=self.functions.get(kname)
                if ktype!='func' or callee is None: raise SideExit
                # Only a checked, canonical arity prologue can be skipped.
                prefix=[('getelem',(i+1,0,i)) for i in range(n)]
                if not callee.code or callee.code[0][0]!='testarity' or callee.code[0][1][:2]!=(0,n) or list(callee.code[1:n+1])!=prefix: raise SideExit
                if None in r[start:start+n]: raise SideExit
                regs=(None,)+r[start:start+n]+(None,)*(callee.nreg-n-1)
                enter=n+1
            else:
                k=a[0] if op=='tailcall' else a[1]
                ktype,kname=self.pool[k]; callee=self.functions.get(kname)
                if ktype!='func' or callee is None: raise SideExit
                dest=f.dest if op=='tailcall' else a[0]
                if r[a[-1]] is None: raise SideExit
                regs=(r[a[-1]],)+(None,)*(callee.nreg-1); enter=0
            if any(prior.fn.index==callee.index for prior in fs) or (len(fs)==1 and op=='tailcall'):
                raise SideExit
            callee_frame=Frame(callee,enter,regs,dest)
            save=fs[:-1] if op=='tailcall' else fs[:-1]+(replace(f,pc=f.pc+1),)
            nxt=save+(callee_frame,)
            stack=sum(h.fn.nreg+4 for h in nxt[1:])
            p=replace(p,stack=max(p.stack,stack),depth=max(p.depth,len(nxt)-1))
            out=self.emit(nxt,p,facts)
        elif op=='return':
            if len(fs)==1 or f.guard: raise SideExit
            caller=fs[-2]
            out=self.emit(fs[:-2]+(replace(caller,regs=st(caller.regs,f.dest,r[a[0]])),),p,facts)
        elif op=='recur':
            if len(fs)!=1 or a!=(self.entry,self.arity) or f.guard: raise SideExit
            changed=[]
            for i in range(self.arity):
                v=r[1+i]
                if v!=V('term','a'+str(i)):
                    changed.append((i,self.term(v)))
            out=[f'charge = {p.cost} + ((rem + {p.visits}) / NvWorkunit);','if(charge > left) goto shortbudget;']
            for i,exp in changed: out.append(f'next{i} = {exp};')
            for i,_ in changed: out.append(f'a{i} = next{i};')
            out += ['left -= charge;',f'rem = (rem + {p.visits}) % NvWorkunit;', 'count++;','continue;']
            self.stack = max(self.stack, p.stack)
            self.depth = max(self.depth, p.depth)
        else:
            return []
        return lines+out if out else []

    def generate(self):
        args=tuple(V('term','a'+str(i)) for i in range(self.arity))
        regs=(None,)+args+(None,)*(self.root.nreg-self.arity-1)
        body=self.emit((Frame(self.root,self.entry,regs),),PathState(),set())
        if not body: return None
        lines=[f'static uvlong\n{self.symbol}(NvModule *m, NvTerm *args, uvlong budget, uvlong *visits, uvlong *iterations, uvlong *nextcost)\n'+'{',
               '    uvlong left, rem, charge, count;']
        # Discard temporaries generated while exploring paths that side-exit.
        used=set(re.findall(r'\b(?:v\d+|next\d+)\b','\n'.join(body)))
        names=[('NvTerm',x.val) for x in args]+[('NvTerm','next'+str(i)) for i in range(self.arity) if 'next'+str(i) in used]+[(t,v) for v,t in self.names.items() if v in used]
        for typ in ('NvTerm','vlong'):
            vs=[v for t,v in names if t==typ]
            for i in range(0,len(vs),12):
                lines.append('    '+typ+' '+', '.join(vs[i:i+12])+';')
        lines+=['    USED(m);','    left = budget; rem = *visits; count = 0;']
        lines += [f'    a{i} = args[{i}];' for i in range(self.arity)]
        lines+=['    for(;;){']+['        '+s for s in body]+['    }','shortbudget:', '    *nextcost = charge;', 'out:']
        lines += [f'    args[{i}] = a{i};' for i in range(self.arity)]
        lines+=['    *visits = rem; *iterations = count;','    return budget-left;','}']
        metadata = dict(function_index=self.root.index, name=self.root.name, entry=self.entry,
                        arity=self.arity, stack=self.stack, depth=self.depth, symbol=self.symbol)
        return '\n'.join(lines),metadata


HEADER='''/* Generated from symbolic bytecode. No native term or pointer escapes a batch. */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include "nvbc.h"
#include "nvvm.h"
#include "nvexec.h"
#include "nvnative.h"
typedef char NvNativePackABI[(NV_NATIVE_ABI == 3) ? 1 : -1];
#define SMALL(t) (((t)&NvTagmask)==NvTagint)
#define BOX(t,k) (NvBoxed(t) && NvHdrkind(NvBoxptr(t)[0])==(k))
#define FORM(t,k,n) (NvBoxed(t) && NvBoxptr(t)[0]==NvHdr((k),(n)))
#define UNPACK(t) ((vlong)(t)>>2)
#define PACK(n) (((NvTerm)(n)<<2)|NvTagint)
'''
