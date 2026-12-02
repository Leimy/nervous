#include <tos.h>

enum { Owners = 4, Capacity = 2048 };
typedef struct Sample Sample;
struct Sample {
	uvlong begin, end, batches, cpu, parks, fires;
	uvlong ns[Capacity];
	int n, helpers;
};
static Sample samples[Owners];
static NvTerm workerpid[Owners], timerpid[Owners];
static uvlong batches[Owners], measurestart, measureend;
static Along finished;

static uvlong
cpuclock(void)
{
	alarm(0);
	return _tos->pcycles;
}

static void
timeoutsample(NvScheduler *s, NvSched *sc, NvTerm pid, uvlong now, uvlong due)
{
	Sample *p = &samples[sc->index];

	if(pid != timerpid[sc->index] || now < measurestart || p->end)
		return;
	if(!p->begin){
		p->begin = now;
		p->batches = batches[sc->index];
		p->parks = sc->sleeps;
		p->fires = sc->timerwakes;
		p->cpu = cpuclock();
		return;
	}
	if(now < due || p->n >= Capacity)
		sysfatal("bad wake sample");
	p->ns[p->n++] = now-due;
	if(now >= measureend){
		p->end = now;
		p->batches = batches[sc->index]-p->batches;
		p->parks = sc->sleeps-p->parks;
		p->fires = sc->timerwakes-p->fires;
		p->cpu = cpuclock()-p->cpu;
		if(aincl(&finished, 1) == Owners)
			nvmachineinterrupt(s);
	}
}
