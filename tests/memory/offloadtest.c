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

/*
 * D074 off-process collection: ownership/wakeup/teardown lifecycle
 * tests (M08-T04c). Every scenario uses nvschedgchold to park a launched
 * collector deterministically before it publishes completion (before it
 * sets the heap idle and semrelease's), instead of racing real
 * scheduling timing: engage the hold, observe state that must be true
 * regardless of timing, release, then observe the fold. The concurrency
 * underneath is real -- genuine rfork(RFPROC|RFMEM) collector procs and
 * a genuine tsemacquire/semrelease completion semaphore in malloc'd
 * shared memory, not a simulation -- these tests pin only the *moment*
 * each observation happens, not the mechanism.
 *
 * gcoffload polarity (D074): 0 never offloads -- the new default,
 * already exercised incidentally by every other C test in this tree via
 * the mechanical ".gcoffload = 0" additions accompanying this task. 1
 * forces every collection off-process, since every execution heap holds
 * at least one live word (its argument tuple) after nvexecinit. These
 * tests force 1 to exercise the mechanism; T04d's later measurement
 * work chooses the real default threshold.
 */

static NvHeap hostheap;

static void
check(int ok, char *why)
{
	if(!ok){
		fprint(2, "FAIL: off-process lifecycle: %s\n", why);
		exits("test");
	}
}

static NvModule *
compile(char *name, char *src)
{
	Parser p;
	Program *pr;
	NvModule *m;
	char err[256];

	pr = parseprogram(&p, name, src, strlen(src));
	check(pr != nil, p.err);
	m = nvcompile(pr, err, sizeof err);
	programfree(pr);
	check(m != nil, err);
	return m;
}

static void
limits(NvLimits *l, uvlong gcoffload)
{
	memset(l, 0, sizeof *l);
	l->maxprocess = 32;
	l->maxmailbox = 8192;
	l->maxmessage = 4096;
	l->maxheap = 0;
	l->gcstress = 0;
	l->maxframe = 16;
	l->maxtermdepth = NvMaxtermdepth;
	l->maxduration = NvMaxduration;
	l->maxatom = 65536;
	l->gcoffload = gcoffload;
}

typedef struct Testclock Testclock;
struct Testclock {
	uvlong now;
};

static uvlong
tcnow(void *aux)
{
	return ((Testclock*)aux)->now;
}

static void
tcwait(void *aux, uvlong deadline)
{
	Testclock *tc;

	tc = aux;
	if(deadline > tc->now)
		tc->now = deadline;
}

/* Bounded safety net: drive to scheduler quiescence. Every fixture here
 * finishes in a handful of steps when the mechanism is correct; this
 * cap only guards against a real regression hanging the test binary. */
enum {
	NvDrivemax = 200000,
};

static int
drive(NvScheduler *s, char *err, int nerr)
{
	int state, i;

	state = NvSchedProgress;
	for(i = 0; i < NvDrivemax && state == NvSchedProgress; i++)
		state = nvschedstep(s, err, nerr);
	return state;
}

/* Bounded poll while *flag is still set (an offlaunched bit, or
 * gcoutstanding > 0 cast through a helper below). Once a hold is
 * released, a real collector completes in microseconds, so this is a
 * generous safety margin, not a timing dependency: correctness does not
 * rely on how many iterations are actually needed. */
enum {
	NvReapmax = 500,
};

static void
reapflag(NvScheduler *s, int *flag, char *err, int nerr)
{
	int i;

	for(i = 0; i < NvReapmax && *flag; i++)
		check(nvschedstep(s, err, nerr) != NvSchedError, err);
}

/*
 * D074 "Launch"/"Completion"/"Never spin"/corollary, plus "Diagnostics".
 * One process, gcstress forces a collection at its very first
 * allocation, gcoffload forces it off-process. Held before it publishes
 * completion: heap owner, offlaunched and gcoutstanding must already
 * reflect the launch, deterministically, because the scheduler proc
 * itself sets them before forking -- the child cannot unset them while
 * held, regardless of real scheduling timing. Also checks that a send
 * during collection is an ordinary send (D068), that nvschedmemory
 * skips a collecting heap and counts it, and that the scheduler never
 * reports idle/deadlock while this lone process's collector is
 * outstanding.
 */
static void
holdbasic(void)
{
	char *src =
		"fn holder() {\n"
		"	x = ${1, 2, 3};\n"
		"	receive {\n"
		"		'go => 'done;\n"
		"	}\n"
		"}\n";
	NvModule *m;
	NvLimits l;
	NvScheduler s;
	NvTerm pid, msg;
	NvExec *e;
	NvProcess *p;
	NvMemstats mem;
	char err[256];
	int i;

	m = compile("holdbasic", src);
	limits(&l, 1);
	check(nvschedinit(&s, m, &l, 1, 1000, err, sizeof err) == 0, err);
	check(nvschedspawnroot(&s, "holder", nvtuple(&hostheap, nil, 0), &pid, err, sizeof err) == 0, err);
	e = nvprocat(&s.runtime, nvpidslot(pid))->exec;
	e->gcstress = 1;

	nvschedgchold(&s, 1);
	check(nvschedstep(&s, err, sizeof err) == NvSchedProgress, "launch step");
	p = nvprocat(&s.runtime, nvpidslot(pid));
	check(e->heap.owner == NvHeapCollecting, "heap not marked collecting immediately after launch");
	check(e->offlaunched, "offlaunched not set immediately after launch");
	check(s.sched[0]->gcoutstanding == 1, "gcoutstanding not incremented immediately after launch");
	check(p->state == Prrunnable, "collecting process not left runnable");

	/* D068: the mailbox is scheduler/sender territory, never touched by
	 * a collector; a send during collection is an ordinary send. */
	msg = nvatom("unrelated");
	check(nvprocsend(&s.runtime, pid, msg, err, sizeof err) == 1, "send during collection failed");
	check(p->head != nil && nvtermkind(p->head->root) == Vatom, "sent message not queued during collection");

	/* D074 "Diagnostics": a collecting heap is skipped, not read racily. */
	nvschedmemory(&s, &mem);
	check(mem.ncollecting == 1, "nvschedmemory did not report the collecting heap as skipped");
	check(mem.nexec == 0, "nvschedmemory counted a collecting heap's exec");

	/* D074 corollary: a collector outstanding with nothing else
	 * dispatchable must report progress, never idle/deadlock. */
	for(i = 0; i < 3; i++)
		check(nvschedstep(&s, err, sizeof err) == NvSchedProgress,
			"reported idle/deadlock while a collector was outstanding");
	check(e->heap.owner == NvHeapCollecting && s.sched[0]->gcoutstanding == 1, "held collector completed despite the hold");

	nvschedgchold(&s, 0);
	reapflag(&s, &e->offlaunched, err, sizeof err);
	check(!e->offlaunched && e->heap.owner == NvHeapIdle, "collector never completed after release");
	check(s.sched[0]->gcoutstanding == 0, "gcoutstanding not decremented after fold");
	check(s.sched[0]->collections >= 1, "completion fold did not credit a collection");

	check(nvprocsend(&s.runtime, pid, nvatom("go"), err, sizeof err) == 1, "wake message failed");
	check(drive(&s, err, sizeof err) == NvSchedDone, "scheduler did not finish");
	check(s.rootstate == NvRootDone, "holder did not complete normally");

	nvschedfree(&s);
	nvmodulefree(m);
	print("ok - send during off-process collection, diagnostics skip it honestly, and the scheduler never reports idle while a collector is outstanding\n");
}

/*
 * D074 "Never spin"/corollary interaction with D048-D050 deadlines: a
 * deadline must still fire for an unrelated waiting process while
 * another process's off-process collector remains outstanding and held
 * indefinitely. Manipulating the fake clock directly (no scheduler call)
 * to already be past the deadline makes this deterministic: the
 * "already expired" fast path fires on the very next nvschedstep call
 * without ever needing to wait on the completion semaphore at all.
 */
static void
holddeadline(void)
{
	char *src =
		"fn holder() {\n"
		"	x = ${1, 2, 3};\n"
		"	receive {\n"
		"		'go => 'done;\n"
		"	}\n"
		"}\n"
		"fn waiter() {\n"
		"	receive {\n"
		"		'go => 'done;\n"
		"		after 5 => 'timedout;\n"
		"	}\n"
		"}\n";
	NvModule *m;
	NvLimits l;
	NvScheduler s;
	NvTerm holderpid, waiterpid;
	NvExec *he;
	Testclock tc;
	NvClock clock;
	char err[256];

	m = compile("holddeadline", src);
	limits(&l, 1);
	memset(&tc, 0, sizeof tc);
	tc.now = 1000;
	clock.aux = &tc;
	clock.now = tcnow;
	clock.wait = tcwait;
	check(nvschedinit(&s, m, &l, 1, 1000, err, sizeof err) == 0, err);
	nvschedsetclock(&s, &clock);
	check(nvschedspawn(&s, "holder", nvtuple(&hostheap, nil, 0), &holderpid, err, sizeof err) == 0, err);
	he = nvprocat(&s.runtime, nvpidslot(holderpid))->exec;
	he->gcstress = 1;
	check(nvschedspawnroot(&s, "waiter", nvtuple(&hostheap, nil, 0), &waiterpid, err, sizeof err) == 0, err);

	nvschedgchold(&s, 1);
	check(nvschedstep(&s, err, sizeof err) == NvSchedProgress, "holder launch step");
	check(he->heap.owner == NvHeapCollecting && s.sched[0]->gcoutstanding == 1, "holder collector not launched");
	check(nvschedstep(&s, err, sizeof err) == NvSchedProgress &&
		nvprocat(&s.runtime, nvpidslot(waiterpid))->state == Prwaiting,
		"waiter did not block on its deadline receive");
	check(nvprocat(&s.runtime, nvpidslot(waiterpid))->hasdeadline &&
		nvprocat(&s.runtime, nvpidslot(waiterpid))->deadline == 1005, "deadline not armed as expected");

	/* Advance the fake clock directly: no scheduler call, so this cannot
	 * race anything. holder's collector is still held throughout. */
	tc.now = 1005;
	check(nvschedstep(&s, err, sizeof err) == NvSchedProgress, "deadline fire step");
	check(he->heap.owner == NvHeapCollecting && s.sched[0]->gcoutstanding == 1,
		"holder's held collector was disturbed by an unrelated deadline");
	check(s.sched[0]->timerwakes >= 1, "deadline did not wake through the collector-outstanding path");

	/* D084 may already dispatch the waiter on the expiry-check step.
	 * Otherwise the next step runs it; the held collector is untouched. */
	check(nvschedstep(&s, err, sizeof err) == NvSchedProgress && s.rootstate == NvRootDone &&
		s.rootvalue != nil && nvtermkind(s.rootvalue->root) == Vatom &&
		strcmp(nvtermatom(s.rootvalue->root), "timedout") == 0,
		"deadline did not fire correctly while an unrelated collector was outstanding");

	nvschedgchold(&s, 0);
	reapflag(&s, &he->offlaunched, err, sizeof err);
	check(nvprocsend(&s.runtime, holderpid, nvatom("go"), err, sizeof err) == 1, "holder wake failed");
	check(drive(&s, err, sizeof err) == NvSchedDone, "scheduler did not finish");

	nvschedfree(&s);
	nvmodulefree(m);
	print("ok - a deadline fires for an unrelated process while another process's collector remains outstanding and held\n");
}

/* D084/D074: this time the deadline belongs to the collecting process
 * itself. Waking it must remove the timer but must not dispatch its heap
 * until publication. A message after expiry still wins on the rescan. */
static void
holdcollectingtimer(void)
{
	char *src =
		"fn dirtytimer() {\n"
		" x = ${1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,\n"
		"       1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1};\n"
		" receive { 'go => 'done; after 5 => 'timedout; }\n"
		"}\n";
	NvModule *m;
	NvLimits l;
	NvScheduler s;
	NvTerm pid;
	NvProcess *p;
	NvExec *e;
	NvClock clock;
	Testclock tc;
	char err[256];
	uvlong reductions;

	m = compile("holdcollectingtimer", src);
	limits(&l, 1);
	tc.now = 1000;
	clock.aux = &tc;
	clock.now = tcnow;
	clock.wait = tcwait;
	check(nvschedinit(&s, m, &l, 1, 1000, err, sizeof err) == 0, err);
	nvschedsetclock(&s, &clock);
	check(nvschedspawnroot(&s, "dirtytimer", nvtuple(&hostheap, nil, 0), &pid, err, sizeof err) == 0, err);
	p = nvprocat(&s.runtime, nvpidslot(pid));
	e = p->exec;
	check(nvschedstep(&s, err, sizeof err) == NvSchedProgress && p->state == Prwaiting &&
		s.sched[0]->runq->ntimer == 1, "dirty timer waiter indexed");
	reductions = e->reductions;
	nvschedgchold(&s, 1);
	check(nvschedstep(&s, err, sizeof err) == NvSchedProgress && e->offlaunched &&
		e->heap.owner == NvHeapCollecting, "timer waiter's idle collector launched");
	tc.now = 1005;
	check(nvschedstep(&s, err, sizeof err) == NvSchedProgress && p->state == Prrunnable &&
		s.sched[0]->timerwakes == 1 && s.sched[0]->runq->ntimer == 0 &&
		e->reductions == reductions && e->offlaunched && e->heap.owner == NvHeapCollecting,
		"timer woke collecting owner without executing it");
	check(nvprocsend(&s.runtime, pid, nvatom("go"), err, sizeof err) == 1 &&
		s.sched[0]->runq->nrunnable == 1, "post-expiry send does not duplicate queue entry");
	nvschedgchold(&s, 0);
	check(drive(&s, err, sizeof err) == NvSchedDone && s.rootstate == NvRootDone &&
		s.rootvalue != nil && nvtermkind(s.rootvalue->root) == Vatom &&
		strcmp(nvtermatom(s.rootvalue->root), "done") == 0 && s.sched[0]->timerwakes == 1,
		"message wins after collecting timer owner's wake");
	nvschedfree(&s);
	nvmodulefree(m);
	print("ok - deadline wakes its collecting owner once, dispatch waits for GC, queued message wins\n");
}

/*
 * D074 "Teardown": nvschedfree must drain an outstanding collector
 * before freeing anything it might still hold a pointer into. Releasing
 * the hold before calling nvschedfree, rather than leaving it engaged,
 * is what makes this deterministic (a real collector then completes in
 * microseconds and nvschedfree's bounded drain picks it up on one of its
 * first iterations) instead of depending on nvschedfree's generous but
 * finite drain bound, or hanging teardown -- the real concurrency (a
 * genuine forked collector completing and semrelease'ing a genuinely
 * shared, malloc'd semaphore) still runs underneath and is exactly what
 * this test exercises: nvschedfree does not crash, hang, or sysfatal.
 */
static void
holdteardown(void)
{
	char *src =
		"fn holder() {\n"
		"	x = ${1, 2, 3};\n"
		"	receive {\n"
		"		'go => 'done;\n"
		"	}\n"
		"}\n";
	NvModule *m;
	NvLimits l;
	NvScheduler s;
	NvTerm pid;
	NvExec *e;
	char err[256];

	m = compile("holdteardown", src);
	limits(&l, 1);
	check(nvschedinit(&s, m, &l, 1, 1000, err, sizeof err) == 0, err);
	check(nvschedspawnroot(&s, "holder", nvtuple(&hostheap, nil, 0), &pid, err, sizeof err) == 0, err);
	e = nvprocat(&s.runtime, nvpidslot(pid))->exec;
	e->gcstress = 1;

	nvschedgchold(&s, 1);
	check(nvschedstep(&s, err, sizeof err) == NvSchedProgress, "launch step");
	check(e->heap.owner == NvHeapCollecting && s.sched[0]->gcoutstanding == 1, "collector not launched before teardown");

	nvschedgchold(&s, 0);
	nvschedfree(&s);
	nvmodulefree(m);
	print("ok - nvschedfree drains an outstanding off-process collector before freeing runtime memory\n");
}

/*
 * D074 corollary, "every runnable process collecting at once": several
 * independent processes each launch their own off-process collector via
 * the demand path (nvprocyield already re-enqueues each at the run-queue
 * tail before its collector launches), so after one launch step per
 * process the entire run queue is runnable-but-collecting. The
 * scheduler must still report progress, never idle, and must still make
 * genuine progress once released.
 */
static void
holdall(void)
{
	char *src =
		"fn holder() {\n"
		"	x = ${1, 2, 3};\n"
		"	receive {\n"
		"		'go => 'done;\n"
		"	}\n"
		"}\n";
	enum { N = 4 };
	NvModule *m;
	NvLimits l;
	NvScheduler s;
	NvTerm pid[N];
	NvExec *e[N];
	char err[256];
	int i, state;

	m = compile("holdall", src);
	limits(&l, 1);
	check(nvschedinit(&s, m, &l, 1, 1000, err, sizeof err) == 0, err);
	for(i = 0; i < N; i++){
		check(nvschedspawn(&s, "holder", nvtuple(&hostheap, nil, 0), &pid[i], err, sizeof err) == 0, err);
		e[i] = nvprocat(&s.runtime, nvpidslot(pid[i]))->exec;
		e[i]->gcstress = 1;
	}

	nvschedgchold(&s, 1);
	/* One launch step per process: FIFO order means each dispatch in
	 * turn is the one not-yet-touched process, since a just-launched
	 * one is re-enqueued at the tail before the next is dispatched. */
	for(i = 0; i < N; i++)
		check(nvschedstep(&s, err, sizeof err) == NvSchedProgress, "launch step");
	for(i = 0; i < N; i++)
		check(e[i]->heap.owner == NvHeapCollecting && e[i]->offlaunched, "a process did not launch its collector");
	check(s.sched[0]->gcoutstanding == N, "not every process launched a collector");

	for(i = 0; i < 3; i++)
		check(nvschedstep(&s, err, sizeof err) == NvSchedProgress,
			"reported idle/deadlock with every runnable process collecting");

	nvschedgchold(&s, 0);
	for(i = 0; i < N; i++)
		reapflag(&s, &e[i]->offlaunched, err, sizeof err);
	check(s.sched[0]->gcoutstanding == 0, "gcoutstanding did not drain to zero after release");

	for(i = 0; i < N; i++)
		check(nvprocsend(&s.runtime, pid[i], nvatom("go"), err, sizeof err) == 1, "wake message failed");
	state = drive(&s, err, sizeof err);
	check(state == NvSchedDone, "scheduler did not finish");
	check(s.completed == N, "not every holder completed");

	nvschedfree(&s);
	nvmodulefree(m);
	print("ok - every runnable process collecting at once still makes progress, never idle, and finishes correctly\n");
}

/* Builds "fn dirty() { x = ${1,1,...,1}; receive { 'go => 'done; } }"
 * with n elements: enough that, once blocked, used words exceed half
 * the initial 64-word space (the D067/D072 opportunistic-collect
 * threshold), without ever needing a collection just to construct it. */
static char *
dirtysrc(void)
{
	static char buf[2048];
	char *p, *e;
	int i;

	p = buf;
	e = buf+sizeof buf;
	p = seprint(p, e, "fn dirty() {\n\tx = ${1");
	for(i = 1; i < 40; i++)
		p = seprint(p, e, ",1");
	seprint(p, e, "};\n\treceive {\n\t\t'go => 'done;\n\t}\n}\n");
	return buf;
}

/*
 * D074 "Idle-sweep concurrency is bounded": several waiting processes
 * with a dirty-enough heap all qualify for opportunistic collection in
 * one idle sweep; with gcoffload forcing every eligible collection
 * off-process, the sweep must cap how many collectors it forks in one
 * pass rather than forking one per qualifying waiter unconditionally.
 * Beyond the cap it still collects, just inline, so every waiter is
 * reclaimed this same pass regardless. The exact cap value is a private
 * constant in lib/sched.c (NvGcsweepcap); this test checks the shape of
 * the behavior (some forked, some inline, all accounted for) rather
 * than hardcoding that constant's value.
 */
static void
holdsweepcap(void)
{
	enum { N = 10 };
	NvModule *m;
	NvLimits l;
	NvScheduler s;
	NvTerm pid[N];
	NvExec *e[N];
	char err[256];
	int i, offloaded, inln, state;

	m = compile("holdsweepcap", dirtysrc());
	limits(&l, 1);
	check(nvschedinit(&s, m, &l, 1, 1000, err, sizeof err) == 0, err);
	for(i = 0; i < N; i++){
		check(nvschedspawn(&s, "dirty", nvtuple(&hostheap, nil, 0), &pid[i], err, sizeof err) == 0, err);
		e[i] = nvprocat(&s.runtime, nvpidslot(pid[i]))->exec;
	}
	/* Dispatch each once: builds its tuple (fits without collecting)
	 * then blocks in receive, dirty and waiting. */
	for(i = 0; i < N; i++)
		check(nvschedstep(&s, err, sizeof err) == NvSchedProgress &&
			nvprocat(&s.runtime, nvpidslot(pid[i]))->state == Prwaiting,
			"dirty process did not block");

	nvschedgchold(&s, 1);
	/* The run queue is empty (every process Prwaiting): this is the
	 * opportunistic idle sweep, not the demand path. */
	check(nvschedstep(&s, err, sizeof err) == NvSchedProgress, "idle sweep step");
	offloaded = 0;
	inln = 0;
	for(i = 0; i < N; i++){
		if(e[i]->heap.owner == NvHeapCollecting)
			offloaded++;
		else
			inln++;
	}
	check(offloaded == (int)s.sched[0]->gcoutstanding, "gcoutstanding disagrees with the number of collecting heaps");
	check(offloaded > 0 && offloaded < N, "the idle sweep did not cap off-process launches");
	check(offloaded+inln == N, "some waiter was neither offloaded nor collected inline this sweep");

	/* D074 corollary: queue empty, but collectors outstanding -- must
	 * not report idle/deadlock. */
	for(i = 0; i < 3; i++)
		check(nvschedstep(&s, err, sizeof err) == NvSchedProgress,
			"reported idle/deadlock with waiting processes still collecting");

	nvschedgchold(&s, 0);
	/*
	 * These processes stay Prwaiting throughout their collection (D067:
	 * the opportunistic path never touches lifecycle state), so they
	 * never reach the run queue's fold path on their own. Wake them
	 * first, THEN drive: once Prrunnable, the ordinary dispatch path
	 * folds each in turn exactly as the demand-path tests above do.
	 */
	for(i = 0; i < N; i++)
		check(nvprocsend(&s.runtime, pid[i], nvatom("go"), err, sizeof err) == 1, "wake message failed");
	state = drive(&s, err, sizeof err);
	check(state == NvSchedDone, "scheduler did not finish");
	check(s.completed == N, "not every dirty process completed");
	check(s.sched[0]->gcoutstanding == 0, "gcoutstanding did not drain to zero");
	/* R3-F05: the offloaded waiters must have been collected for real, like the inline ones. */
	check(s.sched[0]->gcfailed == 0 && s.sched[0]->collections >= N, "an offloaded idle-sweep collection did not collect");

	nvschedfree(&s);
	nvmodulefree(m);
	print("ok - the idle sweep caps off-process launches per pass, still collects every eligible waiter, and every process finishes\n");
}

/*
 * Coordinator-review fix regression: a collection launched by the
 * opportunistic idle sweep targets a Prwaiting process, which (unlike
 * every other fixture above) never becomes Prrunnable on its own here --
 * this process has no message coming and no armed deadline, i.e. it is
 * genuinely, permanently deadlocked. Its completion can therefore only
 * ever be folded by gcfoldall, never by finddispatchable (which sees
 * only Prrunnable slots). Before the fix, gcoutstanding would never
 * return to 0 for this process and the scheduler would report
 * NvSchedProgress forever instead of NvSchedIdle, silently disabling
 * D046 deadlock detection for the rest of this scheduler's life. This
 * is the scenario D074's "never falsely report idle" corollary is
 * really about, from the other direction: idle must eventually be
 * reported once a collector genuinely finishes and nothing else is
 * outstanding, not just "never falsely" while one is still running.
 */
static void
holddeadlock(void)
{
	NvModule *m;
	NvLimits l;
	NvScheduler s;
	NvTerm pid;
	NvExec *e;
	char err[256];
	int i;

	m = compile("holddeadlock", dirtysrc());
	limits(&l, 1);
	check(nvschedinit(&s, m, &l, 1, 1000, err, sizeof err) == 0, err);
	check(nvschedspawn(&s, "dirty", nvtuple(&hostheap, nil, 0), &pid, err, sizeof err) == 0, err);
	e = nvprocat(&s.runtime, nvpidslot(pid))->exec;

	check(nvschedstep(&s, err, sizeof err) == NvSchedProgress &&
		nvprocat(&s.runtime, nvpidslot(pid))->state == Prwaiting,
		"dirty process did not block");

	nvschedgchold(&s, 1);
	/* Empty run queue, one dirty waiter: the opportunistic idle sweep. */
	check(nvschedstep(&s, err, sizeof err) == NvSchedProgress, "idle sweep step");
	check(e->heap.owner == NvHeapCollecting && e->offlaunched && s.sched[0]->gcoutstanding == 1,
		"waiting process's collector was not launched off-process");
	check(nvprocat(&s.runtime, nvpidslot(pid))->state == Prwaiting,
		"D067: opportunistic collection touched lifecycle state");

	for(i = 0; i < 3; i++)
		check(nvschedstep(&s, err, sizeof err) == NvSchedProgress,
			"reported idle/deadlock while this collector was outstanding");

	nvschedgchold(&s, 0);
	reapflag(&s, &e->offlaunched, err, sizeof err);
	check(!e->offlaunched && e->heap.owner == NvHeapIdle, "collector never completed after release");

	/*
	 * R3-F05 regression: an idle-sweep launch has no pending demand
	 * request, and nvexecgc returns without collecting when there is
	 * none. The original collector child called nvexecgc regardless, so
	 * every off-process idle collection collected nothing, folded as a
	 * failure, and left the process eligible for another launch on the
	 * next idle pass -- which made the NvSchedIdle check below a race
	 * against the second no-op child's publish time (it failed under
	 * the loaded gcstress+gcoffload suite run and passed otherwise).
	 * The collection must have happened and been credited, and the
	 * live watermark must now match, so the sweep has nothing to do.
	 */
	check(s.sched[0]->collections == 1 && s.sched[0]->gcfailed == 0,
		"idle-sweep off-process collection was not performed and credited exactly once");
	check(e->livewords == e->heap.words,
		"idle-sweep off-process collection left the live watermark stale");

	/*
	 * The fix under test: with no message ever sent and no deadline
	 * ever armed, this process stays Prwaiting forever and would never
	 * reach finddispatchable's gcfold on its own. Without gcfoldall in
	 * the idle path (and in nvschedfree's drain), gcoutstanding would
	 * still read 1 here and every following nvschedstep call would
	 * loop on tsemacquire indefinitely instead of ever reporting
	 * NvSchedIdle -- a real hang for any caller (including the CLI's
	 * own driving loop) once T04d selects a nonzero gcoffload default.
	 */
	check(s.sched[0]->gcoutstanding == 0,
		"gcoutstanding never reached zero for a waiting process's completed collector "
		"(deadlock detection would be permanently disabled)");
	check(nvschedstep(&s, err, sizeof err) == NvSchedIdle,
		"scheduler did not report deadlock after a waiting process's off-process "
		"collection completed with nothing else outstanding");

	nvschedfree(&s);
	nvmodulefree(m);
	print("ok - a waiting process's off-process collection is folded even though it never reaches the run queue, and deadlock is still reported once nothing is outstanding\n");
}

/*
 * D074 amendment regression (M08-T04d), STATUS/decisions.md: finddispatchable
 * can return 0 not because the run queue is empty but because every
 * runnable slot's heap was NvHeapCollecting at the moment of the scan; if
 * every one of those collectors completes before gcfoldall runs moments
 * later in the SAME nvschedstep call, gcoutstanding reaches 0 while
 * nrunnable is still nonzero -- a false idle, unless the r->nrunnable
 * check added by the amendment catches it. Racing real collector procs
 * for this exact interleaving is not practical: the window is between two
 * adjacent, fast, in-process calls (finddispatchable's scan and
 * gcfoldall) with no syscall or existing hold point between them, so
 * nvschedgchold's park-in-the-child design (releasing controls only when
 * a real child resumes) cannot pin it. This uses NvScheduler's gcidlestep
 * test hook instead, to force the exact interleaving directly from the
 * scheduler proc: flip every outstanding exec's heap to idle-with-success
 * under its own lock -- exactly what a real collector child would have
 * published -- at the one point in nvschedstep between finddispatchable's
 * verdict and the idle branch's own gcfoldall call.
 */
static void
gcidlestephook(NvScheduler *s)
{
	NvRuntime *r;
	NvExec *e;
	ulong i;

	r = &s->runtime;
	for(i = 0; i < r->nslot; i++){
		e = nvprocat(r, i)->exec;
		if(e == nil || !e->offlaunched)
			continue;
		lock(&e->heap.lock);
		e->heap.owner = NvHeapIdle;
		e->gcretry = 1;
		e->gcresult = 1;	/* R3-F05: what the fold reads */
		e->livewords = 1;
		unlock(&e->heap.lock);
	}
}

static void
holdfalseidle(void)
{
	char *src =
		"fn holder() {\n"
		"	x = ${1, 2, 3};\n"
		"	receive {\n"
		"		'go => 'done;\n"
		"	}\n"
		"}\n";
	enum { N = 4 };
	NvModule *m;
	NvLimits l;
	NvScheduler s;
	NvTerm pid[N];
	NvExec *e[N];
	char err[256];
	int i;

	m = compile("holdfalseidle", src);
	limits(&l, 1);
	check(nvschedinit(&s, m, &l, 1, 1000, err, sizeof err) == 0, err);
	for(i = 0; i < N; i++){
		check(nvschedspawn(&s, "holder", nvtuple(&hostheap, nil, 0), &pid[i], err, sizeof err) == 0, err);
		e[i] = nvprocat(&s.runtime, nvpidslot(pid[i]))->exec;
		e[i]->gcstress = 1;
	}

	nvschedgchold(&s, 1);
	/* One launch step per process, exactly like holdall: every process
	 * ends up Prrunnable and NvHeapCollecting, held. */
	for(i = 0; i < N; i++)
		check(nvschedstep(&s, err, sizeof err) == NvSchedProgress, "launch step");
	for(i = 0; i < N; i++)
		check(e[i]->heap.owner == NvHeapCollecting && e[i]->offlaunched, "a process did not launch its collector");
	check(s.sched[0]->gcoutstanding == (uvlong)N, "not every process launched a collector");

	/*
	 * The bug under test: with the hold still engaged (so nothing a real
	 * collector child does can interfere -- they remain parked the
	 * entire time), the next nvschedstep call's finddispatchable finds
	 * every runnable slot collecting and requeues all N (nothing
	 * dispatchable this pass, nrunnable still N). Installing the hook
	 * makes every one of those N collections complete inside THIS SAME
	 * call, right before the idle sweep/gcfoldall run -- exactly the
	 * interleaving enough concurrent real collectors could hit by chance
	 * (bench/largelive.c did), pinned here instead of raced for.
	 */
	s.sched[0]->gcidlestep = gcidlestephook;
	check(nvschedstep(&s, err, sizeof err) == NvSchedProgress,
		"reported idle/deadlock instead of progress when every runnable "
		"process's collector completed in the same step it was found "
		"undispatchable (the D074 amendment's false-idle bug)");
	check(s.sched[0]->gcoutstanding == 0, "gcoutstanding did not drain to zero after the hook folded every collector");
	for(i = 0; i < N; i++)
		check(!e[i]->offlaunched && e[i]->heap.owner == NvHeapIdle, "a collector was not folded by the hook step");
	s.sched[0]->gcidlestep = nil;

	/*
	 * The real collector children are still parked; releasing them now
	 * just lets each wake, take the lock, write Idle over Idle
	 * (idempotent) and semrelease once more (a stale credit the existing
	 * drain/gcfoldall machinery already accounts for generically -- see
	 * gcdrain's comment).
	 *
	 * M10-T00b fix: they must have DONE that before anything below frees
	 * their execs. The hook folded every collection while the children
	 * were parked, so offlaunched is already clear and nothing in the
	 * scheduler will wait for them; driving the processes to completion
	 * now would free each NvExec within microseconds, and a child waking
	 * up to NvGcholdpollms later would lock(&e->heap.lock) on freed
	 * memory -- benign only while the freed block happens to hold a zero
	 * lock word, and a permanently spinning child (and a 100 s
	 * nvschedfree drain ending in "never signalled") when it does not.
	 * That is exactly what happened when T00b grew NvExec/NvProcess and
	 * changed the heap layout. Consume each child's completion credit
	 * here: semrelease is the child's last touch of shared memory, so
	 * once all N credits are in hand every child is provably finished
	 * with e. Counted into gccredits so nvschedfree's R3-F06 accounting
	 * still balances.
	 */
	nvschedgchold(&s, 0);
	for(i = 0; i < N; i++){
		check(tsemacquire(s.sched[0]->gcsem, 1000) > 0, "a parked collector did not signal within 1s of release");
		s.sched[0]->gccredits++;
	}
	for(i = 0; i < N; i++)
		check(!e[i]->offlaunched && e[i]->heap.owner == NvHeapIdle, "a released collector disturbed the folded state");

	for(i = 0; i < N; i++)
		check(nvprocsend(&s.runtime, pid[i], nvatom("go"), err, sizeof err) == 1, "wake message failed");
	check(drive(&s, err, sizeof err) == NvSchedDone, "scheduler did not finish");
	check(s.completed == (uvlong)N, "not every holder completed");

	nvschedfree(&s);
	nvmodulefree(m);
	print("ok - a false idle report is not possible when every runnable process's collector completes in the same step it was found undispatchable (D074 amendment regression)\n");
}

/*
 * Regression safety for the corrected D074 polarity: gcoffload==0 must
 * never launch a collector, even under gcstress forcing many inline
 * collections back to back.
 */
static void
nooffloaddefault(void)
{
	char *src =
		"fn loop(0) { 'done }\n"
		"fn loop(n) {\n"
		"	x = ${n, n, n};\n"
		"	loop(n - 1)\n"
		"}\n";
	NvModule *m;
	NvLimits l;
	NvScheduler s;
	NvTerm n0, arg, pid;
	NvExec *e;
	char err[256];

	m = compile("nooffloaddefault", src);
	limits(&l, 0);
	check(nvschedinit(&s, m, &l, 1, 1000, err, sizeof err) == 0, err);
	n0 = nvint(&hostheap, 200);
	arg = nvtuple(&hostheap, &n0, 1);
	check(nvschedspawnroot(&s, "loop", arg, &pid, err, sizeof err) == 0, err);
	e = nvprocat(&s.runtime, nvpidslot(pid))->exec;
	e->gcstress = 1;

	check(drive(&s, err, sizeof err) == NvSchedDone, "scheduler did not finish");
	check(s.rootstate == NvRootDone, "loop did not complete normally");
	check(s.sched[0]->gcoutstanding == 0 && s.sched[0]->gcofffallback == 0, "off-process activity occurred under gcoffload=0");
	check(s.sched[0]->collections > 0, "gcstress produced no inline collections");

	nvschedfree(&s);
	nvmodulefree(m);
	print("ok - gcoffload=0 never launches a collector, even under repeated gcstress-forced collection\n");
}

/* Finish a real collector after idle is committed but before semacquire.
 * Waiting for the separate retirement credit makes this ordering deterministic. */
static void
finishbeforewait(NvScheduler *s, NvSched *sc)
{
	sc->beforewait = nil;
	check(!sc->wakeatvalid && sc->gcoutstanding == 1, "expected collector-only wait");
	nvschedgchold(s, 0);
	check(tsemacquire(sc->gcsem, 2000) == 1, "collector failed to retire");
	sc->gccredits++;
	check(agetl((Along*)sc->sem) > 0, "collector wake lost before scheduler parked");
}

static void
collectorwake(int nsched)
{
	NvModule *m;
	NvLimits l;
	NvScheduler *s;
	NvTerm pid;
	NvExec *e;
	char err[256];

	m = compile("collectorwake", "fn worker() { x = ${1, 2, 3}; 'done }");
	limits(&l, 1);
	s = mallocz(sizeof *s, 1);
	check(s != nil, "allocate scheduler");
	check(nvschedinit(s, m, &l, 1, 1000, err, sizeof err) == 0, err);
	check(nvschedsetnsched(s, nsched, err, sizeof err) == 0, err);
	check(nvschedspawnroot(s, "worker", nvtuple(&hostheap, nil, 0), &pid, err, sizeof err) == 0, err);
	e = nvprocat(&s->runtime, nvpidslot(pid))->exec;
	e->gcstress = 1;
	nvschedgchold(s, 1);
	s->sched[0]->beforewait = finishbeforewait;
	check(nvmachinerun(s, err, sizeof err) == NvSchedDone, err);
	check(s->sched[0]->beforewait == nil && s->rootstate == NvRootDone, "worker did not resume after collection");
	check(s->sched[0]->gclaunched == s->sched[0]->gccredits, "unretired collector");
	nvschedfree(s);
	free(s);
	nvmodulefree(m);
	print("ok - collector wake survives idle commit with %d scheduler(s)\n", nsched);
}

void
main(void)
{
	nvheapinit(&hostheap, 0);
	collectorwake(1);
	collectorwake(2);
	holdbasic();
	holddeadline();
	holdcollectingtimer();
	holdteardown();
	holdall();
	holdsweepcap();
	holddeadlock();
	holdfalseidle();
	nooffloaddefault();
	nvheapfree(&hostheap);
	print("all off-process lifecycle tests passed\n");
	exits(nil);
}
