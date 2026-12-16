#include <u.h>
#include <libc.h>
#include <bio.h>
#include "nvbc.h"
#include "nvvm.h"
#include "nvexec.h"
#include "nvavljit.h"
#include "nvproc.h"
#include "nvsched.h"

extern void compare(NvExec*, NvExec*, int);
extern void nvloopcounts(uvlong*, uvlong*, uvlong*);

static uvlong
commits(void)
{
	uvlong all, grid, retry;

	nvloopcounts(&all, &grid, &retry);
	return all;
}

static uvlong
links(void)
{
	uvlong all, grid, retry;

	nvloopcounts(&all, &grid, &retry);
	return grid;
}

static uvlong
rollbacks(void)
{
	uvlong all, grid, retry;

	nvloopcounts(&all, &grid, &retry);
	return retry;
}

static int
inproduce(NvExec *e)
{
	NvTerm *frame;
	frame = e->stack+e->fp;
	return frame[NvFramepc]==4 && strcmp(e->module->func[frame[NvFramefunc]].name,"produce")==0;
}

static void
leafgrants(NvModule *m, NvTerm arg)
{
	NvExec a, b;
	char err[128];
	static char *fallback[] = {
		"through_fault", "through_call", "wide_child", "bad_child", "long_child",
	};
	int i, q, s, pref, limit, n, moved, exact;
	uvlong begin, before;
	char *job;

	for(i=0;i<4;i++){
		if(nvexecinit(&b,m,"warm_leaf",arg,0,nil,0,err,sizeof err)<0)sysfatal("init");
		b.countedloops=1;
		if(nvexecruninline(&b,16000)!=NvDone)sysfatal("warm");
		nvexecfree(&b);
	}
	if(!commits())sysfatal("not linked");
	n=moved=exact=0;
	begin=commits();
	for(i=0;i<NvWorkunit;i++)for(q=1;q<=157;q++){
		if(nvexecinit(&a,m,"through_call",arg,0,nil,0,err,sizeof err)<0 ||
		   nvexecinit(&b,m,"through_call",arg,0,nil,0,err,sizeof err)<0)sysfatal("init");
		a.traceon=1;
		b.countedloops=1;
		a.work.count=b.work.count=i;
		// Stop the reference just after the tuple unpack. The warmed JIT
		// enters at that same header directly from the tail call.
		{
			do{
				if(nvexecruninline(&a,1)!=NvYield || a.reductions>180)
					sysfatal("missing header");
			}while(!inproduce(&a));
		}
		pref=a.reductions;
		before=commits();
		if(nvexecruninline(&a,q)!=NvYield || nvexecruninline(&b,pref+q)!=NvYield)
			sysfatal("grant %d",q);
		compare(&a,&b,q);
		if(a.heap.words!=b.heap.words || a.heap.cur->top!=b.heap.cur->top)
			sysfatal("partial commit at %d",q);
		if(commits()-before!=q/78)
			sysfatal("grant %d expected %d linked, saw %llud",q,q/78,commits()-before);
		if(q==77 || q==78 || q==79 || q==155 || q==156 || q==157)exact++;
		if(nvexeccollect(&a,0)<0 || nvexeccollect(&b,0)<0)sysfatal("GC");
		moved++;
		compare(&a,&b,q);
		if(nvexecruninline(&a,4096)!=NvDone || nvexecruninline(&b,4096)!=NvDone ||
		   nvtermequal(a.result->root,b.result->root)!=1 || a.reductions!=b.reductions)
			sysfatal("after moving GC");
		nvexecfree(&a);
		nvexecfree(&b);
		n++;
	}
	print("ok - %d grant checks, %d near commits, %d moving collections, %llud linked including resumes\n",
		n,exact,moved,commits()-begin);
	for(limit=0;limit<nelem(fallback);limit++){
		job=fallback[limit];
		before=commits();
		if(nvexecinit(&a,m,job,arg,0,nil,0,err,sizeof err)<0 ||
		   nvexecinit(&b,m,job,arg,0,nil,0,err,sizeof err)<0)sysfatal("init");
		a.traceon=1;
		b.countedloops=1;
		if(limit==1 && (nvexecsetframelimit(&a,1)<0 || nvexecsetframelimit(&b,1)<0))
			sysfatal("limit");
		q=limit==4 ? 83 : 4096;
		do{
			s=nvexecruninline(&a,q);
			if(nvexecruninline(&b,q)!=s)sysfatal("fallback %s",job);
			compare(&a,&b,q);
			if(a.heap.words!=b.heap.words || a.heap.cur->top!=b.heap.cur->top)
				sysfatal("heap %s",job);
			if(b.reductions>100000)sysfatal("stuck");
		}while(s==NvYield);
		if(limit==2 || limit==4){
			if(s!=NvDone || nvtermequal(a.result->root,b.result->root)!=1)
				sysfatal("fallback answer");
		}else if(s!=NvFault || a.faultreason!=b.faultreason || strcmp(a.fault,b.fault)!=0 ||
			(limit==1 && strcmp(a.fault,"system_limit")!=0) ||
			(limit==0 && strcmp(a.fault,"bad_list")!=0))sysfatal("fault mismatch");
		if(commits()!=before)sysfatal("unexpected direct commit %s",job);
		print("ok - %s %s, %llud reductions\n",job,s==NvFault?a.fault:"done",b.reductions);
		nvexecfree(&a);
		nvexecfree(&b);
	}
}

static void
init(NvExec *e, NvModule *m, char *job, NvTerm arg, int jit, int seed)
{
	char err[128];

	if(nvexecinit(e,m,job,arg,0,nil,0,err,sizeof err)<0)sysfatal("init: %s",err);
	e->traceon=!jit;
	e->countedloops=jit;
	e->work.count=seed;
	if(e->nstack<256){
		e->stack=realloc(e->stack,256*sizeof(NvTerm));
		if(!e->stack)sysfatal("stack");
		e->heap.stackwords=e->nstack=256;
	}
}

// Simulate two actors on one scheduler. For early native yields,
// step the reference by exactly the charged work. A VM instruction
// can itself carry fractional work into one extra reduction. Accept
// that only on ordinary dispatch and only if the same grant on the
// interpreter stops at exactly the same state.
static void
slices(NvModule *m, NvTerm arg, int leaf)
{
	static NvSched sc;
	NvExec ref[2], jit[2], *a, *b;
	int pass, i, turn, q, state, done, retry, overlap, moved, tiny, carry;
	uvlong start, used;
	char *job;

	overlap=moved=tiny=carry=0;
	for(pass=0;pass<5;pass++){
		for(i=0;i<2;i++){
			job=leaf ? "warm_leaf" : i?"long_grid":"probe";
			init(&ref[i],m,job,arg,0,(i+pass)%NvWorkunit);
			init(&jit[i],m,job,arg,1,(i+pass)%NvWorkunit);
		}
		done=0;
		for(turn=0;done<2;turn++){
			if(turn>5000)sysfatal("stalled actors");
			i=turn%2;
			a=&ref[i];
			b=&jit[i];
			if(b->state==NvDone)continue;
			retry=b->loopresume;
			q=pass==0 ? 1000 : retry && pass==1 ? 1 : 333;
			b->sched=&sc;
			b->traceon=retry && pass==2;
			b->gcstress=retry && pass==3;
			b->countedloops=!(retry && pass==4);
			start=b->reductions;
			if(retry && (nvexecrun(b,0)!=NvYield || b->loopresume!=retry || b->reductions!=start))
				sysfatal("zero grant consumed continuation");
			state=nvexecruninline(b,q);
			b->sched=nil;
			used=b->reductions-start;
			if(!used || used>q+1 || (used>q && b->loopresume) || (state!=NvDone && state!=NvYield))
				sysfatal("slice %d charged %llud of %d",turn,used,q);
			if(retry && pass && b->loopresume)sysfatal("stale continuation");
			if(used>q)carry++;
			if(retry && q==1)tiny++;
			if(nvexecruninline(a,used>q ? q : used)!=state)sysfatal("event");
			compare(a,b,q);
			if(state==NvDone){
				if(b->loopresume || nvtermequal(a->result->root,b->result->root)!=1)
					sysfatal("result");
				done++;
			}else if(b->loopresume){
				if(jit[1-i].loopresume)overlap++;
				if(nvexeccollect(a,0)<0 || nvexeccollect(b,0)<0)sysfatal("GC");
				compare(a,b,q);
				moved++;
			}
		}
		for(i=0;i<2;i++){
			nvexecfree(&ref[i]);
			nvexecfree(&jit[i]);
		}
	}
	if(!overlap || !tiny)sysfatal("missing overlapping yields or tiny grants");
	print("ok - %d overlapping pauses, %d moving GCs, %d tiny retries, %d interpreter-matched carries\n",
		overlap,moved,tiny,carry);
}

static void
gridgrants(NvModule *m, NvTerm arg)
{
	NvExec a, b;
	char *job;
	int i, q, n, hits, misses, s;
	uvlong start, undo, before;

	for(i=0;i<5;i++){
		init(&b,m,"probe",arg,1,0);
		if(nvexecruninline(&b,100000)!=NvDone)sysfatal("warm");
		nvexecfree(&b);
	}
	if(!links())sysfatal("no nested calls");
	start=links();
	undo=rollbacks();
	slices(m,arg,0);
	if(links()==start || rollbacks()==undo)sysfatal("no nested slice coverage");
	print("ok - interleaved grids, %llud links and %llud rollbacks\n",links()-start,rollbacks()-undo);
	start=links();
	undo=rollbacks();
	n=hits=misses=0;
	for(i=0;i<NvWorkunit;i++)for(q=1;q<=560;q++){
		init(&a,m,"probe",arg,0,i);
		init(&b,m,"probe",arg,1,i);
		before=links();
		if(nvexecruninline(&a,q)!=NvYield || nvexecruninline(&b,q)!=NvYield)
			sysfatal("grant %d",q);
		compare(&a,&b,q);
		if(links()>before)hits++;
		else misses++;
		if(nvexeccollect(&a,0)<0 || nvexeccollect(&b,0)<0)sysfatal("GC");
		compare(&a,&b,q);
		if(nvexecruninline(&a,100000)!=NvDone || nvexecruninline(&b,100000)!=NvDone ||
		   nvtermequal(a.result->root,b.result->root)!=1 || a.reductions!=b.reductions ||
		   a.work.count!=b.work.count)
			sysfatal("resume %d seed %d",q,i);
		nvexecfree(&a);
		nvexecfree(&b);
		n++;
	}
	if(!hits || !misses || rollbacks()<=undo)sysfatal("coverage");
	print("ok - %d nested grants with moving GC, %d linked before GC, %llud links, %llud retries including resumes\n",
		n,hits,links()-start,rollbacks()-undo);
	for(i=0;i<3;i++){
		job=i==2?"long_grid":i?"broken_grid":"probe";
		init(&a,m,job,arg,0,0);
		init(&b,m,job,arg,1,0);
		before=links();
		undo=rollbacks();
		if(!i && (nvexecsetframelimit(&a,2)<0 || nvexecsetframelimit(&b,2)<0))
			sysfatal("frame limit");
		s=nvexecruninline(&a,500000);
		if(nvexecruninline(&b,500000)!=s)sysfatal("fallback state");
		compare(&a,&b,500000);
		if(i){
			if(rollbacks()==undo || (i==2 && s!=NvDone) || (i==1 && s!=NvFault))sysfatal("fallback %s",job);
			if(s==NvDone && nvtermequal(a.result->root,b.result->root)!=1)sysfatal("answer");
		}else if(s!=NvFault || strcmp(a.fault,"system_limit") || links()!=before)
			sysfatal("frame limit bypass");
		if(s==NvFault && (a.faultreason!=b.faultreason || strcmp(a.fault,b.fault)))
			sysfatal("fault mismatch");
		if(s!=NvDone && s!=NvFault)sysfatal("unexpected state");
		print("ok - %s %s, %llud reductions\n",job,s==NvFault?a.fault:"done",b.reductions);
		nvexecfree(&a);
		nvexecfree(&b);
	}
}

// One committed iteration and every possible remaining grant. The
// parent can run short in its prefix, the child or the building suffix.
// Only its header and the first allocation may survive to the next slice.
static void
leafpause(NvModule *m, NvTerm arg)
{
	static NvSched sc;
	NvExec a, b;
	int i, q, pref, n;
	uvlong before;

	n=0;
	for(i=0;i<NvWorkunit;i++)for(q=78;q<156;q++){
		init(&a,m,"through_call",arg,0,i);
		init(&b,m,"through_call",arg,1,i);
		do{
			if(nvexecruninline(&a,1)!=NvYield || a.reductions>180)
				sysfatal("missing header");
		}while(!inproduce(&a));
		pref=a.reductions;
		before=commits();
		b.sched=&sc;
		if(nvexecruninline(&a,78)!=NvYield || nvexecruninline(&b,pref+q)!=NvYield ||
		   !b.loopresume || !inproduce(&b) || commits()!=before+1)
			sysfatal("no parent pause at %d seed %d",q,i);
		compare(&a,&b,q);
		if(a.heap.words!=b.heap.words || a.heap.cur->top!=b.heap.cur->top)
			sysfatal("heap changed at %d",q);
		if(nvexeccollect(&a,0)<0 || nvexeccollect(&b,0)<0)sysfatal("GC");
		compare(&a,&b,q);
		if(nvexecruninline(&a,1000)!=NvDone || nvexecruninline(&b,1000)!=NvDone ||
		   b.loopresume || a.reductions!=b.reductions || a.work.count!=b.work.count ||
		   nvtermequal(a.result->root,b.result->root)!=1)
			sysfatal("resume after GC at %d seed %d",q,i);
		b.sched=nil;
		nvexecfree(&a);
		nvexecfree(&b);
		n++;
	}
	print("ok - %d scheduled leaf pauses with moving GC\n",n);
}

/* Sweep the first iteration before any parent commit. Exercise both
 * paused child headers and completed results awaiting construction. */
static void
firstpause(NvModule *m, NvTerm arg)
{
	static NvSched sc;
	NvExec a, b;
	int i, q, pref, n, child, post, used;
	n=child=post=0;
	for(i=0;i<NvWorkunit;i++)for(q=1;q<78;q++){
		init(&a,m,"first_leaf",arg,0,i);
		init(&b,m,"first_leaf",arg,1,i);
		do{
			if(nvexecruninline(&a,1)!=NvYield || a.reductions>180)
				sysfatal("missing header");
		}while(!inproduce(&a));
		pref=a.reductions;
		b.sched=&sc;
		if(nvexecruninline(&b,pref+q)!=NvYield)
			sysfatal("early finish");
		used=b.reductions-pref;
		if(used<=0 || used>q || nvexecruninline(&a,used)!=NvYield)
			sysfatal("invalid grant %d seed %d used %d",q,i,used);
		compare(&a,&b,q);
		if(b.loopresume<0)post++;
		else if(b.loopresume && !inproduce(&b))child++;
		if(a.heap.words!=b.heap.words || a.heap.cur->top!=b.heap.cur->top)
			sysfatal("heap changed at %d",q);
		if(nvexeccollect(&a,0)<0 || nvexeccollect(&b,0)<0)sysfatal("GC");
		compare(&a,&b,q);
		if(b.loopresume){
			int retry;

			retry=b.loopresume;
			if(nvexecrun(&b,0)!=NvYield || b.loopresume!=retry || b.reductions!=a.reductions)
				sysfatal("zero grant at %d",q);
		}
		if(i&1)b.traceon=1;
		if(nvexecruninline(&a,1000)!=NvDone || nvexecruninline(&b,1000)!=NvDone ||
		   b.loopresume || a.reductions!=b.reductions || a.work.count!=b.work.count ||
		   nvtermequal(a.result->root,b.result->root)!=1)
			sysfatal("resume after GC at %d seed %d",q,i);
		b.sched=nil;
		nvexecfree(&a);nvexecfree(&b);n++;
	}
	if(!child || !post)sysfatal("missing coverage %d %d",child,post);
	print("ok - %d grants with moving GC, %d child saves and %d suffix saves\n",n,child,post);
}

void
directgrants(NvModule *m, NvTerm arg, int grid)
{
	if(grid)
		gridgrants(m, arg);
	else{
		leafgrants(m, arg);
		leafpause(m,arg);
		firstpause(m,arg);
		slices(m,arg,1);
	}
}
