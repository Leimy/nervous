#include <u.h>
#include <libc.h>
#include <bio.h>
#include <trace.h>

enum { Empty, Sleep, Credit, Zero, Nop, Nphase = 5 };
static char *opname[] = {"empty","sleep","credit","zero"};
static long sem;
static int tickfd, trfd = -1, ctl = -1, pid;
static uvlong hz;
static Traceevent ev[4096];

typedef struct Sample Sample;
struct Sample {
	int block, op, phase, tick0, tick1, rc, nsleep, valid;
	vlong phaseus, edgewidth, elapsed, blocked, ready;
};

static uvlong
ticks(void)
{
	uvlong t = fastticks(nil);
	if(t == ~(uvlong)0) sysfatal("fastticks: %r");
	return t;
}

/* TReal, third 12-byte field, uses CPU 0 ticks expressed in ms. */
static int
coarse(void)
{
	char b[13];
	if(pread(tickfd,b,12,24)!=12) sysfatal("cputime: %r");
	b[12]=0;
	return atoi(b);
}

static void
atphase(Sample *s)
{
	uvlong lo, hi, now, target;
	int t = coarse();
	lo = ticks();
	while(coarse()==t)
		lo = ticks();
	hi = ticks();
	s->edgewidth = (hi-lo)*1000000/hz;
	target = hi + (200 + 2000*s->phase)*hz/1000000;
	do now=ticks(); while(now<target);
	s->phaseus = (now-hi)*1000000/hz;
}

static void
events(Sample *s)
{
	int i, n, state;
	vlong prev;
	n=read(trfd,ev,sizeof ev);
	if(n<0 || n==sizeof ev || n%sizeof ev[0]) sysfatal("trace read: %d %r",n);
	if(s==nil) return;
	s->valid=1;
	state=SRun;
	prev=0;
	for(i=0;i<n/sizeof ev[0];i++){
		if(ev[i].pid!=pid) continue;
		if(ev[i].time<prev) s->valid=0;
		switch(ev[i].etype){
		case SSleep:
			if(state!=SRun) s->valid=0;
			s->nsleep++;
			break;
		case SReady:
			if(state!=SSleep && state!=SRun) s->valid=0;
			if(state==SSleep) s->blocked+=ev[i].time-prev;
			break;
		case SRun:
			if(state!=SReady) s->valid=0;
			s->ready+=ev[i].time-prev;
			break;
		default:
			continue;
		}
		prev=ev[i].time;
		state=ev[i].etype;
	}
	if(state!=SRun) s->valid=0;
}

static void
measure(Sample *s)
{
	uvlong a,b;
	if(s->phase>=0) atphase(s);
	if(s->op==Credit && semrelease(&sem,1)!=1) sysfatal("release: %r");
	if(trfd>=0) events(nil);
	s->tick0=coarse();
	a=ticks();
	switch(s->op){
	case Empty: case Credit: s->rc=tsemacquire(&sem,1); break;
	case Sleep: s->rc=sleep(1); break;
	case Zero: s->rc=tsemacquire(&sem,0); break;
	}
	b=ticks();
	s->tick1=coarse();
	if(trfd>=0) events(s);
	s->elapsed=(b-a)*1000000000ULL/hz;
	if(s->rc!=(s->op==Credit) || sem!=0 || b<a || s->tick1<s->tick0)
		sysfatal("bad %s result %d semaphore %ld", opname[s->op],s->rc,sem);
}

void
main(int argc,char **argv)
{
	int blocks, phased, n, i, j, k, b, count, order[Nop*Nphase], tmp;
	char path[64];
	Biobuf out;
	Sample *samples, *s;
	if(argc!=4 || (strcmp(argv[1],"natural") && strcmp(argv[1],"phase")) ||
	   (strcmp(argv[3],"trace") && strcmp(argv[3],"plain")))
		sysfatal("usage: semtime natural|phase blocks plain|trace");
	blocks=atoi(argv[2]);
	if(blocks<1 || blocks>10000) sysfatal("block count");
	phased=strcmp(argv[1],"phase")==0;
	n=phased ? Nop*Nphase : 1;
	count=blocks*n;
	samples=mallocz(count*sizeof *samples,1);
	tickfd=open("/dev/cputime",OREAD);
	if(samples==nil || tickfd<0 || fastticks(&hz)==~(uvlong)0 || hz==0) sysfatal("setup: %r");
	pid=getpid();
	if(strcmp(argv[3],"trace")==0){
		trfd=open("/proc/trace",OREAD);
		snprint(path,sizeof path,"/proc/%d/ctl",pid);
		ctl=open(path,OWRITE);
		if(trfd<0 || ctl<0 || write(ctl,"trace 1",7)!=7) sysfatal("trace setup: %r");
	}
	srand(701);
	for(b=0;b<blocks;b++){
		for(j=0;j<n;j++) order[j]=j;
		for(j=n-1;j>0;j--){
			k=nrand(j+1); tmp=order[j]; order[j]=order[k]; order[k]=tmp;
		}
		for(j=0;j<n;j++){
			s=&samples[b*n+j]; s->block=b;
			s->op=phased ? order[j]/Nphase : Empty;
			s->phase=phased ? order[j]%Nphase : -1;
			measure(s);
		}
	}
	if(trfd>=0){
		if(write(ctl,"trace 0",7)!=7) sysfatal("trace off: %r");
		close(ctl); close(trfd);
	}
	Binit(&out,1,OWRITE);
	Bprint(&out,"block op phase phase_us edge_us ticks_before_ms ticks_after_ms rc elapsed_ns sleeps valid blocked_ns ready_ns\n");
	for(i=0;i<count;i++){
		s=&samples[i];
		Bprint(&out,"%d %s %d %lld %lld %d %d %d %lld %d %d %lld %lld\n",
			s->block,opname[s->op],s->phase,s->phaseus,s->edgewidth,s->tick0,s->tick1,s->rc,
			s->elapsed,s->nsleep,s->valid,s->blocked,s->ready);
	}
	Bterm(&out);
	exits(nil);
}
