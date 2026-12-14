// Append to the frame comparison in tests/jit/grants.c.
extern uvlong links(void), rollbacks(void);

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
slices(NvModule *m, NvTerm arg)
{
	static NvSched sc;
	NvExec ref[2], jit[2], *a, *b;
	int pass, i, turn, q, state, done, retry, overlap, moved, tiny, carry;
	uvlong start, used;
	char *job;

	overlap=moved=tiny=carry=0;
	for(pass=0;pass<5;pass++){
		for(i=0;i<2;i++){
			job=i?"long_grid":"probe";
			init(&ref[i],m,job,arg,0,(i+pass)%NvWorkunit);
			init(&jit[i],m,job,arg,1,(i+pass)%NvWorkunit);
		}
		done=0;
		for(turn=0;done<2;turn++){
			if(turn>5000)sysfatal("stalled grids");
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

void
main(int argc, char **argv)
{
	NvModule *m;
	NvExec a, b;
	NvHeap h;
	NvTerm arg;
	Biobuf *in;
	char err[128], *job;
	int i, q, n, hits, misses, s;
	uvlong start, undo, before;

	if(argc!=2 || (in=Bopen(argv[1],OREAD))==nil)sysfatal("module");
	m=nvread(in,argv[1],err,sizeof err);
	Bterm(in);
	if(!m || nvverify(m,err,sizeof err)<0)sysfatal("verify: %s",err);
	nvheapinit(&h,0);
	arg=nvtuple(&h,nil,0);
	nvloopstart(m,1);
	for(i=0;i<5;i++){
		init(&b,m,"probe",arg,1,0);
		if(nvexecruninline(&b,100000)!=NvDone)sysfatal("warm");
		nvexecfree(&b);
	}
	if(!links())sysfatal("no nested calls");
	start=links();
	undo=rollbacks();
	slices(m,arg);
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
	nvloopstop(1);
	nvmodulefree(m);
	nvheapfree(&h);
	exits(nil);
}
