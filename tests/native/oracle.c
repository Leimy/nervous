#include <u.h>
#include <libc.h>
#include <bio.h>
#include "nvbc.h"
#include "nvvm.h"
#include "nvexec.h"
#include "nvproc.h"
#include "nvsched.h"

/* The pack supplies one spelling and operand list per C opcode. Give
 * every field a distinct value so the disassembler reveals the arity.
 * This synthetic module only exercises the format. Never execute it. */
extern char *nvopcodecheck[Nopcode];

static void
opcodes(char *path)
{
	NvInsn code[Nopcode];
	NvFunc f;
	NvModule m, *readback;
	Biobuf *b;
	char err[128], want[128], *line;
	int i;

	memset(&m, 0, sizeof m);
	memset(&f, 0, sizeof f);
	m.func = &f;
	m.nfunc = 1;
	f.name = "opcodes";
	f.nreg = 5;
	f.insn = code;
	f.ninsn = Nopcode;
	for(i = 0; i < Nopcode; i++){
		if(nvopcodecheck[i] == nil)
			sysfatal("native generator missing opcode %s", nvopname(i));
		code[i] = (NvInsn){i, 1, 2, 3, 4};
	}
	if((b = Bopen(path, OWRITE)) == nil)
		sysfatal("create %s: %r", path);
	nvdisasm(b, &m);
	Bterm(b);
	if((b = Bopen(path, OREAD)) == nil)
		sysfatal("open %s: %r", path);
	Brdline(b, '\n'); /* module */
	Brdline(b, '\n'); /* function */
	for(i = 0; i < Nopcode; i++){
		snprint(want, sizeof want, "%d: %s", i, nvopcodecheck[i]);
		line = Brdstr(b, '\n', 1);
		if(line == nil || strcmp(line, want) != 0)
			sysfatal("opcode %d: generator '%s', runtime '%s'", i, want, line);
		free(line);
	}
	Bseek(b, 0, 0);
	readback = nvread(b, path, err, sizeof err);
	Bterm(b);
	if(readback == nil)
		sysfatal("read opcode table: %s", err);
	nvmodulefree(readback);
	print("ok - native generator matches all %d runtime opcodes and operand counts\n", Nopcode);
}

/* Run two independent heaps at matching scheduler boundaries. Only the
 * second exec admits native loops. Its scheduler records actual commits. */
static NvSched counter;
static int index, header, budget;

static void
check(int ok, char *why)
{
	if(!ok)
		sysfatal("native loop check: %s (budget %d)", why, budget);
}

static void
same(NvExec *a, NvExec *b)
{
	NvTerm *x, *y;
	ulong fp;
	int n, i;

	check(a->state == b->state && a->reductions == b->reductions &&
		a->work.count == b->work.count && a->branchpending == b->branchpending, "work or state");
	check(a->sp == b->sp && a->fp == b->fp && a->nframe == b->nframe &&
		a->guardfail == b->guardfail && a->binsubj == b->binsubj && a->binpos == b->binpos, "frame state");
	for(fp = a->fp; fp != NvNoframe; fp = (ulong)x[NvFramecaller]){
		x = a->stack + fp;
		y = b->stack + fp;
		check(memcmp(x, y, NvFramehdr * sizeof(NvTerm)) == 0, "frame header or PC");
		n = a->module->func[x[NvFramefunc]].nreg;
		for(i = NvFramehdr; i < NvFramehdr + n; i++)
			check(x[i] == y[i] || nvtermequal(x[i], y[i]) == 1, "register");
	}
}

static void
start(NvExec *e, NvModule *m, NvTerm arg)
{
	char err[128];

	if(nvexecinit(e, m, "scan", arg, 0, nil, 0, err, sizeof err) < 0)
		sysfatal("init: %s", err);
}

static int
atheader(NvExec *e)
{
	return e->stack[e->fp+NvFramefunc] == index && e->stack[e->fp+NvFramepc] == header;
}

/* One ordinary iteration first gives both execs the same capacity for
 * the inlined helper calls. Stop at the next recurrence, using single steps. */
static void
warm(NvExec *e, NvModule *m, NvTerm arg, int seed)
{
	int i, hits;

	start(e, m, arg);
	for(hits = i = 0; i < 256 && hits < 2; i++){
		check(nvexecruninline(e, 1) == NvYield, "warmup");
		if(atheader(e))
			hits++;
	}
	check(hits == 2 && nvexeccollect(e, 48) == 0, "warm header");
	e->work.count = seed;
}

/* Step the ordinary interpreter until the next iteration boundary. */
static int
onecost(NvExec *e)
{
	uvlong before;
	int i;

	before = e->reductions;
	for(i = 0; i < 256; i++){
		check(nvexecruninline(e, 1) == NvYield, "measure ordinary iteration");
		if(atheader(e))
			break;
	}
	check(i < 256, "ordinary backedge");
	return e->reductions - before;
}

static void
answer(NvExec *e)
{
	NvTerm v, a, b;

	check(e->state == NvDone, "expected normal return");
	v = e->result->root;
	check(nvtermkind(v) == Vtuple && nvtuplelen(v) == 2, "result shape");
	a = nvtupleelem(v, 0);
	b = nvtupleelem(v, 1);
	check(nvtermkind(a) == Vint && nvtermint(a) == 6 &&
		nvtermkind(b) == Vint && nvtermint(b) == 7, "result");
}

/* Early yields change which instruction runs last in a slice. Compare the
 * ordinary executor at exactly the amount of work the native executor claims. */
static int
slice(NvExec *a, NvExec *b, int grant)
{
	uvlong before, used;
	int state;

	before = b->reductions;
	state = nvexecruninline(b, grant);
	used = b->reductions - before;
	check(used > 0, "native slice made no progress");
	check(nvexecruninline(a, used) == state, "ordinary event at claimed charge");
	same(a, b);
	return state;
}

static void
edge(NvModule *m, NvTerm arg, int seed, int needed, int delta)
{
	NvExec a, b;
	uvlong before, start;
	int i;

	warm(&a, m, arg, seed);
	warm(&b, m, arg, seed);
	b.countedloops = 1;
	b.sched = &counter;
	budget = needed + delta;
	before = counter.nativeiterations;
	start = b.reductions;
	check(slice(&a, &b, budget) == NvYield, "first yield");
	if(delta <= 0)
		check(b.reductions - start == budget, "full grant for short or exact fresh slice");
	check(counter.nativeiterations == before + (delta >= 0), "iteration admission");
	check(nvexeccollect(&a, 0) == 0 && nvexeccollect(&b, 0) == 0, "moving GC");
	same(&a, &b);
	check(a.heap.words == b.heap.words, "live words after GC");
	for(i = 0; i < 256; i++){
		if(slice(&a, &b, 37) != NvYield)
			break;
	}
	answer(&a);
	answer(&b);
	nvexecfree(&a);
	nvexecfree(&b);
}

/* Leave exactly one reduction too little for two iterations. The scheduler
 * can run a peer at the saved header, and a collection may move every root. */
static void
resume(NvModule *m, NvTerm arg, int seed, int first, int second)
{
	NvExec a, b;
	uvlong before, start;

	warm(&a, m, arg, seed);
	warm(&b, m, arg, seed);
	b.countedloops = 1;
	b.sched = &counter;
	before = counter.nativeiterations;
	start = b.reductions;
	budget = first + second - 1;
	check(slice(&a, &b, budget) == NvYield, "short tail of first slice");
	check(atheader(&b) && b.reductions - start == first &&
		counter.nativeiterations == before + 1, "yield at first uncommitted iteration");
	check(nvexeccollect(&a, 0) == 0 && nvexeccollect(&b, 0) == 0, "GC between native slices");
	same(&a, &b);
	budget = second;
	check(slice(&a, &b, budget) == NvYield, "second slice");
	check(atheader(&b) && b.reductions - start == first + second &&
		counter.nativeiterations == before + 2, "resume natively at exact cost");
	nvexecfree(&a);
	nvexecfree(&b);
}

/* An ordinary recur spends one reduction before reaching the first native
 * header of this slice. Declining the pair must not charge that header. */
static void
firstentry(NvModule *m, NvTerm arg, int first, int second)
{
	NvExec a, b;
	uvlong before, start;
	ulong pc;

	warm(&a, m, arg, 0);
	warm(&b, m, arg, 0);
	check(slice(&a, &b, first - 1) == NvYield, "position before ordinary recur");
	pc = b.stack[b.fp+NvFramepc];
	check(b.stack[b.fp+NvFramefunc] == index &&
		m->func[index].insn[pc].op == Orecur, "ordinary recur selected");
	b.countedloops = 1;
	b.sched = &counter;
	before = counter.nativeiterations;
	start = b.reductions;
	budget = second;
	check(slice(&a, &b, budget) == NvYield && atheader(&b) &&
		b.reductions - start == 1 && counter.nativeiterations == before,
		"zero-commit decline charged only ordinary recur");
	check(slice(&a, &b, budget) == NvYield && atheader(&b) &&
		b.reductions - start == 1 + second && counter.nativeiterations == before + 1,
		"retry first declined pair on next slice");
	nvexecfree(&a);
	nvexecfree(&b);
}

/* A pair more expensive than the entire grant must still finish. */
static void
tiny(NvModule *m, NvTerm arg)
{
	NvExec a, b;
	uvlong before;
	int i, state;

	warm(&a, m, arg, 0);
	warm(&b, m, arg, 0);
	b.countedloops = 1;
	b.sched = &counter;
	before = counter.nativeiterations;
	budget = 1;
	for(i = 0; i < 2048; i++){
		state = nvexecruninline(&a, budget);
		check(nvexecruninline(&b, budget) == state, "tiny grant state");
		same(&a, &b);
		if(state != NvYield)
			break;
	}
	answer(&a);
	answer(&b);
	check(counter.nativeiterations == before, "oversized iteration ran natively");
	nvexecfree(&a);
	nvexecfree(&b);
}

static int
forcedgc(NvModule *m, NvTerm arg)
{
	NvExec a, b;
	uvlong before;
	int i, requests, s;

	start(&a, m, arg);
	start(&b, m, arg);
	b.sched = &counter;
	b.countedloops = 1;
	a.gcstress = b.gcstress = 1;
	before = counter.nativeiterations;
	budget = 101;
	requests = 0;
	for(i = 0; i < 512; i++){
		s = nvexecrun(&a, budget);
		check(nvexecrun(&b, budget) == s, "forced GC event");
		same(&a, &b);
		if(s == NvCollect){
			check(a.gcpending && b.gcpending && a.gcneed == b.gcneed, "reservation");
			nvexecgc(&a);
			nvexecgc(&b);
			check(a.gcretry == b.gcretry && a.livewords == b.livewords, "collection retry");
			same(&a, &b);
			requests++;
		}else if(s != NvYield)
			break;
	}
	answer(&a);
	answer(&b);
	check(requests > 0 && counter.nativeiterations == before, "forced GC fallback");
	nvexecfree(&a);
	nvexecfree(&b);
	return requests;
}

void
main(int argc, char **argv)
{
	static int values[] = {6, 3, 5, 0, -4, 7, 7, 13, 1, 9, 2, 3};
	char err[128];
	Biobuf *in;
	NvHeap h;
	NvExec measure;
	NvModule *m;
	NvTerm args[6], list, arg;
	int seed, delta, first, second, i, requests;

	if(argc != 3 || (in = Bopen(argv[1], OREAD)) == nil)
		sysfatal("usage: oracle sonar-list.nvb opcode-scratch.nvb");
	opcodes(argv[2]);
	m = nvread(in, argv[1], err, sizeof err);
	Bterm(in);
	if(m == nil || nvverify(m, err, sizeof err) < 0)
		sysfatal("module: %s", err);
	index = nvfuncindex(m, "scan");
	check(index >= 0 && m->func[index].loop.kind == LoopNative, "select bench/sonar-list.nv in the build");
	header = m->func[index].loop.pc;
	nvheapinit(&h, 0);
	list = nvlist(&h, NvNil, NvNil);
	for(i = nelem(values) - 1; i >= 0; i--)
		list = nvlist(&h, nvint(&h, values[i]), list);
	args[0] = list;
	args[1] = nvint(&h, 2);
	args[2] = nvint(&h, 4);
	args[3] = nvint(&h, 5);
	args[4] = args[5] = nvint(&h, 0);
	arg = nvtuple(&h, args, nelem(args));
	for(seed = 0; seed < NvWorkunit; seed++){
		warm(&measure, m, arg, seed);
		first = onecost(&measure);
		second = onecost(&measure);
		nvexecfree(&measure);
		for(delta = -1; delta <= 1; delta++)
			edge(m, arg, seed, first, delta);
		resume(m, arg, seed, first, second);
		if(seed == 0)
			firstentry(m, arg, first, second);
	}
	tiny(m, arg);
	requests = forcedgc(m, arg);
	print("ok - native loop: %d budget boundaries, %d budget resumes across GC, zero-commit retry, tiny-grant progress, %d forced GC requests\n", 3*NvWorkunit, NvWorkunit, requests);
	nvmodulefree(m);
	nvheapfree(&h);
	exits(nil);
}
