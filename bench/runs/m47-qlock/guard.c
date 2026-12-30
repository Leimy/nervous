/* Diagnostic launcher only. The monitor has its own heap and QLocks.
 * Only pids and completed work cross the private shared segment. */
#include <u.h>
#include <libc.h>

enum { Nlane=4, Samplems=50, Capturems=8000 };
typedef struct Pulse Pulse;
struct Pulse {
	Avlong done;
	Along pid;
	uchar pad[112];
};
static Pulse *pulse;
static int slow;
static int cancelled;
int forcestall;

void workload(int, char**);

/* Executed by each scheduler. No VM or libc locks on this path. */
void
registerlane(int i, int pid)
{
	aswapl(&pulse[i].pid,pid);
}

void
progress(int i, uvlong reductions)
{
	uvlong previous;

	previous=aswapv(&pulse[i].done,reductions);
	if(slow && previous/256000 != reductions/256000)
		sleep(30);
}

static uvlong
readwork(void)
{
	int i;
	uvlong total;

	total=0;
	for(i=0; i<Nlane; i++)
		total+=agetv(&pulse[i].done);
	return total;
}

static vlong
ms(void)
{
	return uptime()/1000000;
}

static int
interrupt(void *v, char *note)
{
	USED(v);
	if(strcmp(note,"interrupt")!=0)
		return 0;
	cancelled=1;
	return 1;
}

static int
live(int pid)
{
	char path[64];

	snprint(path,sizeof path,"/proc/%d/status",pid);
	return pid>0 && access(path,AEXIST)==0;
}

/* The capture helper and target have separate note groups.
 * Never use an external pid or the caller's note group as a kill target. */
static void
stopgroup(int root)
{
	vlong end;

	if(live(root) && postnote(PNGROUP,root,"kill")<0 && live(root))
		sysfatal("stop watchdog target: %r");
	end=ms()+3000;
	while(live(root) && ms()<end)
		sleep(20);
	if(live(root))
		sysfatal("watchdog target %d still present",root);
}

static void
capture(int root, char *dir, char *pass)
{
	char ids[Nlane][24], leader[24];
	int i, helper;
	vlong end;

	snprint(leader,sizeof leader,"%d",root);
	for(i=0;i<Nlane;i++)
		snprint(ids[i],sizeof ids[i],"%ld",agetl(&pulse[i].pid));
	helper=rfork(RFPROC|RFFDG|RFREND|RFNOTEG|RFNOWAIT);
	if(helper<0){
		fprint(2,"cannot start capture: %r\n");
		return;
	}
	if(helper==0){
		execl("/bin/rc","rc","snapshot.rc",dir,pass,leader,
			ids[0],ids[1],ids[2],ids[3],nil);
		_exits("snapshot");
	}
	end=ms()+Capturems;
	while(live(helper)){
		if(ms()>=end){
			stopgroup(helper);
			fprint(2,"capture %s timed out\n",pass);
			break;
		}
		sleep(20);
	}
}

static void
sample(int fd, char *label, vlong start)
{
	int i;
	fprint(fd,"%s elapsed_ms %lld",label, ms()-start);
	for(i=0;i<Nlane;i++)
		fprint(fd," lane %d pid %ld reductions %lld",i,agetl(&pulse[i].pid),agetv(&pulse[i].done));
	fprint(fd,"\n");
}

void
main(int argc, char **argv)
{
	int root, i, fd, saw, resets, poll, limit;
	uvlong value, last;
	vlong start, changed, now;
	Waitmsg *m;
	char path[512];

	if(argc!=8 || strcmp(argv[3],"4")!=0 || (limit=atoi(argv[5]))<200 || limit>60000)
		sysfatal("usage: qlguard image entry 4 waves idle-ms directory normal|slow|stall");
	slow=strcmp(argv[7],"slow")==0;
	forcestall=strcmp(argv[7],"stall")==0;
	if(!slow && !forcestall && strcmp(argv[7],"normal")!=0)
		sysfatal("bad watchdog mode");
	snprint(path,sizeof path,"%s/progress",argv[6]);
	fd=create(path,OWRITE|OEXCL,0600);
	if(fd<0)
		sysfatal("create progress: %r");
	pulse=segattach(SG_CEXEC,"shared",nil,Nlane*sizeof *pulse);
	if(pulse==(void*)-1)
		sysfatal("progress segment: %r");
	memset(pulse,0,Nlane*sizeof *pulse);
	root=rfork(RFPROC|RFNOTEG|RFFDG|RFREND);
	if(root<0)
		sysfatal("start: %r");
	if(root==0){
		close(fd);
		argv[5]=nil;
		workload(5,argv);
		_exits("unexpected return");
	}

	atnotify(interrupt,1);
	start=changed=ms();
	last=readwork();
	resets=saw=0;
	poll=limit/8;
	if(poll>Samplems)
		poll=Samplems;
	fprint(fd,"root %d idle_ms %d mode %s job %s waves %s\n",root,limit,argv[7],argv[2],argv[4]);
	while(!cancelled && live(root)){
		sleep(poll);
		now=ms();
		value=readwork();
		if(value!=last){
			changed=now;
			last=value;
			resets++;
			continue;
		}
		if(now-changed<limit || !live(root))
			continue;
		/* Confirm across an extra poll before involving the debugger. */
		sleep(poll);
		if(readwork()!=last || !live(root))
			continue;
		saw=1;
		fprint(fd,"stall unchanged_ms %lld\n",ms()-changed);
		sample(fd,"before",start);
		capture(root,argv[6],"before");
		sleep(150);
		sample(fd,"after",start);
		if(live(root))
			capture(root,argv[6],"after");
		fprint(2,"watchdog: no progress for %d ms, evidence in %s\n",limit,argv[6]);
		break;
	}
	if(saw || cancelled)
		stopgroup(root);
	m=wait();
	sample(fd,"end",start);
	fprint(fd,"resets %d\n",resets);
	if(m==nil || m->pid!=root)
		sysfatal("join target: %r");
	if(saw || cancelled){
		/* The other three scheduler processes were started RFNOWAIT.
		 * Joining their parent alone says nothing about their exit. */
		now=ms()+3000;
		for(i=0;i<Nlane;i++){
			while(live(agetl(&pulse[i].pid)) && ms()<now)
				sleep(20);
			if(live(agetl(&pulse[i].pid)))
				sysfatal("scheduler %d still present",i);
		}
		fprint(fd,"watchdog joined\n");
		exits(cancelled ? "interrupted" : "stalled");
	}
	if(m->msg[0])
		sysfatal("workload: %s",m->msg);
	exits(nil);
}
