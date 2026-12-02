#include "lib/sched.c"
#include "include/nervous.h"
#include "include/nvcompile.h"

static int
batchdone(NvExec *e, NvTerm *val, char *err, int nerr)
{
	NvSched *sc = e->sched;
	if(hostself(e,val,err,nerr)<0 || *val!=workerpid[sc->index])
		sysfatal("compute actor placement");
	batches[sc->index]++;
	return 0;
}

void
main(int argc, char **argv)
{
	static char src[] = "fn tick(d){ receive { 'bad => exit 'bad; after d => tick(d) } }\n"
		"fn hot(d){ receive { 'bad => exit 'bad; after d => work(1024,0) } }\n"
		"fn work(0,a){ me=self; work(1024,0) }\n"
		"fn work(n,a){ work(n-1,a+(n*n)%7) }\n";
	static NvScheduler s;
	NvHeap h;
	NvLimits l;
	Parser parser;
	Program *pr;
	NvModule *m;
	NvTerm pid, a, arg;
	char err[256];
	int i, j, k, delay;
	Sample *p;
	if(argc!=2 || (delay=atoi(argv[1])) < 1)
		sysfatal("usage: bench milliseconds");
	pr=parseprogram(&parser,"busy",src,strlen(src));
	if(pr==nil) sysfatal("parse: %s",parser.err);
	m=nvcompile(pr,err,sizeof err);
	if(m==nil) sysfatal("compile: %s",err);
	memset(&l,0,sizeof l);
	l.maxprocess=16; l.maxmailbox=8192; l.maxmessage=4096;
	l.maxframe=128; l.maxtermdepth=NvMaxtermdepth;
	l.maxduration=NvMaxduration; l.maxatom=65536;
	if(nvschedinit(&s,m,&l,1,1000,err,sizeof err)<0 ||
	   nvschedsetnsched(&s,Owners,err,sizeof err)<0) sysfatal("%s",err);
	s.host.self=batchdone;
	nvheapinit(&h,0);
	for(i=0;i<Owners;i++){
		for(k=0;k<2;k++){
			a=nvint(&h,(k ? 80 : delay)*1000000);
			arg=nvtuple(&h,&a,1);
			if(nvschedspawn(&s,k?"hot":"tick",arg,&pid,err,sizeof err)<0 ||
			   (i && nvprocsteal(&s.runtime,nvpidslot(pid),i)<0))
				sysfatal("place: %s",err);
			if(k) workerpid[i]=pid; else timerpid[i]=pid;
			if(step(&s,s.sched[i],NvNil,0,err,sizeof err)!=NvSchedProgress ||
			   nvprocat(&s.runtime,nvpidslot(pid))->state!=Prwaiting)
				sysfatal("initial receive");
		}
	}
	measurestart=clockns()+300000000;
	measureend=measurestart+1500000000;
	nvmachinerun(&s,err,sizeof err);
	if(agetl(&finished)!=Owners || agetl(&s.stopping)!=NvStopInterrupt || s.completed || s.faulted)
		sysfatal("run: %s",err);
	for(i=0;i<Owners;i++){
		p=&samples[i];
		if(!p->end || !p->batches || !p->n || p->parks || s.sched[i]->stealstaken)
			sysfatal("busy invariant: owner %d, parks %llud, samples %d, batches %llud",i,p->parks,p->n,p->batches);
		print("owner %d %llud %llud %llud %llud %llud %d %llud %llud %llud\n",
			i,p->begin,p->end,p->batches,p->cpu,_tos->cyclefreq,p->helpers,p->parks,p->fires,s.sched[i]->sleeps);
		for(j=0;j<p->n;j++) print("wake %d %llud\n",i,p->ns[j]);
	}
	nvschedfree(&s); nvmodulefree(m); nvheapfree(&h);
	exits(nil);
}
