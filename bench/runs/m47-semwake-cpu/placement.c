/* 9front/vz64. Only inspect the processes of this test. */
#include <u.h>
#include <libc.h>
#include <tos.h>
#include <trace.h>

enum { Ncpu=10, N=64, Ring=16384 };
extern int procsize, offaff, offpid, offstate, offwired, runstate, rdystate;

typedef struct Stat Stat;
struct Stat {
	ulong cs, intr, calls;
	int idle;
};
typedef struct Sample Sample;
struct Sample {
	int delay, before, poster, affinity, queued, resumed;
	vlong arm, posting, post, seen, returned, checked, after, awake, parked;
	vlong quiet[Ncpu];
	Stat a[Ncpu], b[Ncpu];
};
static Sample rounds[N];
static Traceevent events[Ring];
static long wake, ack, done, start;
static int n, hot, yield, watch, from, to;
static Along signal;
static uvlong hz;
static vlong marks[4];
static ulong value;

static void
acquire(long *p)
{
	if(semacquire(p, 1) != 1)
		sysfatal("semacquire: %r");
}

static int
file(int pid, char *leaf, int mode)
{
	char path[64];
	int fd;

	snprint(path, sizeof path, "/proc/%d/%s", pid, leaf);
	fd = open(path, mode);
	if(fd < 0)
		sysfatal("open %s: %r", path);
	return fd;
}

static int
field(int fd, int off)
{
	int x;

	if(pread(fd, &x, sizeof x, off) != sizeof x)
		sysfatal("proc field %d: %r", off);
	return x;
}

static int
check(int fd, int want)
{
	int cpu;

	cpu = field(fd, offaff);
	if(cpu<0 || cpu>=Ncpu || (want>=0 && cpu!=want))
		sysfatal("CPU %d, expected %d", cpu, want);
	return cpu;
}

static int
setup(int cpu, int trace)
{
	int pid, fd, ctl;
	uchar wired;
	char b[2];

	alarm(30000);
	pid = getpid();
	fd = file(pid, "proc", OREAD);
	ctl = file(pid, "ctl", OWRITE);
	if(cpu >= 0){
		if(fprint(ctl, "wired %d", cpu) <= 0 || sleep(1)<0)
			sysfatal("wire: %r");
	}
	if(pread(fd, b, 2, procsize-1)!=1 || field(fd, offpid)!=pid
	|| field(fd, offstate)!=runstate || pread(fd, &wired, 1, offwired)!=1
	|| wired!=(cpu>=0))
		sysfatal("check kernel headers and /proc layout");
	check(fd, cpu);
	if(trace && write(ctl, "trace 1", 7)!=7)
		sysfatal("enable trace: %r");
	close(ctl);
	return fd;
}

static void
mark(int fd, int i)
{
	marks[i] = uptime();
	if(write(fd, "event", 5)!=5)
		sysfatal("marker: %r");
	marks[i+1] = uptime();
}

static void
stats(int fd, Stat *out)
{
	char b[4096], *p, *end;
	int i, j, len;
	ulong v[10];

	len = pread(fd, b, sizeof b-1, 0);
	if(len<=0)
		sysfatal("sysstat: %r");
	b[len] = 0;
	p = b;
	for(i=0; i<Ncpu; i++){
		for(j=0; j<10; j++){
			v[j] = strtoul(p, &end, 10);
			if(p==end)
				sysfatal("short sysstat");
			p = end;
		}
		if(v[0]!=i)
			sysfatal("CPU numbering");
		out[i].cs = v[1];
		out[i].intr = v[2];
		out[i].calls = v[3];
		out[i].idle = v[8];
	}
	if(strchr(p, '\n')==nil || strchr(p, '\n')[1])
		sysfatal("expected %d CPUs", Ncpu);
}

static ulong
compute(ulong x, ulong us)
{
	uvlong a, b, limit;
	int j;

	limit = hz * us / 1000000;
	cycles(&a);
	do{
		for(j=0; j<32; j++)
			x = 1664525UL*x + 1013904223UL;
		cycles(&b);
	}while(b-a<limit);
	return x;
}

static void
waiter(int statfd)
{
	int i, fd, ctl;
	Sample *s;

	fd = setup(to, 1);
	ctl = file(getpid(), "ctl", OWRITE);
	mark(ctl, 0);
	for(i=0; i<n; i++){
		s = rounds+i;
		s->before = check(fd, to);
		if(hot)
			semrelease(&start, 1);
		s->arm = uptime();
		semrelease(&ack, 1);
		acquire(&wake);
		s->returned = uptime();
		s->resumed = check(fd, to);
		s->checked = uptime();
		stats(statfd, s->b);
	}
	mark(ctl, 2);
	semrelease(&ack, 1);
	acquire(&done);
	_exits(nil);
}

/* In the hot control a third process keeps the destination awake.
 * It sees a shared flag, computes for 250 us, then blocks on start.
 * It never signals the waiter or touches the wake semaphore. */
static void
helper(void)
{
	int i;
	ulong x;

	setup(to, 0);
	x = 3;
	for(i=0; i<n; i++){
		acquire(&start);
		rounds[i].awake = uptime();
		while(agetl(&signal)<=i)
			;
		x = compute(x, 250);
		rounds[i].parked = uptime();
	}
	acquire(&done);
	_exits(nil);
}

/* Separate observation arm. Record a conservative lower bound on
 * how long each CPU has seen no new IRQ. Do not query the waiter. */
static void
observe(int fd, Sample *s)
{
	Stat now[Ncpu];
	vlong t;
	int j;

	while((t=uptime())-s->seen < 15000000){
		stats(fd, now);
		for(j=0; j<Ncpu; j++)
			if(now[j].intr==s->a[j].intr)
				s->quiet[j] = t;
		value = compute(value, 75);
	}
}

static int
drain(int fd)
{
	int count, bytes;

	count = 0;
	for(;;){
		if(count==Ring)
			sysfatal("trace ring full");
		bytes = read(fd, events+count, (Ring-count)*sizeof(Traceevent));
		if(bytes<0 || bytes%sizeof(Traceevent))
			sysfatal("trace read: %r");
		if(bytes==0)
			return count;
		count += bytes/sizeof(Traceevent);
	}
}

void
main(int argc, char **argv)
{
	int i, j, pid, peer, parent, statfd, fd, tf, count, hp, state;
	ulong seed;
	Sample *s;
	Traceevent *e;
	Stat *a, *b;
	Waitmsg *m;

	if(argc!=6 || (n=atoi(argv[2]))<1 || n>N)
		sysfatal("usage: placement compute|yield|hot|watch rounds seed posterCPU waiterCPU");
	seed = strtoul(argv[3], nil, 10);
	from = atoi(argv[4]);
	to = atoi(argv[5]);
	yield = strcmp(argv[1], "yield")==0;
	hot = strcmp(argv[1], "hot")==0;
	watch = strcmp(argv[1], "watch")==0;
	if((!hot && !watch && !yield && strcmp(argv[1], "compute")!=0)
	|| (hot && (from<0 || to<0 || from==to))
	|| from>=Ncpu || to>=Ncpu || from < -1 || to < -1)
		sysfatal("bad arguments");
	hz = _tos->cyclefreq;
	if(uptime()<0 || hz<1000000 || hz>100000000000ULL)
		sysfatal("clocks");
	statfd = open("/dev/sysstat", OREAD);
	tf = open("/proc/trace", OREAD);
	if(statfd<0 || tf<0)
		sysfatal("open stats or trace: %r");
	drain(tf);
	stats(statfd, rounds[0].a);
	for(i=0; i<n; i++){
		seed = 1664525UL*seed + 1013904223UL;
		rounds[i].delay = 100 + ((seed>>8)%10000);
	}
	parent = getpid();
	hp = -1;
	if(hot){
		hp = rfork(RFPROC|RFMEM|RFFDG);
		if(hp<0)
			sysfatal("helper: %r");
		if(hp==0)
			helper();
	}
	pid = rfork(RFPROC|RFMEM|RFFDG);
	if(pid<0)
		sysfatal("waiter: %r");
	if(pid==0)
		waiter(statfd);
	fd = setup(from, 1);
	peer = file(pid, "proc", OREAD);
	acquire(&ack);
	value = 1234567;
	for(i=0; i<n; i++){
		s = rounds+i;
		value = compute(value, s->delay);
		stats(statfd, s->a);
		s->posting = uptime();
		s->poster = check(fd, from);
		s->post = uptime();
		semrelease(&wake, 1);
		if(hot)
			aswapl(&signal, i+1);
		if(yield && sleep(0)<0)
			sysfatal("yield: %r");
		state = field(peer, offstate);
		s->affinity = field(peer, offaff);
		s->queued = state==rdystate && field(peer, offstate)==rdystate;
		s->seen = uptime();
		if(watch)
			observe(statfd, s);
		else
			value = compute(value, 15000);
		s->after = uptime();
		acquire(&ack);
	}
	semrelease(&done, hot+1);
	for(i=0; i<=hot; i++){
		m = wait();
		if(m==nil || (m->pid!=pid && m->pid!=hp) || m->msg[0])
			sysfatal("child: %s", m ? m->msg : "join");
		free(m);
	}
	alarm(0);
	if(wake || ack || start || done)
		sysfatal("unconsumed credit");
	count = drain(tf);
	close(tf);
	print("run %s %d %s %d %d %d %d %llud %lud\n",
		argv[1], n, argv[3], from, to, parent, pid, hz, value);
	print("clock %lld %lld %lld %lld\n", marks[0],marks[1],marks[2],marks[3]);
	for(i=0; i<n; i++){
		s = rounds+i;
		print("sample %d %d %d %d %d %d %d %lld %lld %lld %lld %lld %lld %lld %lld %lld\n",
			i,s->delay,s->before,s->poster,s->queued,s->affinity,s->resumed,
			s->arm,s->posting,s->post,s->seen,s->returned,s->checked,
			s->after,s->awake,s->parked);
		for(j=0; j<Ncpu; j++){
			a = s->a+j;
			b = s->b+j;
			print("cpu %d %lud %lud %lud %d %lld\n", j, b->cs-a->cs, b->intr-a->intr,
				b->calls-a->calls, a->idle, s->quiet[j]);
		}
	}
	for(i=0; i<count; i++){
		e = events+i;
		if(e->pid==pid || e->pid==parent)
			print("event %c %lud %lld\n", e->pid==pid ? 'w' : 'p', e->etype, e->time);
	}
	print("complete %d\n", n);
	exits(nil);
}
