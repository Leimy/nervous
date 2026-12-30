/* Inspect the private site table in a test build, as in selector.c.
 * Also check the release point: a missing fence may pass a live race. */
#define coherence observefence
#define nvjitsync observeloop
#include "../../lib/loopjit.c"
#undef coherence
#undef nvjitsync
#include "nvproc.h"
#include "nvsched.h"

extern void coherence(void);
extern void nvjitsync(void);
static Along loopsync, avlsync;
static Shared *watch;
static int fenced;
static long started;

void
observeloop(void)
{
	nvjitsync();
	aincl(&loopsync, 1);
}

void
observeavl(void)
{
	nvjitsync();
	aincl(&avlsync, 1);
}

void
observefence(void)
{
	coherence();
	/* Only the writer can change this state. The later unlock fence
	 * cannot satisfy the check once Dual is visible. */
	if(watch && watch->other && agetl(&watch->state) == Ready)
		fenced++;
}

static void
finish(NvExec *e)
{
	int state;

	do
		state = nvexecruninline(e, 1000);
	while(state == NvYield);
	if(state != NvDone || e->result->root != nvatomlookup("ok"))
		sysfatal("callback result, state %d", state);
	nvexecfree(e);
}

void
main(int argc, char **argv)
{
	static NvSched sc[2];
	NvExec writer, reader;
	NvHeap h;
	NvModule *m;
	NvTerm arg;
	Biobuf *in;
	Waitmsg *w;
	LoopSite *first, *alt;
	char err[128];
	int i, pid, state, j, mask, seen;

	if(argc != 2 || (in = Bopen(argv[1], OREAD)) == nil)
		sysfatal("open module");
	m = nvread(in, argv[1], err, sizeof err);
	Bterm(in);
	if(!m || nvverify(m, err, sizeof err) < 0)
		sysfatal("verify: %s", err);
	nvheapinit(&h, 0);
	arg = nvtuple(&h, nil, 0);
	nvavlstart(m, 2);
	nvloopstart(m, 2);
	if(!workers || !variants ||
	   nvexecinit(&writer, m, "sum_first", arg, 0, nil, 0, err, sizeof err) < 0 ||
	   nvexecinit(&reader, m, "map_first", arg, 0, nil, 0, err, sizeof err) < 0)
		sysfatal("shared callback init");
	sc[1].index = 1;
	writer.sched = &sc[0];
	reader.sched = &sc[1];
	writer.countedloops = reader.countedloops = 1;

	/* Stop in the arithmetic fold, before the allocating callback. */
	while(!callbacksites)
		if(nvexecruninline(&writer, 127) != NvYield)
			sysfatal("no first callback");
	for(i = 0; i < m->nfunc; i++)
		if(agetl(&shared[i].state) == Ready && sites[i].callback)
			break;
	if(i == m->nfunc || callbacksites != 1 || shared[i].other || sites[i].update)
		sysfatal("first callback");
	watch = &shared[i];
	first = &sites[i];
	if(workers[0].warm[i].synced != 1 || workers[1].warm[i].synced != 0)
		sysfatal("first-use state leaked to the reader");

	pid = rfork(RFPROC|RFMEM);
	if(pid < 0)
		sysfatal("rfork: %r");
	if(pid == 0){
		alarm(10000);
		semrelease(&started, 1);
		/* No further rendezvous before consuming the published site. */
		while((state = agetl(&watch->state)) == Ready)
			;
		alt = watch->other;
		if(state != Dual || !alt || !alt->text || alt->text == first->text ||
		   !alt->callback || alt->callback == first->callback || !alt->update ||
		   alt->pc != first->pc || alt->keep != first->keep)
			_exits("incomplete second callback");
		finish(&reader);
		if(!workers[1].updates)
			_exits("second callback interpreted");
		_exits(nil);
	}
	while(semacquire(&started, 1) < 0)
		;
	finish(&writer);
	w = wait();
	if(!w || w->pid != pid || *w->msg)
		sysfatal("callback reader: %s", w ? w->msg : "missing");
	free(w);
	if(fenced != 1 || callbacksites != 2 || !workers[0].updates)
		sysfatal("second callback: %d release fences, %d sites", fenced, callbacksites);
	/* Both schedulers used both variants in opposite orders. The
	 * repeated walks also share one pre-fork set of AVL templates. */
	if(workers[0].warm[i].synced != 3 || workers[1].warm[i].synced != 3)
		sysfatal("missing primary or alternate sync");
	seen = 0;
	for(i = 0; i < 2; i++)
		for(j = 0; j < m->nfunc; j++){
			mask = workers[i].warm[j].synced;
			seen += (mask & 1) + ((mask >> 1) & 1);
		}
	if(agetl(&loopsync) != seen || agetl(&avlsync) != 2)
		sysfatal("first use: %ld calls for %d loop variants, %ld AVL", agetl(&loopsync), seen, agetl(&avlsync));
	print("ok - first use per scheduler, %d loop variants, 2 AVL syncs\n", seen);
	print("ok - second callback fenced before Dual, %llud native updates on the reader\n",
		workers[1].updates);
	nvloopstop(0);
	nvavlstop(0);
	nvmodulefree(m);
	nvheapfree(&h);
	exits(nil);
}
