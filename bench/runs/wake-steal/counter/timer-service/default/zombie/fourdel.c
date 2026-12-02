#include "lib/sched.c"
#include "include/nervous.h"
#include "include/nvcompile.h"

static NvScheduler machine;
static Along ready;
static int helpers[4], owners[4];

static int
interrupt(void *ureg, char *msg)
{
	USED(ureg);
	if(strcmp(msg,"interrupt") != 0)
		return 0;
	nvmachineinterrupt(&machine);
	return 1;
}

static void
armed(NvScheduler *s, NvSched *sc)
{
	uvlong limit;
	USED(s);
	sc->beforewait = nil;
	limit = clockns()+2000000000ULL;
	while(!agetl(&sc->timersleeping)){
		if(clockns()>limit)
			sysfatal("timer not armed");
		sleep(1);
	}
	helpers[sc->index] = sc->timerpid;
	owners[sc->index] = getpid();
	if(aincl(&ready,1) == 4)
		print("armed %d %d %d %d %d %d %d %d\n",
			owners[0],owners[1],owners[2],owners[3],
			helpers[0],helpers[1],helpers[2],helpers[3]);
}

void
main(void)
{
	char src[]="fn wait() { receive { 'bad => 'bad; after 60000000000 => 'expired } }";
	NvHeap h;
	NvLimits l;
	Parser parser;
	Program *pr;
	NvModule *m;
	NvTerm pid,arg;
	int i,state;
	char err[256];
	if(rfork(RFNOTEG)<0)
		sysfatal("private note group: %r");
	pr=parseprogram(&parser,"fourdel",src,strlen(src));
	if(pr==nil) sysfatal("%s",parser.err);
	m=nvcompile(pr,err,sizeof err);
	if(m==nil) sysfatal("%s",err);
	memset(&l,0,sizeof l);
	l.maxprocess=16; l.maxmailbox=8192; l.maxmessage=4096;
	l.maxframe=128; l.maxtermdepth=NvMaxtermdepth;
	l.maxduration=NvMaxduration; l.maxatom=65536;
	if(nvschedinit(&machine,m,&l,1,1000,err,sizeof err)<0 ||
	   nvschedsetnsched(&machine,4,err,sizeof err)<0) sysfatal("%s",err);
	nvheapinit(&h,0);
	arg=nvtuple(&h,nil,0);
	for(i=0;i<4;i++){
		if(nvschedspawn(&machine,"wait",arg,&pid,err,sizeof err)<0 ||
		   (i && nvprocsteal(&machine.runtime,nvpidslot(pid),i)<0))
			sysfatal("place: %s",err);
		machine.sched[i]->beforewait=armed;
	}
	nvmachineprepare(&machine);
	if(!atnotify(interrupt,1)) sysfatal("notify: %r");
	state=nvmachinerun(&machine,err,sizeof err);
	atnotify(interrupt,0);
	if(state!=NvSchedError || strcmp(err,"interrupted")!=0 || agetl(&ready)!=4)
		sysfatal("unexpected shutdown: %s",err);
	for(i=0;i<4;i++)
		if(machine.sched[i]->timerpid!=0 || machine.sched[i]->timerwakes)
			sysfatal("timer still registered or expired on owner %d",i);
	nvschedfree(&machine);
	print("joined\n");
	exits(nil);
}
