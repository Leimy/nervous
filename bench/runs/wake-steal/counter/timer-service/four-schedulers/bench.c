#include "lib/sched.c"
#include "include/nervous.h"
#include "include/nvcompile.h"

void
main(int argc, char **argv)
{
	static char source[] = "fn worker(0, d) { 'ok }\n"
		"fn worker(n, d) { receive { 'unexpected => 'error; after d => worker(n - 1, d) } }\n";
	static NvScheduler s;
	NvHeap h;
	NvLimits l;
	Parser parser;
	Program *pr;
	NvModule *m;
	NvTerm pid, args[2], arg;
	char err[256];
	int i, j, delay;
	uvlong start, wall;

	if(argc != 2 || (delay = atoi(argv[1])) < 1)
		sysfatal("usage: bench milliseconds");
	pr = parseprogram(&parser, "four-deadlines", source, strlen(source));
	if(pr == nil) sysfatal("parse: %s", parser.err);
	m = nvcompile(pr, err, sizeof err);
	if(m == nil) sysfatal("compile: %s", err);
	memset(&l, 0, sizeof l);
	l.maxprocess = 16;
	l.maxmailbox = 8192;
	l.maxmessage = 4096;
	l.maxframe = 128;
	l.maxtermdepth = NvMaxtermdepth;
	l.maxduration = NvMaxduration;
	l.maxatom = 65536;
	if(nvschedinit(&s,m,&l,1,1000,err,sizeof err)<0 ||
	   nvschedsetnsched(&s,Nactors,err,sizeof err)<0) sysfatal("%s",err);
	nvheapinit(&h, 0);
	args[0] = nvint(&h, Nrounds);
	args[1] = nvint(&h, delay*1000000);
	arg = nvtuple(&h,args,2);
	for(i=0; i<Nactors; i++){
		if(nvschedspawn(&s,"worker",arg,&pid,err,sizeof err)<0)
			sysfatal("%s",err);
		if(i && nvprocsteal(&s.runtime,nvpidslot(pid),i)<0)
			sysfatal("cannot place actor %d",i);
	}
	start = clockns();
	if(nvmachinerun(&s,err,sizeof err) != NvSchedDone || s.completed != Nactors || s.faulted != 0)
		sysfatal("run: %s",err);
	wall = clockns()-start;
	print("wall %llud\n",wall);
	for(i=0; i<Nactors; i++){
		if(observations[i]!=Nrounds || s.sched[i]->stealstaken!=0 || s.sched[i]->timerwakes==0)
			sysfatal("shard %d: %d expiries, %llud steals, %llud timer fires",i,observations[i],s.sched[i]->stealstaken,s.sched[i]->timerwakes);
		print("cpu %d %llud %llud %llud %llud %d %llud\n",i,cpu[i][0],hz[i][0],cpu[i][1],hz[i][1],servicecount[i],s.sched[i]->timerwakes);
		for(j=0; j<Nrounds; j++)
			print("wake %d %llud %llud\n",i,dueat[i][j],entered[i][j]);
	}
	nvschedfree(&s);
	nvmodulefree(m);
	nvheapfree(&h);
	exits(nil);
}
