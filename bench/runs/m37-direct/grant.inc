// Append after compare() from tests/jit/grants.c.
extern uvlong m37count(void);

static int
inproduce(NvExec *e)
{
	NvTerm *frame;
	frame = e->stack+e->fp;
	return frame[NvFramepc]==4 && strcmp(e->module->func[frame[NvFramefunc]].name,"produce")==0;
}

void
main(int argc, char **argv)
{
	NvModule *m;
	NvExec a, b;
	NvHeap h;
	NvTerm arg;
	Biobuf *in;
	char err[128];
	int i, q, s, pref, limit, n, moved, exact;
	uvlong begin, before;
	char *job;

	if(argc!=2 || (in=Bopen(argv[1],OREAD))==nil)sysfatal("module");
	m=nvread(in,argv[1],err,sizeof err);
	Bterm(in);
	if(m==nil || nvverify(m,err,sizeof err)<0)sysfatal("verify: %s",err);
	nvheapinit(&h,0);
	arg=nvtuple(&h,nil,0);
	nvloopstart(m,1);
	for(i=0;i<4;i++){
		if(nvexecinit(&b,m,"prime_link",arg,0,nil,0,err,sizeof err)<0)sysfatal("init");
		b.countedloops=1;
		if(nvexecruninline(&b,16000)!=NvDone)sysfatal("warm");
		nvexecfree(&b);
	}
	if(!m37count())sysfatal("not linked");
	n=moved=exact=0;
	begin=m37count();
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
		before=m37count();
		if(nvexecruninline(&a,q)!=NvYield || nvexecruninline(&b,pref+q)!=NvYield)
			sysfatal("grant %d",q);
		compare(&a,&b,q);
		if(a.heap.words!=b.heap.words || a.heap.cur->top!=b.heap.cur->top)
			sysfatal("partial commit at %d",q);
		if(m37count()-before!=q/78)
			sysfatal("grant %d expected %d linked, saw %llud",q,q/78,m37count()-before);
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
		n,exact,moved,m37count()-begin);
	for(limit=0;limit<5;limit++){
		job=limit==0?"through_fault":limit==1?"through_call":limit==2?"wide_child":limit==3?"bad_child":"long_child";
		before=m37count();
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
		if(m37count()!=before)sysfatal("unexpected direct commit %s",job);
		print("ok - %s %s, %llud reductions\n",job,s==NvFault?a.fault:"done",b.reductions);
		nvexecfree(&a);
		nvexecfree(&b);
	}
	nvloopstop(1);
	nvmodulefree(m);
	nvheapfree(&h);
	exits(nil);
}
