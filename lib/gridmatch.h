/* Native pack and loop JIT: recognize the successful branch of three-argument
 * get. Match its actual compiled definition and helper, including constant
 * meanings across module-local pools. The regular call is the slow path. */
typedef struct GridConst GridConst;
struct GridConst { int pc, field, kind; char *value; };
#include "gridshape.h"

static int
gridmatchform(NvModule *m, NvFunc *f, NvInsn *shape, int n, GridConst *refs, int nr, int regs)
{
	int i, index;
	NvInsn in, want;
	NvConst *k;

	if(f->ninsn < n) return 0;
	for(i=0; i<n; i++){
		in = f->insn[i];
		want = shape[i];
		/* A register call shortens the row-map fallback by one instruction.
		 * The uniform byte_at entry adds one arity-failure target. Keep
		 * both layouts exact, including all guards and constant values. */
		if(regs && shape == getshape && (i == 0 || i == 4)) want.c--;
		if(regs && shape == getshape && i == 8) want.a--;
		if(regs && shape == byteshape && i == 0) want.c++;
		if(want.a == -1) in.a = -1;
		if(want.b == -1) in.b = -1;
		if(memcmp(&in, &want, sizeof in) != 0) return 0;
	}
	for(i=0; i<nr; i++){
		in = f->insn[refs[i].pc];
		index = refs[i].field == 0 ? in.a : in.b;
		if(index < 0 || index >= m->nconst) return 0;
		k = &m->konst[index];
		if(k->kind != refs[i].kind) return 0;
		if(k->kind == Kint){
			if(k->ival != 0) return 0;
		}else if(strcmp(k->text, refs[i].value) != 0) return 0;
	}
	return 1;
}

static int
gridmatch(NvModule *m, NvFunc *f, NvInsn *shape, int n, GridConst *refs, int nr)
{
	return gridmatchform(m,f,shape,n,refs,nr,0) || gridmatchform(m,f,shape,n,refs,nr,1);
}
