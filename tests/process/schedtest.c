#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../../include/nvbc.h"
#include "../../include/nvvm.h"
#include "../../include/nvexec.h"
#include "../../include/nvproc.h"
#include "../../include/nvsched.h"

static void
fail(char *s)
{
	fprint(2, "FAIL: %s\n", s);
	exits("test");
}

static void
check(int ok, char *s)
{
	if(!ok)
		fail(s);
}

/* D065: register n of the executing frame, read directly from the frame stack. */
#define REG(e, n) ((e)->stack[(e)->fp + NvFramehdr + (n)])

static void
makemodule(NvModule *m, NvFunc *f, NvInsn *insn, NvConst *k)
{
	memset(m, 0, sizeof *m);
	memset(f, 0, 14*sizeof *f);
	memset(insn, 0, 76*sizeof *insn);
	memset(k, 0, 11*sizeof *k);
	k[0].kind = Kint;
	k[0].ival = 42;
	k[1].kind = Katom;
	k[1].text = "boom";
	k[2].kind = Kfunc;
	k[2].text = "child";
	k[3].kind = Katom;
	k[3].text = "true";
	k[4].kind = Katom;
	k[4].text = "take";
	k[5].kind = Kint;
	k[5].ival = 5;
	k[6].kind = Katom;
	k[6].text = "timedout";
	k[7].kind = Katom;
	k[7].text = "infinity";
	k[8].kind = Kint;
	k[8].ival = 2;
	k[9].kind = Katom;
	k[9].text = "soon";
	k[10].kind = Kint;
	k[10].ival = 0;
	f[0].name = "loop";
	f[0].nreg = 1;
	f[0].ninsn = 1;
	f[0].insn = &insn[0];
	insn[0].op = Ojump;
	insn[0].a = 0;
	f[1].name = "done";
	f[1].nreg = 2;
	f[1].ninsn = 2;
	f[1].insn = &insn[1];
	insn[1].op = Oloadk;
	insn[1].a = 1;
	insn[1].b = 0;
	insn[2].op = Oreturn;
	insn[2].a = 1;
	f[2].name = "boom";
	f[2].nreg = 1;
	f[2].ninsn = 1;
	f[2].insn = &insn[3];
	insn[3].op = Ofail;
	insn[3].a = 1;
	f[3].name = "process";
	f[3].nreg = 5;
	f[3].ninsn = 5;
	f[3].insn = &insn[4];
	insn[4].op = Oself;
	insn[4].a = 1;
	insn[5].op = Omakeref;
	insn[5].a = 2;
	insn[6].op = Ospawn;
	insn[6].a = 3;
	insn[6].b = 2;
	insn[6].c = 0;
	insn[7].op = Osend;
	insn[7].a = 4;
	insn[7].b = 3;
	insn[7].c = 2;
	insn[8].op = Ojump;
	insn[8].a = 4;
	f[4].name = "child";
	f[4].nreg = 1;
	f[4].ninsn = 1;
	f[4].insn = &insn[9];
	insn[9].op = Oreturn;
	insn[9].a = 0;
	f[5].name = "receiver";
	f[5].nreg = 3;
	f[5].ninsn = 8;
	f[5].insn = &insn[10];
	insn[10].op = Orecvbegin;
	insn[10].a = 1;
	insn[10].b = 2;
	insn[11].op = Otestatom;
	insn[11].a = 2;
	insn[11].b = 3;
	insn[11].c = 7;
	insn[12].op = Otestatom;
	insn[12].a = 1;
	insn[12].b = 4;
	insn[12].c = 5;
	insn[13].op = Orecvtake;
	insn[14].op = Oreturn;
	insn[14].a = 1;
	insn[15].op = Orecvnext;
	insn[15].a = 1;
	insn[15].b = 2;
	insn[16].op = Ojump;
	insn[16].a = 1;
	insn[17].op = Orecvwait;
	insn[17].a = 0;
	f[6].name = "exiter";
	f[6].nreg = 2;
	f[6].ninsn = 2;
	f[6].insn = &insn[18];
	insn[18].op = Oloadk;
	insn[18].a = 1;
	insn[18].b = 1;
	insn[19].op = Oexit;
	insn[19].a = 1;
	/*
	 * D051 fixture: receive { 'take => return 'take; after 5 => return
	 * 'timedout; }. Local pc within this function: 0 loadk dur=5,
	 * 1 recvdeadline, 2 recvbegin (begin), 3 testatom-found (check,
	 * fails to 9), 4 testatom-candidate=='take (fails to 7), 5 recvtake,
	 * 6 return candidate, 7 recvnext (advance), 8 jump back to check,
	 * 9 recvwaitdeadline retry=begin (two successors: blocks/rescans at
	 * 2, or falls through here when expired), 10 loadk 'timedout,
	 * 11 return.
	 */
	f[7].name = "timedreceiver";
	f[7].nreg = 4;
	f[7].ninsn = 12;
	f[7].insn = &insn[20];
	insn[20].op = Oloadk;
	insn[20].a = 3;
	insn[20].b = 5;
	insn[21].op = Orecvdeadline;
	insn[21].a = 3;
	insn[22].op = Orecvbegin;
	insn[22].a = 1;
	insn[22].b = 2;
	insn[23].op = Otestatom;
	insn[23].a = 2;
	insn[23].b = 3;
	insn[23].c = 9;
	insn[24].op = Otestatom;
	insn[24].a = 1;
	insn[24].b = 4;
	insn[24].c = 7;
	insn[25].op = Orecvtake;
	insn[26].op = Oreturn;
	insn[26].a = 1;
	insn[27].op = Orecvnext;
	insn[27].a = 1;
	insn[27].b = 2;
	insn[28].op = Ojump;
	insn[28].a = 3;
	insn[29].op = Orecvwaitdeadline;
	insn[29].a = 2;
	insn[30].op = Oloadk;
	insn[30].a = 1;
	insn[30].b = 6;
	insn[31].op = Oreturn;
	insn[31].a = 1;
	/*
	 * Three more copies of the same 12-instruction shape as
	 * timedreceiver (local pc layout identical: begin=2, check fail
	 * target=9, pattern fail target=7, advance jump target=3, retry
	 * target=2), differing only in which constant local pc 0 loads as
	 * the duration: 'infinity, a shorter integer, or zero.
	 */
	f[8].name = "infinityreceiver";
	f[8].nreg = 4;
	f[8].ninsn = 12;
	f[8].insn = &insn[32];
	insn[32].op = Oloadk; insn[32].a = 3; insn[32].b = 7;
	insn[33].op = Orecvdeadline; insn[33].a = 3;
	insn[34].op = Orecvbegin; insn[34].a = 1; insn[34].b = 2;
	insn[35].op = Otestatom; insn[35].a = 2; insn[35].b = 3; insn[35].c = 9;
	insn[36].op = Otestatom; insn[36].a = 1; insn[36].b = 4; insn[36].c = 7;
	insn[37].op = Orecvtake;
	insn[38].op = Oreturn; insn[38].a = 1;
	insn[39].op = Orecvnext; insn[39].a = 1; insn[39].b = 2;
	insn[40].op = Ojump; insn[40].a = 3;
	insn[41].op = Orecvwaitdeadline; insn[41].a = 2;
	insn[42].op = Oloadk; insn[42].a = 1; insn[42].b = 6;
	insn[43].op = Oreturn; insn[43].a = 1;

	f[9].name = "shortreceiver";
	f[9].nreg = 4;
	f[9].ninsn = 12;
	f[9].insn = &insn[44];
	insn[44].op = Oloadk; insn[44].a = 3; insn[44].b = 8;
	insn[45].op = Orecvdeadline; insn[45].a = 3;
	insn[46].op = Orecvbegin; insn[46].a = 1; insn[46].b = 2;
	insn[47].op = Otestatom; insn[47].a = 2; insn[47].b = 3; insn[47].c = 9;
	insn[48].op = Otestatom; insn[48].a = 1; insn[48].b = 4; insn[48].c = 7;
	insn[49].op = Orecvtake;
	insn[50].op = Oreturn; insn[50].a = 1;
	insn[51].op = Orecvnext; insn[51].a = 1; insn[51].b = 2;
	insn[52].op = Ojump; insn[52].a = 3;
	insn[53].op = Orecvwaitdeadline; insn[53].a = 2;
	insn[54].op = Oloadk; insn[54].a = 1; insn[54].b = 6;
	insn[55].op = Oreturn; insn[55].a = 1;

	/* A duration that resolves to neither an integer nor 'infinity faults bad_timeout at recvdeadline itself. */
	f[10].name = "badtimeoutreceiver";
	f[10].nreg = 2;
	f[10].ninsn = 3;
	f[10].insn = &insn[56];
	insn[56].op = Oloadk; insn[56].a = 1; insn[56].b = 9;
	insn[57].op = Orecvdeadline; insn[57].a = 1;
	insn[58].op = Oreturn; insn[58].a = 1;

	f[11].name = "zeroreceiver";
	f[11].nreg = 4;
	f[11].ninsn = 12;
	f[11].insn = &insn[59];
	insn[59].op = Oloadk; insn[59].a = 3; insn[59].b = 10;
	insn[60].op = Orecvdeadline; insn[60].a = 3;
	insn[61].op = Orecvbegin; insn[61].a = 1; insn[61].b = 2;
	insn[62].op = Otestatom; insn[62].a = 2; insn[62].b = 3; insn[62].c = 9;
	insn[63].op = Otestatom; insn[63].a = 1; insn[63].b = 4; insn[63].c = 7;
	insn[64].op = Orecvtake;
	insn[65].op = Oreturn; insn[65].a = 1;
	insn[66].op = Orecvnext; insn[66].a = 1; insn[66].b = 2;
	insn[67].op = Ojump; insn[67].a = 3;
	insn[68].op = Orecvwaitdeadline; insn[68].a = 2;
	insn[69].op = Oloadk; insn[69].a = 1; insn[69].b = 6;
	insn[70].op = Oreturn; insn[70].a = 1;

	/* Send 'take to the PID in the entry argument. */
	f[12].name = "waker";
	f[12].nreg = 3;
	f[12].ninsn = 3;
	f[12].insn = &insn[71];
	insn[71].op = Oloadk; insn[71].a = 1; insn[71].b = 4;
	insn[72].op = Osend; insn[72].a = 2; insn[72].b = 0; insn[72].c = 1;
	insn[73].op = Oreturn; insn[73].a = 2;

	f[13].name = "ownerprobe";
	f[13].nreg = 2;
	f[13].ninsn = 2;
	f[13].insn = &insn[74];
	insn[74].op = Oself; insn[74].a = 1;
	insn[75].op = Oreturn; insn[75].a = 1;

	m->nconst = 11;
	m->konst = k;
	m->nfunc = 14;
	m->func = f;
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

/* D109. An execution cutoff and a receive timeout share one heap
 * entry. Moving or removing the latter cannot extend the former. */
static void
workerdeadline(NvLimits *limits, NvTerm arg)
{
	static NvModule m;
	static NvFunc f[14];
	static NvInsn code[76];
	static NvConst k[11];
	NvScheduler s;
	NvProcess *p;
	NvClock clock;
	Testclock tc;
	NvTerm pid, next;
	uvlong when;
	char err[128];

	makemodule(&m, f, code, k);
	/* Use the timed receiver's scan but arm an execution deadline
	 * and block on a plain receive. Operand r3 starts at 5 ns. */
	code[21].op = Oarmdeadline;
	code[21].b = 3;
	code[29].op = Orecvwait;
	f[7].ninsn = 10;
	tc.now = 1000;
	clock.aux = &tc;
	clock.now = tcnow;
	clock.wait = tcwait;
	check(nvschedinit(&s, &m, limits, 70, 1000, err, sizeof err) == 0, err);
	nvschedsetclock(&s, &clock);
	check(nvschedspawnroot(&s, "timedreceiver", arg, &pid, err, sizeof err) == 0, err);
	check(nvschedstep(&s, err, sizeof err) == NvSchedProgress, err);
	p = nvprocat(&s.runtime, nvpidslot(pid));
	check(p->state == Prwaiting && !p->hasdeadline && p->cutoff == 1005 &&
		p->cutoffkey != 0 && p->timerindex == 0, "execution deadline indexes plain receive");
	check(nvprocarmdeadline(&s.runtime, pid, nvint(nil, 2), tc.now, err, sizeof err) == 0 &&
		nvprocnextdeadline(&s.runtime, 0, &when) && when == 1002, "earlier receive timer wins");
	check(nvprocarmdeadline(&s.runtime, pid, nvint(nil, 9), tc.now, err, sizeof err) == 0 &&
		nvprocnextdeadline(&s.runtime, 0, &when) && when == 1005, "execution cutoff wins");
	check(nvprocarmdeadline(&s.runtime, pid, nvatom("infinity"), tc.now, err, sizeof err) == 0 &&
		nvprocnextdeadline(&s.runtime, 0, &when) && when == 1005 && !p->hasdeadline &&
		s.runtime.runq[0]->ntimer == 1, "infinity retains only the worker cutoff");
	tc.now = 1004;
	check(nvprocfiredeadlines(&s.runtime, 0, tc.now) == 0, "never expire early");
	tc.now = 1005;
	check(nvschedstep(&s, err, sizeof err) == NvSchedProgress && s.faulted == 1 &&
		s.rootfaultreason == nvatom("deadline_exceeded") && s.runtime.runq[0]->ntimer == 0,
		"execution deadline faults at equality without resuming callback");
	check(nvschedspawn(&s, "done", arg, &next, err, sizeof err) == 0 &&
		nvpidslot(next) == nvpidslot(pid) && pid != next && p->cutoff == 0 && p->cutoffkey == 0,
		"replacement inherits no cutoff");
	check(nvschedstep(&s, err, sizeof err) == NvSchedProgress && s.completed == 1, "fresh slot runs");
	nvschedfree(&s);
	print("ok - worker cutoff shares a timer, survives receive rearm and retires before slot reuse\n");
}

/* With a one-instruction quantum, the waker's second dispatch is just
 * Osend. Keep the timer armed with a fixed clock until real delivery. */
static void
localtimedsend(NvModule *m, NvLimits *limits, NvTerm arg)
{
	NvScheduler s;
	NvTerm waiter, sender, stale;
	NvProcess *p;
	NvSched *sc;
	NvClock clock;
	Testclock tc;
	uvlong global;
	int i;
	char err[128];

	tc.now = 1000;
	clock.aux = &tc;
	clock.now = tcnow;
	clock.wait = tcwait;
	check(nvschedinit(&s, m, limits, 71, 1, err, sizeof err) == 0, err);
	check(nvschedsetnsched(&s, 2, err, sizeof err) == 0, err);
	nvschedsetclock(&s, &clock);
	sc = s.sched[0];
	check(nvschedspawnroot(&s, "timedreceiver", arg, &waiter, err, sizeof err) == 0, err);
	p = nvprocat(&s.runtime, nvpidslot(waiter));
	for(i = 0; i < 10 && p->state != Prwaiting; i++)
		check(nvschedstep(&s, err, sizeof err) == NvSchedProgress, err);
	check(p->state == Prwaiting && p->timerindex == 0, "index local timed receiver");
	stale = nvpid(nvpidslot(waiter), nvpidgeneration(waiter)+1);
	check(nvschedspawn(&s, "waker", stale, &sender, err, sizeof err) == 0, err);
	for(i = 0; i < 8 && nvprocalive(&s.runtime, sender); i++)
		check(nvschedstep(&s, err, sizeof err) == NvSchedProgress, err);
	check(s.runtime.ndropped == 1 && s.runtime.nsent == 0 && p->timerindex == 0 &&
		p->state == Prwaiting && p->head == nil, "wrong generation leaves local waiter alone");
	check(nvschedspawn(&s, "waker", waiter, &sender, err, sizeof err) == 0, err);
	check(nvschedstep(&s, err, sizeof err) == NvSchedProgress, err);
	global = sc->globalacq;
	check(nvschedstep(&s, err, sizeof err) == NvSchedProgress, err);
	check(sc->globalacq == global && p->state == Prrunnable &&
		p->timerindex == NvNoslot && sc->runq->ntimer == 0 &&
		s.runtime.nsent == 1, "local send wakes once without the global gate");
	for(i = 0; i < 32 && s.runtime.nlive; i++)
		check(nvschedstep(&s, err, sizeof err) == NvSchedProgress, err);
	check(s.runtime.nlive == 0 && s.rootstate == NvRootDone && s.rootvalue != nil &&
		s.rootvalue->root == nvatom("take") && sc->timerwakes == 0, "local reply beats timeout");
	nvschedfree(&s);
	print("ok - local send checks generation, removes deadline and bypasses global gate\n");
}

/* D084: a permanently runnable peer must not starve a waiting deadline.
 * Fake time crosses expiry between dispatches, never through clock.wait.
 * Test both lock domains and both small/large quanta without host sleeps. */
static void
deadlineunderload(NvModule *m, NvLimits *limits, NvTerm arg)
{
	NvScheduler s;
	NvClock clock;
	Testclock tc;
	NvProcess *p;
	NvTerm waiter, spinner;
	NvMemstats mem;
	char err[128];
	int mode, q, i;

	clock.aux = &tc;
	clock.now = tcnow;
	clock.wait = tcwait;
	for(mode = 0; mode <= 1; mode++)
		for(q = 1; q <= 10; q += 9){
			tc.now = 1000;
			check(nvschedinit(&s, m, limits, 70, q, err, sizeof err) == 0, err);
			nvschedsetlocking(&s, 1);
			s.sharded = mode;
			nvschedsetclock(&s, &clock);
			check(nvschedspawnroot(&s, "timedreceiver", arg, &waiter, err, sizeof err) == 0, err);
			p = nvprocat(&s.runtime, nvpidslot(waiter));
			for(i = 0; i < 20 && p->state != Prwaiting; i++)
				check(nvschedstep(&s, err, sizeof err) == NvSchedProgress, err);
			check(p->state == Prwaiting && s.sched[0]->runq->ntimer == 1, "load waiter indexed");
			nvschedmemory(&s, &mem);
			check(mem.timerbytes == (uvlong)s.sched[0]->runq->captimer*sizeof(NvDeadline) &&
				mem.timerbytes > 0, "snapshot includes timer capacity");
			check(nvschedspawn(&s, "loop", arg, &spinner, err, sizeof err) == 0, err);
			tc.now = 1004;
			check(nvschedstep(&s, err, sizeof err) == NvSchedProgress && p->state == Prwaiting &&
				s.sched[0]->timerwakes == 0 && tc.now == 1004, "busy timer never wakes early");
			tc.now = 1005;
			check(nvschedstep(&s, err, sizeof err) == NvSchedProgress && p->state == Prrunnable &&
				p->timerindex == NvNoslot && s.sched[0]->runq->ntimer == 0 &&
				s.sched[0]->timerwakes == 1, "busy expiry enqueues at next dispatch boundary");
			check(s.sched[0]->runq->head == nvpidslot(waiter) && s.sched[0]->runq->nrunnable == 2,
				"expired waiter retains FIFO order, no duplicate enqueue");
			for(i = 0; i < 32 && s.rootstate == NvRootRunning; i++)
				check(nvschedstep(&s, err, sizeof err) == NvSchedProgress, err);
			check(s.rootstate == NvRootDone && s.rootvalue != nil &&
				nvtermkind(s.rootvalue->root) == Vatom &&
				strcmp(nvtermatom(s.rootvalue->root), "timedout") == 0 &&
				s.sched[0]->timerwakes == 1 && tc.now == 1005 &&
				nvprocalive(&s.runtime, spinner), "timeout completes with spinner still runnable");
			nvschedfree(&s);
		}
	print("ok - deadlines wake under continuous runnable load at the next dispatch boundary in both lock modes\n");
}

/* Real scheduler procs with a shared, monotonic logical clock. Every read
 * advances one tick; this tests per-owner idle timer heaps and termination
 * without asserting a host-time latency bound. The clock and machine live
 * on the heap, never on a forked proc's private stack. */
typedef struct Multiclock Multiclock;
struct Multiclock {
	Lock lock;
	uvlong now;
};

static uvlong
mcnow(void *aux)
{
	Multiclock *c;
	uvlong now;

	c = aux;
	lock(&c->lock);
	now = ++c->now;
	unlock(&c->lock);
	return now;
}

static void
mcwait(void *aux, uvlong when)
{
	Multiclock *c;

	c = aux;
	lock(&c->lock);
	if(c->now < when)
		c->now = when;
	unlock(&c->lock);
}

static void
multideadlines(NvModule *m, NvLimits *limits, NvTerm arg)
{
	NvScheduler *s;
	Multiclock *c;
	NvClock clock;
	NvTerm pid;
	char err[128];
	int mode, ns, i, owner;

	for(mode = 0; mode <= 1; mode++)
		for(ns = 1; ns <= 4; ns *= 2){
			s = mallocz(sizeof *s, 1);
			c = mallocz(sizeof *c, 1);
			check(s != nil && c != nil, "multicore timer allocation");
			check(nvschedinit(s, m, limits, 80, 10, err, sizeof err) == 0, err);
			check(nvschedsetnsched(s, ns, err, sizeof err) == 0, err);
			nvschedsetlocking(s, 1);
			s->sharded = mode;
			clock.aux = c;
			clock.now = mcnow;
			clock.wait = mcwait;
			nvschedsetclock(s, &clock);
			check(nvschedspawnroot(s, "timedreceiver", arg, &pid, err, sizeof err) == 0, err);
			for(i = 0; i < 8; i++){
				check(nvschedspawn(s, "timedreceiver", arg, &pid, err, sizeof err) == 0, err);
				owner = i%ns;
				if(owner != 0)
					check(nvprocsteal(&s->runtime, nvpidslot(pid), owner) == 0, "place timed receiver");
			}
			check(nvmachinerun(s, err, sizeof err) == NvSchedDone, err);
			check(s->completed == 9 && s->faulted == 0 && s->runtime.nlive == 0 &&
				s->rootstate == NvRootDone && s->rootvalue != nil &&
				nvtermkind(s->rootvalue->root) == Vatom &&
				strcmp(nvtermatom(s->rootvalue->root), "timedout") == 0,
				"multicore timer completion and root result");
			for(i = 0; i < ns; i++)
				check(s->sched[i]->runq->ntimer == 0 && s->sched[i]->runq->nrunnable == 0,
					"multicore timers and queues drained");
			nvschedfree(s);
			free(s);
			free(c);
		}
	print("ok - per-owner deadlines complete with real scheduler procs in both lock modes at N=1/2/4\n");
}

/* Static storage is shared by the two RFMEM scheduler procs. The two
 * barriers order the send; the timeout only bounds a broken handshake. */
static struct {
	long ready, sent;
	int credit;
	int (*send)(NvExec *, NvTerm, NvTerm, char *, int);
} window;

static void
holdidle(NvScheduler *s, NvSched *sc)
{
	sc->beforewait = nil;
	semrelease(&window.ready, 1);
	if(tsemacquire(&window.sent, 5000) == 1)
		window.credit = *sc->sem;
	/* No other work can finish the machine while this root is waiting.
	 * On failure, interrupt so we can join both procs and report it. */
	if(window.credit != 1)
		nvmachineinterrupt(s);
}

static int
sendinwindow(NvExec *e, NvTerm pid, NvTerm value, char *err, int nerr)
{
	int rc;

	if(tsemacquire(&window.ready, 5000) != 1){
		snprint(err, nerr, "idle barrier timed out");
		return -1;
	}
	rc = window.send(e, pid, value, err, nerr);
	semrelease(&window.sent, 1);
	return rc;
}

static void
idlewake(NvModule *m, NvLimits *limits, NvTerm arg)
{
	NvScheduler *s;
	NvTerm receiver, sender;
	char err[128];
	int mode, state;

	for(mode = 0; mode <= 1; mode++){
		s = mallocz(sizeof *s, 1);
		check(s != nil, "idle/wake allocation");
		check(nvschedinit(s, m, limits, 90, 20, err, sizeof err) == 0, err);
		check(nvschedsetnsched(s, 2, err, sizeof err) == 0, err);
		s->sharded = mode;
		check(nvschedspawnroot(s, "receiver", arg, &receiver, err, sizeof err) == 0, err);
		check(nvschedstep(s, err, sizeof err) == NvSchedProgress &&
			nvprocat(&s->runtime, nvpidslot(receiver))->state == Prwaiting,
			"idle/wake root must be waiting for a message");
		check(nvschedspawn(s, "waker", receiver, &sender, err, sizeof err) == 0, err);
		check(nvprocsteal(&s->runtime, nvpidslot(sender), 1) == 0, "place remote sender");
		memset(&window, 0, sizeof window);
		window.send = s->host.send;
		s->host.send = sendinwindow;
		s->sched[0]->beforewait = holdidle;
		state = nvmachinerun(s, err, sizeof err);
		check(window.credit == 1, "remote send must deposit a credit before idle wait");
		check(state == NvSchedDone && s->rootstate == NvRootDone &&
			s->rootvalue != nil && nvtermkind(s->rootvalue->root) == Vatom &&
			strcmp(nvtermatom(s->rootvalue->root), "take") == 0,
			"woken root must dispatch and consume the remote message");
		check(s->sched[1]->wakessent == 1 && s->sched[0]->wakesrecv >= 1 &&
			s->completed == 2 && s->faulted == 0 && s->runtime.nlive == 0,
			"idle/wake credit and completion accounting");
		nvschedfree(s);
		free(s);
	}
	print("ok - remote wake between idle commit and semaphore wait resumes receiver in both lock modes\n");
}

/* Interrupt a real machine between arming a long deadline and parking.
 * The timer has its own note group, so join must explicitly wake it. */
static int armedpid;

static void
stoparmed(NvScheduler *s, NvSched *sc)
{
	sc->beforewait = nil;
	armedpid = sc->timerpid;
	nvmachineinterrupt(s);
}

static void
timerstop(NvModule *m, NvLimits *limits, NvTerm arg)
{
	NvScheduler s;
	NvTerm root;
	char err[128], path[64];
	vlong over;
	int i;

	over = m->konst[5].ival;
	m->konst[5].ival = 60000000000LL;
	check(nvschedinit(&s, m, limits, 1, 1000, err, sizeof err) == 0, err);
	check(nvschedspawnroot(&s, "timedreceiver", arg, &root, err, sizeof err) == 0, err);
	s.sched[0]->beforewait = stoparmed;
	check(nvmachinerun(&s, err, sizeof err) == NvSchedError &&
		strcmp(err, "interrupted") == 0 && armedpid > 0 &&
		s.sched[0]->timerpid == 0, "interrupted timer must join");
	snprint(path, sizeof path, "/proc/%d", armedpid);
	for(i = 0; i < 1000 && access(path, AEXIST) == 0; i++)
		sleep(1);
	check(access(path, AEXIST) < 0, "timer helper survived interrupted machine");
	nvschedfree(&s);
	m->konst[5].ival = over;
	print("ok - interrupt with an armed deadline joins the timer helper\n");
}

/* The FIFO probe runs on the receiver's owner before the receiver can
 * rescan. Its host callback is outside all runtime locks. The remote
 * waker calls the real send and inspects the queue before releasing the
 * owner. Neither barrier bisects a scheduler critical section. */
static struct {
	long ready, sent;
	Testclock clock;
	ulong slot;
	uvlong enqueues, deadline;
	NvTerm stale;
	int timerfirst, beforeok, staleok, afterok;
	int (*self)(NvExec *, NvTerm *, char *, int);
	int (*send)(NvExec *, NvTerm, NvTerm, char *, int);
} race;

static int
queuedonce(NvScheduler *s)
{
	NvRunq *q;
	NvProcess *p;

	q = s->runtime.runq[0];
	p = nvprocat(&s->runtime, race.slot);
	return p->owner == 0 && p->state == Prrunnable && !p->oncpu &&
		!p->pendingwake && p->hasdeadline && p->deadline == race.deadline &&
		q->ntimer == 0 && p->timerindex == NvNoslot &&
		q->enqueues == race.enqueues+1 && q->nrunnable == 1 &&
		q->head == race.slot && q->tail == race.slot &&
		p->runprev == NvNoslot && p->runnext == NvNoslot;
}

static int
ownerprobe(NvExec *e, NvTerm *pid, char *err, int nerr)
{
	NvScheduler *s;
	NvRunq *q;
	NvProcess *p;

	s = e->host->aux;
	q = s->runtime.runq[0];
	p = nvprocat(&s->runtime, race.slot);
	if(race.timerfirst)
		race.beforeok = queuedonce(s) && s->sched[0]->timerwakes == 1;
	else{
		race.beforeok = p->state == Prwaiting && p->timerindex == 0 &&
			q->ntimer == 1 && q->nrunnable == 0 && q->enqueues == race.enqueues;
		/* Deadline becomes due during this quantum. The remote send
		 * delivers before the owner's next pre-dispatch poll. */
		race.clock.now = race.deadline;
	}
	semrelease(&race.ready, 1);
	if(tsemacquire(&race.sent, 5000) != 1){
		snprint(err, nerr, "timer/send: remote send did not finish");
		nvmachineinterrupt(s);
		return -1;
	}
	return race.self(e, pid, err, nerr);
}

static int
remotesend(NvExec *e, NvTerm pid, NvTerm value, char *err, int nerr)
{
	NvScheduler *s;
	NvSched *sc;
	uvlong global;
	int rc;

	s = e->host->aux;
	sc = e->sched;
	if(tsemacquire(&race.ready, 5000) != 1){
		snprint(err, nerr, "timer/send: owner did not reach probe");
		nvmachineinterrupt(s);
		return -1;
	}
	rc = race.send(e, race.stale, value, err, nerr);
	race.staleok = rc == 0 && s->runtime.ndropped == 1 &&
		nvprocat(&s->runtime, race.slot)->head == nil &&
		(race.timerfirst ? queuedonce(s) : nvprocat(&s->runtime, race.slot)->timerindex == 0);
	global = sc->globalacq;
	rc = race.send(e, pid, value, err, nerr);
	race.afterok = sc->index == 1 && sc->globalacq == global + !s->sharded && queuedonce(s) &&
		s->sched[0]->timerwakes == race.timerfirst;
	semrelease(&race.sent, 1);
	return rc;
}

static void
timersend(NvModule *m, NvLimits *limits, NvTerm arg)
{
	NvScheduler *s;
	NvTerm root, helper, sender;
	NvProcess *p;
	NvClock clock;
	char err[128];
	int mode, first, state;

	for(mode = 0; mode <= 1; mode++)
		for(first = 0; first <= 1; first++){
			memset(&race, 0, sizeof race);
			race.timerfirst = first;
			s = mallocz(sizeof *s, 1);
			check(s != nil, "timer/send allocation");
			check(nvschedinit(s, m, limits, 95, 20, err, sizeof err) == 0, err);
			check(nvschedsetnsched(s, 2, err, sizeof err) == 0, err);
			s->sharded = mode;
			clock.aux = &race.clock;
			clock.now = tcnow;
			clock.wait = tcwait;
			nvschedsetclock(s, &clock);
			check(nvschedspawn(s, "done", arg, &race.stale, err, sizeof err) == 0, err);
			check(nvschedstep(s, err, sizeof err) == NvSchedProgress &&
				!nvprocalive(&s->runtime, race.stale), "retire previous occupant");
			check(nvschedspawnroot(s, "timedreceiver", arg, &root, err, sizeof err) == 0, err);
			check(nvschedstep(s, err, sizeof err) == NvSchedProgress, "block timed receiver");
			race.slot = nvpidslot(root);
			check(race.slot == nvpidslot(race.stale) && root != race.stale, "reuse remote receiver slot");
			p = nvprocat(&s->runtime, race.slot);
			check(p->state == Prwaiting && p->timerindex == 0 &&
				p->hasdeadline && p->deadline > race.clock.now, "arm indexed deadline");
			race.deadline = p->deadline;
			check(nvschedspawn(s, "ownerprobe", arg, &helper, err, sizeof err) == 0, err);
			check(nvschedspawn(s, "waker", root, &sender, err, sizeof err) == 0, err);
			check(nvprocsteal(&s->runtime, nvpidslot(sender), 1) == 0, "place remote waker");
			race.enqueues = s->runtime.runq[0]->enqueues;
			race.self = s->host.self;
			race.send = s->host.send;
			s->host.self = ownerprobe;
			s->host.send = remotesend;
			if(first)
				race.clock.now = race.deadline;
			state = nvmachinerun(s, err, sizeof err);
			check(race.beforeok, "timer/send: unexpected queue state before remote send");
			check(race.staleok, "stale remote PID leaves replacement mailbox and timer alone");
			check(race.afterok, "timer/send: expected one enqueue and an unindexed deadline");
			check(state == NvSchedDone && s->completed == 4 && s->faulted == 0 &&
				s->runtime.nlive == 0 && s->runtime.nsent == 1 && s->runtime.ndropped == 1 &&
				s->sched[0]->timerwakes == first, "timer/send completion accounting");
			check(s->rootstate == NvRootDone && s->rootvalue != nil &&
				nvtermkind(s->rootvalue->root) == Vatom &&
				strcmp(nvtermatom(s->rootvalue->root), "take") == 0,
				"timer/send: matching message wins the rescan");
			nvschedfree(s);
			free(s);
			print("ok - %s first, %s lock: one enqueue, no timer index, matching message taken\n",
				first ? "timer" : "send", mode ? "sharded" : "global");
		}
}

/* Force the same live PID through repeated transfers, independent of the
 * kernel's scheduling choices; the evidence runner also measures real steals. */
static void
relay(NvModule *m, NvLimits *limits, NvTerm arg)
{
	NvScheduler *s;
	NvTerm pid;
	NvProcess *p;
	NvExec *exec;
	NvFrag *message;
	int i, owner;
	char err[128];

	s = mallocz(sizeof *s, 1);
	check(s != nil, "relay allocation");
	check(nvschedinit(s, m, limits, 101, 20, err, sizeof err) == 0, err);
	check(nvschedsetnsched(s, 4, err, sizeof err) == 0, err);
	check(nvschedspawnroot(s, "receiver", arg, &pid, err, sizeof err) == 0, err);
	check(nvprocsend(&s->runtime, pid, nvatom("take"), err, sizeof err) == 1, err);
	p = nvprocat(&s->runtime, nvpidslot(pid));
	exec = p->exec;
	message = p->head;
	for(i = 1; i <= 127; i++){
		owner = i%4;
		check(nvprocsteal(&s->runtime, nvpidslot(pid), owner) == 0, "relay transfer");
		check(p->owner == owner && p->generation == nvpidgeneration(pid) &&
			p->exec == exec && p->head == message &&
			s->sched[(i-1)%4]->runq->nrunnable == 0 &&
			s->sched[owner]->runq->head == nvpidslot(pid), "relay identity/ownership");
	}
	check(nvmachinerun(s, err, sizeof err) == NvSchedDone && s->completed == 1 &&
		s->rootvalue != nil && nvtermequal(s->rootvalue->root, nvatom("take")) == 1,
		"transferred receiver consumes original message");
	nvschedfree(s);
	free(s);
	print("ok - 127 owner transfers preserve PID, execution heap and queued message\n");
}

/* Heap placed: the probe proc must not touch its parent's private stack. */
typedef struct Shardprobe Shardprobe;
struct Shardprobe {
	NvScheduler *s;
	long go;
	long finished;
	int state;
	char err[128];
};

/* A one-instruction quantum ends with the spawn. The child is next in
 * FIFO order and exits before the parent can execute another bytecode. */
static void
atomicspawn(NvLimits limits, NvTerm arg)
{
	NvScheduler s;
	NvModule m;
	NvFunc f[2];
	NvInsn code[3];
	NvConst target;
	NvTerm root, pair, child, ref, notice;
	NvProcess *parent;
	char err[128];

	memset(&m, 0, sizeof m);
	memset(f, 0, sizeof f);
	memset(code, 0, sizeof code);
	memset(&target, 0, sizeof target);
	m.func = f; m.nfunc = 2;
	m.konst = &target; m.nconst = 1;
	target.kind = Kfunc; target.text = "child";
	f[0].name = "parent"; f[0].nreg = 2; f[0].insn = code; f[0].ninsn = 2;
	code[0].op = Ospawnmonitor; code[0].a = 1;
	code[1].op = Oreturn; code[1].a = 1;
	f[1].name = "child"; f[1].nreg = 1; f[1].insn = code+2; f[1].ninsn = 1;
	code[2].op = Oexit; /* immediately exit with the argument tuple */

	check(nvschedinit(&s,&m,&limits,1,1,err,sizeof err)==0, err);
	check(nvschedspawnroot(&s,"parent",arg,&root,err,sizeof err)==0, err);
	check(nvschedstep(&s,err,sizeof err)==NvSchedProgress, "atomic spawn dispatch");
	parent = nvprocat(&s.runtime,nvpidslot(root));
	pair = REG(parent->exec,1);
	check(nvtermkind(pair)==Vtuple && nvtuplelen(pair)==2, "spawn_monitor result pair");
	child = nvtupleelem(pair,0);
	ref = nvtupleelem(pair,1);
	check(nvtermkind(child)==Vpid && nvtermkind(ref)==Vref && s.runtime.monitors!=nil,
		"monitor installed at spawn instruction boundary");
	check(nvschedstep(&s,err,sizeof err)==NvSchedProgress && s.exited==1 &&
		parent->exec->reductions==1 && s.runtime.nlive==1, "child exits before parent resumes");
	check(parent->head!=nil && parent->head==parent->tail, "exactly one queued outcome");
	notice = parent->head->root;
	check(nvtuplelen(notice)==5 && nvtupleelem(notice,0)==nvatom("down") &&
		nvtermequal(nvtupleelem(notice,1),ref)==1 && nvtupleelem(notice,2)==child &&
		nvtupleelem(notice,3)==nvatom("exit") && nvtermequal(nvtupleelem(notice,4),arg)==1,
		"immediate child outcome retains pid, ref and exit payload");
	nvschedfree(&s);

	limits.maxmailbox = 9; /* a monitor needs ten words */
	check(nvschedinit(&s,&m,&limits,1,1,err,sizeof err)==0, err);
	check(nvschedspawnroot(&s,"parent",arg,&root,err,sizeof err)==0, err);
	check(nvschedstep(&s,err,sizeof err)==NvSchedProgress && s.rootfaultreason==nvatom("mailbox_full") &&
		s.runtime.nlive==0 && s.runtime.monitors==nil && s.exited==0 &&
		nvschedstep(&s,err,sizeof err)==NvSchedDone, "registration failure retracts undispatched child");
	nvschedfree(&s);
	print("ok - atomic monitored spawn delivers immediate exit before parent resumes and rolls back on refusal\n");
}

void
main(void)
{
	/* Read-only bytecode shared by the multicore checks below. */
	static NvModule module;
	static NvFunc func[14];
	static NvInsn insn[76];
	static NvConst konst[11];
	NvLimits limits;
	NvScheduler sched, *multi;
	Shardprobe *probe;
	static NvHeap hostheap;
	NvTerm arg, p1, p2, msg, pid[8], reason;
	NvFrag *result;
	char longreason[180];
	NvExec *e1, *e2;
	NvProcess *parent, *child;
	Testclock tc;
	NvClock clock;
	char err[128];
	int i, state, mode, ns, owner, childpid, ready;
	ulong slot;
	uvlong local, global;

	nvheapinit(&hostheap, 0);
	makemodule(&module, func, insn, konst);
	arg = nvtuple(&hostheap, nil, 0);
	check(nvtermkind(arg) == Vtuple, "argument tuple");
	limits.maxprocess = 16;
	limits.maxmailbox = 4096;
	limits.maxmessage = 1024;
	limits.maxframe = 64;
	limits.maxtermdepth = NvMaxtermdepth;
	limits.maxduration = NvMaxduration;
	limits.maxheap = 0;
	limits.gcstress = 0;
	limits.maxatom = 65536;
	limits.gcoffload = 0;

	atomicspawn(limits,arg);
	insn[0].a = 99;
	check(nvschedinit(&sched, &module, &limits, 1, 1, err, sizeof err) < 0, "scheduler rejects invalid module");
	insn[0].a = 0;
	check(nvschedinit(&sched, &module, &limits, 1, 4, err, sizeof err) == 0, err);
	check(nvschedspawn(&sched, "process", arg, &p1, err, sizeof err) == 0, "spawn process-op parent");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress, "run process operations");
	parent = nvprocat(&sched.runtime, nvpidslot(p1));
	e1 = parent->exec;
	check(nvtermkind(REG(e1, 1)) == Vpid && nvtermequal(REG(e1, 1), p1) == 1, "self returns current pid");
	check(nvtermkind(REG(e1, 2)) == Vref && nvtermkind(REG(e1, 3)) == Vpid, "make_ref and spawn return opaque values");
	check(nvtermequal(REG(e1, 2), REG(e1, 4)) == 1, "send returns sent value");
	child = nvprocat(&sched.runtime, nvpidslot(REG(e1, 3)));
	/* D059: the child was enqueued at spawn, the parent re-enqueued behind it when its quantum ended. */
	check(nvprocrunhead(&sched.runtime, 0, &slot) && slot == nvpidslot(REG(e1, 3)), "spawned child is next in dispatch order");
	check(sched.sched[0]->runq->nrunnable == 2 && sched.sched[0]->runq->tail == nvpidslot(p1), "yielded parent is queued behind its child");
	/* D083: both were spawned by scheduler 0 and so are owned by it. */
	check(parent->owner == 0 && child->owner == 0, "spawned processes are owned by the spawning scheduler");
	check(child->head != nil && nvtermkind(child->head->root) == Vref && nvtermequal(child->head->root, REG(e1, 2)) == 1, "send copies value to spawned child mailbox");
	nvschedfree(&sched);
	print("ok - process opcodes use scheduler host context\n");

	check(nvschedinit(&sched, &module, &limits, 4, 20, err, sizeof err) == 0, err);
	check(nvschedspawn(&sched, "receiver", arg, &p1, err, sizeof err) == 0, "spawn receiver");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && nvprocat(&sched.runtime, nvpidslot(p1))->state == Prwaiting, "empty receive blocks");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedIdle, "waiting receiver makes scheduler idle");
	msg = nvint(nil, 7);
	check(nvprocsend(&sched.runtime, p1, msg, err, sizeof err) == 1, "wake with unmatched message");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && nvprocat(&sched.runtime, nvpidslot(p1))->state == Prwaiting, "unmatched message rescans then blocks");
	check(nvprocat(&sched.runtime, nvpidslot(p1))->head != nil && nvtermkind(nvprocat(&sched.runtime, nvpidslot(p1))->head->root) == Vint, "unmatched message remains queued");
	msg = nvatom("take");
	check(nvtermkind(msg) == Vatom, "matching message");
	check(nvprocsend(&sched.runtime, p1, msg, err, sizeof err) == 1, "wake with matching message");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && sched.completed == 1, "matching receive takes message and completes");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedDone, "receiver scheduler done");
	nvschedfree(&sched);
	print("ok - receive bytecode blocks, rescans, preserves, and takes\n");

	for(i = 1; i <= 4; i++){
		check(nvschedinit(&sched, &module, &limits, 10+i, i, err, sizeof err) == 0, err);
		check(nvschedspawn(&sched, "receiver", arg, &p1, err, sizeof err) == 0, "spawn quantum-sweep receiver");
		msg = nvatom("take");
		check(nvtermkind(msg) == Vatom, "quantum-sweep message");
		check(nvprocsend(&sched.runtime, p1, msg, err, sizeof err) == 1, "queue quantum-sweep message");
		state = NvSchedProgress;
		while(state == NvSchedProgress)
			state = nvschedstep(&sched, err, sizeof err);
		check(state == NvSchedDone && sched.completed == 1, "receive result depends on quantum");
		nvschedfree(&sched);
	}
	print("ok - receive outcome is independent of quanta one through four\n");

	check(nvschedinit(&sched, &module, &limits, 9, 1, err, sizeof err) == 0, err);
	check(nvschedspawn(&sched, "receiver", arg, &p1, err, sizeof err) == 0, "spawn quantum-one receiver");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress, "suspend exhausted scan before wait");
	msg = nvatom("take");
	check(nvtermkind(msg) == Vatom, "quantum-boundary message");
	check(nvprocsend(&sched.runtime, p1, msg, err, sizeof err) == 1, "send during suspended scan");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress, "advance suspended scan to wait");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && nvprocat(&sched.runtime, nvpidslot(p1))->state == Prrunnable, "message appended after exhaustion prevents sleep");
	state = NvSchedProgress;
	for(i = 0; i < 8 && state == NvSchedProgress; i++)
		state = nvschedstep(&sched, err, sizeof err);
	check(state == NvSchedDone && sched.completed == 1, "quantum-one receiver consumes appended message");
	nvschedfree(&sched);
	print("ok - receive wakeup is safe across quantum boundary\n");

	check(nvschedinit(&sched, &module, &limits, 5, 10, err, sizeof err) == 0, err);
	check(nvschedspawn(&sched, "exiter", arg, &p1, err, sizeof err) == 0, "spawn explicit exiter");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && sched.exited == 1 && sched.lastexit != nil &&
		nvtermkind(sched.lastexit->root) == Vatom && strcmp(nvtermatom(sched.lastexit->root), "boom") == 0,
		"explicit exit preserves term reason");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedDone, "explicit exit scheduler done");
	nvschedfree(&sched);
	print("ok - explicit exit transfers arbitrary term reason\n");

	check(nvschedinit(&sched, &module, &limits, 6, 10, err, sizeof err) == 0, err);
	check(nvschedspawnroot(&sched, "done", arg, &p1, err, sizeof err) == 0, "spawn root");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && sched.rootstate == NvRootDone && sched.rootvalue != nil &&
		nvtermkind(sched.rootvalue->root) == Vint && nvtermint(sched.rootvalue->root) == 42, "root return value retained after reap");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedDone, "root return scheduler done");
	nvschedfree(&sched);
	/* A module reason may exceed the legacy CLI diagnostic buffer. */
	memset(longreason, 'z', sizeof longreason-1);
	longreason[sizeof longreason-1] = 0;
	konst[1].text = longreason;
	konst[1].atom = NvNil;
	limits.gcstress = 1;
	check(nvschedinit(&sched, &module, &limits, 7, 10, err, sizeof err) == 0, err);
	check(nvschedspawnroot(&sched, "boom", arg, &p1, err, sizeof err) == 0, "spawn faulting root");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && sched.rootstate == NvRootFault && strncmp(sched.rootfault, longreason, sizeof sched.rootfault-1) == 0, "root fault retained after reap");
	check(nvschedspawn(&sched, "badtimeoutreceiver", arg, &p2, err, sizeof err)==0, err);
	while((state=nvschedstep(&sched, err, sizeof err))==NvSchedProgress)
		;
	check(state==NvSchedDone && sched.runtime.nlive==0 && sched.faulted==2 &&
		sched.lastfaultreason==nvatom("bad_timeout") && sched.rootfaultreason==konst[1].atom,
		"later child fault leaves the root atom intact");
	reason=sched.rootfaultreason;
	nvschedfree(&sched);
	check(nvtermkind(reason)==Vatom && strcmp(nvtermatom(reason),longreason)==0,
		"untruncated module reason survives machine teardown");
	check(nvexecutereason(nil,&module,"boom",arg,0,10,0,1,&result,&p2,err,sizeof err)<0 &&
		result==nil && p2==reason && strlen(err)==sizeof err-1,
		"standalone and scheduled failure agree on full atom and bounded text");
	check(nvexecutereason(nil,&module,"loop",arg,0,1,0,0,&result,&p2,err,sizeof err)<0 &&
		p2==nvatom("reduction_limit"), "standalone limit reason");
	check(nvexecutereason(nil,&module,"done",arg,0,10,0,1,&result,&p2,err,sizeof err)==0 &&
		p2==NvNil, "standalone success clears previous fault");
	nvfragfree(result);
	konst[1].text = "boom";
	konst[1].atom = NvNil;
	limits.gcstress = 0;
	print("ok - first-class fault atoms survive child completion and teardown\n");
	check(nvschedinit(&sched, &module, &limits, 8, 10, err, sizeof err) == 0, err);
	check(sched.rootfaultreason==NvNil && sched.lastfaultreason==NvNil, "fresh machine has no retained faults");
	check(nvschedspawnroot(&sched, "exiter", arg, &p1, err, sizeof err) == 0, "spawn exiting root");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && sched.rootstate == NvRootExit && sched.rootvalue != nil &&
		nvtermkind(sched.rootvalue->root) == Vatom && strcmp(nvtermatom(sched.rootvalue->root), "boom") == 0,
		"root exit reason retained after reap");
	nvschedfree(&sched);
	print("ok - root outcomes survive process reaping\n");

	check(nvschedinit(&sched, &module, &limits, 1, 1, err, sizeof err) == 0, err);
	check(nvschedstep(&sched, err, sizeof err) == NvSchedDone, "empty scheduler is done");
	check(nvschedspawn(&sched, "loop", arg, &p1, err, sizeof err) == 0, "spawn loop one");
	check(nvschedspawn(&sched, "loop", arg, &p2, err, sizeof err) == 0, "spawn loop two");
	e1 = nvprocat(&sched.runtime, nvpidslot(p1))->exec;
	e2 = nvprocat(&sched.runtime, nvpidslot(p2))->exec;
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && e1->reductions == 1 && e2->reductions == 0, "first process receives first quantum");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && e1->reductions == 1 && e2->reductions == 1, "second process receives second quantum");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && e1->reductions == 2 && e2->reductions == 1, "round robin returns to first process");
	check(nvprocat(&sched.runtime, nvpidslot(p1))->state == Prrunnable && nvprocat(&sched.runtime, nvpidslot(p2))->state == Prrunnable, "yielded processes remain runnable");
	nvschedfree(&sched);
	print("ok - deterministic round-robin quanta\n");

	check(nvschedinit(&sched, &module, &limits, 2, 1, err, sizeof err) == 0, err);
	check(nvschedspawn(&sched, "done", arg, &p1, err, sizeof err) == 0, "spawn finite process");
	check(nvschedspawn(&sched, "boom", arg, &p2, err, sizeof err) == 0, "spawn faulting process");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress, "finite first quantum");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress, "fault process quantum");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress, "finite completion quantum");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedDone, "scheduler completes after exits");
	check(sched.completed == 1 && sched.faulted == 1 && strcmp(sched.lastfault, "boom") == 0 && sched.sched[0]->dispatches == 3, "completion and fault accounting");
	nvschedfree(&sched);
	print("ok - completion and faults exit processes\n");

	check(nvschedinit(&sched, &module, &limits, 3, 1, err, sizeof err) == 0, err);
	for(i = 0; i < nelem(pid); i++)
		check(nvschedspawn(&sched, "done", arg, &pid[i], err, sizeof err) == 0, "spawn progress process");
	state = NvSchedProgress;
	for(i = 0; i < 32 && state == NvSchedProgress; i++)
		state = nvschedstep(&sched, err, sizeof err);
	check(state == NvSchedDone && sched.completed == nelem(pid) && sched.sched[0]->dispatches == 2*nelem(pid), "many finite processes make progress");
	nvschedfree(&sched);
	print("ok - many scheduled processes make progress\n");

	/* D050: an idle scheduler with an armed deadline advances the clock and wakes; no message ever arrives. */
	memset(&tc, 0, sizeof tc);
	tc.now = 1000;
	clock.aux = &tc;
	clock.now = tcnow;
	clock.wait = tcwait;
	check(nvschedinit(&sched, &module, &limits, 20, 10, err, sizeof err) == 0, err);
	nvschedsetclock(&sched, &clock);
	check(nvschedspawnroot(&sched, "timedreceiver", arg, &p1, err, sizeof err) == 0, "spawn timed root");
	msg = nvatom("other");
	check(nvtermkind(msg) == Vatom, "unrelated unmatched message");
	check(nvprocsend(&sched.runtime, p1, msg, err, sizeof err) == 1, "queue an unmatched message before any dispatch");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && nvprocat(&sched.runtime, nvpidslot(p1))->state == Prwaiting, "timed receive arms, rescans past the unmatched message, and blocks");
	check(nvprocat(&sched.runtime, nvpidslot(p1))->hasdeadline && nvprocat(&sched.runtime, nvpidslot(p1))->deadline == 1005, "deadline armed from installed clock");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && tc.now == 1005, "idle scheduler advances clock to the earliest deadline instead of polling");
	check(nvprocat(&sched.runtime, nvpidslot(p1))->head != nil && nvtermkind(nvprocat(&sched.runtime, nvpidslot(p1))->head->root) == Vatom &&
		strcmp(nvtermatom(nvprocat(&sched.runtime, nvpidslot(p1))->head->root), "other") == 0,
		"the unmatched message survives the timer wakeup, still queued, right before the timeout body runs");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && sched.rootstate == NvRootDone && sched.rootvalue != nil &&
		nvtermkind(sched.rootvalue->root) == Vatom && strcmp(nvtermatom(sched.rootvalue->root), "timedout") == 0, "expired deadline runs the timeout body");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedDone, "timed root scheduler done");
	nvschedfree(&sched);
	print("ok - idle scheduler waits for an armed deadline, preserves an unmatched message, and runs the timeout body\n");

	/* D048: a message that arrives after a purely timer-driven wakeup, but before the rescan, still wins. */
	memset(&tc, 0, sizeof tc);
	tc.now = 2000;
	clock.aux = &tc;
	clock.now = tcnow;
	clock.wait = tcwait;
	check(nvschedinit(&sched, &module, &limits, 21, 1, err, sizeof err) == 0, err);
	nvschedsetclock(&sched, &clock);
	check(nvschedspawnroot(&sched, "timedreceiver", arg, &p1, err, sizeof err) == 0, "spawn timed root for race test");
	for(i = 0; i < 5; i++)
		check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress, "single-step to blocked timed receive");
	check(nvprocat(&sched.runtime, nvpidslot(p1))->state == Prwaiting && tc.now == 2000, "blocked before any clock advance");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && tc.now == 2005 && nvprocat(&sched.runtime, nvpidslot(p1))->state == Prrunnable,
		"idle step wakes the process purely from an expired timer");
	msg = nvatom("take");
	check(nvtermkind(msg) == Vatom, "race message");
	check(nvprocsend(&sched.runtime, p1, msg, err, sizeof err) == 1, "message queued after the timer wakeup, before the rescan");
	state = NvSchedProgress;
	for(i = 0; i < 8 && state == NvSchedProgress; i++)
		state = nvschedstep(&sched, err, sizeof err);
	check(state == NvSchedDone && sched.rootstate == NvRootDone && sched.rootvalue != nil &&
		nvtermkind(sched.rootvalue->root) == Vatom && strcmp(nvtermatom(sched.rootvalue->root), "take") == 0,
		"a message beats an already-expired deadline even when the wakeup was purely timer-driven");
	nvschedfree(&sched);
	print("ok - a message queued after a timer wakeup still wins over the timeout body\n");

	/* D050: equal deadlines are woken together by one idle advance, not one at a time. */
	memset(&tc, 0, sizeof tc);
	tc.now = 3000;
	clock.aux = &tc;
	clock.now = tcnow;
	clock.wait = tcwait;
	check(nvschedinit(&sched, &module, &limits, 22, 10, err, sizeof err) == 0, err);
	nvschedsetclock(&sched, &clock);
	check(nvschedspawn(&sched, "timedreceiver", arg, &p1, err, sizeof err) == 0, "spawn tie-break process one");
	check(nvschedspawn(&sched, "timedreceiver", arg, &p2, err, sizeof err) == 0, "spawn tie-break process two");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && nvprocat(&sched.runtime, nvpidslot(p1))->state == Prwaiting, "process one blocks");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && nvprocat(&sched.runtime, nvpidslot(p2))->state == Prwaiting, "process two blocks with the same deadline");
	check(nvprocat(&sched.runtime, nvpidslot(p1))->deadline == nvprocat(&sched.runtime, nvpidslot(p2))->deadline, "both armed the same absolute deadline");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress &&
		nvprocat(&sched.runtime, nvpidslot(p1))->state == Prrunnable && nvprocat(&sched.runtime, nvpidslot(p2))->state == Prrunnable,
		"one idle advance wakes both tied deadlines together");
	check(sched.sched[0]->runq->head == nvpidslot(p1) &&
		nvprocat(&sched.runtime, nvpidslot(p1))->runnext == nvpidslot(p2) &&
		sched.sched[0]->runq->ntimer == 0, "equal deadline wakes ordered by ascending slot");
	state = NvSchedProgress;
	for(i = 0; i < 16 && state == NvSchedProgress; i++)
		state = nvschedstep(&sched, err, sizeof err);
	check(state == NvSchedDone && sched.completed == 2, "both tied timed receivers complete");
	nvschedfree(&sched);
	print("ok - equal deadlines wake together instead of one idle step at a time\n");

	/* D048: `after 0` performs exactly one nonblocking scan; an empty mailbox never blocks at all. */
	memset(&tc, 0, sizeof tc);
	tc.now = 4000;
	clock.aux = &tc;
	clock.now = tcnow;
	clock.wait = tcwait;
	check(nvschedinit(&sched, &module, &limits, 23, 10, err, sizeof err) == 0, err);
	nvschedsetclock(&sched, &clock);
	check(nvschedspawnroot(&sched, "zeroreceiver", arg, &p1, err, sizeof err) == 0, "spawn zero-timeout root");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && sched.rootstate == NvRootDone && sched.rootvalue != nil &&
		nvtermkind(sched.rootvalue->root) == Vatom && strcmp(nvtermatom(sched.rootvalue->root), "timedout") == 0 && tc.now == 4000,
		"a zero duration times out immediately without ever blocking or advancing the clock");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedDone, "zero-timeout scheduler done");
	nvschedfree(&sched);
	print("ok - a zero duration performs exactly one nonblocking scan\n");

	/* D049/D046: `'infinity` arms nothing, so blocking is ordinary deadlock, not a phantom timer wakeup. */
	memset(&tc, 0, sizeof tc);
	tc.now = 5000;
	clock.aux = &tc;
	clock.now = tcnow;
	clock.wait = tcwait;
	check(nvschedinit(&sched, &module, &limits, 24, 10, err, sizeof err) == 0, err);
	nvschedsetclock(&sched, &clock);
	check(nvschedspawn(&sched, "infinityreceiver", arg, &p1, err, sizeof err) == 0, "spawn infinity receiver");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && nvprocat(&sched.runtime, nvpidslot(p1))->state == Prwaiting &&
		!nvprocat(&sched.runtime, nvpidslot(p1))->hasdeadline, "infinity blocks without arming a deadline");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedIdle && tc.now == 5000,
		"an infinitely waiting process is ordinary deadlock, not a phantom timer wakeup");
	msg = nvatom("take");
	check(nvtermkind(msg) == Vatom, "infinity wake message");
	check(nvprocsend(&sched.runtime, p1, msg, err, sizeof err) == 1, "wake the infinitely waiting receiver");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && sched.completed == 1, "infinity receiver still answers an actual message");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedDone, "infinity scheduler done");
	nvschedfree(&sched);
	print("ok - 'infinity blocks without arming a deadline and is ordinary deadlock, not a timer\n");

	/* D050: differing deadlines wake in order -- the earlier one alone, while the later one keeps waiting. */
	memset(&tc, 0, sizeof tc);
	tc.now = 6000;
	clock.aux = &tc;
	clock.now = tcnow;
	clock.wait = tcwait;
	check(nvschedinit(&sched, &module, &limits, 25, 10, err, sizeof err) == 0, err);
	nvschedsetclock(&sched, &clock);
	check(nvschedspawn(&sched, "timedreceiver", arg, &p1, err, sizeof err) == 0, "spawn longer-duration receiver");
	check(nvschedspawn(&sched, "shortreceiver", arg, &p2, err, sizeof err) == 0, "spawn shorter-duration receiver");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && nvprocat(&sched.runtime, nvpidslot(p1))->state == Prwaiting, "longer-duration receiver blocks");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && nvprocat(&sched.runtime, nvpidslot(p2))->state == Prwaiting, "shorter-duration receiver blocks");
	check(nvprocat(&sched.runtime, nvpidslot(p1))->deadline == 6005 && nvprocat(&sched.runtime, nvpidslot(p2))->deadline == 6002,
		"different durations from the same installed now arm different absolute deadlines");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && tc.now == 6002 &&
		nvprocat(&sched.runtime, nvpidslot(p2))->state == Prrunnable && nvprocat(&sched.runtime, nvpidslot(p1))->state == Prwaiting,
		"idle advance wakes only the earlier deadline, leaving the later one still waiting");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && sched.completed == 1, "shorter-duration receiver completes first");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && tc.now == 6005 && nvprocat(&sched.runtime, nvpidslot(p1))->state == Prrunnable,
		"a second idle advance wakes the remaining later deadline");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && sched.completed == 2, "longer-duration receiver completes after its own deadline");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedDone, "differing-deadline scheduler done");
	nvschedfree(&sched);
	print("ok - differing deadlines wake in earliest-first order rather than together\n");

	/* A duration that resolves to neither an integer nor 'infinity faults bad_timeout through the full execute path. */
	check(nvschedinit(&sched, &module, &limits, 26, 10, err, sizeof err) == 0, err);
	check(nvschedspawn(&sched, "badtimeoutreceiver", arg, &p1, err, sizeof err) == 0, "spawn bad-duration receiver");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedProgress && sched.faulted == 1 && strcmp(sched.lastfault, "bad_timeout") == 0,
		"a non-'infinity, non-integer duration faults bad_timeout through recvdeadline dispatch");
	check(nvschedstep(&sched, err, sizeof err) == NvSchedDone, "bad-duration scheduler done");
	nvschedfree(&sched);
	print("ok - a runtime duration outside the accepted domain faults bad_timeout\n");

	workerdeadline(&limits, arg);
	localtimedsend(&module, &limits, arg);
	deadlineunderload(&module, &limits, arg);
	multideadlines(&module, &limits, arg);
	relay(&module, &limits, arg);
	idlewake(&module, &limits, arg);
	timerstop(&module, &limits, arg);
	timersend(&module, &limits, arg);

	/* A bounded cross-proc probe: scheduler 0 must dispatch/yield while
	 * both the machine gate and scheduler 1's shard are held. Fork BEFORE
	 * taking locks; on timeout release them, join, and then fail safely. */
	multi = mallocz(sizeof *multi, 1);
	probe = mallocz(sizeof *probe, 1);
	check(multi != nil && probe != nil, "shard probe allocation");
	check(nvschedinit(multi, &module, &limits, 30, 1, err, sizeof err) == 0, err);
	check(nvschedsetnsched(multi, 2, err, sizeof err) == 0, err);
	check(nvschedspawn(multi, "loop", arg, &p1, err, sizeof err) == 0, "spawn shard probe");
	probe->s = multi;
	childpid = rfork(RFPROC|RFMEM|RFNOWAIT);
	check(childpid >= 0, "fork shard probe");
	if(childpid == 0){
		while(semacquire(&probe->go, 1) < 0)
			;
		probe->state = nvschedstep(probe->s, probe->err, sizeof probe->err);
		semrelease(&probe->finished, 1);	/* last shared-memory touch */
		_exits(nil);
	}
	qlock(&multi->lock);
	qlock(&multi->sched[1]->lock);
	semrelease(&probe->go, 1);
	while((ready = tsemacquire(&probe->finished, 2000)) < 0)
		;
	qunlock(&multi->sched[1]->lock);
	qunlock(&multi->lock);
	if(ready == 0){
		while((state = tsemacquire(&probe->finished, 2000)) < 0)
			;
		check(state == 1, "shard probe never finished after gates released");
	}
	check(ready == 1 && probe->state == NvSchedProgress,
		"local dispatch blocked on an unrelated shard or machine gate");
	check(multi->sched[0]->localacq == 2 && multi->sched[0]->globalacq == 0,
		"pure dispatch/yield takes only its local shard");
	check(nvprocat(&multi->runtime, nvpidslot(p1))->state == Prrunnable &&
		multi->sched[0]->runq->nrunnable == 1, "probe yields exactly one queue entry");
	nvschedfree(multi);
	free(multi);
	free(probe);
	print("ok - local dispatch progresses with machine gate and another shard held\n");

	/* Same interpreter/queues in global and sharded modes, real procs and
	 * setup-only balanced ownership. Root result and every reap must agree. */
	for(mode = 0; mode <= 1; mode++)
		for(ns = 1; ns <= 4; ns *= 2){
			multi = mallocz(sizeof *multi, 1);
			check(multi != nil, "multicore scheduler allocation");
			check(nvschedinit(multi, &module, &limits, 40+mode*4+ns, 1, err, sizeof err) == 0, err);
			check(nvschedsetnsched(multi, ns, err, sizeof err) == 0, err);
			nvschedsetlocking(multi, 1);
			multi->sharded = mode;
			check(nvschedspawnroot(multi, "done", arg, &p1, err, sizeof err) == 0, "spawn multicore root");
			for(i = 0; i < nelem(pid); i++){
				check(nvschedspawn(multi, "done", arg, &pid[i], err, sizeof err) == 0, "spawn multicore child");
				owner = i%ns;
				if(owner != 0)
					check(nvprocsteal(&multi->runtime, nvpidslot(pid[i]), owner) == 0, "setup balanced ownership");
			}
			state = nvmachinerun(multi, err, sizeof err);
			check(state == NvSchedDone && multi->completed == nelem(pid)+1 &&
				multi->runtime.nlive == 0 && multi->faulted == 0 && multi->exited == 0,
				"global/sharded multicore completion accounting");
			check(multi->rootstate == NvRootDone && multi->rootvalue != nil &&
				nvtermkind(multi->rootvalue->root) == Vint && nvtermint(multi->rootvalue->root) == 42,
				"global/sharded root result");
			local = global = 0;
			for(i = 0; i < ns; i++){
				check(multi->sched[i]->runq->nrunnable == 0, "no duplicate enqueue after reap");
				check(multi->sched[i]->localacq + multi->sched[i]->globalacq == multi->sched[i]->lockacq,
					"local/global acquisition partition");
				local += multi->sched[i]->localacq;
				global += multi->sched[i]->globalacq;
			}
			check(global > 0 && (mode ? local > 0 : local == 0), "lock mode exercised");
			nvschedfree(multi);
			free(multi);
		}
	print("ok - global/sharded blocking locks preserve results and reap at N=1/2/4\n");

	nvheapfree(&hostheap);
	print("all scheduler tests passed\n");
	exits(nil);
}
