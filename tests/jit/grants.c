#include <u.h>
#include <libc.h>
#include <bio.h>
#include "nvbc.h"
#include "nvvm.h"
#include "nvexec.h"
#include "nvavljit.h"
#include "nvproc.h"
#include "nvsched.h"

// Compare all live frames after each grant, including incomplete iterations.
void
compare(NvExec *a, NvExec *b, int q)
{
	NvTerm *x, *y;
	ulong fp;
	int n, i;

	if(a->state != b->state || a->reductions != b->reductions ||
	   a->work.count != b->work.count || a->branchpending != b->branchpending ||
	   a->nframe != b->nframe || a->sp != b->sp || a->fp != b->fp ||
	   a->guardfail != b->guardfail || a->binpos != b->binpos || a->binsubj != b->binsubj)
		sysfatal("executor state mismatch at grant %d, reductions %llud/%llud", q,a->reductions,b->reductions);
	for(fp=a->fp; fp!=NvNoframe; fp=(ulong)x[NvFramecaller]){
		x=a->stack+fp;
		y=b->stack+fp;
		if(memcmp(x,y,NvFramehdr*sizeof *x)!=0)
			sysfatal("frame header at grant %d",q);
		n=a->module->func[x[NvFramefunc]].nreg;
		for(i=NvFramehdr;i<NvFramehdr+n;i++)
			if(x[i]!=y[i] && nvtermequal(x[i],y[i])!=1)
				sysfatal("register at grant %d",q);
	}
}

// Interleave two different headers on one scheduler or rotate them after each slice. At each actual yield,
// step the interpreter by exactly the work committed by the JIT and compare
// every frame, including the uncharged fractional work and the next PC.
static void
slices(NvModule *m, NvTerm arg, int migrate)
{
	static char *name[] = {"slice_points", "slice_wide"};
	static NvSched sc[2];
	NvExec ref[2], jit[2], *a, *b;
	int i, pass, turn, q, retry, state, done, overlap, tiny, collected;
	int paused[2];
	uvlong start, used;
	char err[128];

	sc[1].index = 1;
	collected = overlap = tiny = 0;
	for(pass=0; pass<5; pass++){
		for(i=0; i<2; i++){
			a = &ref[i];
			b = &jit[i];
			if(nvexecinit(a,m,name[i],arg,0,nil,0,err,sizeof err)<0 ||
			   nvexecinit(b,m,name[i],arg,0,nil,0,err,sizeof err)<0)
				sysfatal("slice init: %s", err);
			a->traceon = 1;
			b->countedloops = 1;
			a->work.count = b->work.count = (i+pass)%NvWorkunit;
			paused[i] = 0;
		}
		done = 0;
		for(turn=0; done<2; turn++){
			if(turn > 5000)
				sysfatal("stalled slices");
			i = turn%2;
			a = &ref[i];
			b = &jit[i];
			if(b->state == NvDone)
				continue;
			retry = b->loopresume;
			q = retry && pass==1 ? 1 : 127;
			b->sched = &sc[migrate ? (turn/2)%2 : 0];
			b->traceon = retry && pass==2;
			b->gcstress = retry && pass==3;
			b->countedloops = !(retry && pass==4);
			start = b->reductions;
			if(retry && (nvexecrun(b,0)!=NvYield || b->loopresume!=retry ||
			   b->reductions!=start))
				sysfatal("zero grant consumed a continuation");
			state = nvexecruninline(b,q);
			b->sched = nil;
			used = b->reductions-start;
			if(!used || used>q || (state!=NvYield && state!=NvDone))
				sysfatal("invalid slice %s: %llud of %d, state %d", name[i],used,q,state);
			if(retry && pass && b->loopresume)
				sysfatal("stale continuation after fallback");
			if(retry && q==1)
				tiny++;
			if(nvexecruninline(a,used)!=state)
				sysfatal("slice event mismatch");
			compare(a,b,q);
			if(state==NvDone){
				if(b->loopresume || nvtermequal(a->result->root,b->result->root)!=1)
					sysfatal("slice result mismatch");
				done++;
			}else if(b->loopresume){
				paused[i]++;
				if(jit[1-i].loopresume)
					overlap++;
				if(nvexeccollect(a,0)<0 || nvexeccollect(b,0)<0)
					sysfatal("suspended collection");
				compare(a,b,q);
				collected++;
			}
		}
		for(i=0; i<2; i++){
			if(!paused[i])
				sysfatal("no pause in %s, pass %d", name[i],pass);
			nvexecfree(&ref[i]);
			nvexecfree(&jit[i]);
		}
	}
	if(!overlap || !tiny)
		sysfatal("no overlapping pauses or single-step retries");
	print("ok - JIT slices: %d overlapping pauses, %d collections, %d tiny retries\n",
		overlap,collected,tiny);
}

// Stop at the second wide call after the first recur has cleared R0.
// Give the warmed JIT the exact grant in one go. Move every root before
// dispatching the call, then collect the real caller and child together.
static void
armstop(NvExec *a, NvExec *b)
{
	NvFunc *f;
	NvTerm *frame;
	int i, seen;

	seen = 0;
	for(i=0; i<2000; i++){
		frame = a->stack+a->fp;
		f = a->module->func+frame[NvFramefunc];
		if(strcmp(f->name,"tally")==0 && f->insn[frame[NvFramepc]].op==Ocallregs &&
		   ++seen==2)
			break;
		if(nvexecruninline(a,1)!=NvYield)
			sysfatal("no second match call");
	}
	if(i==2000 || nvexecruninline(b,a->reductions)!=NvYield)
		sysfatal("match call grant");
	for(i=0; i<2; i++){
		compare(a,b,a->reductions);
		if(nvexeccollect(a,0)<0 || nvexeccollect(b,0)<0)
			sysfatal("match call GC");
		compare(a,b,a->reductions);
		if(i==0 && (nvexecruninline(a,1)!=NvYield || nvexecruninline(b,1)!=NvYield ||
		   b->nframe!=2))
			sysfatal("match call dispatch");
	}
	print("ok - exact grant and moving GC before and after match call\n");
}

/* Stop exactly at tuple 4. The reference executes every instruction.
 * Through six reductions both machines must have the same frame. At
 * seven only X0 (the dead argument tuple) may differ. */
static void
tailgrants(NvModule *m, NvTerm arg)
{
	NvExec a, b;
	NvTerm *x, *y;
	NvFunc *f;
	NvInsn *in;
	int i, q, mode, s, idx;
	uvlong base, words;
	char err[128];

	idx = nvfuncindex(m, "pack");
	if(idx < 0 || m->func[idx].applypc != 5)
		sysfatal("missing register entry");
	for(mode=0; mode<=5; mode++) for(q=mode ? 7 : 1; q<=7; q++){
		if(nvexecinit(&a,m,"probe",arg,0,nil,0,err,sizeof err)<0 ||
		   nvexecinit(&b,m,"probe",arg,0,nil,0,err,sizeof err)<0)
			sysfatal("init: %s",err);
		a.traceon = 1;
		b.countedloops = 1;
		for(;;){
			f = m->func+a.stack[a.fp+NvFramefunc];
			in = f->insn+a.stack[a.fp+NvFramepc];
			if(in->op == Otuple && in->c == 4 && in[1].op == Otailcall)
				break;
			if(nvexecruninline(&a,1)!=NvYield || nvexecruninline(&b,1)!=NvYield)
				sysfatal("tail site missing");
			compare(&a,&b,1);
		}
		if(nvexeccollect(&a,5)<0 || nvexeccollect(&b,5)<0)
			sysfatal("tail GC before");
		base = b.reductions;
		words = b.heap.words;
		switch(mode){
		case 1: b.gcstress = 1; break;
		case 2: b.heap.maxwords = 65536; break;
		case 3: b.work.max = 65536; break;
		case 4: b.traceon = 1; break;
		case 5: b.gcretry = 1; break;
		}
		if(nvexecruninline(&a,q)!=NvYield || nvexecruninline(&b,q)!=NvYield ||
		   b.reductions!=base+q || b.reductions!=a.reductions || b.nframe!=1)
			sysfatal("tail grant %d mode %d", q, mode);
		if(q==7 && !mode && b.heap.words!=words)
			sysfatal("tail allocated an argument tuple");
		if(nvexeccollect(&a,0)<0 || nvexeccollect(&b,0)<0)
			sysfatal("tail GC after");
		if(q<7 || mode)
			compare(&a,&b,q);
		else{
			x = a.stack+a.fp;
			y = b.stack+b.fp;
			if(a.sp!=b.sp || a.fp!=b.fp || memcmp(x,y,NvFramehdr*sizeof *x) ||
			   y[NvFramefunc]!=idx || y[NvFramepc]!=5 || y[NvFramehdr]!=NvNil ||
			   a.heap.words!=b.heap.words+5 || b.heap.words>words)
				sysfatal("tail register frame");
			for(i=NvFramehdr+1; i<NvFramehdr+m->func[idx].nreg; i++)
				if(x[i]!=y[i] && nvtermequal(x[i],y[i])!=1)
					sysfatal("tail root %d",i);
		}
		do{
			s = nvexecruninline(&a,1);
			if(nvexecruninline(&b,1)!=s) sysfatal("tail state");
		}while(s==NvYield);
		if(s!=NvDone || a.reductions!=b.reductions || nvtermequal(a.result->root,b.result->root)!=1)
			sysfatal("tail result");
		nvexecfree(&a);
		nvexecfree(&b);
	}
	print("ok - tail registers, grants 1-7, moving GC and guarded fallback\n");
}

/* Compare every possible stop within the call against traced dispatch.
 * A sentinel just outside the live stack distinguishes a skipped frame
 * from an ordinary push and pop even when the results are identical. */
static void
accessgrants(NvModule *m, NvTerm arg)
{
	static char *entry[] = {"atom_probe", "tuple_probe", "miss_probe", "wide_probe"};
	NvExec a, b;
	NvFunc *f;
	NvInsn *in;
	uvlong base;
	ulong mark;
	int i, q, cost, mode, state;
	char err[128];

	for(i=0; i<nelem(entry); i++){
		cost = i==0 || i==3 ? 4 : 5;
		for(mode=0; mode<=(i<2 ? 6 : 0); mode++) for(q=mode ? cost : 1; q<=cost; q++){
			if(nvexecinit(&a,m,entry[i],arg,0,nil,0,err,sizeof err)<0 ||
			   nvexecinit(&b,m,entry[i],arg,0,nil,0,err,sizeof err)<0)
				sysfatal("init: %s",err);
			a.traceon = 1;
			b.countedloops = 1;
			f = m->func+a.stack[a.fp+NvFramefunc];
			for(;;){
				in = f->insn+a.stack[a.fp+NvFramepc];
				if(in->op == Ocallregs)
					break;
				if(nvexecruninline(&a,1)!=NvYield || nvexecruninline(&b,1)!=NvYield)
					sysfatal("missing accessor call");
				compare(&a,&b,1);
			}
			if(nvexeccollect(&a,0)<0 || nvexeccollect(&b,0)<0)
				sysfatal("accessor GC before");
			mark = b.sp+NvFramefunc;
			if(mark>=b.nstack) sysfatal("no sentinel slot");
			b.stack[mark] = ~0ULL;
			base = b.reductions;
			switch(mode){
			case 1: b.gcstress = 1; break;
			case 2: b.heap.maxwords = 65536; break;
			case 3: b.work.max = 65536; break;
			case 4: b.traceon = 1; break;
			case 5: b.gcretry = 1; break;
			case 6:
				if(nvexecsetframelimit(&a,1)<0 || nvexecsetframelimit(&b,1)<0 ||
				   nvexecruninline(&a,q)!=NvFault || nvexecruninline(&b,q)!=NvFault ||
				   b.reductions!=base+1 || a.reductions!=b.reductions || a.faultreason!=b.faultreason)
					sysfatal("accessor skipped frame limit");
				nvexecfree(&a);
				nvexecfree(&b);
				continue;
			}
			if(nvexecruninline(&a,q)!=NvYield || nvexecruninline(&b,q)!=NvYield ||
			   b.reductions!=base+q || (b.stack[mark]==~0ULL)!=(i<2 && !mode && q==cost))
				sysfatal("accessor %s grant %d mode %d",entry[i],q,mode);
			compare(&a,&b,q);
			if(nvexeccollect(&a,0)<0 || nvexeccollect(&b,0)<0)
				sysfatal("accessor GC after");
			compare(&a,&b,q);
			do{
				state = nvexecruninline(&a,1);
				if(nvexecruninline(&b,1)!=state) sysfatal("accessor state");
			}while(state==NvYield);
			if(state!=NvDone || a.reductions!=b.reductions || nvtermequal(a.result->root,b.result->root)!=1)
				sysfatal("accessor result");
			nvexecfree(&a);
			nvexecfree(&b);
		}
	}
	print("ok - accessor grants, moving GC, misses and guarded fallback\n");
}

extern void selectorgrants(NvModule*, NvTerm, int);
extern void directgrants(NvModule*, NvTerm, int);

void
main(int argc, char **argv)
{
	static int grants[]={1,2,7,17,31,63,64,65,127,255,1000,4096};
	Biobuf *in;
	NvModule *m;
	NvExec a,b;
	NvHeap h;
	NvTerm arg;
	char err[128];
	int update, recursive, i,q,seed,s,structured,collect,grid,wide,build,through,outer,inner;
	NvFunc *current;
	uvlong boundaries, collections;

	if(argc!=4 || (in=Bopen(argv[1],OREAD))==nil) sysfatal("open module");
	m=nvread(in,argv[1],err,sizeof err);
	Bterm(in);
	if(m==nil || nvverify(m,err,sizeof err)<0) sysfatal("verify: %s",err);
	nvheapinit(&h,0);
	arg=nvtuple(&h,nil,0);
	nvloopstart(m,strcmp(argv[3],"migrate")==0 ? 2 : 1);
	if(strcmp(argv[2],"accessor")==0 || strcmp(argv[2],"tail4")==0 || strcmp(argv[2],"slices")==0 || strcmp(argv[2],"direct")==0 || strcmp(argv[2],"selector")==0){
		if(strcmp(argv[2],"accessor")==0)
			accessgrants(m,arg);
		else if(strcmp(argv[2],"tail4")==0)
			tailgrants(m,arg);
		else if(strcmp(argv[2],"selector")==0)
			selectorgrants(m,arg,strcmp(argv[3],"arm64")==0);
		else if(strcmp(argv[2],"direct")==0)
			directgrants(m,arg,strcmp(argv[3],"grid")==0);
		else
			slices(m,arg,strcmp(argv[3],"migrate")==0);
		nvloopstop(1);
		nvmodulefree(m);
		nvheapfree(&h);
		exits(nil);
	}
	collections=boundaries=0;
	update=strncmp(argv[2],"update_",7)==0;
	recursive=strncmp(argv[2],"recursive_",10)==0 || strncmp(argv[2],"tuple_",6)==0 ||
		strcmp(argv[2],"map_probe")==0;
	through=strncmp(argv[2],"through_",8)==0;
	inner=outer=0;
	grid=strncmp(argv[2],"grid_",5)==0;
	wide=strcmp(argv[2],"wide_probe")==0;
	build=strcmp(argv[2],"allocate")==0 || strcmp(argv[2],"singleton")==0 ||
		strcmp(argv[2],"broken_tail")==0;
	structured=strcmp(argv[2],"tagged")==0 || build;
	/* Warm the sites before sweeping grants, including the smallest ones. */
	for(i=-1;i<(int)nelem(grants);i++)for(seed=0;seed<(i<0 ? 70 : NvWorkunit);seed++){
		q=i<0 ? 4096 : grants[i];
		if(nvexecinit(&a,m,argv[2],arg,0,nil,0,err,sizeof err)<0 ||
		   nvexecinit(&b,m,argv[2],arg,0,nil,0,err,sizeof err)<0) sysfatal("init: %s",err);
		/* Tracing materializes X0 for apply and four-argument tail
		 * calls. Keep the same register entry for recursive and grid
		 * probes, with native execution disabled on the reference. */
		a.traceon=!(recursive || grid || update);
		a.countedloops=0;
		b.countedloops=1;
		/* Reserve enough room to exercise the full three-frame region
		 * even on a fresh executor. Normal CLI probes also test growth. */
		if((strncmp(argv[2],"nested",6)==0 || grid) && a.nstack<256 && b.nstack<256){
			a.stack=realloc(a.stack,256*sizeof(NvTerm));
			b.stack=realloc(b.stack,256*sizeof(NvTerm));
			if(!a.stack || !b.stack)sysfatal("stack");
			a.heap.stackwords=a.nstack=b.heap.stackwords=b.nstack=256;
		}
		if(strcmp(argv[3],"limit")==0){
			nvexecsetframelimit(&a, recursive ? 5 : 3);
			nvexecsetframelimit(&b, recursive ? 5 : 3);
		}
		a.work.count=b.work.count=seed%NvWorkunit;
		if(i<0 && seed==69 && strcmp(argv[2],"grid_arms")==0)
			armstop(&a,&b);
		do{
			s=nvexecruninline(&a,q);
			if(nvexecruninline(&b,q)!=s) sysfatal("event mismatch");
			compare(&a,&b,q);
			if((through || build || recursive || update) && (a.heap.words!=b.heap.words || a.heap.cur->top!=b.heap.cur->top))
				sysfatal("heap cursor mismatch at grant %d", q);
			collect=s==NvYield && b.nframe>=4 && q==63;
			if(s==NvYield && q==127 && (update || (recursive && b.nframe>=2)))
				collect=1;
			if(s==NvYield && q==7 && strcmp(argv[2],"checksum_probe")==0)
				collect=1;
			if(s==NvYield && b.nframe>=3 && q==17 && strcmp(argv[2],"nested_rows")==0)
				collect=1;
			if(s==NvYield && q==127 && (grid || wide))
				collect=1;
			if(s==NvYield && through && q==7){
				current=&m->func[b.stack[b.fp+NvFramefunc]];
				if(strcmp(current->name,"sum_rows")==0)
					inner++;
				if(strcmp(current->name,"produce")==0 || strcmp(current->name,"via_tail")==0)
					outer++;
				collect=1;
			}
			if(s==NvYield && structured && q>=7){
				current=&m->func[b.stack[b.fp+NvFramefunc]];
				/* Move the current list and every scratch root at a loop
				 * header or immediately before allocating the new tuple. */
				if(strcmp(current->name,"points")==0 || strcmp(current->name,"replace")==0 ||
				   strcmp(current->name,"tails")==0 ||
				   (strcmp(current->name,"rebuild")==0 &&
				    current->insn[b.stack[b.fp+NvFramepc]].op==Otuple))
					collect=1;
			}
			if(collect){
				if(nvexeccollect(&a,0)<0 || nvexeccollect(&b,0)<0)
					sysfatal("collection");
				compare(&a,&b,q);
				collections++;
			}
			if(i>=0)boundaries++;
		}while(s==NvYield);
		if(s==NvDone){
			if(strcmp(argv[3],"done")!=0 || nvtermequal(a.result->root,b.result->root)!=1)
				sysfatal("unexpected result");
		}else if(s!=NvFault || strcmp(argv[3],"done")==0 || a.faultreason!=b.faultreason ||
			 strcmp(a.fault,b.fault)!=0)sysfatal("unexpected stop: %s / %s",a.fault,b.fault);
		if((strcmp(argv[2],"broken_tail")==0 || strcmp(argv[2],"through_fault")==0) &&
		   strcmp(a.fault,"bad_list")!=0)
			sysfatal("expected bad_list, got %s",a.fault);
		if(strcmp(argv[3],"limit")==0 && strcmp(a.fault,"system_limit")!=0)
			sysfatal("expected frame limit, got %s",a.fault);
		nvexecfree(&a);
		nvexecfree(&b);
	}
	if(strncmp(argv[2],"nested",6)==0 && strcmp(argv[3],"limit")!=0 && !collections)
		sysfatal("no nested collection");
	if(through && (!inner || !outer))
		sysfatal("missing collection in caller or callee");
	if((structured || grid || wide || update || (recursive && strcmp(argv[3],"limit")!=0)) && !collections)
		sysfatal("no collection with tagged roots");
	if(strcmp(argv[2],"checksum_probe")==0){
		int leaf, parent;

		leaf = nvfuncindex(m, "digit_sum");
		parent = nvfuncindex(m, "checksums");
		if(!collections || nvjitprobes.image != m || leaf < 0 || parent < 0 ||
		   (nvjitprobes.flags[leaf] & (JitTryCall|JitTryEntry|JitTryLoop|JitLiveCall)) ||
		   (nvjitprobes.flags[parent] & (JitTryLoop|JitAfterReturn)))
			sysfatal("rejected call, loop or return still probing");
	}
	if(collections)
		print("ok - %llud collections in %s\n",collections,argv[2]);
	nvloopstop(1);
	print("ok - loop JIT %s: %llud boundaries\n",argv[2],boundaries);
	nvmodulefree(m);
	nvheapfree(&h);
	exits(nil);
}
