
// Appended to the existing grants.c compare routine in scratch.
void
main(int argc, char **argv)
{
	static NvSched sc;
	static char *jobs[] = {"small_job", "fits_job", "edge_job", "long_job", "mix_job"};
	Biobuf *in;
	NvModule *m;
	NvHeap h;
	NvTerm arg;
	NvExec a,b;
	char err[128], *name;
	int i, j, turns, state, q, tiny, pauses, parents, children, retry;
	uvlong start, used;

	if(argc!=2 || (in=Bopen(argv[1],OREAD))==nil)sysfatal("module");
	m=nvread(in,argv[1],err,sizeof err);
	Bterm(in);
	if(!m || nvverify(m,err,sizeof err)<0)sysfatal("verify: %s",err);
	nvheapinit(&h,0);
	arg=nvtuple(&h,nil,0);
	nvloopstart(m,1);
	for(j=0;j<nelem(jobs);j++){
		tiny=pauses=parents=children=turns=0;
		for(i=0;i<NvWorkunit;i++){
			if(nvexecinit(&a,m,jobs[j],arg,0,nil,0,err,sizeof err)<0 ||
			   nvexecinit(&b,m,jobs[j],arg,0,nil,0,err,sizeof err)<0)sysfatal("init");
			a.traceon=1;
			b.countedloops=1;
			a.work.count=b.work.count=i;
			do{
				if(++turns>20000)sysfatal("stalled %s",jobs[j]);
				retry=b.loopresume;
				q=retry && (i&1) ? 1 : 1000;
				b.traceon=retry && i==2;
				b.countedloops=!(retry && i==4);
				b.gcstress=retry && i==6;
				if(q==1)tiny++;
				b.sched=&sc;
				start=b.reductions;
				if(retry && (nvexecrun(&b,0)!=NvYield || b.loopresume!=retry || b.reductions!=start))
					sysfatal("lost retry");
				state=nvexecruninline(&b,q);
				b.sched=nil;
				used=b.reductions-start;
				if(!used || used>q || (state!=NvYield && state!=NvDone))
					sysfatal("progress %s %d %llud/%d",jobs[j],i,used,q);
				if(nvexecruninline(&a,used)!=state)sysfatal("event");
				compare(&a,&b,q);
				if(state==NvDone)break;
				name=m->func[b.stack[b.fp+NvFramefunc]].name;
				if(strcmp(name,"curve")==0)parents++;
				if(strcmp(name,"error")==0)children++;
				if(b.loopresume)pauses++;
				if(nvexeccollect(&a,0)<0 || nvexeccollect(&b,0)<0)sysfatal("GC");
				compare(&a,&b,q);
			}while(state==NvYield);
			if(b.loopresume || nvtermequal(a.result->root,b.result->root)!=1)sysfatal("result");
			nvexecfree(&a);
			nvexecfree(&b);
		}
		if((j==0 && (!pauses || !tiny || !parents)) || (j>=1 && !children))
			sysfatal("missing coverage");
		print("%s turns %d collections %d parent %d child %d pauses %d tiny %d\n",
			jobs[j],turns,turns-NvWorkunit,parents,children,pauses,tiny);
	}
	nvloopstop(1);
	nvmodulefree(m);
	nvheapfree(&h);
	exits(nil);
}
