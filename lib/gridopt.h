/* Native pack compiler pass: specialize the successful branch of three-argument
 * get. Match its actual compiled definition and helper, including constant
 * meanings across module-local pools. The regular call is the slow path. */
typedef struct GridConst GridConst;
struct GridConst { int pc, field, kind; char *value; };
#include "gridshape.h"

static int
gridmatch(NvModule *m, NvFunc *f, NvInsn *shape, int n, GridConst *refs, int nr)
{
	int i, index;
	NvInsn in;
	NvConst *k;

	if(f->ninsn < n) return 0;
	for(i=0; i<n; i++){
		in = f->insn[i];
		if(shape[i].a == -1) in.a = -1;
		if(shape[i].b == -1) in.b = -1;
		if(memcmp(&in, &shape[i], sizeof in) != 0) return 0;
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
gridspecialize(NvModule *m, char *keep)
{
	int g,b,i,j,limit,base,t,n,slow,callk,res,z,yes,ok;
	NvFunc *f;
	NvInsn *v,arg,call;
	char key[32];
	enum { Width, Height, Bytes, Tmp, Zero, Index, Ok, Byte, Ntmp };
	enum { Slowpc=25, Block=27 };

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
			if(strcmp(m->konst[callk].text,"bytegrid.get")!=0 ||
			   f->ninsn>NvMaxitem-Block) continue;
			base=f->ninsn; slow=base+Slowpc;
			v=realloc(f->insn,(base+Block)*sizeof *v);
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
			G(Oloadk,t+Ok,ok,0,0);
			G(Otuple,res,t+Ok,2,0);
			if(call.op==Ocall) {G(Ojump,j+2,0,0,0);}
			else {G(Oreturn,res,0,0,0);}
			v[n++]=arg;
			G(Ojump,j+1,0,0,0);
#undef G
			if(n!=Block) abort();
			f->ninsn+=n;
		}
	}
	return 0;
}
