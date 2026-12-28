#include <u.h>
#include <libc.h>
#include <bio.h>
#include "nvbc.h"
#include "nvvm.h"
#include "nvexec.h"
#include "profile.h"

volatile uintptr pm, origin;
int inode, il, ir, ih, isize;
uvlong observed[1024], alloct[32], heightfrom[1024], sizefrom[1024];
uvlong hitroot, childnodes, routed, leaves, transferred, newwords, touched;
static uvlong gct, setupgc, ngc, gclive, gcinput, hz;
extern int measuredgc(NvExec*, uvlong);
extern int measuredrun(NvExec*, uvlong);

int
nvexeccollect(NvExec *e, uvlong need)
{
	uvlong before;
	int rc;

	MARK(GC);
	gcinput += e->heap.words;
	before=fastticks(nil);
	rc=measuredgc(e,need);
	gct+=fastticks(nil)-before;
	if(!ngc)setupgc=gct;
	ngc++;
	gclive+=e->heap.words;
	MARK(Outside);
	return rc;
}

#ifndef TIMER
int
nvexecrun(NvExec *e, uvlong q)
{
	int rc;
	uvlong words;

	words=e->heap.words;
#ifdef LIGHT
	if(e->fp!=NvNoframe)
		MARK(e->module->func[e->stack[e->fp+NvFramefunc]].insn+e->stack[e->fp+NvFramepc]);
#endif
	rc=measuredrun(e,q);
	MARK(Outside);
	newwords+=e->heap.words-words;
	return rc;
}
#endif

#ifdef SAMPLE
static uintptr pos[Nlog];
static uchar rot[Nlog];
static int kept, shift;
static volatile int ready;

static void
sample(void)
{
	uint seed;
	volatile uint i;
	uintptr p;

	seed=getpid()*7919;
	ready=1;
	while(kept<Nlog){
		seed=seed*1664525U+1013904223U;
		for(i=8+(seed>>shift); i; i--)
			;
		p=agetv((Avlong*)&pm);
		if(p==Finish)
			break;
		if(!p)
			continue;
		pos[kept]=p;
		rot[kept]=origin!=0;
		kept++;
	}
}

/* Columns after the special markers are by bytecode function and
 * origin. A tail-register transfer counts as control, never allocation. */
enum { Other, Put, Helper, Balance, Rotate, NodeN, NodeR, Height, Size, Ngroup };
enum { Body, Meta, Tail, Alloc, Return, Nkind };

static void
decode(NvModule *m, int index)
{
	int j,i,fn,g,k,bal,put,lh,rh;
#ifdef PIECES
	ulong pcs[9];
#endif
	ulong phase[Finish], cells[Ngroup][Nkind], rotatedraw;
	uintptr p, base;
	NvInsn *v;
	NvFunc *f;

	/* A descheduled actor can leave the observer spinning on one
	 * marker. Report the task as unsampled, retaining its elapsed time. */
	if(kept==Nlog){
		fprint(2,"saturated %d\n",index);
		kept=0;
	}
#ifdef PIECES
	memset(pcs,0,sizeof pcs);
#endif
	memset(phase,0,sizeof phase);
	memset(cells,0,sizeof cells);
	rotatedraw=0;
	bal=nvfuncindex(m,"maps.balance");
	put=nvfuncindex(m,"maps.put");
	lh=nvfuncindex(m,"maps.put_left");
	rh=nvfuncindex(m,"maps.put_right");
	for(i=0;i<kept;i++){
		p=pos[i];
		if(p<Finish){
			phase[p]++;
			if(p==Raw6 && rot[i])rotatedraw++;
			continue;
		}
		for(j=0;j<m->nfunc;j++){
			f=m->func+j;
			base=(uintptr)f->insn;
			if(p>=base && p-base<f->ninsn*sizeof(NvInsn))break;
		}
		if(j==m->nfunc)sysfatal("unknown pc %llux",(uvlong)p);
		v=(NvInsn*)p;
		g=Other;
		if(j==bal)g=Balance;
		else if(j==il || j==ir)g=Rotate;
		else if(j==inode)g=rot[i]?NodeR:NodeN;
		else if(j==ih)g=Height;
		else if(j==isize)g=Size;
#ifdef PIECES
		else if(j==put){
			int u;
			g=Put;
			u=v-m->func[j].insn;
			if(u<=4)pcs[0]++;
			else if(u<=16)pcs[1]++;
			else if(u<=24)pcs[2]++;
			else if(u==25)pcs[3]++;
			else if(v->op==Otestint)pcs[4]++;
			else if(v->op==Ocallregs)pcs[5]++;
			else if(u<=35 || u>=59)pcs[6]++;
			else if(u<=39 || (u>=48 && u<=50))pcs[7]++;
			else pcs[8]++;
		}
#else
		else if(j==put)g=Put;
#endif
		else if(j==lh || j==rh)g=Helper;
		k=Body;
		if(v->op==Ocallregs){
			fn=m->konst[v->b].call.index;
			if(fn==ih || fn==isize)k=Meta;
		}
		if(v->op==Otuple)k=v->c==4?Tail:Alloc;
		if(v->op==Otailcall)k=Tail;
		if(v->op==Oreturn)k=Return;
		cells[g][k]++;
	}
#ifdef PIECES
	fprint(2,"piece %d %d",index,shift);
	for(i=0;i<9;i++)fprint(2," %lud",pcs[i]);
	fprint(2,"\n");
#endif
	fprint(2,"sample %d %d %d %lud",index,shift,kept,rotatedraw);
	for(i=1;i<Finish;i++)fprint(2," %lud",phase[i]);
	for(i=0;i<Ngroup;i++)for(k=0;k<Nkind;k++)fprint(2," %lud",cells[i][k]);
	fprint(2,"\n");
}
#endif

void
watch(NvModule *m, int index)
{
	USED(index);
	if(m->nfunc>nelem(observed))sysfatal("module too big");
	inode=nvfuncindex(m,"maps.node");
	il=nvfuncindex(m,"maps.rotate_left");
	ir=nvfuncindex(m,"maps.rotate_right");
	ih=nvfuncindex(m,"maps.height");
	isize=nvfuncindex(m,"maps.size");
	memset(observed,0,sizeof observed);
	memset(alloct,0,sizeof alloct);
	memset(heightfrom,0,sizeof heightfrom);
	memset(sizefrom,0,sizeof sizefrom);
	hitroot=childnodes=routed=leaves=transferred=newwords=touched=0;
	setupgc=gct=ngc=gclive=gcinput=0;
	fastticks(&hz);
#ifdef SAMPLE
	origin=ready=kept=0;
	shift=(index&1)?18:20;
	MARK(0);
	switch(rfork(RFPROC|RFMEM)){
	case -1: sysfatal("sampler: %r");
	case 0: sample(); exits(nil);
	}
	while(!ready) sleep(0);
	MARK(Outside);
#endif
}

void
report(NvModule *m, int index)
{
#ifdef CENSUS
	int i;
#endif
	USED(m);
#ifdef SAMPLE
	MARK(Finish);
	if(waitpid()<0)sysfatal("sampler wait");
	decode(m,index);
#endif
	fprint(2,"timer %d %llud %llud %llud %llud %llud %llud\n",index,ngc,
	    (gct/hz)*1000000000ULL + (gct%hz)*1000000000ULL/hz,gcinput,gclive,newwords,setupgc*1000000000ULL/hz);
#ifdef CENSUS
	for(i=0;i<m->nfunc;i++)
		if(observed[i] || heightfrom[i] || sizefrom[i])
			fprint(2,"calls %d %s %llud height %llud size %llud\n",index,m->func[i].name,observed[i],heightfrom[i],sizefrom[i]);
	for(i=0;i<nelem(alloct);i++)if(alloct[i])fprint(2,"tuples %d %d %llud\n",index,i,alloct[i]);
	fprint(2,"flow %d %llud %llud %llud %llud %llud %llud\n",index,childnodes,routed,leaves,transferred,hitroot,touched);
#endif
}
