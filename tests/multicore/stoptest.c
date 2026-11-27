#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../../include/nvbc.h"
#include "../../include/nvvm.h"
#include "../../include/nvexec.h"
#include "../../include/nvproc.h"
#include "../../include/nvsched.h"

/* Separate tests choose a single injection point. Send the kernel note to
 * the publishing proc only: a group broadcast could hide a consumed credit
 * by delivering a second interrupt to the peer. del.rc tests group delivery. */
enum { Entry, Before, After, Credits };
static NvScheduler *machine;
static int target, phase, seen, observed, hadcredit;
static char *reason[] = {"none", "done", "idle", "error", "interrupt"};
static char *point[] = {"run entry", "before publication", "after publication", "before credit drain"};

static int
interrupt(void *ureg, char *msg)
{
	USED(ureg);
	if(strcmp(msg, "interrupt") != 0)
		return 0;
	nvmachineinterrupt(machine);
	observed = agetl(&machine->stopping);
	seen++;
	return 1;
}

static void
deliver(void)
{
	if(postnote(PNPROC, getpid(), "interrupt") < 0 || seen != 1)
		sysfatal("stoptest: synchronous note delivery failed: %r");
}

/* Called under the real machine gate, only in the instrumented object. */
void
nvstoptestpublish(int why, int after)
{
	if(why == target && phase == (after ? After : Before) && seen == 0)
		deliver();
}

void
nvstoptestcredits(NvSched *sc)
{
	if(phase == Credits && sc->index == 0 && seen == 0)
		deliver();
}

static void
checkcredit(NvScheduler *s, NvSched *sc)
{
	/* A scheduler that rechecks stop and never sleeps also passes. If it
	 * does sleep, inspect and restore the credit; bound the failing case. */
	hadcredit = tsemacquire(sc->sem, 0) == 1;
	semrelease(sc->sem, 1);
	USED(s);
}

static int
trial(int why, int timing)
{
	static NvInsn insn = { Ojump, 0 };
	static NvFunc func = { "loop", 1, 1, &insn };
	static NvModule module = { 0, nil, 1, &func };
	NvScheduler *s;
	NvLimits limits;
	NvTerm pid;
	char err[256];
	int rc, want, ok;

	memset(&limits, 0, sizeof limits);
	limits.maxprocess = 8;
	limits.maxmailbox = 1024;
	limits.maxmessage = 64;
	limits.maxframe = 64;
	limits.maxatom = 65536;
	limits.maxtermdepth = NvMaxtermdepth;
	limits.maxduration = NvMaxduration;
	s = mallocz(sizeof *s, 1);
	if(s == nil || nvschedinit(s, &module, &limits, 1, 8, err, sizeof err) < 0 ||
	   nvschedsetnsched(s, 2, err, sizeof err) < 0)
		sysfatal("stoptest: setup failed");
	if(timing == Credits){
		/* Owner 1 stays busy. Its single loop is below the steal threshold. */
		if(nvschedspawn(s, "loop", nvint(nil, 1), &pid, err, sizeof err) < 0 ||
		   nvprocsteal(&s->runtime, nvpidslot(pid), 1) < 0)
			sysfatal("loop setup: %s", err);
		s->sched[0]->beforewait = checkcredit;
	}else if(why == NvStopIdle || why == NvStopError){
		/* A bare runnable slot triggers step's missing-exec error. A bare
		 * waiting slot instead has no work, deadline or outstanding GC. */
		if(nvprocspawn(&s->runtime, &pid, err, sizeof err) < 0)
			sysfatal("spawn: %s", err);
		if(why == NvStopIdle && (nvprocdispatch(&s->runtime, pid, err, sizeof err) < 0 ||
		   nvprocwait(&s->runtime, pid, err, sizeof err) < 0 || nvprocoffcpu(&s->runtime, pid) < 0))
			sysfatal("wait setup: %s", err);
	}
	target = why;
	phase = timing;
	seen = 0;
	observed = -1;
	hadcredit = 1;
	err[0] = 0;
	nvmachineprepare(s);
	machine = s;
	if(!atnotify(interrupt, 1))
		sysfatal("install note handler");
	if(phase == Entry)
		deliver();
	rc = nvmachinerun(s, err, sizeof err);
	atnotify(interrupt, 0);
	machine = nil;
	want = phase == After ? why : NvStopInterrupt;
	ok = seen == 1 && observed == want && agetl(&s->stopping) == want && hadcredit;
	switch(want){
	case NvStopDone:
		ok = ok && rc == NvSchedDone;
		break;
	case NvStopIdle:
		ok = ok && rc == NvSchedIdle;
		break;
	default:
		ok = ok && rc == NvSchedError &&
			strcmp(err, want == NvStopInterrupt ? "interrupted" : "runnable process has no execution state") == 0;
	}
	print("%s - %s / %s: handler=%s final=%s expected=%s sleep-credit=%d err=%s\n",
		ok ? "ok" : "FAIL", reason[why], point[timing],
		seen ? reason[observed] : "not invoked", reason[agetl(&s->stopping)], reason[want], hadcredit, err);
	if(timing == Entry){
		/* Plain reuse must start fresh; prepared reuse must retain a DEL
		 * accepted between handler registration and the next run. */
		phase = Entry;
		ok = ok && nvmachinerun(s, err, sizeof err) == NvSchedDone;
		nvmachineprepare(s);
		machine = s;
		seen = 0;
		if(!atnotify(interrupt, 1))
			sysfatal("install reuse handler");
		deliver();
		rc = nvmachinerun(s, err, sizeof err);
		atnotify(interrupt, 0);
		machine = nil;
		ok = ok && rc == NvSchedError && strcmp(err, "interrupted") == 0;
		print("%s - plain and interruptible machine reuse\n", ok ? "ok" : "FAIL");
	}
	nvschedfree(s);
	free(s);
	return ok;
}

/* These words outlive the machine. Hold a joined child past teardown,
 * then target that child alone, with the shared handler still installed. */
static long releasechild, tested;
static int latecase, callbacks;
static int
canary(void *ureg, char *msg)
{
	USED(ureg);
	if(strcmp(msg, "interrupt") != 0)
		return 0;
	callbacks++;
	return 1;
}

void
nvstoptestretired(void)
{
	if(!latecase)
		return;
	if(tsemacquire(&releasechild, 5000) != 1 ||
	   postnote(PNPROC, getpid(), "interrupt") < 0)
		_exits("late DEL failed");
	semrelease(&tested, 1);
}

static void
latechild(void)
{
	static NvInsn insn = { Oreturn, 0 };
	static NvFunc func = { "done", 1, 1, &insn };
	static NvModule module = { 0, nil, 1, &func };
	NvLimits limits;
	NvScheduler *s;
	char err[128];

	memset(&limits, 0, sizeof limits);
	limits.maxprocess = 8;
	limits.maxframe = 64;
	limits.maxtermdepth = NvMaxtermdepth;
	limits.maxduration = NvMaxduration;
	limits.maxatom = 65536;
	limits.maxmessage = 64;
	limits.maxmailbox = 1024;
	s = mallocz(sizeof *s, 1);
	if(s == nil || nvschedinit(s, &module, &limits, 1, 8, err, sizeof err) < 0 ||
	   nvschedsetnsched(s, 2, err, sizeof err) < 0 || !atnotify(canary, 1))
		sysfatal("late DEL setup");
	phase = Entry; /* no ordinary stop publication probe */
	latecase = 1;
	if(nvmachinerun(s, err, sizeof err) != NvSchedDone)
		sysfatal("late DEL join: %s", err);
	nvschedfree(s);
	free(s);
	semrelease(&releasechild, 1);
	if(tsemacquire(&tested, 5000) != 1 || callbacks != 0)
		sysfatal("late DEL: retired child died or invoked shared handler");
	/* The parent still has its own notifier. */
	if(postnote(PNPROC, getpid(), "interrupt") < 0 || callbacks != 1)
		sysfatal("late DEL: parent handler changed");
	latecase = 0;
	atnotify(canary, 0);
	print("ok - child handles DEL after join and free without invoking shared handler\n");
}

void
main(void)
{
	int failures, why;

	latechild();
	failures = !trial(NvStopDone, Entry);
	for(why = NvStopDone; why <= NvStopError; why++){
		failures += !trial(why, Before);
		failures += !trial(why, After);
	}
	failures += !trial(NvStopInterrupt, Credits);
	if(failures)
		exits("shutdown regression");
	exits(nil);
}
