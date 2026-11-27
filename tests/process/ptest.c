#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../../include/nvbc.h"
#include "../../include/nvvm.h"
#include "../../include/nvexec.h"
#include "../../include/nvpat.h"
#include "../../include/nvproc.h"
#include "../../include/nvalloc.h"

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

/* All test values are small, so nvint never needs a heap to box them. */
static NvTerm
integer(vlong n)
{
	return nvint(nil, n);
}

/*
 * Builds a chain of nested 1-element tuples of the given depth (depth 1 is
 * the bare integer, with no tuple wrapper) in heap h, by repeated nvtuple.
 * D061: construction never traverses or bounds depth, so this never fails,
 * however deep -- that is exactly the property termdepth() below tests.
 */
static NvTerm
chain(NvHeap *h, int depth)
{
	NvTerm v;
	int i;

	v = integer(1);
	for(i = 1; i < depth; i++)
		v = nvtuple(h, &v, 1);
	return v;
}

/* The core fixture is single-threaded. Its value object counts fragment
 * allocations through the same hook as the multicore exitstorm fixture. */
static long livefragments;

void
nvfragaccount(int allocated)
{
	livefragments += allocated ? 1 : -1;
}

static void
monitorwake(void *aux, int from, int owner)
{
	int *wakes;

	wakes = aux;
	check(from == 1 && owner == 0, "notification wake routes to watcher owner");
	(*wakes)++;
}

static void
monitors(void)
{
	NvLimits limits;
	NvRuntime r;
	NvHeap heap;
	NvTerm watcher, target, ref, stale, payload;
	int wakes;
	long before;
	NvProcess *p;
	NvFrag *f;
	char err[128];

	memset(&limits, 0, sizeof limits);
	before = livefragments;
	wakes = 0;
	limits.maxprocess = 2;
	limits.maxmessage = limits.maxmailbox = 10; /* five-field tuple + ref + root */
	limits.maxframe = 8;
	limits.maxatom = 65536;
	limits.maxduration = NvMaxduration;
	limits.maxtermdepth = NvMaxtermdepth;
	nvheapinit(&heap,0);
	check(nvruntimeinit(&r,&limits,1,err,sizeof err)==0,err);
	check(nvruntimesetnrunq(&r,2,err,sizeof err)==0,err);
	r.wakehook = monitorwake;
	r.wakeaux = &wakes;
	check(nvprocspawn(&r,&watcher,err,sizeof err)==0,err);
	check(nvprocspawn(&r,&target,err,sizeof err)==0,err);
	p = nvprocat(&r,nvpidslot(watcher));
	check(nvprocmonitor(&r,watcher,integer(3),&heap,&ref,err,sizeof err)<0 &&
		strcmp(err,"bad_pid")==0 && r.monitors==nil, "monitor rejects non-pid");
	nvallocfail(0);
	check(nvprocmonitor(&r,watcher,target,&heap,&ref,err,sizeof err)<0 &&
		strcmp(err,"system_limit")==0 && r.monitors==nil && p->mailboxwords==0,
		"monitor allocation failure rolls back the notice and credit");
	nvallocfail(-1);
	check(nvprocmonitor(&r,watcher,target,&heap,&ref,err,sizeof err)==0,err);
	check(nvprocdemonitor(&r,watcher,integer(1),err,sizeof err)<0 &&
		strcmp(err,"bad_argument")==0,"demonitor rejects non-ref");
	check(nvprocdemonitor(&r,target,ref,err,sizeof err)==0,"foreign watcher cannot cancel");
	check(nvprocdemonitor(&r,watcher,ref,err,sizeof err)==1 &&
		p->mailboxwords==0 && r.monitors==nil && livefragments==before,
		"cancellation immediately releases notice and credit");
	check(nvprocdemonitor(&r,watcher,ref,err,sizeof err)==0,"repeat cancellation");
	check(nvprocmonitor(&r,watcher,target,&heap,&ref,err,sizeof err)==0,err);
	check(p->mailboxwords==10 && p->head==nil, "monitor reserves exactly one notification");
	check(nvprocsend(&r,watcher,integer(1),err,sizeof err)<0 && strcmp(err,"mailbox_full")==0,
		"ordinary send cannot consume reserved credit");
	check(nvprocmonitor(&r,watcher,target,&heap,&ref,err,sizeof err)<0 &&
		strcmp(err,"mailbox_full")==0, "second registration refused atomically");
	check(nvprocsteal(&r,nvpidslot(target),1)==0, "place target on remote owner");
	check(nvprocdispatch(&r,watcher,err,sizeof err)==0 &&
		nvprocwait(&r,watcher,err,sizeof err)==0 && nvprocoffcpu(&r,watcher)==0,
		"park watcher off CPU");
	payload = chain(&heap,4);
	check(nvprocexitreason(&r,target,NvExit,payload)==1, "exit monitored target");
	check(nvprocdemonitor(&r,watcher,ref,err,sizeof err)==0,
		"delivery wins and leaves queued notice intact");
	check(wakes==1 && p->state==Prrunnable && r.monitors==nil && p->mailboxwords==10 && nvprocpop(&r,watcher,&f,err,sizeof err)==1,
		"reserved notification delivered once at exact capacity");
	check(nvtermequal(nvtupleelem(f->root,1),ref)==1 &&
		nvtupleelem(f->root,3)==nvatom("exit_limited") &&
		nvtupleelem(f->root,4)==nvatom("system_limit"), "oversized exit fallback");
	nvfragfree(f);
	check(p->head==nil && p->mailboxwords==0,"monitor credit released");
	stale = target;
	check(nvprocspawn(&r,&target,err,sizeof err)==0 && target!=stale,"reuse target slot");
	check(nvprocmonitor(&r,watcher,stale,&heap,&ref,err,sizeof err)==0 &&
		nvprocpop(&r,watcher,&f,err,sizeof err)==1,"stale generation observed immediately");
	check(nvtupleelem(f->root,2)==stale && nvtupleelem(f->root,3)==nvatom("noproc"),
		"stale monitor ignores live replacement");
	nvfragfree(f);
	check(nvprocmonitor(&r,watcher,target,&heap,&ref,err,sizeof err)==0,err);
	check(nvprocexit(&r,watcher)==1 && r.monitors==nil,"retiring watcher cancels registration");
	check(nvprocspawn(&r,&watcher,err,sizeof err)==0 && nvprocexit(&r,target)==1 &&
		nvprocat(&r,nvpidslot(watcher))->head==nil,"replacement watcher receives no notification");
	check(nvprocmonitor(&r,watcher,watcher,&heap,&ref,err,sizeof err)==0,err);
	nvruntimefree(&r);
	nvheapfree(&heap);
	check(livefragments==before, "all monitor fragments released after shutdown");
	print("ok - monitor credit, remote wake, bounded exit, generation reuse and fragment balance\n");
}

static void
mailboxlimits(void)
{
	NvRuntime r;
	NvLimits limits;
	NvHeap h;
	NvTerm pid, v, elem[2];
	NvFrag *got, *headbefore, *tailbefore;
	char err[128];
	uvlong words, wordsbefore;

	/* D064/D066: an integer message fragment is 1 word: nword 0, plus the root word. */
	words = 1;
	limits.maxprocess = 1;
	limits.maxmessage = words;
	limits.maxmailbox = words;
	limits.maxheap = 0;
	limits.gcstress = 0;
	limits.maxframe = 64;
	limits.maxtermdepth = NvMaxtermdepth;
	limits.maxduration = NvMaxduration;
	limits.maxatom = 65536;
	limits.gcoffload = 0;
	check(nvruntimeinit(&r, &limits, 1, err, sizeof err) == 0, err);
	check(nvprocspawn(&r, &pid, err, sizeof err) == 0, "limit-test spawn");
	v = integer(1);
	check(nvprocsend(&r, pid, v, err, sizeof err) == 1, "exact mailbox boundary");
	/*
	 * R3 gap 3a: a send refused as mailbox_full must enqueue nothing.
	 * Capture the mailbox's exact state (word budget plus head/tail
	 * fragment pointers, from include/nvproc.h's NvProcess) right before
	 * the refused send and require it to be bit-for-bit unchanged after,
	 * not merely that the call returned an error.
	 */
	wordsbefore = nvprocat(&r, nvpidslot(pid))->mailboxwords;
	headbefore = nvprocat(&r, nvpidslot(pid))->head;
	tailbefore = nvprocat(&r, nvpidslot(pid))->tail;
	check(nvprocsend(&r, pid, v, err, sizeof err) < 0 && strcmp(err, "mailbox_full") == 0, "mailbox aggregate boundary");
	check(nvprocat(&r, nvpidslot(pid))->mailboxwords == wordsbefore &&
		nvprocat(&r, nvpidslot(pid))->head == headbefore &&
		nvprocat(&r, nvpidslot(pid))->tail == tailbefore,
		"refused send at the aggregate boundary enqueued or reordered a fragment");
	check(nvprocpop(&r, pid, &got, err, sizeof err) == 1, "limit-test pop");
	nvfragfree(got);
	check(nvprocsend(&r, pid, v, err, sizeof err) == 1, "mailbox budget restored");
	nvruntimefree(&r);

	/*
	 * D066: limits are word counts now, not the old byte estimate, so the
	 * previous "maxmailbox = bytes-1" underflow probe has no equivalent --
	 * a word limit of 0 is simply rejected by nvruntimeinit, and there is
	 * no smaller-than-one nonzero word count to underflow into by
	 * accident. Instead this exercises a message that fits the (larger)
	 * per-message limit but not the (smaller) mailbox limit: a 2-tuple of
	 * two ints is 1 header word + 2 element words = 3 body words, so
	 * nvfragwords() is 4, which exceeds maxmailbox (2) even though it is
	 * within maxmessage (4).
	 */
	nvheapinit(&h, 0);
	limits.maxmessage = 4;
	limits.maxmailbox = 2;
	check(nvruntimeinit(&r, &limits, 2, err, sizeof err) == 0, err);
	check(nvprocspawn(&r, &pid, err, sizeof err) == 0, "underflow-test spawn");
	elem[0] = integer(1);
	elem[1] = integer(2);
	v = nvtuple(&h, elem, 2);
	/*
	 * R3 gap 3a, continued: this mailbox never receives a single
	 * successful send, so its word budget and fragment chain must stay
	 * at their freshly spawned zero/nil state across BOTH refusals
	 * below, not just report an error each time.
	 */
	wordsbefore = nvprocat(&r, nvpidslot(pid))->mailboxwords;
	headbefore = nvprocat(&r, nvpidslot(pid))->head;
	tailbefore = nvprocat(&r, nvpidslot(pid))->tail;
	check(nvprocsend(&r, pid, v, err, sizeof err) < 0 && strcmp(err, "mailbox_full") == 0, "message larger than mailbox rejected");
	check(nvprocat(&r, nvpidslot(pid))->mailboxwords == wordsbefore &&
		nvprocat(&r, nvpidslot(pid))->head == headbefore &&
		nvprocat(&r, nvpidslot(pid))->tail == tailbefore,
		"oversized-message refusal enqueued or reordered a fragment");
	/* D064: NvNil ("no term") is malformed input; nvprocsend rejects it as mailbox_full without ever calling nvfragcopy. */
	check(nvprocsend(&r, pid, NvNil, err, sizeof err) < 0 && strcmp(err, "mailbox_full") == 0, "malformed value rejected");
	check(nvprocat(&r, nvpidslot(pid))->mailboxwords == wordsbefore &&
		nvprocat(&r, nvpidslot(pid))->head == headbefore &&
		nvprocat(&r, nvpidslot(pid))->tail == tailbefore,
		"malformed-value refusal enqueued or reordered a fragment");
	nvruntimefree(&r);
	nvheapfree(&h);
	print("ok - mailbox accounting boundaries and malformed values\n");
}

/*
 * D061: construction no longer bounds depth, so the old "term construction
 * depth is controlled" test (which expected the (K+1)th nvtuple to fail)
 * has nothing left to test -- every nvtuple below succeeds. What D061
 * moved the ceiling to is the traversals: nvfragcopy (the process-boundary
 * copy that used to run inside construction) and nvtermequal both refuse
 * to recurse past NvMaxtermdepth, reporting NvTermlimit, while a value at
 * exactly the ceiling still copies and compares normally.
 */
static void
termdepth(void)
{
	NvHeap h;
	NvTerm v, a, b, c, d;
	NvFrag *f;

	nvheapinit(&h, 0);

	v = chain(&h, NvMaxtermdepth+1);
	check(nvfragcopy(v, ~0ULL, &f) == NvTermlimit, "copy past the depth ceiling is rejected");

	check(nvtermequal(v, v) == 1, "identical word is a fast equality path, no traversal needed");

	a = chain(&h, NvMaxtermdepth+1);
	b = chain(&h, NvMaxtermdepth+1);
	check(nvtermequal(a, b) == NvTermlimit, "comparing two too-deep values also hits the ceiling");

	c = chain(&h, NvMaxtermdepth);
	d = chain(&h, NvMaxtermdepth);
	check(nvfragcopy(c, ~0ULL, &f) == 0, "a chain of exactly the maximum depth copies fine");
	nvfragfree(f);
	check(nvtermequal(c, d) == 1, "and compares equal to an independently built twin");

	nvheapfree(&h);
	print("ok - term depth is enforced at copy and comparison, not construction\n");
}

static void
timeouts(void)
{
	NvRuntime r;
	NvLimits limits;
	NvTerm pid, dur, inf, bad, v;
	NvFrag *got;
	NvProcess *p;
	char err[128];

	limits.maxprocess = 1;
	limits.maxmailbox = 4096;
	limits.maxmessage = 1024;
	limits.maxheap = 0;
	limits.maxframe = 64;
	limits.maxtermdepth = NvMaxtermdepth;
	limits.maxduration = NvMaxduration;
	limits.maxatom = 65536;
	limits.gcstress = 0;
	limits.gcoffload = 0;
	check(nvruntimeinit(&r, &limits, 1, err, sizeof err) == 0, err);
	check(nvprocspawn(&r, &pid, err, sizeof err) == 0, "spawn timeout tester");
	p = nvprocat(&r, nvpidslot(pid));
	check(nvprocdispatch(&r, pid, err, sizeof err) == 0, "dispatch timeout tester");

	dur = integer(100);
	check(nvprocarmdeadline(&r, pid, dur, 1000, err, sizeof err) == 0, "arm deadline");
	check(p->hasdeadline && p->deadline == 1100, "deadline computed from now plus duration");
	check(nvprocrecvbegin(&r, pid, &v, err, sizeof err) == 0, "empty scan begin");
	check(nvprocrecvwaitdeadline(&r, pid, 1050, err, sizeof err) == 0 && p->state == Prwaiting, "not yet expired blocks");

	/* Use real lifecycle APIs: direct state writes bypass queue/timer
	 * membership and the oncpu wake deferral. */
	check(nvprocoffcpu(&r, pid) == 0, "leave CPU after timed wait");
	check(nvprocwake(&r, nvpidslot(pid)) == 0, "wake timed waiter");
	check(nvprocdispatch(&r, pid, err, sizeof err) == 0, "redispatch after not-yet-expired wait");
	check(nvprocrecvbegin(&r, pid, &v, err, sizeof err) == 0, "second empty scan begin");
	check(nvprocrecvwaitdeadline(&r, pid, 1100, err, sizeof err) == 1 && p->state == Prrunning && !p->hasdeadline,
		"expired deadline reports fallthrough and clears itself so it cannot fire twice");

	/* A message queued before the exhausted scan resumes always wins, even past expiry. */
	check(nvprocarmdeadline(&r, pid, dur, 2000, err, sizeof err) == 0, "re-arm deadline");
	check(nvprocrecvbegin(&r, pid, &v, err, sizeof err) == 0, "third empty scan begin");
	check(nvprocsend(&r, pid, nvatom("queued"), err, sizeof err) == 1, "message races exhausted scan");
	check(nvprocrecvwaitdeadline(&r, pid, 2500, err, sizeof err) == 0 && p->state == Prrunning && p->hasdeadline,
		"message beats an already-expired deadline and keeps it armed for the retry");
	check(nvprocpop(&r, pid, &got, err, sizeof err) == 1 && nvtermkind(got->root) == Vatom && strcmp(nvtermatom(got->root), "queued") == 0,
		"raced message retained for the retry scan");
	nvfragfree(got);

	/* `'infinity` arms nothing, and a plain recvwait clears any stale deadline. */
	inf = nvatom("infinity");
	check(nvprocarmdeadline(&r, pid, inf, 3000, err, sizeof err) == 0 && !p->hasdeadline, "infinity arms nothing");
	check(nvprocarmdeadline(&r, pid, dur, 3000, err, sizeof err) == 0 && p->hasdeadline, "re-arm before plain recvwait");
	check(nvprocrecvbegin(&r, pid, &v, err, sizeof err) == 0, "fourth empty scan begin");
	check(nvprocrecvwait(&r, pid, err, sizeof err) == 0 && !p->hasdeadline && p->state == Prwaiting,
		"plain recvwait clears a stale deadline left over from an earlier after-clause");

	/* Bad duration domains fault distinctly and never arm anything. */
	bad = nvatom("soon");
	check(nvprocarmdeadline(&r, pid, bad, 4000, err, sizeof err) < 0 && strcmp(err, "bad_timeout") == 0,
		"non-infinity atom duration rejected");
	bad = integer(-1);
	check(nvprocarmdeadline(&r, pid, bad, 4000, err, sizeof err) < 0 && strcmp(err, "bad_timeout") == 0,
		"negative duration rejected");
	bad = integer(NvMaxduration+1);
	check(nvprocarmdeadline(&r, pid, bad, 4000, err, sizeof err) < 0 && strcmp(err, "bad_timeout") == 0,
		"duration above the accepted bound rejected");
	check(!p->hasdeadline, "rejected durations never arm a deadline");

	nvruntimefree(&r);
	print("ok - receive deadlines arm, expire, lose to queued messages, and reject bad durations\n");
}

/* Full invariant/oracle walk is test-only; production never scans timers. */
static void
checktimers(NvRuntime *r)
{
	NvRunq *q;
	NvProcess *p;
	NvDeadline *d, *up;
	ulong i, j, n;
	int owner;

	for(owner = 0; owner < r->nrunq; owner++){
		q = r->runq[owner];
		n = 0;
		check(q->ntimer <= q->captimer, "timer capacity bound");
		for(i = 0; i < r->nslot; i++){
			p = nvprocat(r, i);
			if(p->owner != owner)
				continue;
			if(p->state == Prwaiting && p->hasdeadline && !p->pendingwake){
				n++;
				check(p->timerindex < q->ntimer, "waiting timer missing index");
				check(q->timer[p->timerindex].slot == i, "timer index reverse mapping");
			}else
				check(p->timerindex == NvNoslot, "nonwaiting timer retained index");
		}
		check(n == q->ntimer, "timer count matches waiting set");
		for(j = 0; j < q->ntimer; j++){
			d = &q->timer[j];
			p = nvprocat(r, d->slot);
			check(p->owner == owner && p->generation == d->generation &&
				p->timerindex == j && p->deadline == d->when, "timer identity/key");
			if(j != 0){
				up = &q->timer[(j-1)/2];
				check(up->when < d->when || (up->when == d->when && up->slot < d->slot),
					"timer heap ordering");
			}
		}
	}
}

enum { WaitArmed, WaitScan, ArmWaiting };

static int
insertdeadline(NvRuntime *r, NvTerm pid, int path, char *err, int nerr)
{
	switch(path){
	case WaitArmed:
		return nvprocwait(r, pid, err, nerr);
	case WaitScan:
		return nvprocrecvwaitdeadline(r, pid, 100, err, nerr);
	default:
		return nvprocarmdeadline(r, pid, integer(5), 100, err, nerr);
	}
}

static void
deadlinegrowfail(int path)
{
	NvLimits l;
	NvRuntime r;
	NvRunq *q;
	NvDeadline saved[8], *storage;
	NvTerm pid, value;
	NvProcess *p, before;
	uvlong enqueues, when;
	char err[128];
	int i, rc;

	memset(&l, 0, sizeof l);
	l.maxprocess = nelem(saved)+1;
	l.maxmailbox = 1024;
	l.maxmessage = 64;
	l.maxframe = 64;
	l.maxtermdepth = NvMaxtermdepth;
	l.maxduration = 100;
	l.maxatom = 65536;
	check(nvruntimeinit(&r, &l, 1, err, sizeof err) == 0, err);
	q = r.runq[0];
	for(i=0; i<nelem(saved); i++){
		check(nvprocspawn(&r, &pid, err, sizeof err) == 0, err);
		check(nvprocdispatch(&r, pid, err, sizeof err) == 0, err);
		check(nvprocarmdeadline(&r, pid, integer(20+i), 100, err, sizeof err) == 0, err);
		check(nvprocwait(&r, pid, err, sizeof err) == 0, err);
		check(nvprocoffcpu(&r, pid) == 0, "original waiter off cpu");
	}
	check(q->ntimer == nelem(saved) && q->ntimer == q->captimer, "full deadline heap");
	storage = q->timer;
	memmove(saved, storage, sizeof saved);
	check(nvprocspawn(&r, &pid, err, sizeof err) == 0, err);
	check(nvprocdispatch(&r, pid, err, sizeof err) == 0, err);
	p = nvprocat(&r, nvpidslot(pid));
	if(path == ArmWaiting){
		check(nvprocwait(&r, pid, err, sizeof err) == 0, err);
		check(nvprocoffcpu(&r, pid) == 0, "unarmed waiter off cpu");
	}else{
		check(nvprocarmdeadline(&r, pid, integer(5), 100, err, sizeof err) == 0, err);
		if(path == WaitScan){
			/* Keep a real unmatched fragment as the exhausted scan cursor. */
			check(nvprocsend(&r, pid, integer(7), err, sizeof err) == 1, err);
			check(nvprocrecvbegin(&r, pid, &value, err, sizeof err) == 1, err);
			check(nvprocrecvnext(&r, pid, &value, err, sizeof err) == 0, err);
			check(p->scanning && p->scanprev == p->head && p->head != nil, "exhausted scan");
		}
	}
	memmove(&before, p, sizeof before);
	enqueues = q->enqueues;
	err[0] = 0;
	nvallocfail(0);
	rc = insertdeadline(&r, pid, path, err, sizeof err);
	nvallocfail(-1);
	check(rc == -1 && strcmp(err, "system_limit") == 0, "timer realloc must fail");
	check(memcmp(&before, p, sizeof before) == 0, "failed growth changed process or scan");
	check(q->timer == storage && q->captimer == nelem(saved) && q->ntimer == nelem(saved) &&
		memcmp(q->timer, saved, sizeof saved) == 0, "failed growth changed existing timers");
	check(q->nrunnable == 0 && q->enqueues == enqueues, "failed growth enqueued work");
	checktimers(&r);

	check(insertdeadline(&r, pid, path, err, sizeof err) == 0, "retry same deadline operation");
	if(path != ArmWaiting)
		check(nvprocoffcpu(&r, pid) == 0, "retried waiter off cpu");
	check(q->ntimer == nelem(saved)+1 && p->state == Prwaiting &&
		nvprocnextdeadline(&r, 0, &when) && when == 105, "retry installed earliest timer");
	checktimers(&r);
	check(nvprocfiredeadlines(&r, 0, 104) == 0 && nvprocfiredeadlines(&r, 0, 105) == 1 &&
		nvprocfiredeadlines(&r, 0, 105) == 0, "retried deadline fires once at 105");
	check(q->nrunnable == 1 && q->head == nvpidslot(pid) && q->tail == q->head &&
		q->enqueues == enqueues+1 && p->state == Prrunnable && p->timerindex == NvNoslot,
		"retried timer wakes exactly its process");
	for(i=0; i<nelem(saved); i++)
		check(nvprocfiredeadlines(&r, 0, 120+i) == 1, "original timer still fires on time");
	checktimers(&r);
	nvruntimefree(&r);
}

static void
deadlineheap(void)
{
	enum { N = 33 };
	NvLimits l;
	NvRuntime r;
	NvTerm pid[N], fresh, value, inf;
	NvProcess *p;
	NvFrag *msg;
	uvlong when;
	ulong i, j, cap, slot, best;
	char err[128];

	memset(&l, 0, sizeof l);
	l.maxprocess = N;
	l.maxmailbox = 4096;
	l.maxmessage = 1024;
	l.maxframe = 64;
	l.maxtermdepth = NvMaxtermdepth;
	l.maxatom = 65536;
	l.maxduration = 0;
	check(nvruntimeinit(&r, &l, 1, err, sizeof err) < 0, "zero maxduration refused");
	l.maxduration = -1;
	check(nvruntimeinit(&r, &l, 1, err, sizeof err) < 0, "negative maxduration refused");
	l.maxduration = NvMaxduration+1;
	check(nvruntimeinit(&r, &l, 1, err, sizeof err) < 0, "oversized maxduration refused");
	l.maxduration = 100;
	check(nvruntimeinit(&r, &l, 1, err, sizeof err) == 0, err);
	check(nvruntimesetnrunq(&r, 2, err, sizeof err) == 0, err);
	inf = nvatom("infinity");
	for(i = 0; i < N; i++){
		check(nvprocspawn(&r, &pid[i], err, sizeof err) == 0, err);
		check(nvprocdispatch(&r, pid[i], err, sizeof err) == 0, err);
		check(nvprocarmdeadline(&r, pid[i], integer((i*17)%N+1), 1000, err, sizeof err) == 0, err);
		check(nvprocwait(&r, pid[i], err, sizeof err) == 0, err);
		check(nvprocoffcpu(&r, pid[i]) == 0, "timer setup offcpu");
		checktimers(&r);
	}
	check(r.runq[0]->ntimer == N && r.runq[0]->captimer == N, "heap grew past eight, bounded by live limit");
	cap = r.runq[0]->captimer;
	/* Both sift directions, arbitrary interior removal, and slot reuse. */
	for(i = 0; i < N; i++){
		check(nvprocarmdeadline(&r, pid[i], integer(N-i), 1000, err, sizeof err) == 0, err);
		checktimers(&r);
	}
	for(i = 0; i < N; i += 3){
		check(nvprocexit(&r, pid[i]) == 1, "exit indexed waiter");
		checktimers(&r);
		check(nvprocspawn(&r, &fresh, err, sizeof err) == 0 && nvpidslot(fresh) == i &&
			!nvprocalive(&r, pid[i]), "indexed slot reuse");
		checktimers(&r);
		pid[i] = fresh;	/* occupy the slot until every reuse was checked */
	}
	for(i = 0; i < N; i += 3)
		check(nvprocexit(&r, pid[i]) == 1, "reused slot cleanup");
	/* Independent O(slots) oracle for every remaining minimum. */
	while(nvprocnextdeadline(&r, 0, &when)){
		best = NvNoslot;
		for(j = 0; j < r.nslot; j++){
			p = nvprocat(&r, j);
			if(p->timerindex != NvNoslot && (best == NvNoslot ||
			   p->deadline < nvprocat(&r, best)->deadline))
				best = j;
		}
		check(best != NvNoslot && when == nvprocat(&r, best)->deadline, "minimum agrees with oracle");
		check(nvprocfiredeadlines(&r, 0, when-1) == 0, "no early timer wake");
		check(nvprocfiredeadlines(&r, 0, when) == 1, "exactly one distinct deadline fired");
		check(nvprocrunhead(&r, 0, &slot) && slot == best, "wake order agrees with oracle");
		checktimers(&r);
		check(nvprocexit(&r, nvpid(best, nvprocat(&r, best)->generation)) == 1, "drain fired waiter");
	}
	check(nvprocspawn(&r, &fresh, err, sizeof err) == 0, err);
	check(nvprocdispatch(&r, fresh, err, sizeof err) == 0, err);
	check(nvprocarmdeadline(&r, fresh, integer(100), 0, err, sizeof err) == 0, "maxduration exact boundary");
	check(nvprocarmdeadline(&r, fresh, integer(101), 0, err, sizeof err) < 0 &&
		strcmp(err, "bad_timeout") == 0, "runtime maxduration enforced");
	p = nvprocat(&r, nvpidslot(fresh));
	check(p->deadline == 100 && p->hasdeadline, "bad duration leaves prior deadline intact");
	check(nvprocarmdeadline(&r, fresh, integer(1), ~0ULL, err, sizeof err) < 0 &&
		strcmp(err, "system_limit") == 0 && p->deadline == 100, "overflow leaves deadline intact");
	check(nvprocwait(&r, fresh, err, sizeof err) == 0, err);
	for(i = 0; i < 1000; i++)
		check(nvprocarmdeadline(&r, fresh, integer(i%100), 200, err, sizeof err) == 0 &&
			r.runq[0]->ntimer == 1 && r.runq[0]->captimer == cap, "rearm has no stale accumulation");
	/* Timer first, then send, in the oncpu yield window: one deferred enqueue. */
	check(nvprocfiredeadlines(&r, 0, 300) == 1 && p->pendingwake, "timer defers oncpu wake");
	check(nvprocsend(&r, fresh, integer(7), err, sizeof err) == 1, "message after timer");
	check(nvprocfiredeadlines(&r, 0, 300) == 0 && r.runq[0]->nrunnable == 0, "no duplicate timer wake");
	checktimers(&r);
	check(nvprocoffcpu(&r, fresh) == 1 && r.runq[0]->nrunnable == 1, "one deferred enqueue");
	check(nvprocpop(&r, fresh, &msg, err, sizeof err) == 1, "drain wake message");
	nvfragfree(msg);
	/* Start a new receive, wake before expiry, then migrate its rescan. */
	check(nvprocdispatch(&r, fresh, err, sizeof err) == 0, err);
	check(nvprocarmdeadline(&r, fresh, integer(100), 400, err, sizeof err) == 0, err);
	check(nvprocwait(&r, fresh, err, sizeof err) == 0 && nvprocoffcpu(&r, fresh) == 0, "block before migration");
	check(nvprocwake(&r, nvpidslot(fresh)) == 0, "wake before deadline for migration");
	check(nvprocsteal(&r, nvpidslot(fresh), 1) == 0 && p->deadline == 500, "steal retains absolute deadline");
	check(nvprocdispatch(&r, fresh, err, sizeof err) == 0, err);
	check(nvprocrecvbegin(&r, fresh, &value, err, sizeof err) == 0, err);
	check(nvprocrecvwaitdeadline(&r, fresh, 450, err, sizeof err) == 0 &&
		r.runq[0]->ntimer == 0 && r.runq[1]->ntimer == 1, "reblock indexes new owner");
	/* Send first, then timer, still oncpu: again one deferred enqueue. */
	check(nvprocsendfrom(&r, 0, fresh, integer(8), err, sizeof err) == 1, "message before timer");
	check(nvprocfiredeadlines(&r, 1, 500) == 0, "send cancels timer membership");
	check(nvprocoffcpu(&r, fresh) == 1 && r.runq[1]->nrunnable == 1, "message enqueues once at new owner");
	check(nvprocdispatch(&r, fresh, err, sizeof err) == 0, err);
	check(nvprocrecvbegin(&r, fresh, &value, err, sizeof err) == 1, err);
	check(nvprocrecvtake(&r, fresh, &msg, err, sizeof err) == 0 && !p->hasdeadline, "take clears receive deadline");
	nvfragfree(msg);
	check(nvprocarmdeadline(&r, fresh, integer(0), 600, err, sizeof err) == 0, "zero duration legal");
	check(nvprocwait(&r, fresh, err, sizeof err) == 0, err);
	check(nvprocarmdeadline(&r, fresh, inf, 600, err, sizeof err) == 0 &&
		r.runq[1]->ntimer == 0 && !p->hasdeadline, "infinity removes indexed deadline");
	checktimers(&r);
	nvruntimefree(&r);
	print("ok - indexed deadline growth, rearm, removal, reuse, migration, wake ordering and duration limits\n");
}

void
main(void)
{
	NvRuntime runtime;
	NvLimits limits;
	NvHeap h;
	NvTerm p1, p2, stale, ref1, ref2, v, elem[2];
	NvFrag *got;
	NvPattern pattern[2], pe[2];
	NvPatClause clause[2];
	NvBindings bindings;
	NvProcess *pp;
	ulong before;
	char err[128];
	int which, rc;

	monitors();
	mailboxlimits();
	termdepth();
	timeouts();
	deadlineheap();
	deadlinegrowfail(WaitArmed);
	deadlinegrowfail(WaitScan);
	deadlinegrowfail(ArmWaiting);
	print("ok - deadline heap growth rolls back, retries and fires on all three insertion paths\n");

	nvheapinit(&h, 0);

	limits.maxprocess = 2;
	limits.maxmailbox = 4096;
	limits.maxmessage = 1024;
	limits.maxheap = 0;
	limits.maxframe = 64;
	limits.maxtermdepth = NvMaxtermdepth;
	limits.maxduration = NvMaxduration;
	limits.maxatom = 65536;
	limits.gcstress = 0;
	limits.gcoffload = 0;
	check(nvruntimeinit(&runtime, &limits, 0x1234, err, sizeof err) == 0, err);
	check(nvprocspawn(&runtime, &p1, err, sizeof err) == 0, "spawn p1");
	check(nvprocspawn(&runtime, &p2, err, sizeof err) == 0, "spawn p2");
	check(nvtermkind(p1) == Vpid && nvtermkind(p2) == Vpid && !nvtermequal(p1, p2), "opaque pid identity");
	check(nvprocspawn(&runtime, &v, err, sizeof err) < 0 && strcmp(err, "system_limit") == 0, "process limit");
	print("ok - process limit and PID identity\n");

	check(nvprocref(&runtime, &h, &ref1, err, sizeof err) == 0, "ref1");
	check(nvprocref(&runtime, &h, &ref2, err, sizeof err) == 0, "ref2");
	check(nvtermkind(ref1) == Vref && !nvtermequal(ref1, ref2), "unique refs");
	print("ok - opaque unique refs\n");

	v = integer(1);
	check(nvprocsend(&runtime, p2, v, err, sizeof err) == 1, "send 1");
	v = integer(2);
	check(nvprocsend(&runtime, p2, v, err, sizeof err) == 1, "send 2");
	check(nvprocpop(&runtime, p2, &got, err, sizeof err) == 1 && nvtermint(got->root) == 1, "fifo first");
	nvfragfree(got);
	check(nvprocpop(&runtime, p2, &got, err, sizeof err) == 1 && nvtermint(got->root) == 2, "fifo second");
	nvfragfree(got);
	print("ok - FIFO and per-sender order\n");

	/*
	 * D062: atoms are interned words, not owned storage, so building the
	 * message tuple's atom element is just nvatom -- there is no separate
	 * free-and-dangle hazard the way a private strdup used to have.
	 */
	elem[0] = nvatom("keep");
	elem[1] = integer(1);
	v = nvtuple(&h, elem, 2);
	check(nvprocsend(&runtime, p2, v, err, sizeof err) == 1, "send keep");
	elem[0] = nvatom("take");
	elem[1] = integer(9);
	v = nvtuple(&h, elem, 2);
	check(nvprocsend(&runtime, p2, v, err, sizeof err) == 1, "send take");
	memset(pattern, 0, sizeof pattern);
	memset(pe, 0, sizeof pe);
	pe[0].kind = Patom;
	pe[0].name = "take";
	pe[1].kind = Pvar;
	pe[1].name = "x";
	pattern[0].kind = Ptuple;
	pattern[0].n = 2;
	pattern[0].elem = pe;
	pattern[1].kind = Pwild;
	clause[0].pattern = &pattern[0];
	clause[1].pattern = &pattern[1];
	memset(&bindings, 0, sizeof bindings);
	check(nvprocreceive(&runtime, nil, p2, clause, 1, &bindings, &which, &got, err, sizeof err) < 0 && strcmp(err, "bad_state") == 0, "receive requires running process");
	check(nvprocdispatch(&runtime, p2, err, sizeof err) == 0, "dispatch selective receiver");
	check(nvprocdispatch(&runtime, p2, err, sizeof err) < 0 && strcmp(err, "bad_state") == 0, "duplicate dispatch rejected");
	rc = nvprocreceive(&runtime, nil, p2, clause, 1, &bindings, &which, &got, err, sizeof err);
	check(rc == 1 && which == 0 && nvbinding(&bindings, "x") != nil && nvtermint(*nvbinding(&bindings, "x")) == 9, "selective receive");
	check(nvprocyield(&runtime, p2, err, sizeof err) == 0, "yield selective receiver");
	nvbindingsfree(&bindings);
	nvfragfree(got);
	check(nvprocpop(&runtime, p2, &got, err, sizeof err) == 1, "unmatched retained");
	check(nvtermkind(got->root) == Vtuple && strcmp(nvtermatom(nvtupleelem(got->root, 0)), "keep") == 0, "unmatched order");
	nvfragfree(got);
	print("ok - oldest matching receive preserves unmatched messages\n");

	v = integer(7);
	check(nvprocsend(&runtime, p2, v, err, sizeof err) == 1, "clause send");
	memset(&bindings, 0, sizeof bindings);
	check(nvprocdispatch(&runtime, p2, err, sizeof err) == 0, "dispatch wildcard receiver");
	rc = nvprocreceive(&runtime, nil, p2, clause+1, 1, &bindings, &which, &got, err, sizeof err);
	check(rc == 1 && which == 0 && nvtermint(got->root) == 7, "clause wildcard");
	check(nvprocyield(&runtime, p2, err, sizeof err) == 0, "yield wildcard receiver");
	nvfragfree(got);
	nvbindingsfree(&bindings);
	print("ok - clause order within candidate\n");

	pattern[1].kind = Patom;
	pattern[1].name = "wake";
	clause[1].pattern = &pattern[1];
	memset(&bindings, 0, sizeof bindings);
	check(nvprocdispatch(&runtime, p2, err, sizeof err) == 0, "dispatch waiting receiver");
	check(nvprocreceive(&runtime, nil, p2, clause+1, 1, &bindings, &which, &got, err, sizeof err) == 0 && nvprocat(&runtime, nvpidslot(p2))->state == Prwaiting, "receive transitions running to waiting");
	check(nvprocyield(&runtime, p2, err, sizeof err) < 0 && strcmp(err, "bad_state") == 0, "waiting process cannot yield");
	/*
	 * M10-T01 (D081): nvprocdispatch marked p2 oncpu and nothing has
	 * taken it off yet, so this models a sender on another scheduler
	 * that sees Prwaiting while the receiver is still inside its
	 * quantum. The wake must be deferred (pendingwake), not enqueued --
	 * a running process on a run queue is the bug this exists to
	 * prevent -- and a second sender in the same window must not make
	 * it wake twice. nvprocoffcpu, which the scheduler calls when
	 * nvexecrun returns, then performs the one enqueue.
	 */
	pp = nvprocat(&runtime, nvpidslot(p2));
	before = runtime.runq[0]->nrunnable;
	v = nvatom("wake");
	check(nvprocsend(&runtime, p2, v, err, sizeof err) == 1 && pp->state == Prwaiting && pp->oncpu && pp->pendingwake &&
		runtime.runq[0]->nrunnable == before, "send to a waiting process still on the CPU defers the wake");
	check(nvprocsend(&runtime, p2, v, err, sizeof err) == 1 && pp->state == Prwaiting && pp->pendingwake &&
		runtime.runq[0]->nrunnable == before, "a second send in the same quantum defers idempotently");
	check(nvprocoffcpu(&runtime, p2) == 1 && pp->state == Prrunnable && !pp->oncpu && !pp->pendingwake &&
		runtime.runq[0]->nrunnable == before+1, "leaving the CPU performs the deferred wake exactly once");
	check(nvprocdispatch(&runtime, p2, err, sizeof err) == 0, "redispatch woken receiver");
	check(nvprocreceive(&runtime, nil, p2, clause+1, 1, &bindings, &which, &got, err, sizeof err) == 1, "woken receive consumes message");
	nvfragfree(got);
	nvbindingsfree(&bindings);
	/* The second window's message is still queued; drain it so the next receive blocks. */
	check(nvprocpop(&runtime, p2, &got, err, sizeof err) == 1 && nvtermkind(got->root) == Vatom, "second deferred-window message retained");
	nvfragfree(got);
	/* The other half: a wake of a waiting process that is OFF the CPU enqueues immediately. */
	memset(&bindings, 0, sizeof bindings);
	check(nvprocreceive(&runtime, nil, p2, clause+1, 1, &bindings, &which, &got, err, sizeof err) == 0 && pp->state == Prwaiting, "receive blocks again on the emptied mailbox");
	check(nvprocoffcpu(&runtime, p2) == 0 && !pp->oncpu && !pp->pendingwake && pp->state == Prwaiting &&
		runtime.runq[0]->nrunnable == before, "leaving the CPU with no deferred wake changes nothing");
	check(nvprocsend(&runtime, p2, v, err, sizeof err) == 1 && pp->state == Prrunnable && runtime.runq[0]->nrunnable == before+1,
		"send to a waiting process off the CPU wakes it immediately, once");
	check(nvprocdispatch(&runtime, p2, err, sizeof err) == 0, "redispatch immediately woken receiver");
	check(nvprocreceive(&runtime, nil, p2, clause+1, 1, &bindings, &which, &got, err, sizeof err) == 1, "immediately woken receive consumes message");
	check(nvprocyield(&runtime, p2, err, sizeof err) == 0, "yield woken receiver");
	nvfragfree(got);
	nvbindingsfree(&bindings);
	print("ok - explicit process lifecycle transitions, deferred and immediate wakes\n");

	/* D061: a PID is an immediate word, so "copying" one is a bare assignment. */
	stale = p1;
	check(nvprocexit(&runtime, p1) == 1, "exit p1");
	check(nvprocsend(&runtime, stale, v, err, sizeof err) == 0, "dead pid drop");
	check(nvprocspawn(&runtime, &p1, err, sizeof err) == 0, "reuse slot");
	check(!nvtermequal(stale, p1) && !nvprocalive(&runtime, stale), "stale generation");

	nvprocat(&runtime, nvpidslot(p1))->generation = NvMaxgeneration;
	p1 = nvpid(nvpidslot(p1), NvMaxgeneration);
	stale = p1;
	check(nvpidslot(stale) == nvpidslot(p1) && nvpidgeneration(stale) == NvMaxgeneration, "exhausted pid copy");
	check(nvprocexit(&runtime, p1) == 1, "exit exhausted generation");
	check(nvprocspawn(&runtime, &p1, err, sizeof err) == 0, "spawn after generation exhaustion");
	check(nvpidslot(p1) != nvpidslot(stale) && nvprocat(&runtime, nvpidslot(stale))->state == Prretired && !nvprocalive(&runtime, stale),
		"exhausted generation retires slot");
	print("ok - dead sends, stale PIDs, and exhausted generations do not alias\n");

	nvheapfree(&h);
	nvruntimefree(&runtime);
	print("all process core tests passed\n");
	exits(nil);
}
