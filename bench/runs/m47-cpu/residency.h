/* Diagnostic only. The workload has four scheduler processes, no
 * external devices, timers or collector helpers. Cache per-lane events
 * in memory and write them only after the schedulers have joined. */
#include <trace.h>

enum { Maxspan=262144, Maxev=524288, Ring=16384 };
typedef struct Span Span;
struct Span {
	uvlong start;
	ulong elapsed, kernel;
	long action;
	ulong key;
};
typedef struct Lane Lane;
struct Lane {
	Span *samples;
	int n, pid, ctl, drained;
	uchar pad[104];
};
static Lane lane[4];
static int level, tfd=-1, nevents, peak;
static Traceevent *events;
static Along reading;

static uvlong
be64(uchar *b)
{
	uvlong v;
	int i;

	v=0;
	for(i=0;i<8;i++)
		v=(v<<8)|b[i];
	return v;
}

/* Kernel events use uptime. Take the tick and uptime fields from
 * the same todget call at both ends of each trace. */
static void
anchor(void)
{
	int fd;
	uchar b[32];

	fd=open("/dev/bintime",OREAD);
	if(fd<0 || read(fd,b,sizeof b)!=sizeof b)
		sysfatal("bintime: %r");
	close(fd);
	print("anchor %llud %llud %llud\n",be64(b+8),be64(b+16),be64(b+24));
}

void
draintrace(void)
{
	int n;

	if(tfd<0 || !acasl(&reading,0,1))
		return;
	if(nevents+Ring>Maxev)
		sysfatal("trace buffer full");
	n=read(tfd,events+nevents,Ring*sizeof(Traceevent));
	if(n<0 || n%sizeof(Traceevent))
		sysfatal("trace read: %r");
	n/=sizeof(Traceevent);
	if(n==Ring)
		sysfatal("kernel trace ring full");
	if(n>peak)
		peak=n;
	nevents+=n;
	aswapl(&reading,0);
}

/* A single service wave can overflow the 16K kernel ring. Drain at
 * turn boundaries as well. Only one process reads the stream at once. */
static void
checkpoint(int id)
{
	Lane *l;

	l=lane+id;
	if(level==2 && l->n-l->drained >= 1024){
		l->drained=l->n;
		draintrace();
	}
}

static void
prepareprobe(void)
{
	int i;
	char *arg;

	arg=getenv("detail");
	if(!arg || (strcmp(arg,"0") && strcmp(arg,"1") && strcmp(arg,"2")))
		sysfatal("bad detail level");
	level=atoi(arg);
	free(arg);
	if(sizeof(Span)!=24 || sizeof(Traceevent)!=16)
		sysfatal("unexpected record layout");
	if(!level)
		return;
	for(i=0;i<4;i++){
		lane[i].samples=malloc(sizeof(Span)*Maxspan);
		if(!lane[i].samples)
			sysfatal("span buffer: %r");
	}
	if(level==2){
		events=malloc(sizeof(Traceevent)*Maxev);
		if(!events)
			sysfatal("kernel buffer: %r");
		tfd=open("/proc/trace",OREAD);
		if(tfd<0)
			sysfatal("open trace: %r");
		draintrace();
		nevents=peak=0;
		anchor();
	}
}

static void
beginprobe(NvSched *sc)
{
	char path[80];
	Lane *l;

	l=lane+sc->index;
	l->pid=getpid();
	if(level==2){
		snprint(path,sizeof path,"/proc/%d/ctl",l->pid);
		l->ctl=open(path,OWRITE);
		if(l->ctl<0 || write(l->ctl,"trace 1",7)!=7)
			sysfatal("start trace: %r");
	}
	beginwindow(sc);
}

static void
endprobe(NvSched *sc)
{
	Lane *l;

	endwindow(sc);
	if(level==2){
		l=lane+sc->index;
		if(write(l->ctl,"trace 0",7)!=7)
			sysfatal("stop trace: %r");
		close(l->ctl);
	}
}

/* +/- 1 is the machine gate, +/- 2..5 the shards. Positive is
 * acquisition and negative is release. 0 is the idle semaphore.
 * The rendezvous tag identifies a reusable slot in libc's QLp pool. */
static Span*
beginspan(int id, int action, ulong key)
{
	Lane *l;
	Span *v;

	l=lane+id;
	if(l->n>=Maxspan)
		sysfatal("span buffer full");
	v=l->samples+l->n++;
	v->action=action;
	v->key=key;
	v->kernel=_tos->kcycles;
	cycles(&v->start);
	return v;
}

static void
endspan(Span *v)
{
	uvlong now;

	cycles(&now);
	v->elapsed=now-v->start;
	v->kernel=(ulong)_tos->kcycles-v->kernel;
}

static void*
timedmeet(int id, int action, void *tag, void *val)
{
	Span *v;
	void *result;

	if(!level)
		return rendezvous(tag,val);
	v=beginspan(id,action,(ulong)(uintptr)tag);
	result=rendezvous(tag,val);
	endspan(v);
	return result;
}

static int
timedidle(NvSched *sc)
{
	Span *v;
	int rc;

	if(!level)
		return semacquire(sc->sem,1);
	v=beginspan(sc->index,0,0);
	rc=semacquire(sc->sem,1);
	endspan(v);
	return rc;
}

static void
postcredit(int from, NvSched *to, int why)
{
	Span *v;

	if(level && from>=0){
		v=beginspan(from,why,to->index);
		semrelease(to->sem,1);
		endspan(v);
	}else
		semrelease(to->sem,1);
}

static void
dumpprobe(void)
{
	int i, j, fd, n, keep;

	if(level==2){
		draintrace();
		close(tfd);
		tfd=-1;
		anchor();
		keep=0;
		for(j=0;j<nevents;j++)
			for(i=0;i<4;i++)
				if(events[j].pid==lane[i].pid){
					events[keep++]=events[j];
					break;
				}
		nevents=keep;
	}
	print("probe %d %d %d\n",level,nevents,peak);
	if(!level)
		return;
	fd=create("samples",OWRITE|OEXCL,0600);
	if(fd<0)
		sysfatal("samples: %r");
	for(i=0;i<4;i++){
		print("lane %d %d %d\n",i,lane[i].pid,lane[i].n);
		n=lane[i].n*sizeof(Span);
		if(n && write(fd,lane[i].samples,n)!=n)
			sysfatal("write samples: %r");
	}
	n=nevents*sizeof(Traceevent);
	if(n && write(fd,events,n)!=n)
		sysfatal("write events: %r");
	close(fd);
}
