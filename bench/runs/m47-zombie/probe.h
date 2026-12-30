/* Private benchmark hooks. Counts are per lane. Only the separate
 * trace trials enable kernel tracing or sample the semaphore path. */
#include <trace.h>
#include "window.h"
enum { Ring=16384, Limit=524288, Maxidle=65536 };
typedef struct Span Span;
struct Span {
	vlong start, end;
};
typedef struct Lane Lane;
struct Lane {
	int pid, ctl, count, credit, turns;
	vlong mark[4];
	Span *idle;
	uchar *why;
};
static Lane lane[4];
static int tfd=-1, total, peak, mono;
static Traceevent *events;
static Along reader;

static vlong
stamp(void)
{
	vlong t;
	t = mono ? uptime() : nsec();
	if(t < 0)
		sysfatal("probe clock: %r");
	return t;
}

static void
drain(void)
{
	int bytes, n;
	if(tfd<0 || !acasl(&reader,0,1))
		return;
	if(total+Ring>Limit)
		sysfatal("trace buffer full");
	bytes=read(tfd, events+total, Ring*sizeof(Traceevent));
	if(bytes<0 || bytes%sizeof(Traceevent))
		sysfatal("trace read: %r");
	n=bytes/sizeof(Traceevent);
	if(n==Ring)
		sysfatal("kernel ring full");
	if(n>peak)
		peak=n;
	total+=n;
	aswapl(&reader,0);
}

static void
prepare(NvScheduler *machine)
{
	int i;
	char *arg;

	setupwindow();
	arg=getenv("detail");
	if(!arg || (strcmp(arg,"0") && strcmp(arg,"1")))
		sysfatal("detail");
	i=atoi(arg);
	free(arg);
	if(!i)
		return;
	mono = uptime()>=0;
	if(sizeof(Traceevent)!=16 || sizeof(Span)!=16)
		sysfatal("trace layout");
	for(i=0;i<machine->nsched;i++){
		lane[i].idle=mallocz(Maxidle*sizeof(Span),1);
		lane[i].why=mallocz(Maxidle,1);
		if(!lane[i].idle || !lane[i].why)
			sysfatal("lane allocation");
	}
	events=malloc(Limit*sizeof(Traceevent));
	tfd=open("/proc/trace",OREAD);
	if(!events || tfd<0)
		sysfatal("trace open: %r");
	drain();
	peak=total=0;
}

static void
marker(Lane *l,int i)
{
	l->mark[i]=stamp();
	if(write(l->ctl,"event",5)!=5)
		sysfatal("event: %r");
	l->mark[i+1]=stamp();
}

static void
beginlane(NvSched *sc)
{
	char path[64];
	Lane *l;
	l=lane+sc->index;
	l->pid=getpid();
	if(tfd>=0){
		snprint(path,sizeof path,"/proc/%d/ctl",l->pid);
		l->ctl=open(path,OWRITE);
		if(l->ctl<0 || write(l->ctl,"trace 1",7)!=7)
			sysfatal("trace on: %r");
		marker(l,0);
	}
	beginwindow(sc);
}

static void
endlane(NvSched *sc)
{
	Lane *l;
	endwindow(sc);
	if(tfd>=0){
		l=lane+sc->index;
		marker(l,2);
		if(write(l->ctl,"trace 0",7)!=7)
			sysfatal("trace off: %r");
		close(l->ctl);
	}
}

/* No timer, offload, external input or cancellation. Posting an idle
 * credit is serialized by the destination shard or the all-shard gate.
 * The extra unconditional stop credit may remain unused. */
static void
post(NvSched *sc,int why)
{
	Lane *l;
	if(tfd>=0){
		l=lane+sc->index;
		if(l->credit>=Maxidle)
			sysfatal("credit limit");
		l->why[l->credit++]=why;
	}
	semrelease(sc->sem,1);
}

static int
timedidle(NvSched *sc)
{
	int rc;
	Lane *l;
	Span *sp;
	if(tfd<0)
		return semacquire(sc->sem,1);
	l=lane+sc->index;
	if(l->count>=Maxidle)
		sysfatal("span limit");
	sp=l->idle+l->count++;
	sp->start=stamp();
	rc=semacquire(sc->sem,1);
	sp->end=stamp();
	if(rc!=1)
		sysfatal("interrupted sleep");
	return rc;
}

static void
finishprobe(NvScheduler *s)
{
	int i,fd,n;
	Lane *l;
	reportwindows(s);
	if(tfd<0)
		return;
	drain();
	close(tfd);
	print("trace %d %d %d\n",total,peak,mono);
	fd=create("samples",OWRITE|OEXCL,0600);
	if(fd<0)
		sysfatal("samples: %r");
	for(i=0;i<active;i++){
		l=lane+i;
		if(l->count!=s->sched[i]->sleeps || l->credit<l->count || l->credit>l->count+1 ||
		   (l->credit>l->count && l->why[l->count]!=8))
			sysfatal("credit mismatch %d %d %d",i,l->credit,l->count);
		print("lane %d %d %d %lld %lld %lld %lld\n",i,l->pid,l->count,
			l->mark[0],l->mark[1],l->mark[2],l->mark[3]);
		n=l->count*sizeof(Span);
		if(n && (write(fd,l->idle,n)!=n || write(fd,l->why,l->count)!=l->count))
			sysfatal("samples write: %r");
	}
	n=total*sizeof(Traceevent);
	if(n && write(fd,events,n)!=n)
		sysfatal("events write: %r");
	close(fd);
}
