#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../../include/nervous.h"
#include "../../include/nvbc.h"
#include "../../include/nvvm.h"
#include "../../include/nvexec.h"
#include "../../include/nvcompile.h"
#include "../../include/nvproc.h"
#include "../../include/nvsched.h"

static void
check(int ok, char *why)
{
	if(!ok)
		sysfatal("exitstorm: %s", why);
}

static NvModule *
module(char *file)
{
	Parser p;
	Program *pr;
	NvModule *m;
	Dir *d;
	char *src, err[256];
	long n;
	int fd;

	fd = open(file, OREAD);
	check(fd >= 0, "open source");
	d = dirfstat(fd);
	check(d != nil, "stat source");
	check(d->length > 0 && d->length <= 1024*1024, "source size");
	n = d->length;
	free(d);
	src = malloc(n+1);
	check(src != nil, "source allocation");
	check(readn(fd, src, n) == n, "read source");
	close(fd);
	src[n] = 0;
	pr = parseprogram(&p, file, src, n);
	free(src);
	check(pr != nil, p.err);
	m = nvcompile(pr, err, sizeof err);
	programfree(pr);
	check(m != nil, err);
	return m;
}


/* Shared by rfork schedulers. Read the counters only after join. */
static Lock accountlock;
static uvlong allocations, releases;

void
nvfragaccount(int allocated)
{
	lock(&accountlock);
	if(allocated)
		allocations++;
	else
		releases++;
	unlock(&accountlock);
}

static void
storm(NvModule *m, int ns)
{
	enum { Flooders = 4, Sends = 5000, Quit = 100 };
	NvScheduler *s;
	NvLimits l;
	NvMemstats mem;
	NvHeap h;
	NvTerm av[3], arg, pid, result, root, victim;
	int i;
	uvlong accepted, dropped;
	char err[256];

	allocations = releases = 0;
	memset(&l, 0, sizeof l);
	l.maxprocess = Flooders+2;
	l.maxmailbox = 2*1024*1024;
	l.maxmessage = 128*1024;
	l.maxframe = 1024;
	l.maxtermdepth = NvMaxtermdepth;
	l.maxduration = NvMaxduration;
	l.maxatom = 65536;
	s = mallocz(sizeof *s, 1);
	check(s != nil, "machine allocation");
	check(nvschedinit(s, m, &l, 1, 1000, err, sizeof err) == 0, err);
	check(nvschedsetnsched(s, ns, err, sizeof err) == 0, err);
	nvheapinit(&h, 0);
	/* Start the source fixture's processes before dispatch so the victim
	 * and flooders have known homes, even on a lightly loaded guest. */
	av[0] = nvint(nil, Flooders);
	av[1] = nvint(nil, 0);
	arg = nvtuple(&h, av, 2);
	check(nvschedspawnroot(s, "collect", arg, &root, err, sizeof err) == 0, err);
	av[0] = nvint(nil, Quit);
	arg = nvtuple(&h, av, 1);
	check(nvschedspawn(s, "victim", arg, &victim, err, sizeof err) == 0, err);
	av[0] = root;
	av[1] = victim;
	av[2] = nvint(nil, Sends);
	arg = nvtuple(&h, av, 3);
	for(i=0; i<Flooders; i++){
		check(nvschedspawn(s, "flooder", arg, &pid, err, sizeof err) == 0, err);
		if(ns > 1)
			check(nvprocsteal(&s->runtime, nvpidslot(pid), 1+i%(ns-1)) == 0,
				"place remote flooder");
	}
	nvheapfree(&h);
	check(nvmachinerun(s, err, sizeof err) == NvSchedDone, err);
	check(s->rootstate == NvRootDone && s->rootvalue != nil, "missing root result");
	result = s->rootvalue->root;
	check(nvtermkind(result) == Vtuple && nvtuplelen(result) == 2 &&
		nvtermkind(nvtupleelem(result,0)) == Vatom &&
		strcmp(nvtermatom(nvtupleelem(result,0)), "done") == 0 &&
		nvtermkind(nvtupleelem(result,1)) == Vint &&
		nvtermint(nvtupleelem(result,1)) == Flooders*Sends, "flooder reports");
	check(s->runtime.nlive == 0 && s->completed == Flooders+1 &&
		s->exited == 1 && s->faulted == 0 && s->lastexit != nil &&
		nvtermkind(s->lastexit->root) == Vatom &&
		strcmp(nvtermatom(s->lastexit->root), "enough") == 0, "exit accounting");
	accepted = s->runtime.nsent;
	dropped = s->runtime.ndropped;
	check(accepted+dropped == Flooders*(Sends+1) && accepted >= Quit+Flooders &&
		(ns > 1 || dropped > 0), "accepted and dead-PID send counts");
	if(ns == 1)
		check(accepted > Quit+Flooders, "victim must exit with a queued backlog");
	nvschedmemory(s, &mem);
	check(mem.nmailbox == 0 && mem.mailboxbytes == 0 && mem.nadopted == 0 &&
		mem.adoptedbytes == 0 && mem.ncollecting == 0 && mem.nexec == 0,
		"message storage after join");
	check(allocations >= accepted && allocations == releases+2,
		"only root result and exit reason may remain after join");
	nvschedfree(s);
	free(s);
	check(allocations == releases, "fragment allocation/free imbalance after teardown");
	print("ok - exitstorm N=%d accepted=%llud dropped=%llud backlog=%llud "
		"allocated=%llud freed=%llud queued=0 adopted=0 outstanding=0\n",
		ns, accepted, dropped, accepted-Quit-Flooders, allocations, releases);
}

void
main(int argc, char **argv)
{
	NvModule *m;
	int ns;

	if(argc != 2)
		sysfatal("usage: exitstormtest exitstorm.nv");
	m = module(argv[1]);
	for(ns=1; ns<=4; ns*=2)
		storm(m, ns);
	nvmodulefree(m);
	exits(nil);
}
