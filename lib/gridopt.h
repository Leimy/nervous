/* Native pack compiler pass: specialize the successful branch of three-argument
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

/* Prove that the remainder of this arm never observes the whole result.
 * Follow forward branches only. Unrecognized instructions and exhausted
 * analysis budget leave the ordinary tuple path in place. */
static int
gridbody(NvFunc *f, int pc, int result, int *budget)
{
	NvInsn in;
	int next;

	while(pc >= 0 && pc < f->ninsn && --*budget >= 0){
		in = f->insn[pc];
		next = pc+1;
		switch(in.op){
		case Oreturn: case Oexit:
			return in.a != result;
		case Otailcall:
			return in.b != result;
		case Ofail:
			return 1;
		case Ojump:
			next = in.a;
			break;
		case Otestarity: case Otestatom: case Otestint:
			if(in.a == result || in.c <= pc || !gridbody(f, in.c, result, budget))
				return 0;
			break;
		case Oloadk:
			break;
		case Ogetelem: case Omove:
			if(in.b == result) return 0;
			break;
		case Omul: case Oadd:
			if(in.b == result || in.c == result) return 0;
			break;
		case Otuple:
			if(result >= in.b && result-in.b < in.c) return 0;
			break;
		case Ocallregs:
			if(result >= in.c && result-in.c < in.d) return 0;
			break;
		case Ocall:
			if(in.c == result) return 0;
			break;
		default:
			return 0;
		}
		if(next <= pc) return 0;
		pc = next;
	}
	return 0;
}

/* Match the compiler's straight-line projection of {ok, Byte}. */
static int
gridprojection(NvModule *m, NvFunc *f, int pc, int result)
{
	NvInsn *v;
	NvConst *tag;

	if(pc < 0 || pc+4 >= f->ninsn) return 0;
	v = f->insn+pc;
	if(v[0].op != Otestarity || v[0].a != result || v[0].b != 2 ||
	   v[1].op != Ogetelem || v[1].b != result || v[1].c != 0 ||
	   v[1].a == result || v[2].op != Otestatom || v[2].a != v[1].a ||
	   v[3].op != Ogetelem || v[3].b != result || v[3].c != 1 ||
	   v[3].a == result)
		return 0;
	tag = &m->konst[v[2].b];
	return tag->kind == Katom && strcmp(tag->text,"ok") == 0;
}

/* Emit into a separate block; failures from the grid guards still run the
 * original call and match. Preserve each successful projection's registers. */
static int
gridforward(NvModule *m, NvFunc *f, int pc, int result, int byte, int base, NvInsn *out)
{
	NvInsn *v, literal;
	int budget, second, n;

	if(f->insn[pc].op == Otestatom && f->insn[pc].a == result)
		pc = f->insn[pc].c;
	if(!gridprojection(m,f,pc,result)) return 0;
	v = f->insn+pc;
	budget = 256;
	n = 0;
	out[n++] = (NvInsn){Oloadk,v[1].a,v[2].b,0,0};
	out[n++] = (NvInsn){Omove,v[3].a,byte,0,0};
	literal = v[4];
	if(literal.op == Otestint && literal.a == v[3].a){
		second = literal.c;
		if(!gridprojection(m,f,second,result) || !gridbody(f,pc+5,result,&budget))
			return 0;
		literal.c = base+n+2;
		out[n++] = literal;
		out[n++] = (NvInsn){Ojump,pc+5,0,0,0};
		pc = second;
		v = f->insn+pc;
		out[n++] = (NvInsn){Oloadk,v[1].a,v[2].b,0,0};
		out[n++] = (NvInsn){Omove,v[3].a,byte,0,0};
	}
	if(!gridbody(f,pc+4,result,&budget)) return 0;
	out[n++] = (NvInsn){Ojump,pc+4,0,0,0};
	return n;
}

static int
gridspecialize(NvModule *m, char *keep)
{
	int g,b,i,j,limit,base,t,n,slow,callk,res,z,yes,ok;
	NvFunc *f;
	NvInsn *v,arg,call,forward[7];
	int nf, block;
	char key[32];
	enum { Width, Height, Bytes, Tmp, Zero, Index, Ok, Byte, Ntmp };
	enum { Checks=22 };

	g=nvfuncindex(m,"bytegrid.get"); b=nvfuncindex(m,"bytegrid.byte_at");
	if(g<0 || b<0 ||
	   !gridmatch(m,&m->func[g],getshape,nelem(getshape),getshapeconst,nelem(getshapeconst)) ||
	   !gridmatch(m,&m->func[b],byteshape,nelem(byteshape),byteshapeconst,nelem(byteshapeconst)))
		return 0;
	z=m->func[g].insn[13].b; yes=m->func[g].insn[10].b;
	ok=m->func[b].insn[6].b;
	/* Native pack builds supply comma-delimited function indices from lower(). */
	for(i=0; i<m->nfunc; i++){
		snprint(key,sizeof key,",%d,",i);
		if(strstr(keep,key) != nil) continue;
		f=&m->func[i]; limit=f->ninsn; t=f->nreg;
		if(i==g || i==b || t+Ntmp>NvMaxreg) continue;
		for(j=0; j+1<limit; j++){
			arg=f->insn[j]; call=f->insn[j+1];
			if(arg.op!=Otuple || arg.c!=3) continue;
			if(call.op==Ocall && call.c==arg.a) {callk=call.b;res=call.a;}
			else if(call.op==Otailcall && call.b==arg.a) {callk=call.a;res=arg.a;}
			else continue;
			if(strcmp(m->konst[callk].text,"bytegrid.get")!=0) continue;
			base=f->ninsn;
			nf=0;
			if(call.op==Ocall && j+2<limit)
				nf=gridforward(m,f,j+2,res,t+Byte,base+Checks,forward);
			slow=base+Checks+(nf ? nf : 3);
			block=slow-base+2;
			if(base>NvMaxitem-block) continue;
			v=realloc(f->insn,(base+block)*sizeof *v);
			if(v==nil) return -1;
			f->insn=v; f->nreg=t+Ntmp;
			v[j]=(NvInsn){Ojump,base,0,0,0};
			v+=base; n=0;
#define G(op,a,b,c,d) v[n++]=(NvInsn){op,a,b,c,d}
			G(Otestarity,arg.b,3,slow,0);
			G(Ogetelem,t+Width,arg.b,0,0);
			G(Ogetelem,t+Height,arg.b,1,0);
			G(Ogetelem,t+Bytes,arg.b,2,0);
			G(Oistype,t+Tmp,t+Bytes,Vbin,0);
			G(Otestatom,t+Tmp,yes,slow,0);
			G(Oistype,t+Tmp,t+Width,Vint,0);
			G(Otestatom,t+Tmp,yes,slow,0);
			G(Oistype,t+Tmp,t+Height,Vint,0);
			G(Otestatom,t+Tmp,yes,slow,0);
			G(Oistype,t+Tmp,arg.b+1,Vint,0);
			G(Otestatom,t+Tmp,yes,slow,0);
			G(Oistype,t+Tmp,arg.b+2,Vint,0);
			G(Otestatom,t+Tmp,yes,slow,0);
			G(Oloadk,t+Zero,z,0,0);
			G(Otestge,arg.b+1,t+Zero,slow,0);
			G(Otestlt,arg.b+1,t+Width,slow,0);
			G(Otestge,arg.b+2,t+Zero,slow,0);
			G(Otestlt,arg.b+2,t+Height,slow,0);
			G(Omul,t+Index,arg.b+2,t+Width,0);
			G(Oadd,t+Index,t+Index,arg.b+1,0);
			G(Obinbyteat,t+Byte,t+Bytes,t+Index,slow);
			if(nf){
				memmove(v+n,forward,nf*sizeof *forward);
				n+=nf;
			}else{
				G(Oloadk,t+Ok,ok,0,0);
				G(Otuple,res,t+Ok,2,0);
				if(call.op==Ocall){ G(Ojump,j+2,0,0,0); }
				else{ G(Oreturn,res,0,0,0); }
			}
			v[n++]=arg;
			G(Ojump,j+1,0,0,0);
#undef G
			if(n!=block) abort();
			f->ninsn+=n;
		}
	}
	return 0;
}
