/* Append to the sender prototype's lib/sched.c in a scratch build.
 * Exercise the exact revalidation code with the state it can find after
 * dropping the destination shard. There are no scheduler children here. */
static void
expectqueue(NvScheduler *s, NvTerm pid, vlong stamp, int expect, char *why)
{
	NvProcess *p;
	helpsignalled(s, s->sched[0], s->sched[1], pid, stamp);
	p = nvprocat(&s->runtime, nvpidslot(pid));
	if(p->owner != expect || s->sched[expect]->runq->nrunnable != 1 ||
	   s->sched[1-expect]->runq->nrunnable != 0)
		sysfatal("wake-steal revalidation: %s", why);
}

void
main(void)
{
	static NvInsn insn = {Oreturn,0};
	static NvFunc func = {"done",1,1,&insn};
	static NvModule m = {0,nil,1,&func};
	NvScheduler s;
	NvLimits l;
	NvTerm pid, stale;
	NvProcess *p;
	vlong stamp;
	char err[128];

	memset(&l,0,sizeof l);
	l.maxprocess=8; l.maxmailbox=4096; l.maxmessage=128;
	l.maxframe=64; l.maxatom=65536; l.maxtermdepth=NvMaxtermdepth;
	l.maxduration=NvMaxduration;
	if(nvschedinit(&s,&m,&l,1,20,err,sizeof err)<0 ||
	   nvschedsetnsched(&s,2,err,sizeof err)<0 ||
	   nvschedspawn(&s,"done",nvint(nil,0),&stale,err,sizeof err)<0 ||
	   nvprocexit(&s.runtime,stale)!=1 ||
	   nvschedspawn(&s,"done",nvint(nil,0),&pid,err,sizeof err)<0)
		sysfatal("setup: %s",err);
	if(pid==stale || nvpidslot(pid)!=nvpidslot(stale))
		sysfatal("slot was not reused");
	p=nvprocat(&s.runtime,nvpidslot(pid));
	if(p->owner!=1 && nvprocsteal(&s.runtime,nvpidslot(pid),1)<0)
		sysfatal("placement");
	stamp=clockns()-10000000;
	aswapv(&s.sched[1]->idleat, stamp);
	expectqueue(&s, stale, stamp, 1, "reused PID");
	expectqueue(&s, pid, stamp-1, 1, "different sleep episode");
	aswapv(&s.sched[1]->idleat, 0);
	expectqueue(&s, pid, stamp, 1, "owner resumed");
	aswapv(&s.sched[1]->idleat, stamp);
	aswapv(&s.idlemask, 2);
	expectqueue(&s, pid, stamp, 1, "no credit");
	aswapv(&s.idlemask, 0);
	p->exec->heap.owner=NvHeapCollecting;
	expectqueue(&s, pid, stamp, 1, "collector owns heap");
	p->exec->heap.owner=NvHeapIdle;
	p->exec->offlaunched=1;
	expectqueue(&s, pid, stamp, 1, "off-process collector outstanding");
	p->exec->offlaunched=0;
	aswapl(&s.stopping,NvStopInterrupt);
	expectqueue(&s, pid, stamp, 1, "DEL");
	aswapl(&s.stopping,NvStopNone);
	expectqueue(&s, pid, stamp, 0, "eligible actor");
	expectqueue(&s, pid, stamp, 0, "already moved");
	if(s.sched[0]->stealstaken!=1 || s.sched[1]->stealsgiven!=1)
		sysfatal("charged more than one transfer");
	nvschedfree(&s);
	print("ok - PID, sleep episode, credit, GC, DEL and repeat-transfer guards\n");
	exits(nil);
}
