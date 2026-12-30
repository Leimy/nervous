/* Two processes, one waiter.  No Nervous code, timers for pacing,
 * priority changes or CPU pinning.  See README.md for the protocol. */
#include <u.h>
#include <libc.h>
#include <tos.h>
#include <trace.h>

enum { Maxround = 512, Ring = 16384, Compute, Yield, Block };
typedef struct Sample Sample;
struct Sample {
	vlong arm, post, returned, afterwork, ack;
	ulong delay;
};
static Sample sample[Maxround];
static Traceevent events[Ring];
static long wake, ack;
static uvlong hz;
static int mono;
static vlong marks[4];
static ulong value = 1234567;

static vlong
stamp(void)
{
	vlong t;

	t = mono ? uptime() : nsec();
	if(t < 0)
		sysfatal("no clock: %r");
	return t;
}

/* Elapsed budget, not a cross-CPU timestamp. No system calls here. */
static void
compute(ulong us)
{
	uvlong start, now, limit;
	ulong x;
	int j;

	x = value;
	limit = hz * us / 1000000;
	cycles(&start);
	do {
		for(j=0; j<32; j++)
			x = 1664525UL*x + 1013904223UL;
		cycles(&now);
	} while(now-start < limit);
	value = x;
}

static void
acquire(long *s)
{
	if(semacquire(s, 1) != 1)
		sysfatal("semacquire: %r");
}

/* Current kernels timestamp trace events with uptime. Older kernels
 * use nsec. Bracket two kernel events to verify the chosen timebase. */
static void
marker(int fd, int i)
{
	marks[i] = stamp();
	if(write(fd, "event", 5) != 5)
		sysfatal("event: %r");
	marks[i+1] = stamp();
}

static void
waiter(int n, int traced)
{
	char path[64];
	int i, fd;

	alarm(30000);
	fd = -1;
	if(traced){
		snprint(path, sizeof path, "/proc/%d/ctl", getpid());
		fd = open(path, OWRITE);
		if(fd < 0 || write(fd, "trace 1", 7) != 7)
			sysfatal("enable trace: %r");
		marker(fd, 0);
	}
	for(i=0; i<n; i++){
		/* Acknowledge the previous sample, or announce startup. */
		sample[i].arm = stamp();
		semrelease(&ack, 1);
		acquire(&wake);
		sample[i].returned = stamp();
	}
	if(traced){
		marker(fd, 2);
		if(write(fd, "trace 0", 7) != 7)
			sysfatal("disable trace: %r");
		close(fd);
	}
	semrelease(&ack, 1);
	_exits(nil);
}

static int
drain(int fd)
{
	long bytes;
	int n;

	n = 0;
	for(;;){
		if(n == Ring)
			sysfatal("trace ring full");
		bytes = read(fd, events+n, (Ring-n)*sizeof(Traceevent));
		if(bytes < 0 || bytes%sizeof(Traceevent))
			sysfatal("trace read: %r");
		if(bytes == 0)
			return n;
		n += bytes/sizeof(Traceevent);
	}
}

void
main(int argc, char **argv)
{
	int i, n, mode, pid, fd, traced, count;
	ulong seed;
	Waitmsg *m;
	Sample *s;
	Traceevent *e;

	if(argc != 5 || (n=atoi(argv[2]))<1 || n>Maxround)
		sysfatal("usage: semwake compute|yield|block rounds seed trace|plain");
	if(strcmp(argv[1], "compute") == 0)
		mode = Compute;
	else if(strcmp(argv[1], "yield") == 0)
		mode = Yield;
	else if(strcmp(argv[1], "block") == 0)
		mode = Block;
	else
		sysfatal("bad mode");
	seed = strtoul(argv[3], nil, 10);
	traced = strcmp(argv[4], "trace") == 0;
	if(!traced && strcmp(argv[4], "plain") != 0)
		sysfatal("bad trace setting");
	mono = uptime() >= 0;
	stamp();
	hz = _tos->cyclefreq;
	if(hz < 1000000 || hz > 100000000000ULL)
		sysfatal("no usable cycle clock");
	for(i=0; i<n; i++){
		seed = 1664525UL*seed + 1013904223UL;
		sample[i].delay = 100 + ((seed>>8)%10000);
	}
	alarm(30000);
	fd = -1;
	if(traced){
		fd = open("/proc/trace", OREAD);
		if(fd < 0)
			sysfatal("open trace: %r");
		drain(fd);
	}
	pid = rfork(RFPROC|RFMEM);
	if(pid < 0)
		sysfatal("rfork: %r");
	if(pid == 0)
		waiter(n, traced);

	acquire(&ack);
	for(i=0; i<n; i++){
		s = &sample[i];
		compute(s->delay);
		s->post = stamp();
		semrelease(&wake, 1);
		if(mode != Block){
			if(mode == Yield && sleep(0)<0)
				sysfatal("yield: %r");
			compute(15000);
			s->afterwork = stamp();
		}
		acquire(&ack);
		s->ack = stamp();
	}
	m = wait();
	if(m == nil || m->pid != pid || m->msg[0])
		sysfatal("waiter failed: %s", m ? m->msg : "join");
	alarm(0);
	if(wake || ack)
		sysfatal("unconsumed credits");
	count = 0;
	if(traced){
		count = drain(fd);
		close(fd);
	}
	print("run %s %d %s %s %d %llud %lud\n",argv[1], n, argv[3], argv[4], pid, hz, value);
	print("clock %s %lld %lld %lld %lld\n",mono ? "uptime" : "nsec",
		marks[0], marks[1], marks[2], marks[3]);
	for(i=0; i<n; i++){
		s = &sample[i];
		print("sample %d %lud %lld %lld %lld %lld %lld\n",i,s->delay,
			s->arm,s->post,s->returned,s->afterwork,s->ack);
	}
	for(i=0; i<count; i++){
		e = events+i;
		if(e->pid == pid)
			print("event %lud %lld\n",e->etype,e->time);
	}
	print("complete %d\n", n);
	exits(nil);
}
