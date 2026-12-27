#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../include/nvbc.h"
#include "../include/nvvm.h"
#include "../include/nvexec.h"
#include "../include/nvpat.h"
#include "../include/nvproc.h"

static void monitorexit(NvRuntime *, NvTerm, int, NvTerm);

static NvProcess *
lookup(NvRuntime *r, NvTerm pid)
{
	NvProcess *p;
	ulong slot;

	if(nvtermkind(pid) != Vpid)
		return nil;
	slot = nvpidslot(pid);
	if(slot >= r->nslot)
		return nil;
	p = nvprocat(r, slot);
	if(p->generation != nvpidgeneration(pid) ||
	   p->state != Prrunnable && p->state != Prrunning && p->state != Prwaiting)
		return nil;
	return p;
}

int
nvruntimeinit(NvRuntime *r, NvLimits *limits, uvlong incarnation, char *err, int nerr)
{
	memset(r, 0, sizeof *r);
	if(limits == nil || limits->maxprocess == 0 || limits->maxmailbox == 0 || limits->maxmessage == 0 ||
	   limits->maxframe == 0 || limits->maxtermdepth == 0 || limits->maxtermdepth > NvMaxtermdepth ||
	   limits->maxatom == 0 || limits->maxduration < 1 || limits->maxduration > NvMaxduration ||
	   (limits->gcstress != 0 && limits->gcstress != 1)){
		snprint(err, nerr, "bad process limits");
		return -1;
	}
	/* D061: a slot index must fit the PID representation's slot field. */
	if(limits->maxprocess > NvMaxslot+1){
		snprint(err, nerr, "bad process limits");
		return -1;
	}
	/* D062: install this runtime's atom table ceiling. */
	if(nvatomlimit(limits->maxatom) < 0){
		snprint(err, nerr, "bad process limits");
		return -1;
	}
	r->limits = *limits;
	r->incarnation = incarnation;
	r->nextref = 1;
	if(nvruntimesetnrunq(r, 1, err, nerr) < 0){
		free(r->runq);
		memset(r, 0, sizeof *r);
		return -1;
	}
	return 0;
}

int
nvruntimesetnrunq(NvRuntime *r, int n, char *err, int nerr)
{
	NvRunq **q, *nq;
	int i;

	if(n < 1 || n > NvMaxsched){
		snprint(err, nerr, "bad scheduler count");
		return -1;
	}
	if(n <= r->nrunq)
		return 0;
	q = realloc(r->runq, n*sizeof *q);
	if(q == nil){
		snprint(err, nerr, "out of memory");
		return -1;
	}
	r->runq = q;
	for(i = r->nrunq; i < n; i++){
		nq = mallocz(sizeof *nq, 1);
		if(nq == nil){
			snprint(err, nerr, "out of memory");
			return -1;	/* the first r->nrunq queues remain valid */
		}
		nq->head = NvNoslot;
		nq->tail = NvNoslot;
		r->runq[i] = nq;
		r->nrunq = i+1;
	}
	return 0;
}

/* The queue a slot belongs on: its owner's (D083). */
static NvRunq *
runqof(NvRuntime *r, NvProcess *p)
{
	return r->runq[p->owner];
}

/*
 * D059: a run queue is an intrusive doubly linked FIFO threaded through
 * the process slots by index. Every transition into Prrunnable appends
 * (spawn, quantum yield, message wake, deadline wake) and every transition
 * out removes (dispatch, or exit of a not-yet-dispatched process), so the
 * queue holds exactly the Prrunnable slots and dispatch is O(1) regardless
 * of how many processes are waiting. D083/D087: there is one queue per
 * scheduler and a slot always goes on its owner's -- a wake from another
 * scheduler enqueues remotely rather than migrating the process; at N=1
 * every owner is 0. Links are indices, not pointers: this
 * keeps them compact and keeps a PID's slot number stable, although D082's
 * segmented table no longer moves slots on growth (a pointer would now
 * survive growth too, but the index representation is unchanged).
 */
/* Called only under this queue's protection in the instrumented fixtures.
 * Never inspect other owners under a local shard. A repeated slot is a
 * cycle in this intrusive list and exceeds the recorded length. */
#ifdef NVCHECKQUEUE
static void
checkqueue(NvRuntime *r, NvRunq *q)
{
	NvProcess *p;
	ulong slot, prev, n;

	n = 0;
	prev = NvNoslot;
	for(slot = q->head; slot != NvNoslot; slot = p->runnext){
		if(slot >= r->nslot || ++n > q->nrunnable)
			sysfatal("run queue has invalid slot or duplicate entry");
		p = nvprocat(r, slot);
		if(p->owner < 0 || p->owner >= r->nrunq || r->runq[p->owner] != q ||
		   p->state != Prrunnable || p->oncpu || p->runprev != prev)
			sysfatal("run queue ownership, state or link mismatch");
		prev = slot;
	}
	if(n != q->nrunnable || prev != q->tail)
		sysfatal("run queue length or tail mismatch");
}
#else
#define checkqueue(r, q)
#endif

static void
runenq(NvRuntime *r, ulong slot)
{
	NvProcess *p;
	NvRunq *q;

	p = nvprocat(r, slot);
	q = runqof(r, p);
	p->runnext = NvNoslot;
	p->runprev = q->tail;
	if(q->tail == NvNoslot)
		q->head = slot;
	else
		nvprocat(r, q->tail)->runnext = slot;
	q->tail = slot;
	q->nrunnable++;
	q->enqueues++;
	checkqueue(r, q);
}

static void
runrm(NvRuntime *r, ulong slot)
{
	NvProcess *p;
	NvRunq *q;

	p = nvprocat(r, slot);
	q = runqof(r, p);
	if(p->runprev == NvNoslot)
		q->head = p->runnext;
	else
		nvprocat(r, p->runprev)->runnext = p->runnext;
	if(p->runnext == NvNoslot)
		q->tail = p->runprev;
	else
		nvprocat(r, p->runnext)->runprev = p->runprev;
	p->runnext = NvNoslot;
	p->runprev = NvNoslot;
	q->nrunnable--;
	checkqueue(r, q);
}

int
nvprocrunhead(NvRuntime *r, int sched, ulong *slot)
{
	NvRunq *q;

	if(sched < 0 || sched >= r->nrunq)
		return 0;
	q = r->runq[sched];
	if(q->head == NvNoslot)
		return 0;
	*slot = q->head;
	return 1;
}

/* D084: indexed heap maintenance, always under the owner's protection.
 * Reserve before changing lifecycle/receive state; failure leaves the old
 * deadline/index intact. Wake/removal never allocates. Capacity is retained
 * at the high-water waiting set, not grown by re-arms or expired entries. */
static int
timerless(NvDeadline a, NvDeadline b)
{
	return a.when < b.when || (a.when == b.when && a.slot < b.slot);
}

static void
timerput(NvRuntime *r, NvRunq *q, ulong i, NvDeadline d)
{
	q->timer[i] = d;
	nvprocat(r, d.slot)->timerindex = i;
}

static void
timerfix(NvRuntime *r, NvRunq *q, ulong i)
{
	NvDeadline d;
	ulong parent, child;

	d = q->timer[i];
	if(i > 0 && timerless(d, q->timer[(i-1)/2])){
		do{
			parent = (i-1)/2;
			if(!timerless(d, q->timer[parent]))
				break;
			timerput(r, q, i, q->timer[parent]);
			i = parent;
		}while(i > 0);
	}else{
		while(i < q->ntimer/2){
			child = 2*i+1;
			if(child+1 < q->ntimer && timerless(q->timer[child+1], q->timer[child]))
				child++;
			if(!timerless(q->timer[child], d))
				break;
			timerput(r, q, i, q->timer[child]);
			i = child;
		}
	}
	timerput(r, q, i, d);
}

static int
timerreserve(NvRuntime *r, NvProcess *p, char *err, int nerr)
{
	NvRunq *q;
	NvDeadline *a;
	ulong cap, max;

	q = runqof(r, p);
	if(p->timerindex != NvNoslot || q->ntimer < q->captimer)
		return 0;
	max = (~0UL)/sizeof *a;
	cap = q->captimer;
	if(cap >= max){
		snprint(err, nerr, "system_limit");
		return -1;
	}
	cap = cap == 0 ? 8 : cap > max/2 ? max : cap*2;
	if(cap > r->limits.maxprocess)
		cap = r->limits.maxprocess;
	if(cap <= q->ntimer){
		snprint(err, nerr, "system_limit");
		return -1;
	}
	a = realloc(q->timer, cap*sizeof *a);
	if(a == nil){
		snprint(err, nerr, "system_limit");
		return -1;
	}
	q->timer = a;
	q->captimer = cap;
	return 0;
}

static void
timerrm(NvRuntime *r, NvProcess *p)
{
	NvRunq *q;
	ulong i;

	i = p->timerindex;
	if(i == NvNoslot)
		return;
	q = runqof(r, p);
	q->ntimer--;
	if(i != q->ntimer){
		timerput(r, q, i, q->timer[q->ntimer]);
		timerfix(r, q, i);
	}
	p->timerindex = NvNoslot;
}

/* A blocked actor has one timer even when a callback deadline
 * and a receive timeout overlap. Neither consumes the other. */
static uvlong
timerwhen(NvProcess *p)
{
	if(p->cutoff != 0 && (!p->hasdeadline || p->cutoff < p->deadline))
		return p->cutoff;
	return p->deadline;
}

/* Capacity reserved by caller; also updates an existing waiting deadline. */
static void
timerset(NvRuntime *r, NvProcess *p, ulong slot)
{
	NvRunq *q;
	NvDeadline d;
	ulong i;

	q = runqof(r, p);
	i = p->timerindex;
	if(i == NvNoslot)
		i = q->ntimer++;
	d.when = timerwhen(p);
	d.slot = slot;
	d.generation = p->generation;
	timerput(r, q, i, d);
	timerfix(r, q, i);
}

static void
timerclear(NvRuntime *r, NvProcess *p)
{
	timerrm(r, p);
	p->hasdeadline = 0;
	p->deadline = 0;
}

int
nvprocnextdeadline(NvRuntime *r, int owner, uvlong *when)
{
	NvRunq *q;

	q = r->runq[owner];
	if(q->ntimer == 0)
		return 0;
	*when = q->timer[0].when;
	return 1;
}

int
nvprocfiredeadlines(NvRuntime *r, int owner, uvlong now)
{
	NvRunq *q;
	NvDeadline d;
	NvProcess *p;
	int n;

	q = r->runq[owner];
	n = 0;
	while(q->ntimer != 0 && q->timer[0].when <= now){
		d = q->timer[0];
		if(d.slot >= r->nslot)
			return -1;
		p = nvprocat(r, d.slot);
		if(p->owner != owner || p->generation != d.generation ||
		   p->state != Prwaiting || (!p->hasdeadline && p->cutoff == 0) || p->pendingwake ||
		   p->timerindex != 0 || timerwhen(p) != d.when)
			return -1;
		if(nvprocwakefrom(r, owner, d.slot) < 0)
			return -1;
		n++;
	}
	return n;
}

int
nvprocwakefrom(NvRuntime *r, int from, ulong slot)
{
	NvProcess *p;

	if(slot >= r->nslot)
		return -1;
	p = nvprocat(r, slot);
	if(p->state != Prwaiting)
		return -1;
	/* A message or timer wake removes the index exactly once, including
	 * the oncpu window. Keep the absolute deadline for the rescan. */
	timerrm(r, p);
	/*
	 * Still inside its quantum on some scheduler (see NvProcess.oncpu):
	 * enqueueing now would put a running process on a run queue. Defer;
	 * the owner enqueues it in nvprocoffcpu. Idempotent for a second
	 * sender in the same window.
	 */
	if(p->oncpu){
		p->pendingwake = 1;
		return 0;
	}
	p->state = Prrunnable;
	runenq(r, slot);
	/* D085: the slot is on its owner's queue; now tell the owner, if anyone is listening. */
	if(r->wakehook != nil)
		r->wakehook(r->wakeaux, from, p->owner);
	return 0;
}

int
nvprocoffcpu(NvRuntime *r, NvTerm pid)
{
	NvProcess *p;

	p = lookup(r, pid);
	if(p == nil)
		return -1;
	p->oncpu = 0;
	if(!p->pendingwake)
		return 0;
	p->pendingwake = 0;
	if(p->state != Prwaiting)
		return 0;	/* the quantum ended some other way; the message is in the mailbox */
	p->state = Prrunnable;
	runenq(r, nvpidslot(pid));	/* own queue, by the owner: no hook needed */
	return 1;
}

int
nvprocwake(NvRuntime *r, ulong slot)
{
	return nvprocwakefrom(r, -1, slot);
}

int
nvprocsteal(NvRuntime *r, ulong slot, int newowner)
{
	NvProcess *p;

	if(slot >= r->nslot || newowner < 0 || newowner >= r->nrunq)
		return -1;
	p = nvprocat(r, slot);
	if(p->state != Prrunnable || p->owner == newowner)
		return -1;
	/*
	 * Unmovable while its heap is anyone's but the interpreter's: an
	 * off-process collector (offlaunched, D083) or its owner's inline
	 * collection, which runs with the runtime lock released and marks
	 * the heap NvHeapCollecting under that lock first (M10-T01). The
	 * owner read here is made under the same lock the marker held.
	 */
	if(p->exec != nil && (p->exec->offlaunched || p->exec->heap.owner != NvHeapIdle))
		return -1;
	runrm(r, slot);		/* from the old owner's queue... */
	p->owner = newowner;
	runenq(r, slot);	/* ...onto the new owner's tail; counted as its arrival */
	return 0;
}

/*
 * D074/D059: move an already-Prrunnable slot to the run-queue tail. Used
 * by the scheduler to skip a runnable slot whose heap is under
 * off-process collection without dispatching it or disturbing the
 * FIFO order of every other runnable slot.
 */
int
nvprocrequeue(NvRuntime *r, ulong slot)
{
	if(slot >= r->nslot)
		return -1;
	if(nvprocat(r, slot)->state != Prrunnable)
		return -1;
	runrm(r, slot);
	runenq(r, slot);
	return 0;
}

static void
execfree(NvProcess *p)
{
	if(p->exec == nil)
		return;
	nvexecfree(p->exec);
	free(p->exec);
	p->exec = nil;
}

/* D064: the mailbox is a chain of self-contained fragments; free each whole. */
static void
mailboxfree(NvProcess *p)
{
	NvFrag *f, *next;

	for(f = p->head; f != nil; f = next){
		next = f->next;
		nvfragfree(f);
	}
	p->head = p->tail = nil;
	p->scanprev = p->scan = nil;
	p->scanning = 0;
	p->mailboxwords = 0;
}

void
nvruntimefree(NvRuntime *r)
{
	ulong i;

	if(r == nil)
		return;
	while(r->monitors != nil){
		NvMonitor *m;

		m = r->monitors;
		r->monitors = m->next;
		nvfragfree(m->notice);
		free(m);
	}
	for(i = 0; i < r->nslot; i++){
		execfree(nvprocat(r, i));
		mailboxfree(nvprocat(r, i));
	}
	for(i = 0; i < r->nchunk; i++)
		free(r->chunk[i]);
	free(r->chunk);
	for(i = 0; i < r->nrunq; i++){
		free(r->runq[i]->timer);
		free(r->runq[i]);
	}
	free(r->runq);
	memset(r, 0, sizeof *r);
}

int
nvprocspawn(NvRuntime *r, NvTerm *pid, char *err, int nerr)
{
	return nvprocspawnon(r, 0, pid, err, nerr);
}

int
nvprocspawnon(NvRuntime *r, int owner, NvTerm *pid, char *err, int nerr)
{
	NvProcess *p, *newchunk;
	NvProcess **newarray;
	ulong slot, max;

	if(owner < 0 || owner >= r->nrunq){
		snprint(err, nerr, "bad_scheduler");
		return -1;
	}
	if(r->nlive >= r->limits.maxprocess){
		snprint(err, nerr, "system_limit");
		return -1;
	}
	/* Exits lower freehint; successful spawns advance it. Lowest-slot
	 * reuse is unchanged, but append-only creation does not rescan live slots. */
	for(slot = r->freehint; slot < r->nslot; slot++){
		r->slotprobes++;
		p = nvprocat(r, slot);
		if(p->state == Prexited && p->generation == NvMaxgeneration){
			p->state = Prretired;
			continue;
		}
		if(p->state == Prfree || p->state == Prexited)
			break;
	}
	if(slot == r->nslot){
		/* D061: a slot index must fit the PID representation's slot field. */
		max = NvMaxslot+1;
		if(r->nslot >= max){
			snprint(err, nerr, "system_limit");
			return -1;
		}
		if(r->nslot == r->nchunk*NvProcchunk){
			/*
			 * D082: growth appends one full chunk; there is no partial-
			 * capacity doubling phase any more. Guard the chunk pointer
			 * array's own realloc size against overflow -- in practice
			 * this bound is astronomically larger than NvMaxslot+1, but
			 * it is checked here rather than assumed.
			 */
			if(r->nchunk >= (~0UL)/sizeof *newarray){
				snprint(err, nerr, "system_limit");
				return -1;
			}
			newchunk = mallocz(NvProcchunk*sizeof *newchunk, 1);
			if(newchunk == nil){ snprint(err,nerr,"system_limit"); return -1; }
			newarray = realloc(r->chunk, (r->nchunk+1)*sizeof *newarray);
			if(newarray == nil){
				free(newchunk);
				snprint(err,nerr,"system_limit");
				return -1;
			}
			newarray[r->nchunk] = newchunk;
			r->chunk = newarray;
			r->nchunk++;
			r->tablegrows++;
		}
		/* Spare capacity is not a slot until initialized here. Retired
		 * slots may require capacity beyond maxprocess (a LIVE limit). */
		/* slot == nslot here; nvprocat is a macro that evaluates its slot
		 * argument twice, so never pass it an expression with a side effect. */
		p = nvprocat(r, slot);
		r->nslot++;
		memset(p, 0, sizeof *p);
	}else{
		p = nvprocat(r, slot);
		execfree(p);
		mailboxfree(p);
		/*
		 * R2-F15: belt-and-suspenders alongside nvprocexit's own clear.
		 * nvprocexit already zeroes hasdeadline/deadline on every path
		 * that can make a slot Prexited, so this is redundant today, but
		 * it makes the invariant true by local inspection at the point
		 * of reuse rather than depending on every future exit path having
		 * remembered to clear it there instead.
		 */
		p->hasdeadline = 0;
		p->deadline = 0;
		p->oncpu = 0;
		p->pendingwake = 0;
	}
	p->cutoff = p->cutoffkey = 0;
	p->timerindex = NvNoslot;
	r->freehint = slot+1;
	p->generation++;
	if(p->generation == 0)
		p->generation++;
	p->owner = owner;	/* D083: before runenq, which queues on the owner */
	p->state = Prrunnable;
	runenq(r, slot);
	r->nlive++;
	r->nspawned++;
	if(r->nlive > r->maxlive)
		r->maxlive = r->nlive;
	*pid = nvpid(slot, p->generation);
	return 0;
}

int
nvprocdispatch(NvRuntime *r, NvTerm pid, char *err, int nerr)
{
	NvProcess *p;

	p = lookup(r, pid);
	if(p == nil){ snprint(err, nerr, "bad_pid"); return -1; }
	if(p->state != Prrunnable){ snprint(err, nerr, "bad_state"); return -1; }
	runrm(r, nvpidslot(pid));
	p->state = Prrunning;
	p->oncpu = 1;
	p->pendingwake = 0;
	return 0;
}

int
nvprocyield(NvRuntime *r, NvTerm pid, char *err, int nerr)
{
	NvProcess *p;

	p = lookup(r, pid);
	if(p == nil){ snprint(err, nerr, "bad_pid"); return -1; }
	if(p->state != Prrunning){ snprint(err, nerr, "bad_state"); return -1; }
	p->state = Prrunnable;
	runenq(r, nvpidslot(pid));
	return 0;
}

int
nvprocwait(NvRuntime *r, NvTerm pid, char *err, int nerr)
{
	NvProcess *p;

	p = lookup(r, pid);
	if(p == nil){ snprint(err, nerr, "bad_pid"); return -1; }
	if(p->state != Prrunning){ snprint(err, nerr, "bad_state"); return -1; }
	if((p->hasdeadline || p->cutoff != 0) && timerreserve(r, p, err, nerr) < 0)
		return -1;
	p->state = Prwaiting;
	if(p->hasdeadline || p->cutoff != 0)
		timerset(r, p, nvpidslot(pid));
	return 0;
}

int
nvprocexit(NvRuntime *r, NvTerm pid)
{
	return nvprocexitreason(r, pid, NvDone, NvNil);
}

int
nvprocexitreason(NvRuntime *r, NvTerm pid, int state, NvTerm detail)
{
	NvProcess *p;

	p = lookup(r, pid);
	if(p == nil)
		return 0;
	if(r->monitors != nil)
		monitorexit(r, pid, state, detail);
	timerrm(r, p);
	/* D059: a process that dies before its first (or next) dispatch is still queued. */
	if(p->state == Prrunnable)
		runrm(r, nvpidslot(pid));
	execfree(p);
	mailboxfree(p);
	/*
	 * R2-F15: a deadline belongs to the process slot (D050), so exit must
	 * clear it here as well as mailboxfree/execfree clearing everything
	 * else. Without this, hasdeadline/deadline survive on an exited slot
	 * and, before this fix, on a slot nvprocspawn later reuses. The idle
	 * deadline scan in nvschedstep guards on state==Prwaiting, so a dead
	 * or freshly reused (Prrunnable) slot was never actually observed by
	 * it -- but that guard, not this clear, was doing the work D050
	 * describes. Clearing it here and in nvprocspawn's reuse branch above
	 * makes D050's "cannot outlive its slot" literally true of the field,
	 * not just true of the field's only reader.
	 */
	p->hasdeadline = 0;
	p->deadline = 0;
	p->oncpu = 0;
	p->pendingwake = 0;
	p->cutoff = p->cutoffkey = 0;
	p->state = Prexited;
	if(nvpidslot(pid) < r->freehint)
		r->freehint = nvpidslot(pid);
	if(r->nlive > 0)
		r->nlive--;
	return 1;
}

int
nvprocalive(NvRuntime *r, NvTerm pid)
{
	return lookup(r, pid) != nil;
}

int
nvprocref(NvRuntime *r, NvHeap *heap, NvTerm *ref, char *err, int nerr)
{
	uvlong n;
	NvTerm t;

	n = r->nextref;
	if(n == 0 || n == ~0ULL){
		r->nextref = ~0ULL;
		snprint(err, nerr, "system_limit");
		return -1;
	}
	r->nextref++;
	t = nvref(heap, r->incarnation, n);
	if(t == NvNil){
		snprint(err, nerr, nvheapexhausted(heap) ? "system_limit" : "out_of_memory");
		return -1;
	}
	*ref = t;
	return 0;
}

/*
 * D047/D061: nvfragcopy always enforces the portable NvMaxtermdepth
 * ceiling, but a runtime may configure a stricter limits.maxtermdepth. This
 * walks an already-copied fragment's root to enforce that stricter ceiling;
 * it is only ever called when maxtermdepth < NvMaxtermdepth, so the
 * recursion is bounded by NvMaxtermdepth (256) either way and cannot
 * exhaust the host C stack.
 */
static int
toodeep(NvTerm t, int depth, int maxdepth)
{
	int i, n;

	if(depth > maxdepth)
		return 1;
	while(nvtermkind(t) == Vlist){
		if(nvtuplelen(t) == 0) return 0;
		if(toodeep(nvtupleelem(t, 0), depth+1, maxdepth)) return 1;
		t = nvtupleelem(t, 1);
	}
	if(nvtermkind(t) != Vtuple && nvtermkind(t) != Vfun)
		return 0;
	n = nvtuplelen(t);
	for(i = 0; i < n; i++)
		if(toodeep(nvtupleelem(t, i), depth+1, maxdepth))
			return 1;
	return 0;
}

static void
appendmail(NvRuntime *r, int from, NvTerm pid, NvProcess *p, NvFrag *f)
{
	f->next = nil;
	if(p->tail != nil)
		p->tail->next = f;
	else
		p->head = f;
	p->tail = f;
	p->mailboxwords += nvfragwords(f);
	if(p->state == Prwaiting)
		nvprocwakefrom(r, from, nvpidslot(pid));
}

static uvlong
mailbudget(NvRuntime *r, NvProcess *p)
{
	uvlong available;

	if(p->mailboxwords >= r->limits.maxmailbox)
		return 0;
	available = r->limits.maxmailbox - p->mailboxwords;
	return available < r->limits.maxmessage ? available : r->limits.maxmessage;
}

/* Prepaid host completion: the full allocation counts against both budgets.
 * The caller owns it until delivery or process teardown. */
int
nvprocreserve(NvRuntime *r, NvTerm pid, NvTerm template, NvFrag **out, char *err, int nerr)
{
	NvProcess *p;
	NvFrag *f;
	int rc;

	p = lookup(r,pid);
	if(p == nil || toodeep(template,1,r->limits.maxtermdepth)){
		snprint(err,nerr,"mailbox_full");
		return -1;
	}
	rc = nvfragcopy(template,mailbudget(r,p),&f);
	if(rc < 0){
		snprint(err,nerr,rc == NvTermlimit ? "mailbox_full" : "system_limit");
		return -1;
	}
	p->mailboxwords += nvfragwords(f);
	*out = f;
	return 0;
}

/* Roll back a prepaid but unpublished host message. */
void
nvprocrelease(NvRuntime *r, NvTerm pid, NvFrag *f)
{
	NvProcess *p;

	if(f==nil) return;
	p = lookup(r,pid);
	if(p!=nil) p->mailboxwords -= nvfragwords(f);
	nvfragfree(f);
}

void
nvprocdeliver(NvRuntime *r, int from, NvTerm pid, NvFrag *f)
{
	NvProcess *p;

	p = lookup(r,pid);
	if(p == nil){
		nvfragfree(f);
		return;
	}
	p->mailboxwords -= nvfragwords(f);
	appendmail(r,from,pid,p,f);
}

/* Build one ordinary fragment, including a private copy of the ref.
 * The small stack tuple exists only during nvfragcopy. */
int
nvprocmonitor(NvRuntime *r, NvTerm watcher, NvTerm target, NvHeap *heap, NvTerm *ref, char *err, int nerr)
{
	NvTerm tuple[6], token;
	NvProcess *p;
	NvMonitor *m;
	NvFrag *f;
	int rc;

	p = lookup(r, watcher);
	if(p == nil || nvtermkind(target) != Vpid){
		snprint(err,nerr,"bad_pid");
		return -1;
	}
	if(nvprocref(r, heap, &token, err, nerr) < 0)
		return -1;
	tuple[0] = NvHdr(Btuple,5);
	tuple[1] = nvatomlookup("down");
	tuple[2] = token;
	tuple[3] = target;
	tuple[4] = nvatomlookup("noproc");
	tuple[5] = nvatomlookup("none");
	rc = nvfragcopy((NvTerm)(uintptr)tuple, mailbudget(r,p), &f);
	if(rc < 0 || r->limits.maxtermdepth < 2){
		if(rc == 0) nvfragfree(f);
		snprint(err,nerr,rc == NvTermerror ? "system_limit" : "mailbox_full");
		return -1;
	}
	if(lookup(r,target) == nil){
		appendmail(r, p->owner, watcher, p, f);
	}else{
		m = malloc(sizeof *m);
		if(m == nil){
			nvfragfree(f);
			snprint(err,nerr,"system_limit");
			return -1;
		}
		m->watcher = watcher;
		m->target = target;
		m->notice = f;
		m->next = r->monitors;
		r->monitors = m;
		p->mailboxwords += nvfragwords(f);
	}
	*ref = token;
	return 0;
}

/* Under the same structural lock as monitorexit. Only pending records
 * are examined; a notice already in the FIFO belongs to receive. */
int
nvprocdemonitor(NvRuntime *r, NvTerm watcher, NvTerm ref, char *err, int nerr)
{
	NvMonitor **link, *m;
	NvProcess *p;

	p = lookup(r, watcher);
	if(p == nil || nvtermkind(ref) != Vref){
		snprint(err,nerr,p == nil ? "bad_pid" : "bad_argument");
		return -1;
	}
	for(link = &r->monitors; (m = *link) != nil; link = &m->next){
		if(m->watcher != watcher || !nvtermequal(nvtupleelem(m->notice->root,1),ref))
			continue;
		*link = m->next;
		p->mailboxwords -= nvfragwords(m->notice);
		nvfragfree(m->notice);
		free(m);
		return 1;
	}
	return 0;
}

/* Registration, retirement and enqueue are serialized with ordinary
 * sends. The reserved fragment always fits, even after a later send. */
static void
monitorexit(NvRuntime *r, NvTerm pid, int state, NvTerm detail)
{
	NvMonitor **link, *m;
	NvProcess *p;
	NvFrag *f, *copy;
	NvTerm *fields;
	int from;

	from = nvprocat(r,nvpidslot(pid))->owner;
	link = &r->monitors;
	while((m = *link) != nil){
		if(m->watcher != pid && m->target != pid){
			link = &m->next;
			continue;
		}
		*link = m->next;
		p = nvprocat(r,nvpidslot(m->watcher));
		f = m->notice;
		p->mailboxwords -= nvfragwords(f);
		if(m->watcher == pid){
			nvfragfree(f);
		}else{
			fields = nvtupleelems(f->root);
			fields[3] = nvatomlookup(state == NvFault ? "fault" : state == NvExit ? "exit" : "normal");
			if(state != NvDone)
				fields[4] = detail;
			if(state == NvExit && NvBoxed(detail)){
				/* Only a private template may temporarily borrow detail. */
				copy = nil;
				if(nvfragcopy(f->root, mailbudget(r,p), &copy) == 0 &&
				   !toodeep(copy->root,1,r->limits.maxtermdepth)){
					nvfragfree(f);
					f = copy;
				}else{
					if(copy != nil) nvfragfree(copy);
					fields[3] = nvatomlookup("exit_limited");
					fields[4] = nvatomlookup("system_limit");
				}
			}
			appendmail(r, from, m->watcher, p, f);
		}
		free(m);
	}
}

/*
 * D064 message boundary. value == NvNil is rejected before nvfragcopy is
 * even called: nvfragcopy reports that case as NvTermerror, which is
 * numerically identical to its generic allocation-failure return (-1), so
 * the only way to report the NvNil case as mailbox_full (as nvproc.h's
 * nvprocsend contract requires) rather than misreporting a real allocation
 * failure as mailbox_full is to catch it here first.
 */
int
nvprocsend(NvRuntime *r, NvTerm pid, NvTerm value, char *err, int nerr)
{
	return nvprocsendfrom(r, -1, pid, value, err, nerr);
}

int
nvprocsendfrom(NvRuntime *r, int from, NvTerm pid, NvTerm value, char *err, int nerr)
{
	NvProcess *p;
	NvFrag *f;
	uvlong budget;
	int rc;

	p = lookup(r, pid);
	if(p == nil){
		r->ndropped++;
		return 0;
	}
	if(value == NvNil){
		snprint(err, nerr, "mailbox_full");
		return -1;
	}
	budget = mailbudget(r,p);
	rc = nvfragcopy(value, budget, &f);
	if(rc == NvTermlimit){
		snprint(err, nerr, "mailbox_full");
		return -1;
	}
	if(rc < 0){
		snprint(err, nerr, "system_limit");
		return -1;
	}
	if(r->limits.maxtermdepth < NvMaxtermdepth && toodeep(f->root, 1, r->limits.maxtermdepth)){
		nvfragfree(f);
		snprint(err, nerr, "mailbox_full");
		return -1;
	}
	appendmail(r, from, pid, p, f);
	if(r->nrunq == 1)
		r->nsent++;
	else
		aincv(&r->sentcount, 1);
	return 1;
}

int
nvprocpop(NvRuntime *r, NvTerm pid, NvFrag **msg, char *err, int nerr)
{
	NvProcess *p;
	NvFrag *f;

	p = lookup(r, pid);
	if(p == nil){ snprint(err,nerr,"bad_pid"); return -1; }
	if(p->scanning){ snprint(err,nerr,"bad_state"); return -1; }
	f = p->head;
	if(f == nil)
		return 0;
	p->head = f->next;
	if(p->head == nil)
		p->tail = nil;
	p->mailboxwords -= nvfragwords(f);
	f->next = nil;
	*msg = f;
	return 1;
}

/* Bytecode receive scanning is an explicit host-owned phase. */
int
nvprocrecvbegin(NvRuntime *r, NvTerm pid, NvTerm *value, char *err, int nerr)
{
	NvProcess *p;

	p = lookup(r, pid);
	if(p == nil){ snprint(err,nerr,"bad_pid"); return -1; }
	if(p->state != Prrunning){ snprint(err,nerr,"bad_state"); return -1; }
	if(p->scanning){ snprint(err,nerr,"bad_state"); return -1; }
	p->scanning = 1;
	p->scanprev = nil;
	p->scan = p->head;
	if(p->scan == nil)
		return 0;
	*value = p->scan->root;
	return 1;
}

int
nvprocrecvnext(NvRuntime *r, NvTerm pid, NvTerm *value, char *err, int nerr)
{
	NvProcess *p;

	p = lookup(r, pid);
	if(p == nil){ snprint(err,nerr,"bad_pid"); return -1; }
	if(p->state != Prrunning || !p->scanning){ snprint(err,nerr,"bad_state"); return -1; }
	if(p->scan == nil)
		return 0;
	p->scanprev = p->scan;
	p->scan = p->scan->next;
	if(p->scan == nil)
		return 0;
	*value = p->scan->root;
	return 1;
}

/* Non-consuming reservation query; the owner alone may take this candidate. */
int
nvprocrecvneed(NvRuntime *r, NvTerm pid, uvlong *words, char *err, int nerr)
{
	NvProcess *p;

	p = lookup(r, pid);
	if(p == nil){ snprint(err,nerr,"bad_pid"); return -1; }
	if(p->state != Prrunning || !p->scanning || p->scan == nil){ snprint(err,nerr,"bad_state"); return -1; }
	*words = nvfragwords(p->scan);
	return 0;
}

int
nvprocrecvtake(NvRuntime *r, NvTerm pid, NvFrag **taken, char *err, int nerr)
{
	NvProcess *p;
	NvFrag *f;

	p = lookup(r, pid);
	if(p == nil){ snprint(err,nerr,"bad_pid"); return -1; }
	if(p->state != Prrunning || !p->scanning || p->scan == nil){ snprint(err,nerr,"bad_state"); return -1; }
	f = p->scan;
	if(p->scanprev != nil)
		p->scanprev->next = f->next;
	else
		p->head = f->next;
	if(p->tail == f)
		p->tail = p->scanprev;
	p->mailboxwords -= nvfragwords(f);
	timerclear(r, p);
	p->scanprev = p->scan = nil;
	p->scanning = 0;
	f->next = nil;
	*taken = f;
	return 0;
}

int
nvprocrecvwait(NvRuntime *r, NvTerm pid, char *err, int nerr)
{
	NvProcess *p;

	p = lookup(r, pid);
	if(p == nil){ snprint(err,nerr,"bad_pid"); return -1; }
	if(p->state != Prrunning || !p->scanning || p->scan != nil){ snprint(err,nerr,"bad_state"); return -1; }
	/*
	 * A receive with no `after` clause never has an active deadline.
	 * Clearing it here means a deadline armed by an earlier receive in
	 * this same process, and left unconsumed because that receive
	 * matched a message instead of timing out, can never leak into an
	 * unrelated later plain receive and wake it early.
	 */
	timerclear(r, p);
	/* A send may append after this scan exhausted but before recvwait runs. */
	if(p->scanprev == nil ? p->head != nil : p->scanprev->next != nil){
		p->scanprev = nil;
		p->scanning = 0;
		return 0;
	}
	if(nvprocwait(r, pid, err, nerr) < 0)
		return -1;
	p->scanprev = nil;
	p->scanning = 0;
	return 0;
}

/*
 * D049/D050: validate and arm one absolute deadline for a receive's
 * `after` clause. An `'infinity` duration arms nothing, matching an
 * ordinary unbounded receive. Any other non-integer term, or an integer
 * outside 0..limits.maxduration, faults `bad_timeout` (D084). The
 * compiler still uses NvMaxduration for literals. The checked add keeps
 * deadline arithmetic total even for a host-supplied near-overflow now.
 */
int
nvprocarmdeadline(NvRuntime *r, NvTerm pid, NvTerm duration, uvlong now, char *err, int nerr)
{
	NvProcess *p;
	uvlong deadline;
	vlong ival;

	p = lookup(r, pid);
	if(p == nil){ snprint(err,nerr,"bad_pid"); return -1; }
	if(nvtermkind(duration) == Vatom){
		if(strcmp(nvtermatom(duration), "infinity") != 0){
			snprint(err,nerr,"bad_timeout");
			return -1;
		}
		/* A waiting process with an execution cutoff already owns an
		 * index. Rearm in place if its receive timeout was earlier. */
		if(p->state == Prwaiting && !p->pendingwake && p->cutoff != 0){
			p->hasdeadline = 0;
			p->deadline = 0;
			timerset(r, p, nvpidslot(pid));
		}else
			timerclear(r, p);
		return 0;
	}
	if(nvtermkind(duration) != Vint){
		snprint(err,nerr,"bad_timeout");
		return -1;
	}
	ival = nvtermint(duration);
	if(ival < 0 || ival > r->limits.maxduration){
		snprint(err,nerr,"bad_timeout");
		return -1;
	}
	deadline = now + (uvlong)ival;
	if(deadline < now){
		snprint(err,nerr,"system_limit");
		return -1;
	}
	if(p->state == Prwaiting && !p->pendingwake && timerreserve(r, p, err, nerr) < 0)
		return -1;
	p->hasdeadline = 1;
	p->deadline = deadline;
	if(p->state == Prwaiting && !p->pendingwake)
		timerset(r, p, nvpidslot(pid));
	return 0;
}

/*
 * D048/D050/D051: resume an exhausted receive scan. A message that
 * raced the scan (queued after it exhausted, before this call) always
 * takes priority over an expired deadline, exactly like nvprocrecvwait:
 * the process stays runnable and the caller retries the scan from the
 * oldest retained message. Otherwise, an expired armed deadline is
 * consumed (cleared so it cannot fire twice) and reported to the caller
 * so it can fall through to the timeout body instead of blocking.
 */
int
nvprocrecvwaitdeadline(NvRuntime *r, NvTerm pid, uvlong now, char *err, int nerr)
{
	NvProcess *p;

	p = lookup(r, pid);
	if(p == nil){ snprint(err,nerr,"bad_pid"); return -1; }
	if(p->state != Prrunning || !p->scanning || p->scan != nil){ snprint(err,nerr,"bad_state"); return -1; }
	if(p->scanprev == nil ? p->head != nil : p->scanprev->next != nil){
		p->scanprev = nil;
		p->scanning = 0;
		return 0;
	}
	if((p->hasdeadline ? now < p->deadline : p->cutoff != 0) &&
	   timerreserve(r, p, err, nerr) < 0)
		return -1;
	p->scanprev = nil;
	p->scanning = 0;
	if(p->hasdeadline && now >= p->deadline){
		timerclear(r, p);
		return 1;
	}
	p->state = Prwaiting;
	if(p->hasdeadline || p->cutoff != 0)
		timerset(r, p, nvpidslot(pid));
	return 0;
}

int
nvprocreceive(NvRuntime *r, NvHeap *h, NvTerm pid, NvPatClause *clause, int nclause, NvBindings *bindings, int *which, NvFrag **msg, char *err, int nerr)
{
	NvProcess *p;
	NvFrag *f, *prev;
	int selected, rc;

	p = lookup(r, pid);
	if(p == nil){ snprint(err,nerr,"bad_pid"); return -1; }
	if(p->state != Prrunning || p->scanning){ snprint(err,nerr,"bad_state"); return -1; }
	/* The host pattern receive is untimed. */
	timerclear(r, p);
	prev = nil;
	for(f = p->head; f != nil; prev = f, f = f->next){
		rc = nvclauseselect(h, clause, nclause, f->root, bindings, &selected, err, nerr);
		if(rc < 0)
			return -1;
		if(rc == 0)
			continue;
		if(prev != nil)
			prev->next = f->next;
		else
			p->head = f->next;
		if(p->tail == f)
			p->tail = prev;
		p->mailboxwords -= nvfragwords(f);
		f->next = nil;
		*msg = f;
		if(which != nil)
			*which = selected;
		return 1;
	}
	if(nvprocwait(r, pid, err, nerr) < 0)
		return -1;
	if(which != nil)
		*which = -1;
	return 0;
}
