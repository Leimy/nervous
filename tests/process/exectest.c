#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../../include/nvbc.h"
#include "../../include/nvvm.h"
#include "../../include/nvexec.h"

static void
fail(char *s)
{
	fprint(2, "FAIL: %s\n", s);
	exits("test");
}

/* Compare register-call entry and the caller continuation with one-opcode
 * dispatch, including allocating fallbacks, moving GC and split quanta. */
static void
frameoracle(NvTerm arg)
{
	NvInsn caller[] = {
		{Oloadk,1,0}, {Ocallregs,2,2,1,1}, {Oadd,3,2,1},
		{Otestgt,3,2,6}, {Otuple,4,2,2}, {Oreturn,4}, {Ofail,3},
	};
	NvInsn callee[] = {
		{Otestarity,0,1,8}, {Ogetelem,1,0,0}, {Oloadk,2,1},
		{Otesteq,2,2,8}, {Oadd,3,1,2}, {Otuple,4,3,1},
		{Ogetelem,5,4,0}, {Oreturn,5}, {Ofail,3},
	};
	NvFunc fn[] = {
		{"caller",5,nelem(caller),caller}, {"callee",96,nelem(callee),callee},
	};
	NvConst k[4];
	NvModule m = {nelem(k),k,nelem(fn),fn};
	NvExec fast, ref;
	int q, scenario, st, n, j, collections;
	ulong fp;
	NvTerm *a, *b;
	char err[128];

	memset(k,0,sizeof k);
	k[1].ival = 1;
	k[2].kind = Kfunc; k[2].text = "callee";
	k[3].kind = Katom; k[3].text = "failed";
	if(nvverify(&m,err,sizeof err)<0) fail("frame oracle module");
	for(scenario=0; scenario<3; scenario++){
		k[0].ival = scenario == 0 ? 1 : scenario == 1 ? NvMaxsmall : 0;
		for(q=1; q<=32; q++){
			if(nvexecinit(&fast,&m,"caller",arg,0,nil,0,err,sizeof err)<0 ||
			   nvexecinit(&ref,&m,"caller",arg,0,nil,1,err,sizeof err)<0)
				fail("frame oracle init");
			fast.countedloops = 1;
			fast.gcstress = ref.gcstress = 1;
			fast.work.count = ref.work.count = NvWorkunit-1;
			collections = 0;
			do{
				st = nvexecrun(&fast,q);
				if(st!=nvexecrun(&ref,q) || fast.reductions!=ref.reductions ||
				   fast.work.count!=ref.work.count || fast.branchpending!=ref.branchpending ||
				   fast.nframe!=ref.nframe || fast.sp!=ref.sp || fast.fp!=ref.fp ||
				   fast.gcneed!=ref.gcneed)
					fail("frame oracle boundary");
				for(fp=fast.fp; fp!=NvNoframe; fp=(ulong)a[NvFramecaller]){
					a=fast.stack+fp; b=ref.stack+fp;
					if(memcmp(a,b,NvFramehdr*sizeof *a)!=0)
						fail("frame oracle header");
					n=fn[(int)a[NvFramefunc]].nreg;
					for(j=NvFramehdr; j<NvFramehdr+n; j++)
						if(a[j]!=b[j] && nvtermequal(a[j],b[j])!=1)
							fail("frame oracle register");
				}
				if(st==NvCollect){
					collections++;
					nvexecgc(&fast);
					nvexecgc(&ref);
				}
			}while(st==NvYield || st==NvCollect);
			if(collections<2) fail("frame oracle missed GC");
			if(scenario==2){
				if(st!=NvFault || strcmp(fast.fault,ref.fault)!=0)
					fail("frame oracle fault");
			}else if(st!=NvDone || nvtermequal(fast.result->root,ref.result->root)!=1)
				fail("frame oracle result");
			nvexecfree(&fast);
			nvexecfree(&ref);
		}
	}
	print("ok - frame re-entry matches traced dispatch through GC and yields at quanta 1..32\n");
}

/* X1..X3 move right by one in the tail case, overwriting both a
 * source argument and the closure. The large target forces stack growth.
 * Compare each boundary with traced tuple dispatch, including moving
 * collection while only the new frame retains the boxed capture. */
static void
applyoracle(NvTerm arg)
{
	NvInsn caller[] = {
		{Oloadk,1,0}, {Oloadk,2,1}, {Oloadk,3,2}, {Otuple,4,1,1},
		{Oclosure,4,3,4,1}, {Oapply,5,4,1,3}, {Oreturn,5},
	};
	NvInsn leaf[] = {
		{Otestarity,0,4,7}, {Ogetelem,1,0,0}, {Ogetelem,2,0,1},
		{Ogetelem,3,0,2}, {Ogetelem,4,0,3}, {Otuple,5,1,4},
		{Oreturn,5}, {Ofail,4},
	};
	NvFunc fn[] = {
		{"caller",6,nelem(caller),caller}, {"leaf",96,nelem(leaf),leaf},
	};
	NvConst k[5];
	NvModule m = {nelem(k),k,nelem(fn),fn};
	NvExec a, b;
	NvTerm *x, *y;
	char err[128];
	int tail, q, state, i, entered, split;

	memset(k,0,sizeof k);
	k[0].ival = 7; k[1].ival = 8; k[2].ival = 9;
	k[3].kind = Kfunc; k[3].text = "leaf";
	k[4].kind = Katom; k[4].text = "bad_arity";
	for(tail = 0; tail <= 1; tail++){
		if(tail)
			caller[5] = (NvInsn){Otailapply,4,1,3,0};
		if(nvverify(&m,err,sizeof err) < 0 || fn[1].applypc != 5)
			fail("apply register entry");
		/* The small initial heap cannot cover this stack growth. The
		 * retry may have a smaller grant and must fit the tuple too. */
		if(nvexecinit(&a,&m,"caller",arg,0,nil,0,err,sizeof err) < 0 ||
		   nvexecinit(&b,&m,"caller",arg,0,nil,1,err,sizeof err) < 0)
			fail("apply retry init");
		if(nvexecrun(&a,16) != NvCollect || nvexecrun(&b,16) != NvCollect ||
		   a.reductions != 5 || b.reductions != 5 || a.gcneed != b.gcneed)
			fail("apply retry reservation");
		nvexecgc(&a);
		nvexecgc(&b);
		if(nvexecrun(&a,1) != NvYield || nvexecrun(&b,1) != NvYield ||
		   nvexecruninline(&a,16) != NvDone || nvexecruninline(&b,16) != NvDone ||
		   nvtermequal(a.result->root,b.result->root) != 1 ||
		   a.reductions != 14-tail || b.reductions != 14-tail)
			fail("apply retry result");
		nvexecfree(&a);
		nvexecfree(&b);
		entered = split = 0;
		for(q = 1; q <= 16; q++){
			if(nvexecinit(&a,&m,"caller",arg,0,nil,0,err,sizeof err) < 0 ||
			   nvexecinit(&b,&m,"caller",arg,0,nil,1,err,sizeof err) < 0)
				fail("apply init");
			/* Leave room for the stack charge. A GC retry deliberately
			 * selects tuple dispatch, which we test separately. */
			if(nvexeccollect(&a,128) || nvexeccollect(&b,128))
				fail("apply reservation");
			do{
				state = nvexecrun(&a,q);
				if(state != nvexecrun(&b,q) || a.reductions != b.reductions ||
				   a.fp != b.fp || a.sp != b.sp || a.nframe != b.nframe)
					fail("apply boundary");
				if(state == NvCollect){
					nvexecgc(&a);
					nvexecgc(&b);
					continue;
				}
				if(state != NvYield)
					break;
				x = a.stack+a.fp;
				y = b.stack+b.fp;
				if(memcmp(x,y,NvFramehdr*sizeof *x))
					fail("apply pc");
				if(x[NvFramefunc] == 1){
					x += NvFramehdr;
					y += NvFramehdr;
					if(x[0] == NvNil)
						entered++;
					else
						split++;
					for(i = 1; i < fn[1].nreg; i++)
						if(x[i] != y[i] && nvtermequal(x[i],y[i]) != 1)
							fail("apply registers");
				}
				if(nvexeccollect(&a,128) || nvexeccollect(&b,128))
					fail("apply moving roots");
			}while(state == NvYield || state == NvCollect);
			if(state != NvDone || nvtermequal(a.result->root,b.result->root) != 1 ||
			   a.reductions != 14-tail)
				fail("apply result");
			nvexecfree(&a);
			nvexecfree(&b);
		}
		if(!entered || !split)
			fail("apply oracle coverage");
	}
	/* A matching prefix alone is insufficient. This valid target
	 * returns the original arguments, so X0 has to remain available. */
	leaf[6].a = 0;
	if(nvverify(&m,err,sizeof err) < 0 || fn[1].applypc != 0 ||
	   nvexecinit(&a,&m,"caller",arg,0,nil,0,err,sizeof err) < 0 ||
	   nvexecruninline(&a,100) != NvDone || nvtuplelen(a.result->root) != 4)
		fail("apply tuple fallback");
	nvexecfree(&a);
	print("ok - indirect entry, overlapping tail arguments, moving captures and quanta 1..16\n");
}

/* Pause inside a legacy binary match, then read a different binary with a
 * one-instruction quantum. The next legacy read must resume its own cursor. */
static void
byteatslice(void)
{
	NvInsn insn[] = {
		{Ogetelem,1,0,0}, {Ogetelem,2,0,1}, {Ogetelem,3,0,2}, {Oloadk,4,0},
		{Obintestbinary,1,10}, {Obinskip,4,10}, {Obinbyteat,3,2,3,8},
		{Ojump,8}, {Obinintget,4,10,4}, {Oreturn,4}, {Ofail,1},
	};
	NvFunc f = {"at",5,nelem(insn),insn};
	NvConst k[2];
	NvModule m = {nelem(k),k,1,&f};
	uchar outer[] = {17,19}, inner[] = {128,255};
	NvTerm args[3], *regs;
	NvExec e;
	NvHeap h;
	char err[128];
	uvlong words;
	int offset, pc, wanted;

	memset(k,0,sizeof k);
	k[0].kind=Kint; k[0].ival=1;
	k[1].kind=Katom; k[1].text="failed";
	if(nvverify(&m,err,sizeof err)<0) fail("indexed byte slice verify");
	nvheapinit(&h,0);
	args[0]=nvbin(&h,outer,sizeof outer);
	args[1]=nvbin(&h,inner,sizeof inner);
	for(offset=1; offset<=2; offset++){
		args[2]=nvint(&h,offset);
		if(nvexecinit(&e,&m,"at",nvtuple(&h,args,3),0,nil,0,err,sizeof err)<0)
			fail("indexed byte slice init");
		if(nvexecrun(&e,6)!=NvYield || e.stack[e.fp+NvFramepc]!=6 ||
		   e.binsubj!=1 || e.binpos!=1 || e.reductions!=6)
			fail("indexed byte slice setup");
		if(nvexeccollect(&e,0)<0 || e.collections!=1) fail("indexed byte slice collect");
		words=e.heap.words;
		pc=offset==1 ? 7 : 8;
		wanted=offset==1 ? 255 : offset;
		if(nvexecrun(&e,1)!=NvYield || e.stack[e.fp+NvFramepc]!=(NvTerm)pc ||
		   e.reductions!=7 || e.binsubj!=1 || e.binpos!=1 ||
		   e.heap.words!=words || e.collections!=1)
			fail("indexed byte single reduction");
		regs=e.stack+e.fp+NvFramehdr;
		if(nvtermkind(regs[3])!=Vint || nvtermint(regs[3])!=wanted)
			fail("indexed byte aliased destination");
		if(nvexecruninline(&e,8)!=NvDone || nvtermint(e.result->root)!=19)
			fail("indexed byte preserved outer cursor");
		nvexecfree(&e);
	}
	nvheapfree(&h);
	print("ok - indexed byte hit and miss preserve budget, cursor and roots across GC\n");
}

/* These tests measure bytecode quanta, not collector scheduling. */
#define nvexecrun nvexecruninline

/* The caller's comparison must charge the same visits and respect every
 * quantum boundary whether the returned pair lives in the heap or not. */
static void
pairoracle(NvTerm arg)
{
	NvInsn caller[] = {{Ocall,1,0,0}, {Oeqpair,1,1,2}, {Oreturn,1}};
	NvInsn producer[] = {{Oloadk,1,1}, {Oloadk,2,2}, {Otuple,3,1,2}, {Oreturn,3}};
	NvFunc fn[] = {{"caller",2,nelem(caller),caller}, {"pair",4,nelem(producer),producer}};
	NvConst k[3];
	NvModule m = {nelem(k),k,nelem(fn),fn};
	NvExec fast, ref;
	int q, limit, state, elided;
	char err[128];

	memset(k,0,sizeof k);
	k[0].kind = Kfunc; k[0].text = "pair";
	k[1].kind = Katom; k[1].text = "ok";
	k[2].kind = Kint; k[2].ival = 35;
	if(nvverify(&m,err,sizeof err)<0) fail("pair oracle verify");
	elided = 0;
	for(q=1; q<=10; q++) for(limit=1; limit<=3; limit++){
		if(nvexecinit(&fast,&m,"caller",arg,0,nil,0,err,sizeof err)<0 ||
		   nvexecinit(&ref,&m,"caller",arg,0,nil,1,err,sizeof err)<0)
			fail("pair oracle init");
		nvexecsetworklimit(&fast,limit);
		nvexecsetworklimit(&ref,limit);
		fast.work.count = ref.work.count = NvWorkunit-1;
		do{
			state = nvexecrun(&fast,q);
			if(state!=nvexecrun(&ref,q) || fast.reductions!=ref.reductions ||
			   fast.work.count!=ref.work.count || fast.fp!=ref.fp ||
			   fast.sp!=ref.sp || fast.nframe!=ref.nframe)
				fail("pair oracle boundary");
			if(state==NvYield && fast.stack[fast.fp+NvFramepc]!=ref.stack[ref.fp+NvFramepc])
				fail("pair oracle pc");
		}while(state==NvYield);
		if(limit<3){
			if(state!=NvFault || strcmp(fast.fault,"system_limit") || strcmp(ref.fault,"system_limit"))
				fail("pair oracle work limit");
		}else if(state!=NvDone || fast.result->root!=nvatom("true") || fast.result->root!=ref.result->root)
			fail("pair oracle result");
		if(fast.heap.words+3==ref.heap.words) elided++;
		nvexecfree(&fast);
		nvexecfree(&ref);
	}
	if(elided==0) fail("pair oracle never elided a tuple");
	print("ok - tagged pair equality preserves quanta and work ceilings and elides the returned tuple\n");
}

/*
 * D076-D079: VM-level tests for the nine binary opcodes. Each case
 * hand-writes a tiny module (no Kbin constants exist, so binaries are
 * built at runtime with binalloc + binappint/binappbin), runs it to a
 * terminal state, and inspects the result or fault string.
 */

static int
binisbin(NvTerm t, int *len)
{
	if(nvtermkind(t) != Vbin)
		return 0;
	if(len != nil)
		*len = (int)nvbinlen(t);
	return 1;
}

static int
binbyteseq(NvTerm t, uchar *want, int n)
{
	int i;

	if(!binisbin(t, nil) || (int)nvbinlen(t) != n)
		return 0;
	for(i = 0; i < n; i++)
		if(((uchar*)nvbinbytes(t))[i] != want[i])
			return 0;
	return 1;
}

static int
binisatom(NvTerm t, char *text)
{
	return nvtermkind(t) == Vatom && strcmp(nvtermatom(t), text) == 0;
}

/* Run exec until it reaches a terminal state (NvDone/NvFault/NvExit). */
static int
bintestrun(NvExec *exec)
{
	uvlong q;

	for(q = 16; ; ){
		int st = nvexecruninline(exec, q);
		if(st != NvYield)
			return st;
		q = 1;
	}
}

void
bintests(void)
{
	NvHeap h;
	NvTerm arg;
	NvModule m; NvFunc f; NvInsn insn[20]; NvConst konst[4];
	NvExec exec; int len;
	uchar want[8];
	NvTerm r;

	nvheapinit(&h, 0);
	arg = nvtuple(&h, nil, 0);

	/* A. Construction: binalloc, binappint width 1 (unsigned BE),
	 * binappint width 2 (unsigned BE), binappint width 2 (signed LE). */
	memset(&m,0,sizeof m); memset(&f,0,sizeof f); memset(insn,0,sizeof insn); memset(konst,0,sizeof konst);
	f.name="a"; f.nreg=6; f.ninsn=8; f.insn=insn;
	konst[0].kind=Kint; konst[0].ival=0x12;
	konst[1].kind=Kint; konst[1].ival=0x3456;
	konst[2].kind=Kint; konst[2].ival=-2;
	m.nconst=3; m.konst=konst; m.nfunc=1; m.func=&f;
	insn[0].op=Obinalloc;  insn[0].a=1;
	insn[1].op=Oloadk;     insn[1].a=2; insn[1].b=0;
	insn[2].op=Obinappint; insn[2].a=1; insn[2].b=1; insn[2].c=2; insn[2].d=(1<<2);
	insn[3].op=Oloadk;     insn[3].a=2; insn[3].b=1;
	insn[4].op=Obinappint; insn[4].a=1; insn[4].b=1; insn[4].c=2; insn[4].d=(2<<2);
	insn[5].op=Oloadk;     insn[5].a=2; insn[5].b=2;
	insn[6].op=Obinappint; insn[6].a=1; insn[6].b=1; insn[6].c=2; insn[6].d=(2<<2)|3;
	insn[7].op=Oreturn;    insn[7].a=1;
	if(nvexecinit(&exec,&m,"a",arg,0,nil,0,nil,0)<0) fail("bin A init");
	if(nvexecsetframelimit(&exec,8)<0) fail("bin A framelimit");
	if(bintestrun(&exec)!=NvDone) fail("bin A did not finish");
	r=exec.result->root;
	if(!binisbin(r,&len)||len!=5) fail("bin A result");
	want[0]=0x12; want[1]=0x34; want[2]=0x56; want[3]=0xFE; want[4]=0xFF;
	if(!binbyteseq(r, want, 5)) fail("bin A bytes");
	nvexecfree(&exec);
	print("ok - binary construction (binalloc + binappint widths)\n");

	/* B. Append: build <<9>> and <<1,2,3>>; binappend -> <<9,1,2,3>>;
	 * binappbin size 2 -> <<9,1,2>>; return both as a tuple. */
	memset(&m,0,sizeof m); memset(&f,0,sizeof f); memset(insn,0,sizeof insn); memset(konst,0,sizeof konst);
	f.name="b"; f.nreg=5; f.ninsn=15; f.insn=insn;
	konst[0].kind=Kint; konst[0].ival=1;
	konst[1].kind=Kint; konst[1].ival=2;
	konst[2].kind=Kint; konst[2].ival=3;
	konst[3].kind=Kint; konst[3].ival=9;
	m.nconst=4; m.konst=konst; m.nfunc=1; m.func=&f;
	insn[0].op=Obinalloc;   insn[0].a=1;
	insn[1].op=Obinalloc;   insn[1].a=2;
	insn[2].op=Oloadk;      insn[2].a=3; insn[2].b=3;
	insn[3].op=Obinappint;  insn[3].a=1; insn[3].b=1; insn[3].c=3; insn[3].d=(1<<2);
	insn[4].op=Oloadk;      insn[4].a=3; insn[4].b=0;
	insn[5].op=Obinappint;  insn[5].a=2; insn[5].b=2; insn[5].c=3; insn[5].d=(1<<2);
	insn[6].op=Oloadk;      insn[6].a=3; insn[6].b=1;
	insn[7].op=Obinappint;  insn[7].a=2; insn[7].b=2; insn[7].c=3; insn[7].d=(1<<2);
	insn[8].op=Oloadk;      insn[8].a=3; insn[8].b=2;
	insn[9].op=Obinappint;  insn[9].a=2; insn[9].b=2; insn[9].c=3; insn[9].d=(1<<2);
	insn[10].op=Obinappend; insn[10].a=3; insn[10].b=1; insn[10].c=2;
	/* r4 := 2 (size), then r4 := r1 ++ first 2 bytes of r2 = <<9,1,2>>. */
	insn[11].op=Oloadk;     insn[11].a=4; insn[11].b=1;
	insn[12].op=Obinappbin; insn[12].a=4; insn[12].b=1; insn[12].c=2; insn[12].d=4;
	insn[13].op=Otuple;     insn[13].a=0; insn[13].b=3; insn[13].c=2;
	insn[14].op=Oreturn;    insn[14].a=0;
	if(nvexecinit(&exec,&m,"b",arg,0,nil,0,nil,0)<0) fail("bin B init");
	if(nvexecsetframelimit(&exec,8)<0) fail("bin B framelimit");
	if(bintestrun(&exec)!=NvDone) fail("bin B did not finish");
	r=exec.result->root;
	if(nvtermkind(r)!=Vtuple||nvtuplelen(r)!=2) fail("bin B shape");
	if(!binbyteseq(nvtupleelem(r,0),(uchar*)"\x09\x01\x02\x03",4)) fail("bin B append");
	if(!binbyteseq(nvtupleelem(r,1),(uchar*)"\x09\x01\x02",3)) fail("bin B appbin");
	nvexecfree(&exec);
	print("ok - binary append (binappend + binappbin)\n");

	/* C. Match success: subject <<9,97,98,99>>; bintestbinary,
	 * binintget len (width 1), binbinget size len, binend;
	 * return ${len, extracted}. Check len==3, extracted==<<97,98,99>>. */
	memset(&m,0,sizeof m); memset(&f,0,sizeof f); memset(insn,0,sizeof insn); memset(konst,0,sizeof konst);
	f.name="c"; f.nreg=5; f.ninsn=17; f.insn=insn;
	konst[0].kind=Kint; konst[0].ival=3;
	konst[1].kind=Kint; konst[1].ival=97;
	konst[2].kind=Kint; konst[2].ival=98;
	konst[3].kind=Kint; konst[3].ival=99;
	m.nconst=4; m.konst=konst; m.nfunc=1; m.func=&f;
	insn[0].op=Obinalloc;      insn[0].a=1;
	insn[1].op=Obinalloc;      insn[1].a=2;
	insn[2].op=Oloadk;         insn[2].a=3; insn[2].b=0;
	insn[3].op=Obinappint;     insn[3].a=1; insn[3].b=1; insn[3].c=3; insn[3].d=(1<<2);
	insn[4].op=Oloadk;         insn[4].a=3; insn[4].b=1;
	insn[5].op=Obinappint;     insn[5].a=1; insn[5].b=1; insn[5].c=3; insn[5].d=(1<<2);
	insn[6].op=Oloadk;         insn[6].a=3; insn[6].b=2;
	insn[7].op=Obinappint;     insn[7].a=1; insn[7].b=1; insn[7].c=3; insn[7].d=(1<<2);
	insn[8].op=Oloadk;         insn[8].a=3; insn[8].b=3;
	insn[9].op=Obinappint;     insn[9].a=1; insn[9].b=1; insn[9].c=3; insn[9].d=(1<<2);
	/* every mismatch goes to 16, which returns the subject (not a tuple) */
	insn[10].op=Obintestbinary; insn[10].a=1; insn[10].b=16;
	insn[11].op=Obinintget;   insn[11].a=3; insn[11].b=16; insn[11].c=(1<<2);
	insn[12].op=Obinbinget;   insn[12].a=4; insn[12].b=3; insn[12].c=16;
	insn[13].op=Obinend;      insn[13].a=16;
	insn[14].op=Otuple;       insn[14].a=3; insn[14].b=3; insn[14].c=2;
	insn[15].op=Oreturn;      insn[15].a=3;
	insn[16].op=Oreturn;      insn[16].a=1;
	if(nvexecinit(&exec,&m,"c",arg,0,nil,0,nil,0)<0) fail("bin C init");
	if(nvexecsetframelimit(&exec,8)<0) fail("bin C framelimit");
	if(bintestrun(&exec)!=NvDone) fail("bin C did not finish");
	r=exec.result->root;
	if(nvtermkind(r)!=Vtuple||nvtuplelen(r)!=2) fail("bin C shape");
	if(nvtermkind(nvtupleelem(r,0))!=Vint||nvtermint(nvtupleelem(r,0))!=3) fail("bin C len");
	if(!binbyteseq(nvtupleelem(r,1),(uchar*)"\x61\x62\x63",3)) fail("bin C extracted");
	nvexecfree(&exec);
	print("ok - binary match (intget + binget + end)\n");

	/* D. Mismatches: each must reach the fail target (returns `mismatch),
	 * never fault. Four sub-cases in one group. */
	{
		/*
		 * Every mismatch jumps to a two-instruction tail (loadk r1 := the
		 * 'mismatch atom; return r1). Every success path returns 'matchfail
		 * or a binary instead, so reaching 'mismatch proves the fail edge.
		 */
		NvModule m2; NvFunc f2; NvInsn i2[12]; NvConst k2[3]; NvExec e2;

		/* D1: subject is an integer. */
		memset(&m2,0,sizeof m2); memset(&f2,0,sizeof f2); memset(i2,0,sizeof i2); memset(k2,0,sizeof k2);
		f2.name="d1"; f2.nreg=2; f2.ninsn=6; f2.insn=i2;
		k2[0].kind=Katom; k2[0].text="mismatch";
		k2[1].kind=Katom; k2[1].text="matchfail";
		k2[2].kind=Kint; k2[2].ival=7;
		m2.nconst=3; m2.konst=k2; m2.nfunc=1; m2.func=&f2;
		i2[0].op=Oloadk;         i2[0].a=1; i2[0].b=2;
		i2[1].op=Obintestbinary; i2[1].a=1; i2[1].b=4;
		i2[2].op=Oloadk;         i2[2].a=1; i2[2].b=1;
		i2[3].op=Oreturn;        i2[3].a=1;
		i2[4].op=Oloadk;         i2[4].a=1; i2[4].b=0;
		i2[5].op=Oreturn;        i2[5].a=1;
		if(nvexecinit(&e2,&m2,"d1",arg,0,nil,0,nil,0)<0) fail("bin D1 init");
		if(nvexecsetframelimit(&e2,8)<0) fail("bin D1 framelimit");
		if(bintestrun(&e2)!=NvDone || !binisatom(e2.result->root,"mismatch")) fail("bin D1 mismatch");
		nvexecfree(&e2);

		/* D2: binintget width 4 on a 2-byte binary. */
		memset(&m2,0,sizeof m2); memset(&f2,0,sizeof f2); memset(i2,0,sizeof i2); memset(k2,0,sizeof k2);
		f2.name="d2"; f2.nreg=2; f2.ninsn=9; f2.insn=i2;
		k2[0].kind=Katom; k2[0].text="mismatch";
		k2[1].kind=Katom; k2[1].text="matchfail";
		k2[2].kind=Kint; k2[2].ival=1;
		m2.nconst=3; m2.konst=k2; m2.nfunc=1; m2.func=&f2;
		i2[0].op=Obinalloc;      i2[0].a=1;
		i2[1].op=Oloadk;         i2[1].a=0; i2[1].b=2;
		i2[2].op=Obinappint;     i2[2].a=1; i2[2].b=1; i2[2].c=0; i2[2].d=(1<<2);
		i2[3].op=Obinappint;     i2[3].a=1; i2[3].b=1; i2[3].c=0; i2[3].d=(1<<2);
		i2[4].op=Obintestbinary; i2[4].a=1; i2[4].b=7;
		i2[5].op=Obinintget;     i2[5].a=0; i2[5].b=7; i2[5].c=(4<<2);
		i2[6].op=Oreturn;        i2[6].a=0;
		i2[7].op=Oloadk;         i2[7].a=1; i2[7].b=0;
		i2[8].op=Oreturn;        i2[8].a=1;
		if(nvexecinit(&e2,&m2,"d2",arg,0,nil,0,nil,0)<0) fail("bin D2 init");
		if(nvexecsetframelimit(&e2,8)<0) fail("bin D2 framelimit");
		if(bintestrun(&e2)!=NvDone || !binisatom(e2.result->root,"mismatch")) fail("bin D2 mismatch");
		nvexecfree(&e2);

		/* D3: binbinget size 10 on a 3-byte binary. */
		memset(&m2,0,sizeof m2); memset(&f2,0,sizeof f2); memset(i2,0,sizeof i2); memset(k2,0,sizeof k2);
		f2.name="d3"; f2.nreg=3; f2.ninsn=11; f2.insn=i2;
		k2[0].kind=Katom; k2[0].text="mismatch";
		k2[1].kind=Katom; k2[1].text="matchfail";
		k2[2].kind=Kint; k2[2].ival=10;
		m2.nconst=3; m2.konst=k2; m2.nfunc=1; m2.func=&f2;
		i2[0].op=Obinalloc;      i2[0].a=1;
		i2[1].op=Oloadk;         i2[1].a=0; i2[1].b=2;
		i2[2].op=Obinappint;     i2[2].a=1; i2[2].b=1; i2[2].c=0; i2[2].d=(1<<2);
		i2[3].op=Obinappint;     i2[3].a=1; i2[3].b=1; i2[3].c=0; i2[3].d=(1<<2);
		i2[4].op=Obinappint;     i2[4].a=1; i2[4].b=1; i2[4].c=0; i2[4].d=(1<<2);
		i2[5].op=Obintestbinary; i2[5].a=1; i2[5].b=9;
		i2[6].op=Oloadk;         i2[6].a=2; i2[6].b=2;
		i2[7].op=Obinbinget;     i2[7].a=0; i2[7].b=2; i2[7].c=9;
		i2[8].op=Oreturn;        i2[8].a=0;
		i2[9].op=Oloadk;         i2[9].a=1; i2[9].b=0;
		i2[10].op=Oreturn;       i2[10].a=1;
		if(nvexecinit(&e2,&m2,"d3",arg,0,nil,0,nil,0)<0) fail("bin D3 init");
		if(nvexecsetframelimit(&e2,8)<0) fail("bin D3 framelimit");
		if(bintestrun(&e2)!=NvDone || !binisatom(e2.result->root,"mismatch")) fail("bin D3 mismatch");
		nvexecfree(&e2);

		/* D4: binend with a trailing byte left (consumed 2 of 3). */
		memset(&m2,0,sizeof m2); memset(&f2,0,sizeof f2); memset(i2,0,sizeof i2); memset(k2,0,sizeof k2);
		f2.name="d4"; f2.nreg=3; f2.ninsn=12; f2.insn=i2;
		k2[0].kind=Katom; k2[0].text="mismatch";
		k2[1].kind=Katom; k2[1].text="matchfail";
		k2[2].kind=Kint; k2[2].ival=2;
		m2.nconst=3; m2.konst=k2; m2.nfunc=1; m2.func=&f2;
		i2[0].op=Obinalloc;      i2[0].a=1;
		i2[1].op=Oloadk;         i2[1].a=0; i2[1].b=2;
		i2[2].op=Obinappint;     i2[2].a=1; i2[2].b=1; i2[2].c=0; i2[2].d=(1<<2);
		i2[3].op=Obinappint;     i2[3].a=1; i2[3].b=1; i2[3].c=0; i2[3].d=(1<<2);
		i2[4].op=Obinappint;     i2[4].a=1; i2[4].b=1; i2[4].c=0; i2[4].d=(1<<2);
		i2[5].op=Obintestbinary; i2[5].a=1; i2[5].b=10;
		i2[6].op=Oloadk;         i2[6].a=2; i2[6].b=2;
		i2[7].op=Obinbinget;     i2[7].a=0; i2[7].b=2; i2[7].c=10;
		i2[8].op=Obinend;        i2[8].a=10;
		i2[9].op=Oreturn;        i2[9].a=0;
		i2[10].op=Oloadk;        i2[10].a=1; i2[10].b=0;
		i2[11].op=Oreturn;       i2[11].a=1;
		if(nvexecinit(&e2,&m2,"d4",arg,0,nil,0,nil,0)<0) fail("bin D4 init");
		if(nvexecsetframelimit(&e2,8)<0) fail("bin D4 framelimit");
		if(bintestrun(&e2)!=NvDone || !binisatom(e2.result->root,"mismatch")) fail("bin D4 mismatch");
		nvexecfree(&e2);

		print("ok - binary mismatch (fail target, not fault)\n");
	}

	/* E. Faults: badarith, overflow, bad_binary (x2). */
	{
		NvModule m2; NvFunc f2; NvInsn i2[4]; NvConst k2[1]; NvExec e2;
		NvTerm arg2;

		/* E1: binappint with an atom value -> badarith. */
		memset(&m2,0,sizeof m2); memset(&f2,0,sizeof f2); memset(i2,0,sizeof i2); memset(k2,0,sizeof k2);
		f2.name="e1"; f2.nreg=3; f2.ninsn=3; f2.insn=i2;
		k2[0].kind=Katom; k2[0].text="x";
		m2.nconst=1; m2.konst=k2; m2.nfunc=1; m2.func=&f2;
		i2[0].op=Obinalloc;  i2[0].a=1;
		i2[1].op=Oloadk;     i2[1].a=2; i2[1].b=0;
		i2[2].op=Obinappint; i2[2].a=1; i2[2].b=1; i2[2].c=2; i2[2].d=(1<<2);
		arg2=nvatom("x");
		if(nvexecinit(&e2,&m2,"e1",arg2,0,nil,0,nil,0)<0) fail("bin E1 init");
		if(nvexecsetframelimit(&e2,8)<0) fail("bin E1 framelimit");
		if(bintestrun(&e2)!=NvFault || strcmp(e2.fault,"badarith")!=0) fail("bin E1 fault");
		nvexecfree(&e2);

		/* E2: binappint 300 width 1 unsigned -> overflow. */
		memset(&m2,0,sizeof m2); memset(&f2,0,sizeof f2); memset(i2,0,sizeof i2); memset(k2,0,sizeof k2);
		f2.name="e2"; f2.nreg=3; f2.ninsn=3; f2.insn=i2;
		k2[0].kind=Kint; k2[0].ival=300;
		m2.nconst=1; m2.konst=k2; m2.nfunc=1; m2.func=&f2;
		i2[0].op=Obinalloc;  i2[0].a=1;
		i2[1].op=Oloadk;     i2[1].a=2; i2[1].b=0;
		i2[2].op=Obinappint; i2[2].a=1; i2[2].b=1; i2[2].c=2; i2[2].d=(1<<2);
		if(nvexecinit(&e2,&m2,"e2",arg,0,nil,0,nil,0)<0) fail("bin E2 init");
		if(nvexecsetframelimit(&e2,8)<0) fail("bin E2 framelimit");
		if(bintestrun(&e2)!=NvFault || strcmp(e2.fault,"overflow")!=0) fail("bin E2 fault");
		nvexecfree(&e2);

		/* E3: binappbin with size -1 -> bad_binary. */
		memset(&m2,0,sizeof m2); memset(&f2,0,sizeof f2); memset(i2,0,sizeof i2); memset(k2,0,sizeof k2);
		f2.name="e3"; f2.nreg=4; f2.ninsn=5; f2.insn=i2;
		k2[0].kind=Kint; k2[0].ival=-1;
		m2.nconst=1; m2.konst=k2; m2.nfunc=1; m2.func=&f2;
		i2[0].op=Obinalloc;  i2[0].a=1;
		i2[1].op=Obinalloc;  i2[1].a=2;
		i2[2].op=Oloadk;     i2[2].a=0; i2[2].b=0;
		i2[3].op=Obinappbin; i2[3].a=1; i2[3].b=1; i2[3].c=2; i2[3].d=0;
		if(nvexecinit(&e2,&m2,"e3",arg,0,nil,0,nil,0)<0) fail("bin E3 init");
		if(nvexecsetframelimit(&e2,8)<0) fail("bin E3 framelimit");
		if(bintestrun(&e2)!=NvFault || strcmp(e2.fault,"bad_binary")!=0) fail("bin E3 fault");
		nvexecfree(&e2);

		/* E4: binintget with no preceding bintestbinary -> bad_binary. */
		memset(&m2,0,sizeof m2); memset(&f2,0,sizeof f2); memset(i2,0,sizeof i2); memset(k2,0,sizeof k2);
		f2.name="e4"; f2.nreg=2; f2.ninsn=1; f2.insn=i2;
		m2.nfunc=1; m2.func=&f2;
		i2[0].op=Obinintget; i2[0].a=1; i2[0].b=0; i2[0].c=(1<<2);
		if(nvexecinit(&e2,&m2,"e4",arg,0,nil,0,nil,0)<0) fail("bin E4 init");
		if(nvexecsetframelimit(&e2,8)<0) fail("bin E4 framelimit");
		if(bintestrun(&e2)!=NvFault || strcmp(e2.fault,"bad_binary")!=0) fail("bin E4 fault");
		nvexecfree(&e2);

		print("ok - binary faults (badarith, overflow, bad_binary)\n");
	}

	/* F. Remainder: subject <<7,8,9>>; binremget -> <<8,9>> (pos was 1
	 * after a 1-byte intget), then binremget again -> <<>>; return both. */
	memset(&m,0,sizeof m); memset(&f,0,sizeof f); memset(insn,0,sizeof insn); memset(konst,0,sizeof konst);
	f.name="f"; f.nreg=4; f.ninsn=14; f.insn=insn;
	konst[0].kind=Kint; konst[0].ival=7;
	konst[1].kind=Kint; konst[1].ival=8;
	konst[2].kind=Kint; konst[2].ival=9;
	m.nconst=3; m.konst=konst; m.nfunc=1; m.func=&f;
	insn[0].op=Obinalloc;      insn[0].a=1;
	insn[1].op=Oloadk;         insn[1].a=2; insn[1].b=0;
	insn[2].op=Obinappint;     insn[2].a=1; insn[2].b=1; insn[2].c=2; insn[2].d=(1<<2);
	insn[3].op=Oloadk;         insn[3].a=2; insn[3].b=1;
	insn[4].op=Obinappint;     insn[4].a=1; insn[4].b=1; insn[4].c=2; insn[4].d=(1<<2);
	insn[5].op=Oloadk;         insn[5].a=2; insn[5].b=2;
	insn[6].op=Obinappint;     insn[6].a=1; insn[6].b=1; insn[6].c=2; insn[6].d=(1<<2);
	/* every mismatch goes to 13, which returns the subject (not a tuple) */
	insn[7].op=Obintestbinary; insn[7].a=1; insn[7].b=13;
	insn[8].op=Obinintget;     insn[8].a=2; insn[8].b=13; insn[8].c=(1<<2);
	insn[9].op=Obinremget;     insn[9].a=2;
	insn[10].op=Obinremget;    insn[10].a=3;	/* r1 stays the subject */
	insn[11].op=Otuple;        insn[11].a=0; insn[11].b=2; insn[11].c=2;	/* ${r2, r3} */
	insn[12].op=Oreturn;       insn[12].a=0;
	insn[13].op=Oreturn;       insn[13].a=1;
	if(nvexecinit(&exec,&m,"f",arg,0,nil,0,nil,0)<0) fail("bin F init");
	if(nvexecsetframelimit(&exec,8)<0) fail("bin F framelimit");
	if(bintestrun(&exec)!=NvDone) fail("bin F did not finish");
	r=exec.result->root;
	if(nvtermkind(r)!=Vtuple||nvtuplelen(r)!=2) fail("bin F shape");
	if(!binbyteseq(nvtupleelem(r,0),(uchar*)"\x08\x09",2)) fail("bin F rem0");
	if(!binisbin(nvtupleelem(r,1),&len)||len!=0) fail("bin F rem1");
	nvexecfree(&exec);
	print("ok - binary remainder (binremget)\n");

	nvheapfree(&h);
}

/* x0 = 5; x(k+1) = ${x(k), x(k)}: d tuple objects, 2^(d+1)-1 node visits. */
static NvTerm
chain(NvHeap *h, int d)
{
	NvTerm cur, elem[2];
	int i;

	cur = nvint(nil, 5);
	for(i = 0; i < d; i++){
		elem[0] = cur;
		elem[1] = cur;
		cur = nvtuple(h, elem, 2);
		if(cur == NvNil)
			fail("work chain alloc");
	}
	return cur;
}

/*
 * D080: traversal work is charged to reductions (NvWorkunit visits per
 * reduction) and bounded per traversal by nvexecsetworklimit. The
 * argument is ${a, b}, two independently built depth-8 shared chains;
 * nvexecinit's copy unshares them (255 tuples each in the process heap)
 * but the visit count of comparing them is the same either way: 511.
 */
static void
worktests(void)
{
	NvHeap h;
	NvTerm elem[2], arg;
	NvModule m; NvFunc f; NvInsn insn[8]; NvConst konst[2];
	NvExec exec;
	int st;

	nvheapinit(&h, 0);
	elem[0] = chain(&h, 8);
	elem[1] = chain(&h, 8);
	arg = nvtuple(&h, elem, 2);
	if(arg == NvNil) fail("work arg");

	/* r1 := arg[0]; r2 := arg[1]; testeq r1 r2 -> 5; r0 := 'eq; return; 5: r0 := 'ne; return */
	memset(&m,0,sizeof m); memset(&f,0,sizeof f); memset(insn,0,sizeof insn); memset(konst,0,sizeof konst);
	konst[0].kind=Katom; konst[0].text="eq";
	konst[1].kind=Katom; konst[1].text="ne";
	f.name="w"; f.nreg=3; f.ninsn=7; f.insn=insn;
	insn[0].op=Ogetelem; insn[0].a=1; insn[0].b=0; insn[0].c=0;
	insn[1].op=Ogetelem; insn[1].a=2; insn[1].b=0; insn[1].c=1;
	insn[2].op=Otesteq;  insn[2].a=1; insn[2].b=2; insn[2].c=5;
	insn[3].op=Oloadk;   insn[3].a=0; insn[3].b=0;
	insn[4].op=Oreturn;  insn[4].a=0;
	insn[5].op=Oloadk;   insn[5].a=0; insn[5].b=1;
	insn[6].op=Oreturn;  insn[6].a=0;
	m.nconst=2; m.konst=konst; m.nfunc=1; m.func=&f;

	/* 1. Charging: one 511-visit testeq ends a 10-reduction quantum. */
	if(nvexecinit(&exec,&m,"w",arg,0,nil,0,nil,0)<0) fail("work 1 init");
	if(exec.work.count!=0) fail("work 1: host-initiated argument copy was charged");
	st = nvexecrun(&exec, 10);
	if(st!=NvYield) fail("work 1: expensive testeq did not end the quantum");
	/* getelem, getelem, testeq = 3; 511 visits = 63 reductions, remainder 7 */
	if(exec.reductions!=66 || exec.work.count!=7) fail("work 1: charge accounting");
	st = nvexecrun(&exec, 10);
	if(st!=NvDone || !binisatom(exec.result->root,"eq")) fail("work 1: result");
	if(exec.reductions!=68) fail("work 1: total reductions");
	nvexecfree(&exec);
	print("ok - traversal work is charged as reductions and ends the quantum\n");

	/* 2. Ceiling on testeq: 100 visits allowed, 511 needed -> system_limit. */
	if(nvexecinit(&exec,&m,"w",arg,0,nil,0,nil,0)<0) fail("work 2 init");
	nvexecsetworklimit(&exec, 100);
	st = nvexecrun(&exec, 1000);
	if(st!=NvFault || strcmp(exec.fault,"system_limit")!=0) fail("work 2: ceiling did not fault system_limit");
	nvexecfree(&exec);

	/* 3. The ceiling is exact: 511 visits pass at 511, fault at 510. */
	if(nvexecinit(&exec,&m,"w",arg,0,nil,0,nil,0)<0) fail("work 3a init");
	nvexecsetworklimit(&exec, 511);
	if(nvexecrun(&exec,1000)!=NvDone || !binisatom(exec.result->root,"eq")) fail("work 3a: 511 visits under a 511 ceiling");
	nvexecfree(&exec);
	if(nvexecinit(&exec,&m,"w",arg,0,nil,0,nil,0)<0) fail("work 3b init");
	nvexecsetworklimit(&exec, 510);
	if(nvexecrun(&exec,1000)!=NvFault || strcmp(exec.fault,"system_limit")!=0) fail("work 3b: 511 visits over a 510 ceiling");
	nvexecfree(&exec);
	print("ok - work ceiling faults system_limit at exactly max+1 visits\n");

	/* Refusing an equality traversal must reject both == and != guards. */
	for(insn[2].op=Oguardeq; insn[2].op<=Oguardne; insn[2].op++){
		if(nvexecinit(&exec,&m,"w",arg,0,nil,0,nil,0)<0) fail("guard equality init");
		nvexecsetworklimit(&exec, 100);
		if(nvexecrun(&exec,1000)!=NvDone || !binisatom(exec.result->root,"ne") ||
		   exec.reductions < 5+100/NvWorkunit)
			fail("guard equality ceiling or work charge");
		nvexecfree(&exec);
	}
	/* 4. The root return copy is counted and bounded too. */
	memset(&m,0,sizeof m); memset(&f,0,sizeof f); memset(insn,0,sizeof insn);
	f.name="ret"; f.nreg=2; f.ninsn=2; f.insn=insn;
	insn[0].op=Ogetelem; insn[0].a=1; insn[0].b=0; insn[0].c=0;
	insn[1].op=Oreturn;  insn[1].a=1;
	m.nfunc=1; m.func=&f;
	if(nvexecinit(&exec,&m,"ret",arg,0,nil,0,nil,0)<0) fail("work 4a init");
	nvexecsetworklimit(&exec, 100);
	if(nvexecrun(&exec,1000)!=NvFault || strcmp(exec.fault,"system_limit")!=0) fail("work 4a: return copy over the ceiling");
	if(exec.result!=nil) fail("work 4a: refused copy left a result");
	nvexecfree(&exec);
	if(nvexecinit(&exec,&m,"ret",arg,0,nil,0,nil,0)<0) fail("work 4b init");
	nvexecsetworklimit(&exec, 1000);
	if(nvexecrun(&exec,1000)!=NvDone || nvtermkind(exec.result->root)!=Vtuple) fail("work 4b: return copy under the ceiling");
	nvexecfree(&exec);
	print("ok - root return copy is bounded by the work ceiling\n");

	nvheapfree(&h);
}

/* A successful comparison and branch may straddle a scheduler quantum. */
static void
branchquanta(NvTerm arg, int op)
{
	NvInsn code[] = {
		{Oloadk, 1, 0}, {Oloadk, 2, 1}, {Otestlt, 1, 2, 4},
		{Oreturn, 1}, {Oreturn, 2},
	};
	NvConst k[2];
	NvFunc f;
	NvModule m;
	NvExec e;
	int i;

	memset(k, 0, sizeof k);
	k[0].kind = k[1].kind = Kint;
	memset(&f, 0, sizeof f);
	code[2].op = op;
	f.name = "branch";
	f.nreg = 3;
	f.ninsn = nelem(code);
	f.insn = code;
	m.nconst = nelem(k);
	m.konst = k;
	m.nfunc = 1;
	m.func = &f;
	for(i = 0; i < 2; i++){
		k[0].ival = i == 0 ? -2 : 7;
		k[1].ival = i == 0 ? 7 : -2;
		if(nvexecinit(&e, &m, "branch", arg, 0, nil, 0, nil, 0) < 0)
			fail("branch init");
		if(nvexecrun(&e, 3) != NvYield || e.reductions != 3 ||
		   nvexecrun(&e, 0) != NvYield || e.reductions != 3)
			fail("branch compare quantum");
		if(nvexecrun(&e, 1) != NvYield || e.reductions != 4)
			fail("branch charge quantum");
		if(nvexecrun(&e, 1) != NvDone || e.reductions != 5 ||
		   e.result == nil || nvtermint(e.result->root) != -2)
			fail("branch resume");
		nvexecfree(&e);
	}
	code[2].a = 0; /* The entry argument is a tuple. */
	if(nvexecinit(&e, &m, "branch", arg, 0, nil, 0, nil, 0) < 0)
		fail("branch fault init");
	if(op == Oguardlt){
		if(nvexecrun(&e, 3) != NvYield || e.reductions != 3 ||
		   nvexecrun(&e, 1) != NvDone || e.reductions != 4 ||
		   nvtermint(e.result->root) != k[1].ival)
			fail("guard order fault charge");
	}else if(nvexecrun(&e, 5) != NvFault || e.reductions != 3 || strcmp(e.fault, "badarith") != 0)
		fail("branch fault charge");
	nvexecfree(&e);
	print("ok - numeric branches preserve split quanta and fault cost\n");
}

/* Compare scheduler-visible equality costs with the ordinary (traced)
 * executor. Both outcomes occur in a loop that crosses work-unit boundaries. */
static void
equalityquanta(NvTerm arg, int op)
{
	NvInsn code[] = {
		{Oloadk,1,0}, {Oloadk,2,1}, {Oloadk,3,2}, {Osub,1,1,2},
		{Otesteq,1,3,6}, {Oreturn,1}, {Ojump,3},
	};
	NvConst k[3];
	NvFunc f = {"eqloop",4,nelem(code),code};
	NvModule m = {nelem(k),k,1,&f};
	NvExec fast, slow;
	int q, st;

	memset(k,0,sizeof k);
	code[4].op=op;
	if(op==Oguardne){
		code[5]=(NvInsn){Ojump,3,0,0,0};
		code[6]=(NvInsn){Oreturn,1,0,0,0};
	}
	k[0].ival=77;
	k[1].ival=1;
	for(q=1;q<=24;q++){
		if(nvexecinit(&fast,&m,"eqloop",arg,0,nil,0,nil,0)<0 ||
		   nvexecinit(&slow,&m,"eqloop",arg,0,nil,1,nil,0)<0)
			fail("eq quantum init");
		do{
			st=nvexecrun(&fast,q);
			if(st!=nvexecrun(&slow,q) || fast.reductions!=slow.reductions ||
			   fast.work.count!=slow.work.count || fast.stack[NvFramepc]!=slow.stack[NvFramepc])
				fail("eq quantum divergence");
		}while(st==NvYield);
		if(st!=NvDone || nvtermint(fast.result->root)!=0)
			fail("eq quantum result");
		nvexecfree(&fast);
		nvexecfree(&slow);
	}
	print("ok - immediate equality preserves visits and quantum boundaries\n");
}

/* A permuted register layout, with yield-by-yield comparison against the
 * existing interpreter, including scratch registers used by GC. */
/* Observe collection requests before the inline collector consumes them. */
#undef nvexecrun
static void
looporacle(void)
{
	NvInsn code[] = {
		{Oloadk,3,0}, {Oloadk,1,1}, {Oloadk,4,2}, {Oloadk,2,3}, {Oloadk,5,4},
		{Otestgt,3,1,7}, {Oreturn,4},
		{Oadd,8,3,2}, {Omul,6,3,3}, {Orem,6,6,5}, {Oadd,4,4,6},
		{Omove,3,8}, {Orecur,5,5}
	};
	NvConst k[5];
	NvFunc f = {"work", 9, nelem(code), code};
	NvModule m = {nelem(k), k, 1, &f};
	NvHeap heap;
	NvTerm arg;
	NvExec a,b;
	int q, scenario, st, j;
	int mulresume, remresume, collections;
	uvlong before;
	char err[128];

	mulresume = remresume = collections = 0;
	memset(k,0,sizeof k);
	nvheapinit(&heap,0);
	arg = nvtuple(&heap,nil,0);
	for(scenario=0; scenario<9; scenario++){
		k[0].ival = scenario == 2 ? 1518500240LL : -8;
		k[1].ival = k[0].ival+70;
		k[2].ival = scenario == 1 ? NvMaxsmall-35 : 0;
		k[3].ival = 1;
		k[4].ival = scenario == 3 ? 0 : 11;
		if(scenario == 4){
			k[2].ival = 0x7fffffffffffffffLL-10;
		}
		if(scenario == 5)
			code[8].op = Oadd;
		if(scenario >= 6){
			/* sum(i+1,n,acc+i), using the same permuted register roles. */
			if(scenario == 6){
				code[8] = code[10]; code[8].c = 3;
				code[9] = code[11]; code[10] = code[12];
			}
			f.ninsn = 11;
			if(scenario == 7)
				k[2].ival = NvMaxsmall-80;
			if(scenario == 8)
				k[3].ival = 2;
		}
		if(nvverify(&m,err,sizeof err)<0 || f.loop.cost != (scenario >= 6 ? 6 : scenario == 5 ? 0 : 8))
			fail("loop recognition");
		for(q=1;q<=32;q++){
			/* Tracing forces the reference through one-opcode dispatch. */
			if(nvexecinit(&a,&m,"work",arg,0,nil,1,err,sizeof err)<0 ||
			   nvexecinit(&b,&m,"work",arg,0,nil,0,err,sizeof err)<0)
				fail("loop oracle init");
			b.countedloops = 1;
			a.gcstress = b.gcstress = 1;
			do{
				before = b.reductions;
				st = nvexecrun(&a,q);
				if(st != nvexecrun(&b,q) || a.reductions != b.reductions ||
				   b.reductions-before > (uvlong)q || a.work.count != b.work.count ||
				   a.gcpending != b.gcpending || a.gcretry != b.gcretry || a.gcneed != b.gcneed ||
				   a.branchpending != b.branchpending || a.sp != b.sp ||
				   a.fp != b.fp || a.stack[NvFramepc] != b.stack[NvFramepc])
					fail("loop quantum state");
				for(j=NvFramehdr;j<a.sp;j++)
					if(a.stack[j] != b.stack[j] && nvtermequal(a.stack[j],b.stack[j]) != 1)
						fail("loop register divergence");
				if(st == NvYield && scenario == 0){
					mulresume += b.stack[NvFramepc] == 8;
					remresume += b.stack[NvFramepc] == 9;
				}
				if(st == NvCollect){
					collections++;
					nvexecgc(&a);
					nvexecgc(&b);
				}
			}while(st == NvYield || st == NvCollect);
			if(st == NvDone){
				if(nvtermequal(a.result->root,b.result->root) != 1)
					fail("loop result");
			}else if(st != NvFault || strcmp(a.fault,b.fault) != 0)
				fail("loop fault");
			nvexecfree(&a);
			nvexecfree(&b);
		}
	}
	if(mulresume == 0 || remresume == 0 || collections == 0)
		fail("loop oracle missed resumption or collection");
	nvheapfree(&heap);
	print("ok - counted loop registers, PC, reductions and faults across quanta 1..32\n");
	print("ok - resumed multiply and remainder match traced dispatch with forced collection\n");
}

/* The backward jump enters smallrun at mul. Its destination aliases
 * the left operand, so fallback must leave both inputs intact. */
static void
mulquanta(NvTerm arg)
{
	NvInsn code[] = {
		{Ojump,3}, {Omul,1,1,2}, {Oreturn,1},
		{Oloadk,1,0}, {Oloadk,2,1}, {Ojump,1},
	};
	NvConst k[2];
	NvFunc f = {"product",3,nelem(code),code};
	NvModule m = {nelem(k),k,1,&f};
	struct {
		vlong a, b, want;
		int overflow;
	} cases[] = {
		{4096, 2654435761LL, 10872568877056LL},
		{-2654435761LL, 3, -7963307283LL},
		{-3, -2654435761LL, 7963307283LL},
		{NvMaxsmall, 0, 0},
		{2147483647, -2, -4294967294LL},
		{1, NvMaxsmall, NvMaxsmall},
		{NvMinsmall, 1, NvMinsmall},
		{NvMinsmall, -1, NvMaxsmall+1},
		{NvMinsmall, 4, (vlong)0x8000000000000000ULL},
		{NvMaxsmall+1, 2, 1LL<<62},
		{NvMinsmall, -4, 0, 1},
		{5, NvMinsmall, 0, 1},
		{1LL<<32, 1LL<<32, 0, 1}, /* wrapped low half is zero */
	};
	NvExec e;
	char err[128];
	uvlong used;
	int i, q, st;

	memset(k, 0, sizeof k);
	if(nvverify(&m,err,sizeof err)<0)
		fail("multiply module");
	for(i=0; i<nelem(cases); i++){
		k[0].ival = cases[i].a;
		k[1].ival = cases[i].b;
		for(q=1; q<=6; q++){
			if(nvexecinit(&e,&m,"product",arg,0,nil,0,err,sizeof err)<0)
				fail("multiply init");
			e.gcstress = 1;
			used = 0;
			do{
				st = nvexecruninline(&e,q);
				used += q;
				if(st==NvYield && (used>=6 || e.reductions!=used))
					fail("multiply grant");
				if(st==NvYield && used==5 &&
				   (cases[i].overflow || e.stack[NvFramepc]!=2 ||
				    nvtermint(e.stack[NvFramehdr+1])!=cases[i].want))
					fail("multiply slice boundary");
			}while(st==NvYield);
			if(cases[i].overflow){
				if(st!=NvFault || e.reductions!=5 || strcmp(e.fault,"overflow")!=0)
					fail("multiply overflow");
			}else if(st!=NvDone || e.reductions!=6 || nvtermkind(e.result->root)!=Vint ||
			         nvtermint(e.result->root)!=cases[i].want)
				fail("multiply result");
			nvexecfree(&e);
		}
	}
	print("ok - wide multiply, boxed results, overflow and quanta 1..6\n");
}

/* Compare the VM at each handoff, including the allocating slow path. */
static void
searchtrial(NvModule *m, NvTerm arg, uvlong q, int visits, int atheader, vlong want, char *why)
{
	NvExec fast, ref;
	int j, st;

	if(nvexecinit(&fast,m,"search",arg,0,nil,0,nil,0)<0 ||
	   nvexecinit(&ref,m,"search",arg,0,nil,1,nil,0)<0)
		fail("search oracle init");
	fast.countedloops = 1;
	fast.gcstress = ref.gcstress = 1;
	if(atheader){
		/* Execute the four setup loads before varying the remaining budget. */
		if(nvexecruninline(&fast,4)!=NvYield || nvexecruninline(&ref,4)!=NvYield ||
		   fast.stack[NvFramepc]!=4 || ref.stack[NvFramepc]!=4)
			fail("divisor header setup");
	}
	fast.work.count = ref.work.count = visits;
	do{
		st = nvexecrun(&fast,q);
		if(st!=nvexecrun(&ref,q) || fast.reductions!=ref.reductions ||
		   fast.work.count!=ref.work.count || fast.branchpending!=ref.branchpending ||
		   fast.gcpending!=ref.gcpending || fast.gcretry!=ref.gcretry || fast.gcneed!=ref.gcneed ||
		   fast.fp!=ref.fp || fast.sp!=ref.sp || fast.stack[NvFramepc]!=ref.stack[NvFramepc])
			fail("search yield divergence");
		for(j=NvFramehdr; j<fast.sp; j++)
			if(fast.stack[j]!=ref.stack[j] && nvtermequal(fast.stack[j],ref.stack[j])!=1)
				fail("search register divergence");
		if(st==NvCollect){
			nvexecgc(&fast);
			nvexecgc(&ref);
		}
	}while(st==NvYield || st==NvCollect);
	if(st==NvDone){
		if(why!=nil || nvtermequal(fast.result->root,ref.result->root)!=1 ||
		   (want>=0 && nvtermint(fast.result->root)!=want))
			fail("search result");
	}else if(st!=NvFault || want>=0 || strcmp(fast.fault,ref.fault)!=0 ||
	         (why!=nil && strcmp(fast.fault,why)!=0))
		fail("search fault");
	nvexecfree(&fast);
	nvexecfree(&ref);
}

/* Compare every yield with the general, instruction-at-a-time executor.
 * Return scratch values on side exits so materialization is observable. */
static void
searchoracle(NvTerm arg)
{
	NvInsn divisor[] = {
		{Oloadk,3,0}, {Oloadk,2,1}, {Oloadk,1,2}, {Oloadk,4,3},
		{Omul,5,3,3}, {Otestgt,5,2,7}, {Oreturn,5},
		{Orem,6,2,3}, {Otesteq,6,1,10}, {Oreturn,6},
		{Oadd,3,3,4}, {Orecur,4,4}
	};
	NvInsn square[] = {
		{Oloadk,3,0}, {Oloadk,2,1}, {Oloadk,1,2}, {Oloadk,4,3},
		{Otestgt,3,2,6}, {Oreturn,3}, {Omul,5,3,3},
		{Otestge,5,1,9}, {Oreturn,5}, {Oadd,3,3,4}, {Orecur,4,4}
	};
	NvConst k[4];
	NvFunc f = {"search",7};
	NvModule m = {nelem(k),k,1,&f};
	struct {
		vlong first, limit, criterion, result;
		char *fault;
	} edges[] = {
		{2, 1009, 0, 1024, nil},	/* prime, exits with 32 squared */
		{2, 67, 3, 4, nil},	/* odd limit, match at an even divisor */
		{2, 79, 2, 7, nil},	/* odd limit, match at an odd divisor */
		{2, 70, 2, 4, nil},	/* even limit, match at an even divisor */
		{2, 82, 1, 3, nil},	/* even limit, match at an odd divisor */
		{0, 1009, 0, -1, "divide_by_zero"},
		{NvMaxsmall+1, 1009, 0, -1, "overflow"},
	};
	uvlong large[] = {56, 57, 58, 1000, ~0ULL/NvWorkunit, ~0ULL/NvWorkunit+1, ~0ULL};
	int kind, scenario, q, j, v;
	char err[128];

	for(kind=LoopDivisorSearch; kind<=LoopSquareSearch; kind++){
		f.insn = kind == LoopDivisorSearch ? divisor : square;
		f.ninsn = kind == LoopDivisorSearch ? nelem(divisor) : nelem(square);
		for(scenario=0; scenario<8; scenario++){
			memset(k,0,sizeof k);
			k[0].ival = 2;
			k[1].ival = 1009;
			k[2].ival = kind == LoopDivisorSearch ? 0 : 100000;
			k[3].ival = 1;
			switch(scenario){
			case 1: k[1].ival = 899; k[2].ival = kind == LoopDivisorSearch ? 0 : 1000000; break;
			case 2: k[3].ival = 2; break;
			case 3: k[0].ival = -1; k[2].ival = 3; break;
			case 4: k[0].ival = 1518500247LL; k[1].ival = k[2].ival = NvMaxsmall; break;
			case 5: k[0].ival = 3; k[1].ival = NvMaxsmall+1; k[2].ival = 0; break;
			case 6: k[2].kind = Kfloat; k[2].ival = 0x4050000000000000LL; break;
			case 7: k[2].ival = 3; break;
			}
			if(nvverify(&m,err,sizeof err)<0 || f.loop.kind!=kind || f.loop.cost!=7)
				fail("search recognition");
			for(q=1; q<=32; q++)
				searchtrial(&m,arg,q,q%NvWorkunit,0,-1,nil);
		}
		if(kind == LoopDivisorSearch){
			/* Expose the divisor itself at a matching remainder. */
			divisor[9].a = 3;
			for(scenario=0; scenario<nelem(edges); scenario++){
				memset(k,0,sizeof k);
				k[0].ival = edges[scenario].first;
				k[1].ival = edges[scenario].limit;
				k[2].ival = edges[scenario].criterion;
				k[3].ival = 1;
				if(nvverify(&m,err,sizeof err)<0 || f.loop.kind!=kind || f.loop.cost!=7)
					fail("divisor edge recognition");
				for(v=0; v<NvWorkunit; v++){
					for(q=1; q<=32; q++)
						searchtrial(&m,arg,q,v,1,edges[scenario].result,edges[scenario].fault);
					/* This prime has enough successful steps for several visit charges. */
					if(scenario==0)
						for(j=0; j<nelem(large); j++)
							searchtrial(&m,arg,large[j],v,1,edges[scenario].result,nil);
				}
			}
		}
		/* Clobbering the retained limit in the predicate is legal bytecode,
		 * but its next iteration no longer has an invariant limit. */
		j = kind == LoopDivisorSearch ? 7 : 6;
		f.insn[j].a = f.insn[j+1].a = 2;
		if(kind == LoopDivisorSearch)
			divisor[9].a = 2;
		else
			square[8].a = 2;
		if(nvverify(&m,err,sizeof err)<0 || f.loop.cost!=0)
			fail("search alias accepted");
	}
	print("ok - early exits preserve registers, faults, visits and reductions at quanta 1..32\n");
	print("ok - divisor match parity and each incoming visit remainder at quantum boundaries\n");
}
#define nvexecrun nvexecruninline


void
main(void)
{
	NvModule m;
	NvFunc f;
	NvInsn insn[3];
	NvConst konst[1];
	NvHeap h;
	NvTerm arg;
	NvExec exec;
	char err[128];
	int i, state;

	looporacle();
	/*
	 * A small host-owned heap for the (trivial, shared) argument tuple.
	 * nvexecinit copies arg into each exec's own process heap, so one
	 * host heap and one built term safely serve every test below; it is
	 * freed once at the very end.
	 */
	nvheapinit(&h, 0);
	arg = nvtuple(&h, nil, 0);

	memset(&m,0,sizeof m); memset(&f,0,sizeof f); memset(insn,0,sizeof insn);
	f.name="loop"; f.nreg=1; f.ninsn=1; f.insn=insn; insn[0].op=Ojump; insn[0].a=0;
	m.nfunc=1; m.func=&f;
	if(nvexecinit(&exec,&m,"loop",arg,0,nil,0,err,sizeof err)<0) fail("loop init");
	for(i=0;i<1000;i++) if(nvexecrun(&exec,1)!=NvYield) fail("loop did not yield");
	if(exec.reductions!=1000 || exec.fault[0]!=0) fail("yield accounting");
	nvexecfree(&exec);
	print("ok - reduction exhaustion yields without fault\n");

	memset(&m,0,sizeof m); memset(&f,0,sizeof f); memset(insn,0,sizeof insn); memset(konst,0,sizeof konst);
	konst[0].kind=Kfunc; konst[0].text="recurse";
	f.name="recurse"; f.nreg=2; f.ninsn=2; f.insn=insn;
	insn[0].op=Ocall; insn[0].a=1; insn[0].b=0; insn[0].c=0;
	insn[1].op=Oreturn; insn[1].a=1;
	m.nconst=1; m.konst=konst; m.nfunc=1; m.func=&f;
	if(nvexecinit(&exec,&m,"recurse",arg,0,nil,0,err,sizeof err)<0 || nvexecsetframelimit(&exec,4)<0) fail("recursive init");
	if(nvexecrun(&exec,16)!=NvFault || strcmp(exec.fault,"system_limit")!=0 || exec.nframe!=4) fail("call depth limit");
	nvexecfree(&exec);
	print("ok - call depth exhaustion faults offending execution\n");

	/*
	 * D061: construction no longer traverses, so Otuple can nest a tuple
	 * arbitrarily deep without faulting -- the old version of this test,
	 * which expected Otuple itself to fault at depth 256, no longer
	 * applies. The NvMaxtermdepth ceiling instead lives at the
	 * traversals that must recurse: nvfragcopy (which Oreturn uses to
	 * hand the root result to its caller), nvtermequal, and nvtermprint.
	 * This test rebuilds the old "grow" loop -- Otuple nests one level
	 * (register 1 := ${register 0}), Otailcall restarts the same
	 * function at pc 0 with register 0 := register 1 (D065) -- and
	 * proves the new boundary instead: run it long enough to nest a
	 * value deeper than NvMaxtermdepth, then turn the tail call into a
	 * return of that too-deep value and confirm *that* faults
	 * system_limit.
	 *
	 * Nothing here ever finishes normally on its own (grow only ever
	 * tail-calls itself), so it is driven with an exact quantum and then
	 * patched in place: the module's own instruction array is read live
	 * by nvexecrun on every dispatch, so overwriting insn[1] after the
	 * quantum changes what the *next* dispatch does.
	 *
	 * A whole number of grow iterations always leaves pc back at 0 (the
	 * Otuple slot), never at 1, because Otailcall resets pc to 0 on
	 * every iteration; only an odd reduction count -- a whole number of
	 * iterations plus one further lone Otuple dispatch -- leaves pc at 1
	 * with register 1 already holding the freshly nested value. Running
	 * NvMaxtermdepth+1 complete iterations plus that one extra Otuple
	 * dispatch is 2*(NvMaxtermdepth+2)-1 reductions (one short of the
	 * naive "2*(NvMaxtermdepth+2)" full-iteration figure) and nests the
	 * value to depth NvMaxtermdepth+3 -- comfortably past the ceiling.
	 */
	memset(&m,0,sizeof m); memset(&f,0,sizeof f); memset(insn,0,sizeof insn); memset(konst,0,sizeof konst);
	konst[0].kind=Kfunc; konst[0].text="grow";
	f.name="grow"; f.nreg=2; f.ninsn=2; f.insn=insn;
	insn[0].op=Otuple; insn[0].a=1; insn[0].b=0; insn[0].c=1;
	insn[1].op=Otailcall; insn[1].a=0; insn[1].b=1;
	m.nconst=1; m.konst=konst; m.nfunc=1; m.func=&f;
	if(nvexecinit(&exec,&m,"grow",arg,0,nil,0,err,sizeof err)<0) fail("term-limit init");
	if(nvexecrun(&exec,2*(NvMaxtermdepth+2)-1)!=NvYield) fail("term-limit growth did not yield");
	insn[1].op=Oreturn; insn[1].a=1; insn[1].b=0; insn[1].c=0;
	if(nvexecrun(&exec,1)!=NvFault || strcmp(exec.fault,"system_limit")!=0) fail("term depth fault reason");
	if(exec.result!=nil) fail("refused root return copy left a result");
	nvexecfree(&exec);
	print("ok - term depth is enforced at the return boundary, not construction\n");

	/*
	 * R3 ownership transition 3f, the other half: `exit reason` copies its
	 * reason out through the same nvfragcopy boundary as the root return.
	 * Same growth, same patch, but into Oexit: the copy must be refused
	 * with system_limit and must leave exitreason nil, so a failed exit
	 * transfer neither leaks a half-built fragment nor reports a reason
	 * that was never fully copied.
	 */
	insn[1].op=Otailcall; insn[1].a=0; insn[1].b=1; insn[1].c=0;
	if(nvexecinit(&exec,&m,"grow",arg,0,nil,0,err,sizeof err)<0) fail("exit-depth init");
	if(nvexecrun(&exec,2*(NvMaxtermdepth+2)-1)!=NvYield) fail("exit-depth growth did not yield");
	insn[1].op=Oexit; insn[1].a=1; insn[1].b=0; insn[1].c=0;
	if(nvexecrun(&exec,1)!=NvFault || strcmp(exec.fault,"system_limit")!=0) fail("exit depth fault reason");
	if(exec.exitreason!=nil) fail("refused exit reason copy left a reason");
	nvexecfree(&exec);
	print("ok - term depth is enforced at the exit boundary too\n");

	memset(&m,0,sizeof m); memset(&f,0,sizeof f); memset(insn,0,sizeof insn); memset(konst,0,sizeof konst);
	konst[0].kind=Kint; konst[0].ival=42;
	f.name="main"; f.nreg=2; f.ninsn=3; f.insn=insn;
	insn[0].op=Onop; insn[1].op=Oloadk; insn[1].a=1; insn[1].b=0; insn[2].op=Oreturn; insn[2].a=1;
	m.nconst=1; m.konst=konst; m.nfunc=1; m.func=&f;
	if(nvexecinit(&exec,&m,"main",arg,0,nil,0,err,sizeof err)<0) fail("finite init");
	state=NvYield;
	for(i=0;i<3 && state==NvYield;i++) state=nvexecrun(&exec,1);
	if(state!=NvDone || exec.result==nil || nvtermkind(exec.result->root)!=Vint || nvtermint(exec.result->root)!=42 || exec.reductions!=3)
		fail("finite resume result");
	print("ok - execution resumes across quanta\n");
	/* nvexecfree owns and frees exec.result since we never took it. */
	nvexecfree(&exec);
	branchquanta(arg, Otestlt);
	branchquanta(arg, Oguardlt);
	equalityquanta(arg, Otesteq);
	equalityquanta(arg, Oguardeq);
	equalityquanta(arg, Oguardne);
	mulquanta(arg);
	searchoracle(arg);
	frameoracle(arg);
	applyoracle(arg);
	pairoracle(arg);
	byteatslice();
	bintests();
	worktests();
	nvheapfree(&h);
	print("all resumable execution tests passed\n");
	exits(nil);
}
