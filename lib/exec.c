#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../include/nvbc.h"
#include "../include/nvvm.h"
#include "../include/nvexec.h"
#ifdef NVAVLJIT
#include "../include/nvavljit.h"
#define Probe(e, idx, bits) ((e)->module == nvjitprobes.image && (nvjitprobes.flags[idx] & (bits)))
#endif
#ifdef NVNATIVE
#include "../include/nvnative.h"
#endif

/*
 * D061-D066: registers, constants, and results are NvTerm words now, not
 * NvValue structs. There is no nvvaluefree: storage belongs to e->heap
 * (D063) or to a fragment (D064), and both are freed whole, not per
 * register. D065: frames live in e->stack, a realloc-grown array of
 * words; a frame is NvFramehdr header words (function index, pc, caller
 * frame offset, caller destination register) followed by that
 * function's registers. e->fp is the executing frame's offset, e->sp
 * the words in use, e->nstack the capacity.
 *
 * Load-bearing discipline (D063): e->stack can move (realloc) only when
 * a frame is pushed -- Ocall and the growth Otailcall may need. curfunc/
 * curregs/curpc are therefore recomputed at the top of every dispatch
 * loop iteration rather than cached across iterations, so no stale
 * pointer into e->stack ever survives a call, tailcall, or return. Heap
 * allocations (nvint, nvtuple, nvheapcopy, host calls) do not move the
 * stack, so a register pointer remains valid across those; only e->stack
 * itself must never be assumed stable across a push.
 */

static NvFunc *
curfunc(NvExec *e)
{
	return &e->module->func[(int)e->stack[e->fp+NvFramefunc]];
}

static NvTerm *
curregs(NvExec *e)
{
	return e->stack + e->fp + NvFramehdr;
}

static ulong
curpc(NvExec *e)
{
	return (ulong)e->stack[e->fp+NvFramepc];
}

static void
setpc(NvExec *e, ulong pc)
{
	e->stack[e->fp+NvFramepc] = pc;
}

static int
stackcap(ulong current, uvlong need, ulong *out)
{
	ulong cap, max;

	max = (~0UL)/sizeof(NvTerm);
	cap = current ? current : 64;
	while(cap < need){
		if(cap > max/2)
			return -1;
		cap *= 2;
	}
	*out = cap;
	return 0;
}

/* Only the interpreter moves the frame stack; the collector never does. */
static int
growstack(NvExec *e, ulong need)
{
	ulong cap;
	NvTerm *p;

	e->heap.exhausted = 0;
	if(need <= e->nstack)
		return 0;
	if(stackcap(e->nstack, need, &cap) < 0 ||
	   (e->heap.maxwords != 0 && (cap > e->heap.maxwords ||
	    e->heap.words > e->heap.maxwords-cap))){
		e->heap.exhausted = 1;
		return -1;
	}
	p = realloc(e->stack, cap*sizeof(NvTerm));
	if(p == nil)
		return -1;
	e->stack = p;
	e->nstack = cap;
	e->heap.stackwords = cap;
	return 0;
}

/*
 * D065: push a new frame for funcidx on top of the stack, with reg[0]
 * set to arg and every other register NvNil. Sets e->fp/e->sp on
 * success; leaves them untouched on failure (out_of_memory).
 */
static int
pushframe(NvExec *e, int funcidx, NvTerm arg, ulong callerfp, int dst)
{
	NvFunc *f;
	ulong off, nsp;
	NvTerm *r;
	int i;

	f = &e->module->func[funcidx];
	off = e->sp;
	nsp = off + NvFramehdr + f->nreg;
	if(growstack(e, nsp) < 0)
		return -1;
	e->stack[off+NvFramefunc] = (NvTerm)funcidx;
	e->stack[off+NvFramepc] = 0;
	e->stack[off+NvFramecaller] = (NvTerm)callerfp;
	e->stack[off+NvFramedst] = (NvTerm)dst;
	r = e->stack + off + NvFramehdr;
	for(i = 0; i < f->nreg; i++)
		r[i] = NvNil;
	r[0] = arg;
	e->fp = off;
	e->sp = nsp;
	return 0;
}

/*
 * D062/D090: the runtime's own fixed atoms ('true, 'false, 'ok,
 * 'undefined) are interned once by nvexecinternmodule -- before any
 * instruction of any module runs -- and cached here as term words, so
 * every use is a load with no allocation and no table lookup. D090
 * removed the lazy first-use intern that used to live in fixedatom:
 * these statics are shared by every scheduler proc under RFMEM, and a
 * write here from an interpreter path would race. fixedatom is now a
 * pure read; NvNil means the caller skipped nvexecinternmodule, which
 * every nvexecinit path calls, so it is unreachable for a live exec.
 */
static NvTerm cachedtrue, cachedfalse, cachedok, cachedundefined;

static int
fixedatom(NvTerm *cache, NvTerm *out)
{
	if(*cache == NvNil)
		return -1;
	*out = *cache;
	return 0;
}

static int
boolatom(int truth, NvTerm *out)
{
	return fixedatom(truth ? &cachedtrue : &cachedfalse, out);
}

static int
internfixed(NvTerm *cache, char *text)
{
	if(*cache == NvNil)
		*cache = nvatom(text);
	return *cache == NvNil ? -1 : 0;
}

int
nvexecinternmodule(NvModule *m)
{
	NvConst *k;
	int i;

	if(internfixed(&cachedtrue, "true") < 0 || internfixed(&cachedfalse, "false") < 0 ||
	   internfixed(&cachedok, "ok") < 0 || internfixed(&cachedundefined, "undefined") < 0)
		return -1;
	if(m == nil)
		return 0;
	/*
	 * D062: intern every Katom constant once, here, rather than on every
	 * loadk/testatom dispatch. m->konst is shared by every NvExec built
	 * from this module (D042 borrows one module for its whole lifetime),
	 * so after the first call each entry's atom is already set and this
	 * loop is a cheap no-op scan.
	 */
	for(i = 0; i < m->nconst; i++){
		k = &m->konst[i];
		if(k->kind == Kfunc && !k->call.resolved){
			k->call.index = nvfuncindex(m, k->text);
			k->call.resolved = 1;
		}
		if(k->kind == Katom && k->atom == NvNil){
			k->atom = nvatom(k->text);
			if(k->atom == NvNil)
				return -1;
		}
	}
	return 0;
}

static int
addok(vlong a, vlong b, vlong *r)
{
	if(b > 0 && a > (vlong)0x7fffffffffffffffLL-b || b < 0 && a < (vlong)0x8000000000000000LL-b) return -1;
	*r = a+b; return 0;
}

static int
subok(vlong a, vlong b, vlong *r)
{
	if(b < 0 && a > (vlong)0x7fffffffffffffffLL+b || b > 0 && a < (vlong)0x8000000000000000LL+b) return -1;
	*r = a-b; return 0;
}

static int
mulok(vlong a, vlong b, vlong *r)
{
	vlong min, max;
	min = (vlong)0x8000000000000000LL;
	max = (vlong)0x7fffffffffffffffLL;
	if(a == 0 || b == 0){ *r = 0; return 0; }
	if(a == -1){ if(b == min) return -1; *r = -b; return 0; }
	if(b == -1){ if(a == min) return -1; *r = -a; return 0; }
	if(a > 0){
		if(b > 0){ if(a > max/b) return -1; }
		else if(b < min/a) return -1;
	}else{
		if(b > 0){ if(a < min/b) return -1; }
		else if(a < max/b) return -1;
	}
	*r = a*b; return 0;
}

/*
 * D060: while a guard executes (guardfail >= 0), a fault is clause failure,
 * not process failure: control transfers to the guard's fail target and
 * guard mode ends. guardfail lives on NvExec, not per-frame, because
 * guards cannot call and so cannot nest (D060). NvGuardfault is private to
 * this file; run() returns it and nvexecrun resumes the loop instead of
 * reporting it.
 */
enum {
	NvGuardfault = 100,
};

static int
fault(NvExec *e, char *s)
{
	if(e->guardfail >= 0){
		setpc(e, e->guardfail);
		e->guardfail = -1;
		return NvGuardfault;
	}
	e->faultreason = nvatomlookup(s);
	if(e->faultreason == NvNil)
		e->faultreason = nvatomlookup("host_error");
	snprint(e->fault, sizeof e->fault, "%s", s);
	e->state = NvFault;
	return NvFault;
}

int
nvexecinit(NvExec *e, NvModule *m, char *entry, NvTerm arg, uvlong maxheap, Biobuf *trace, int traceon, char *err, int nerr)
{
	return nvexecinitw(e, m, entry, arg, maxheap, trace, traceon, nil, err, nerr);
}

int
nvexecinitw(NvExec *e, NvModule *m, char *entry, NvTerm arg, uvlong maxheap, Biobuf *trace, int traceon, NvWork *w, char *err, int nerr)
{
	int idx, rc;
	NvTerm copied;

	memset(e, 0, sizeof *e);
	/* D062/D090: every atom this module can name, and the fixed four. */
	if(nvexecinternmodule(m) < 0){ snprint(err,nerr,"out_of_memory"); return -1; }
	idx = nvfuncindex(m, entry);
	if(idx < 0){ snprint(err,nerr,"bad_function"); return -1; }
	e->module = m;
	nvheapinit(&e->heap, maxheap);
	/*
	 * NvTermerror (nvheapcopy's "malformed input: NvNil") and a genuine
	 * allocation failure share the code -1, so the only way to report
	 * them as the distinct reasons "bad_argument" vs "out_of_memory" is
	 * to rule the NvNil case out ourselves before calling nvheapcopy.
	 */
	if(arg == NvNil){
		snprint(err,nerr,"bad_argument");
		nvheapfree(&e->heap);
		return -1;
	}
	/* Charge the initial retained stack before copying the argument. */
	if(pushframe(e, idx, NvNil, NvNoframe, -1) < 0){
		snprint(err,nerr, e->heap.exhausted ? "system_limit" : "out_of_memory");
		nvexecfree(e);
		return -1;
	}
	/* D080: the spawner, if any, pays for and bounds this copy. */
	rc = nvheapcopyw(&e->heap, arg, w, &copied);
	if(rc < 0){
		snprint(err,nerr, rc == NvTermlimit || e->heap.exhausted ? "system_limit" : "out_of_memory");
		nvexecfree(e);
		return -1;
	}
	curregs(e)[0] = copied;
	e->trace = trace;
	e->traceon = traceon;
	e->nframe = 1;
	e->maxframe = 1024;
	e->state = NvYield;
	e->guardfail = -1;
	e->binsubj = -1;
	/* Initial copying used non-moving chunks; compact once before execution. */
	rc = nvexeccollect(e, 0);
	if(rc < 0){
		snprint(err,nerr, rc == NvTermlimit ? "system_limit" : "out_of_memory");
		nvexecfree(e);
		return -1;
	}
	e->heap.managed = 1;
	e->collections = 0;
	return 0;
}

/* Host callbacks keep process and mailbox representation out of bytecode. */
int
nvexecsetframelimit(NvExec *e, ulong maxframe)
{
	if(e == nil || maxframe == 0 || e->nframe > maxframe)
		return -1;
	e->maxframe = maxframe;
	return 0;
}

void
nvexecsethost(NvExec *e, NvExecHost *host)
{
	e->host = host;
}

void
nvexecsetworklimit(NvExec *e, uvlong max)
{
	if(e != nil)
		e->work.max = max;
}

/* Convert a numeric term for mixed binary64 arithmetic. */
static double
number(NvTerm t, int kind)
{
	return kind == Vfloat ? nvtermfloat(t) : (double)nvtermint(t);
}

/* A bad numeric operand faults before the branch consumes its reduction. */
static int
ordertruth(int op, NvTerm a, NvTerm b)
{
	vlong left, right;
	int ka, kb, cmp;
	double x, y;

	ka = nvtermkind(a);
	kb = nvtermkind(b);
	if(ka==Vint && kb==Vint){
		left = nvtermint(a); right = nvtermint(b);
		cmp = (left>right) - (left<right);
	}else if(ka==Vint && kb==Vfloat)
		cmp = nvintfloatcmp(nvtermint(a),nvtermfloat(b));
	else if(ka==Vfloat && kb==Vint)
		cmp = -nvintfloatcmp(nvtermint(b),nvtermfloat(a));
	else if(ka==Vfloat && kb==Vfloat){
		x=nvtermfloat(a); y=nvtermfloat(b);
		cmp = (x>y) - (x<y);
	}else return -1;
	return op == Olt ? cmp<0 : op == Ole ? cmp<=0 : op == Ogt ? cmp>0 : cmp>=0;
}

/* Some 9front targets enable overflow traps by default. Let the
 * operation produce an IEEE result so the VM can fault just this actor.
 * Restore the caller's status before re-enabling its overflow trap. */
static char*
floatresult(int op, double x, double y, vlong *out)
{
	ulong fcr, fsr;
	double z;

	if(op != Oadd && op != Osub && op != Omul && op != Odiv)
		return "badarith";
	if(op == Odiv && y == 0.0)
		return "divide_by_zero";
	fcr = getfcr();
	fsr = 0;
	if(fcr & FPOVFL){
		fsr = getfsr();
		setfcr(fcr & ~FPOVFL);
	}
	switch(op){
	case Oadd: z = x+y; break;
	case Osub: z = x-y; break;
	case Omul: z = x*y; break;
	default: z = x/y; break; /* Odiv */
	}
	memmove(out, &z, sizeof z);
	if(fcr & FPOVFL){
		setfsr(fsr);
		setfcr(fcr);
	}
	return NvFloatFinite(*out) ? nil : "overflow";
}

static char *
arithresult(NvExec *e, NvInsn *in, vlong *out, int *real)
{
	NvTerm *r;
	double x, y;
	int ka, kb;
	vlong a, b;

	r = curregs(e);
	ka = nvtermkind(r[in->b]);
	kb = nvtermkind(r[in->c]);
	*real = ka == Vfloat || kb == Vfloat;
	if(*real){
		if((ka!=Vint && ka!=Vfloat) || (kb!=Vint && kb!=Vfloat)) return "badarith";
		x = number(r[in->b],ka);
		y = number(r[in->c],kb);
		return floatresult(in->op, x, y, out);
	}
	if(ka != Vint || kb != Vint) return "badarith";
	a = nvtermint(r[in->b]); b = nvtermint(r[in->c]);
	switch(in->op){
	case Oadd: if(addok(a,b,out) < 0) return "overflow"; break;
	case Osub: if(subok(a,b,out) < 0) return "overflow"; break;
	case Omul: if(mulok(a,b,out) < 0) return "overflow"; break;
	case Odiv: case Orem:
		if(b == 0) return "divide_by_zero";
		if(a == (vlong)0x8000000000000000ULL && b == -1){
			if(in->op == Odiv) return "overflow";
			*out = 0;
		}else
			*out = in->op == Odiv ? a/b : a%b;
		break;
	}
	return nil;
}

/*
 * D076: the subject of the binary match in progress. binsubj is a
 * register index recorded by bintestbinary; a verified module cannot
 * prove that every bin*get follows one in the same frame, so check the
 * index and the term kind on every use rather than trusting it.
 */
static int
binsubject(NvExec *e, NvTerm *out)
{
	if(e->binsubj < 0 || e->binsubj >= curfunc(e)->nreg)
		return -1;
	*out = curregs(e)[e->binsubj];
	if(nvtermkind(*out) != Vbin || e->binpos > nvbinlen(*out))
		return -1;
	return 0;
}

/* Called with a validated subject. Subtract the cursor before comparing sizes. */
static vlong
matchsize(NvTerm size, uvlong remaining)
{
	vlong n;

	if(nvtermkind(size) != Vint)
		return -1;
	n = nvtermint(size);
	return n >= 0 && (uvlong)n <= remaining ? n : -1;
}

/*
 * D079 sizing reservation for the append opcodes. The result size is
 * known from the operand registers at instruction start, so it is
 * reserved exactly like a fixed-size instruction (D067). Invalid
 * operands reserve nothing; run() reports their fault.
 */
static char *
binappneed(NvExec *e, NvInsn *in, uvlong *space)
{
	NvTerm *r;
	uvlong clen, add;
	vlong sz;

	r = curregs(e);
	*space = 0;
	if(nvtermkind(r[in->b]) != Vbin)
		return nil;
	clen = nvbinlen(r[in->b]);
	switch(in->op){
	case Obinappint:
		add = in->d>>2;
		break;
	case Obinappbin:
		if(nvtermkind(r[in->c]) != Vbin || nvtermkind(r[in->d]) != Vint)
			return nil;
		sz = nvtermint(r[in->d]);
		if(sz < 0 || (uvlong)sz > nvbinlen(r[in->c]))
			return nil;
		add = sz;
		break;
	default:	/* Obinappend */
		if(nvtermkind(r[in->c]) != Vbin)
			return nil;
		add = nvbinlen(r[in->c]);
		break;
	}
	if(clen > ~0ULL-add || (*space = nvbinwords(clen+add)) == 0)
		return "system_limit";
	return nil;
}

/* Validate the immutable chain before reserving its one output object. */
static char *
binjoinneed(NvTerm chain, vlong *bytes, uvlong *space, uvlong *visits, uvlong max)
{
	NvTerm part;
	uvlong total, len;
	int kind;

	kind = nvtermkind(chain) == Vlist ? Vlist : Vtuple;
	total = 0;
	while(nvtermkind(chain) == kind && nvtuplelen(chain) == 2){
		if(kind == Vlist && ++*visits > max && max != 0) return "system_limit";
		part = nvtupleelem(chain, 0);
		if(nvtermkind(part) != Vbin)
			return "bad_binary";
		len = nvbinlen(part);
		if(len > ~0ULL-total || nvbinwords(total+len) == 0)
			return "system_limit";
		total += len;
		chain = nvtupleelem(chain, 1);
	}
	if(kind == Vlist ? (nvtermkind(chain) != Vlist || nvtuplelen(chain) != 0) : chain != nvatomlookup("end"))
		return "bad_binary";
	*space = nvbinwords(total);
	*bytes = total;
	return nil;
}

/* These stack tuples are read only during structural equality. Neither
 * escapes to a register, a heap or a collection point. */
static int
eqpair(NvExec *e, NvInsn *test, NvTerm value)
{
	NvTerm literal[3];

	literal[0] = NvHdr(Btuple, 2);
	literal[1] = e->module->konst[test->b].atom;
	literal[2] = ((NvTerm)e->module->konst[test->c].ival << 2) | NvTagint;
	return nvtermequalw(value, (NvTerm)(uintptr)literal, &e->work);
}

enum {
	PrepCollect = 1,
	PrepCompared,
	PrepCompareLimit,
	PrepFused,
	Tail4cost = 2+1+4,
};

#include "hashmap.h"

/* Fuse tuple, return and the caller's in-place comparison. An intervening
 * tail call retains both the original caller and its result register. */
static int
returnpair(NvExec *e, NvTerm *frame, NvInsn *tuple)
{
	NvTerm *caller, pair[3];
	NvInsn *test;
	ulong fp;
	int dst, equal;

	fp = (ulong)frame[NvFramecaller];
	if(fp == NvNoframe) return 0;
	caller = e->stack + fp;
	dst = (int)frame[NvFramedst];
	test = &e->module->func[(int)caller[NvFramefunc]].insn[(ulong)caller[NvFramepc]];
	if(test->op != Oeqpair || test->a != dst) return 0;
	pair[0] = NvHdr(Btuple, 2);
	pair[1] = frame[NvFramehdr + tuple->b];
	pair[2] = frame[NvFramehdr + tuple->b + 1];
	equal = eqpair(e, test, (NvTerm)(uintptr)pair);
	e->sp = e->fp;
	e->fp = fp;
	e->nframe--;
	if(equal < 0) return PrepCompareLimit;
	caller[NvFramehdr + dst] = equal ? cachedtrue : cachedfalse;
	caller[NvFramepc]++;
	return PrepCompared;
}

/* A tuple used immediately as the argument of a static tail call need
 * never become a root. applypc proves the callee unpacks exactly four
 * registers and cannot observe X0. Commit only the complete seven-op
 * sequence. Growth, GC retries and split grants use ordinary dispatch. */
static int
tailregs4(NvExec *e, NvFunc *f, NvInsn *in, NvTerm *r, uvlong remaining)
{
	NvFunc *target;
	int fn;

	if(remaining < Tail4cost || in+1 >= f->insn+f->ninsn ||
	   in[1].op != Otailcall || in[1].b != in->a ||
	   e->traceon || e->gcstress || e->heap.maxwords || e->work.max ||
	   e->heap.cur == nil || e->heap.words > e->heap.cur->cap)
		return 0;
	fn = e->module->konst[in[1].a].call.index;
	if(fn < 0)
		return 0;
	target = e->module->func+fn;
	if(target->applypc != 5 || target->nreg > e->nstack-e->fp-NvFramehdr)
		return 0;
	/* The source may overlap X1..X4, even starting at X0. Preserve
	 * caller and destination, and clear every other callee root. */
	memmove(r+1, r+in->b, 4*sizeof *r);
	r[0] = NvNil;
	memset(r+5, 0, (target->nreg-5)*sizeof *r);
	e->stack[e->fp+NvFramefunc] = fn;
	e->sp = e->fp+NvFramehdr+target->nreg;
	setpc(e, 5);
	return 1;
}

/* Fuse callregs through return only when the ordinary frame would fit
 * without growth or collection. Read the argument before writing a possibly
 * overlapping destination. A miss leaves the entire call for dispatch. */
static int
accesscall(NvExec *e, NvInsn *in, NvTerm *r, uvlong remaining)
{
	NvFunc *f;
	NvInsn *p;
	NvTerm arg, atom;
	int fn;

	fn = e->module->konst[in->b].call.index;
	if(fn < 0)
		return 0;
	f = e->module->func+fn;
	if(!f->accessarity || remaining < 4 || e->traceon || e->gcstress ||
	   e->heap.maxwords || e->work.max || e->work.count >= NvWorkunit ||
	   e->nframe >= e->maxframe || NvFramehdr+f->nreg > e->nstack-e->sp ||
	   e->heap.cur == nil || e->heap.words > e->heap.cur->cap)
		return 0;
	p = f->insn;
	atom = e->module->konst[p[2].b].atom;
	if(atom == NvNil)
		return 0;
	arg = r[in->c];
	if(arg == atom){
		r[in->a] = ((NvTerm)e->module->konst[p[3].b].ival << 2) | NvTagint;
		return 4; /* callregs, testatom, loadk, return */
	}
	if(remaining < 5 || !NvBoxed(arg) || NvBoxptr(arg)[0] != NvHdr(Btuple, f->accessarity))
		return 0;
	r[in->a] = NvBoxptr(arg)[1+p[6].c];
	return 5; /* callregs, testatom, testarity, getelem, return */
}

/*
 * D067: no writes, side effects or reduction charge precede reservation.
 * space is bump-space demand; charge also covers adoption/stack growth.
 * Adopted words participate in space pressure even when maxheap is zero.
 * A successful collection permits one retry, not endless stress requests.
 * A returned pair consumed by eqpair has no reservation. In that case
 * preflight completes the three instructions and reports their outcome.
 */
static int
prepare(NvExec *e, NvInsn *in, uvlong remaining, vlong *integer, int *detail, char *err, int nerr)
{
	NvHeap *h;
	NvConst *k;
	NvTerm t, *r;
	uvlong space, charge, newsp, limit, visits;
	ulong cap;
	vlong v;
	char *why;
	int idx, active, retry, fits, tail;

	h = &e->heap;
	retry = e->gcretry;
	e->gcretry = 0;
	if(retry >= 2){
		snprint(err,nerr, retry == 2 ? "system_limit" : "out_of_memory");
		return -1;
	}
	space = charge = visits = 0;
	active = 0;
	why = nil;
	switch(in->op){
	case Ohput: case Ohget: case Ohremove: case Ohslot:
		return hamtop(e, in, curregs(e)+in->b, retry, integer, err, nerr, nil);
	case Olistnil:
		space = 1;
		break;
	case Ocons:
		if(nvtermkind(curregs(e)[in->c]) != Vlist) why = "bad_list";
		else space = 3;
		break;
	case Otuple:
		if(in->c == 4 && !retry && tailregs4(e, curfunc(e), in, curregs(e), remaining)){
			*detail = Tail4cost;
			return PrepFused;
		}
		/* Verified tuples always have a fallthrough successor. Only inspect
		 * its caller when that successor returns this exact pair. */
		if(in->c == 2 && in[1].op == Oreturn && in[1].a == in->a &&
		   remaining >= 3 && !e->traceon && !e->gcstress && !retry){
			idx = returnpair(e, e->stack+e->fp, in);
			if(idx != 0) return idx;
		}
		space = 1+in->c;
		break;
	case Oloadk:
		k = &e->module->konst[in->b];
		if(k->kind == Kfloat || (k->kind == Kint && (k->ival < NvMinsmall || k->ival > NvMaxsmall)))
			space = 2;
		break;
	case Ofloatbits:
		*detail = 0;
		t = curregs(e)[in->b];
		if(nvtermkind(t)!=Vfloat) why = "badarith";
		else{
			*integer = NvBoxptr(t)[1];
			if(*integer < NvMinsmall || *integer > NvMaxsmall) space = 2;
		}
		break;
	case Obitsfloat:
		*detail = 1;
		t = curregs(e)[in->b];
		if(nvtermkind(t)!=Vint) why = "badarith";
		else{
			*integer = nvtermint(t);
			if(!NvFloatFinite(*integer)) why = "badarith";
			else space = 2;
		}
		break;
	case Oadd: case Osub: case Omul: case Odiv: case Orem:
		why = arithresult(e, in, integer, detail);
		if(why == nil && (*detail || *integer < NvMinsmall || *integer > NvMaxsmall))
			space = 2;
		break;
	case Ospawnmonitor:
		if(e->host == nil || e->host->spawnmonitor == nil)
			why = "bad_process_context";
		else
			space = 6; /* three words each for the ref and result tuple */
		break;
	case Oarmdeadline:
		if(e->host == nil || e->host->armdeadline == nil)
			why = "bad_process_context";
		else
			space = 3; /* reserve the token before changing timer state */
		break;
	case Omonitor:
		if(e->host == nil || e->host->monitor == nil)
			why = "bad_process_context";
		else
			space = 3; /* returned ref */
		break;
	case Omakeref:
		if(e->host == nil || e->host->makeref == nil)
			why = "bad_process_context";
		else
			space = 3;
		break;
	/* D079: binary sizes come from operand registers, read here. */
	case Obinjoin:
		why = binjoinneed(curregs(e)[in->b], integer, &space, &visits, e->work.max);
		break;
	case Obinalloc:
		space = 2;
		break;
	case Obinappint: case Obinappbin: case Obinappend:
		why = binappneed(e, in, &space);
		break;
	case Obinintget:
		space = 2;	/* a decoded value may need a boxed Bint */
		break;
	case Obinbinget:
		r = curregs(e);
		if(binsubject(e, &t) == 0){
			v = matchsize(r[in->b], nvbinlen(t)-e->binpos);
			if(v >= 0 && (space = nvbinwords((uvlong)v)) == 0)
				why = "system_limit";
		}
		break;
	case Obinremget:
		if(binsubject(e, &t) == 0 &&
		   (space = nvbinwords(nvbinlen(t)-e->binpos)) == 0)
			why = "system_limit";
		break;
	case Oclosure:
		if(e->module->konst[in->b].call.index < 0) why = "bad_function";
		else space = 2+in->d;
		break;
	case Oapply: case Otailapply:
		tail = in->op == Otailapply;
		t = curregs(e)[tail ? in->a : in->b];
		if(nvtermkind(t) != Vfun){ why = "bad_function"; break; }
		v = nvtermint(nvtupleelem(t, 0));
		idx = v & 0xffff;
		if((v >> 16) != e->module->generation || idx >= e->module->nfunc){
			why = "bad_function";
			break;
		}
		/* Replace the identity with the argument tuple header. Both this
		 * allocation and stack growth must fit before committing either. */
		space = nvtuplelen(t) + (tail ? in->c : in->d);
		*integer = idx;
		/* space also equals the arity check plus all projections. Keep
		 * a split prologue, tracing and explicit GC controls literal. */
		*detail = 0;
		if(e->module->func[idx].applypc == space && remaining > space &&
		   !e->traceon && !e->gcstress && !retry && !h->maxwords && !e->work.max){
			*detail = space;
			space = 0;
		}
		goto checkframe;
	case Ocallregs: case Ocall: case Otailcall:
		if(in->op == Ocallregs && in->d == 1 && !retry){
			*detail = accesscall(e, in, curregs(e), remaining);
			if(*detail){
				setpc(e, curpc(e)+1);
				return PrepFused;
			}
		}
		tail = in->op == Otailcall;
		k = &e->module->konst[tail ? in->a : in->b];
		idx = k->call.index;
		if(idx < 0){ why = "bad_function"; break; }
	checkframe:
		active = 1;
		if(!tail && e->nframe >= e->maxframe){ why = "system_limit"; break; }
		newsp = (uvlong)(tail ? e->fp : e->sp) + NvFramehdr + e->module->func[idx].nreg;
		if(stackcap(e->nstack, newsp, &cap) < 0){ why = "system_limit"; break; }
		charge = cap-e->nstack;
		break;
	case Orecvtake:
		active = 1;
		if(e->host == nil || e->host->recvtake == nil || e->host->recvneed == nil){
			why = "bad_process_context";
			break;
		}
		if(e->host->recvneed(e, &charge, err, nerr) < 0){
			if(err[0] == 0) snprint(err,nerr,"bad_state");
			return -1;
		}
		break;
	}
	if(why != nil){ snprint(err,nerr,"%s",why); return -1; }
	if(space != 0){ charge += space; active = 1; }
	if(!active)
		return 0;
	limit = h->maxwords == 0 ? ~0ULL : h->maxwords;
	fits = e->nstack <= limit && h->words <= limit-e->nstack && charge <= limit-e->nstack-h->words;
	fits = fits && h->cur != nil && space <= h->cur->cap-h->cur->top &&
		h->words <= h->cur->cap && charge <= h->cur->cap-h->words;
	if(fits && (!e->gcstress || retry == 1)){
		e->work.count += visits;
		return 0;
	}
	if(retry == 1){
		snprint(err,nerr,"system_limit");
		return -1;
	}
	/* On a retry the next grant may split the prologue. Reserve
	 * the argument tuple as well as the original stack charge. */
	if(in->op == Oapply || in->op == Otailapply)
		charge += *detail;
	e->gcneed = charge;
	e->gcpending = 1;
	return PrepCollect;
}

/* Every completed recur discards the same scratch slots, even when
 * a scheduler quantum ends exactly at the header. */
static void
loopback(NvFunc *f, NvTerm *r, vlong index)
{
	int j;

	r[f->loop.index] = ((NvTerm)index<<2) | NvTagint;
	r[0] = NvNil;
	for(j=f->loop.keep+1; j<f->nreg; j++)
		r[j] = NvNil;
}

/* Commit only complete iterations. Let normal dispatch perform either
 * exit test so its PC, result registers and charges are exact. */
static uvlong
searchrun(NvExec *e, NvFunc *f, NvTerm *r, uvlong budget)
{
	NvLoop *l;
	vlong i, first, limit, criterion;
	uvlong used, cost, count;
	int visits;

	l = &f->loop;
	if((r[l->index]&NvTagmask) != NvTagint || (r[l->limit]&NvTagmask) != NvTagint ||
	   (r[l->criterion]&NvTagmask) != NvTagint || r[l->step] != (1<<2 | NvTagint))
		return 0;
	i = first = (vlong)r[l->index] >> 2;
	limit = (vlong)r[l->limit] >> 2;
	criterion = (vlong)r[l->criterion] >> 2;
	/* Both forms can continue only while i*i fits a small integer.
	 * Its first out-of-range successor still squares safely in vlong. */
	if(i < 0 || i > 1518500249LL)
		return 0;
	cost = l->cost;
	if(l->kind == LoopDivisorSearch){
		if(i == 0)
			return 0;
		visits = e->work.count;
		used = 0;
		/* For an even divisor the remainder has the same low bit as limit.
		 * If that rules out a match, check two in-range divisors together. */
		if((limit ^ criterion) & 1){
			while(budget-used > 2*cost+1 && (i+1)*(i+1) <= limit &&
			      limit%(i|1) != criterion){
				i += 2;
				used += 2*cost;
				visits += 2;
				if(visits >= NvWorkunit){
					visits -= NvWorkunit;
						used++;
				}
			}
		}
		while(budget-used > cost && i*i <= limit && limit%i != criterion){
			i++;
			used += cost;
			if(++visits == NvWorkunit){
				visits = 0;
				used++;
			}
		}
		e->work.count = visits;
	}else{
		count = budget/cost;
		while(count > 0 && i <= limit && i*i < criterion){
			i++;
			count--;
		}
		used = (i-first)*cost;
	}
	if(used != 0)
		loopback(f, r, i);
	return used;
}

/* Start and finish at the loop header. An incomplete iteration stays
 * entirely in the ordinary interpreter, including its overflow/GC path. */
static uvlong
countedrun(NvFunc *f, NvTerm *r, uvlong budget)
{
	NvLoop *l;
	vlong i, n, acc, next, divisor, end, count, first;

	l = &f->loop;
	if((r[l->index]&NvTagmask) != NvTagint || (r[l->limit]&NvTagmask) != NvTagint ||
	   (r[l->acc]&NvTagmask) != NvTagint || r[l->step] != (1<<2 | NvTagint))
		return 0;
	first = i = (vlong)r[l->index] >> 2;
	n = (vlong)r[l->limit] >> 2;
	acc = (vlong)r[l->acc] >> 2;
	if(n == NvMaxsmall)
		n--;
	if(l->divisor){
		if((r[l->divisor]&NvTagmask) != NvTagint)
			return 0;
		divisor = (vlong)r[l->divisor] >> 2;
		if(divisor == 0 || i < -1518500249LL)
			return 0;
		if(n > 1518500249LL)
			n = 1518500249LL;
	}
	if(i > n)
		return 0;
	count = n-i+1;
	if((uvlong)count > budget/l->cost)
		count = budget/l->cost;
	end = i+count;
	if(l->divisor){
		for(; i<end; i++){
			next = acc + (i*i)%divisor;
			if(next > NvMaxsmall)
				break;
			acc = next;
		}
	}else{
		for(; i<end; i++){
			next = acc+i;
			if(next < NvMinsmall || next > NvMaxsmall)
				break;
			acc = next;
		}
	}
	if(i == first)
		return 0;
	r[l->acc] = ((NvTerm)acc<<2) | NvTagint;
	loopback(f, r, i);
	return (i-first)*l->cost;
}

#ifdef NVAVLJIT
/* Only for non-root returns. The caller may have moved since entry. */
static int
popresult(NvExec *e, ulong caller, NvTerm value)
{
	int dst;

	dst = e->stack[e->fp+NvFramedst];
	e->stack[caller+NvFramehdr+dst] = value;
	e->sp = e->fp;
	e->fp = caller;
	e->nframe--;
	return dst;
}

/* Use the real caller frame. It may have moved since the call, and
 * the current callee may have replaced itself with a tail call. */
static uvlong
afterreturn(NvExec *e, int dst, uvlong budget)
{
	int resume;
	uvlong used;

	used = nvloopafter(e, curfunc(e), curregs(e), curpc(e), dst, budget, &resume);
	if(used)
		setpc(e, resume);
	return used;
}

/* A compiled return has charged Oreturn, but only the executor pops
 * the frame. A negative resume tells the caller to drop its old window. */
static uvlong
loopstep(NvExec *e, NvFunc *f, NvInsn *in, NvTerm *r, uvlong budget, int *resume, int entering)
{
	uvlong used;
	ulong caller;
	int dst;

	used = nvlooprun(e, f, in, r, budget, resume, entering);
	if(*resume < 0){
		caller = e->stack[e->fp+NvFramecaller];
		dst = popresult(e, caller, r[1]);
		used += afterreturn(e, dst, budget-used);
	}
	return used;
}
#endif

/*
 * At a backedge, execute nonallocating instructions in this frame
 * with one local PC. Stop before the first instruction needing the general
 * executor. The JIT build can follow non-growing register calls and
 * plain returns. A compiled backedge can allocate or pop a frame,
 * ending this dispatch on a pop.
 * Every completed instruction still consumes its ordinary reduction.
 */
static uvlong
smallrun(NvExec *e, NvFunc *f, NvTerm *r, uvlong budget)
{
	NvInsn *in, *header;
	NvConst *k;
	NvTerm t;
	uvlong used;
	vlong a, b, v;
	int j;

	used = 0;
reenter:
#ifdef NVAVLJIT
	/* Both register calls and fused four-argument tails arrive here with
	 * the unpack complete. A miss leaves the live frame untouched. */
	if(Probe(e, f-e->module->func, JitTuple) && curpc(e) == f->applypc &&
	   used < budget && e->nframe > 1){
		uvlong charge;

		charge = nvloopconstruct(e, f, budget-used, &t);
		if(charge){
			j = popresult(e, e->stack[e->fp+NvFramecaller], t);
			used += charge;
			if(used < budget && Probe(e, e->stack[e->fp+NvFramefunc], JitAfterReturn))
				used += afterreturn(e, j, budget-used);
			if(used == budget || e->loopresume)
				return used;
			f = curfunc(e);
			r = curregs(e);
			goto reenter;
		}
	}
#endif
	in = f->insn + curpc(e);
	header = e->countedloops && f->loop.cost ? f->insn+f->loop.pc : nil;
	if(in == header){
	batch:
		if(used == budget)
			goto done;
		if(f->loop.kind == LoopAccumulate)
			used += countedrun(f, r, budget-used);
		else
			used += searchrun(e, f, r, budget-used);
	}
	for(; used < budget; used++){
		switch(in->op){
		case Otuple:
			if(in->c != 4 || e->gcretry || !tailregs4(e, f, in, r, budget-used))
				goto done;
			used += Tail4cost;
			f = curfunc(e);
			goto reenter;
		case Ocallregs:
			if(in->d == 1 && !e->gcretry){
				j = accesscall(e, in, r, budget-used);
				if(j){
					used += j-1;
					break;
				}
			}
#ifndef NVAVLJIT
			goto done;
#else
			{
				int fn;
				ulong caller;

				/* Only the zero-charge case of prepare: the whole frame
				 * fits, there is no heap pressure and no retry or limit
				 * to handle. Fall through to general dispatch otherwise.
				 * A verified callregs target has an exact unpack prologue. */
				fn = e->module->konst[in->b].call.index;
				if(!e->countedloops || fn < 0 || Probe(e, fn, JitTryCall | JitTryEntry | JitRebuild) ||
				   e->gcstress || e->gcretry || e->heap.maxwords ||
				   e->nframe >= e->maxframe || !e->heap.cur ||
				   e->heap.words > e->heap.cur->cap ||
				   NvFramehdr+e->module->func[fn].nreg > e->nstack-e->sp)
					goto done;
				caller = e->fp;
				if(pushframe(e, fn, NvNil, caller, in->a) < 0)
					goto done;
				e->stack[caller+NvFramepc] = in-f->insn+1;
				e->nframe++;
				/* No growth, so the caller's register window is still valid. */
				memmove(curregs(e)+1, r+in->c, in->d*sizeof(NvTerm));
				setpc(e, in->d+1);
				used++;
				f = curfunc(e);
				r = curregs(e);
				goto reenter;
			}
		case Oreturn:
			{
				ulong caller;

				/* A plain return cannot allocate. Keep root completion
				 * and any possible native continuation in run(). */
				caller = e->stack[e->fp+NvFramecaller];
				if(caller == NvNoframe || Probe(e, e->stack[caller+NvFramefunc], JitAfterReturn))
					goto done;
				popresult(e, caller, r[in->a]);
				used++;
				if(used == budget)
					return used; /* caller PC was saved by the call */
				f = curfunc(e);
				r = curregs(e);
				goto reenter;
			}
		case Otestint:
			if((r[in->a]&NvTagmask) != NvTagint)
				goto done;
			if(((vlong)r[in->a]>>2) != e->module->konst[in->b].ival){
				in = f->insn+in->c;
				continue;
			}
			break;
		case Olistnil:
			{
				uvlong charge;

				charge = nvlooppair(e, f, &in, r, budget-used);
				if(!charge)
					goto done;
				used += charge-1;
				if(in == nil)
					return used+1;
				continue;
			}
#endif
		case Oloadk:
			k = &e->module->konst[in->b];
			if(k->kind != Kint || k->ival < NvMinsmall || k->ival > NvMaxsmall)
				goto done;
			r[in->a] = ((NvTerm)k->ival << 2) | NvTagint;
			break;
		case Omove:
			r[in->a] = r[in->b];
			break;
		case Otestarity:
#ifdef NVAVLJIT
			/* Let the opt-in executor offer its lookup site first. */
			if(in-f->insn == 6) goto done;
#endif
			t = r[in->a];
			if(!NvBoxed(t) || NvHdrkind(NvBoxptr(t)[0]) != Btuple ||
			   NvHdrlen(NvBoxptr(t)[0]) != in->b){
				in = f->insn+in->c;
				continue;
			}
			break;
		case Otestlist:
#ifdef NVNATIVE
			if(f->loop.kind == LoopNative && in == f->insn+f->loop.pc) goto done;
#endif
			t = r[in->a];
			if(!NvBoxed(t) || NvHdrkind(NvBoxptr(t)[0]) != Blist ||
			   NvHdrlen(NvBoxptr(t)[0]) != in->b){
				in = f->insn+in->c;
				continue;
			}
			break;
		case Ogetelem:
			t = r[in->b];
			if(!NvBoxed(t) || NvHdrkind(NvBoxptr(t)[0]) != Btuple ||
			   in->c >= NvHdrlen(NvBoxptr(t)[0])) goto done;
			r[in->a] = NvBoxptr(t)[1+in->c];
			break;
		case Olistget:
			t = r[in->b];
			if(!NvBoxed(t) || NvHdrkind(NvBoxptr(t)[0]) != Blist ||
			   NvHdrlen(NvBoxptr(t)[0]) != 2) goto done;
			r[in->a] = NvBoxptr(t)[1+in->c];
			break;
		case Oadd: case Osub: case Omul: case Odiv: case Orem:
		case Olt: case Ole: case Ogt: case Oge:
			if((r[in->b] & NvTagmask) != NvTagint || (r[in->c] & NvTagmask) != NvTagint)
				goto done;
			a = (vlong)r[in->b] >> 2;
			b = (vlong)r[in->c] >> 2;
			switch(in->op){
			case Olt: r[in->a] = a < b ? cachedtrue : cachedfalse; goto next;
			case Ole: r[in->a] = a <= b ? cachedtrue : cachedfalse; goto next;
			case Ogt: r[in->a] = a > b ? cachedtrue : cachedfalse; goto next;
			case Oge: r[in->a] = a >= b ? cachedtrue : cachedfalse; goto next;
			case Oadd: v = a+b; break;
			case Osub: v = a-b; break;
			case Omul:
				/* Keep the cheap 32-bit case. On overflow or a boxed
				 * result, retry this instruction before charging it. */
				if(a == (int)a && b == (int)b)
					v = a*b;
				else{
					/* Taking &v makes 7c spill the other arithmetic results. */
					vlong product;

					if(mulok(a, b, &product) < 0)
						goto done;
					v = product;
				}
				break;
			case Odiv: case Orem:
				if(b == 0) goto done;
				v = in->op == Odiv ? a/b : a%b;
				break;
			default: goto done;
			}
			if(v < NvMinsmall || v > NvMaxsmall) goto done;
			r[in->a] = ((NvTerm)v << 2) | NvTagint;
			break;
		case Oguardeq: case Oguardne:
		case Otesteq:
			if((r[in->a] & NvTagmask) != NvTagint || (r[in->b] & NvTagmask) != NvTagint)
				goto done;
			/* Two immediate integers require exactly one term visit. */
			if(++e->work.count == NvWorkunit){
				e->work.count = 0;
				used++;
			}
			if((r[in->a] == r[in->b]) == (in->op == Oguardne)){
				in = f->insn + in->c;
				continue;
			}
			break;
		case Oguardlt: case Otestlt:
			a = r[in->a]; b = r[in->b];
			j = a < b;
			goto orderbranch;
		case Oguardle: case Otestle:
			a = r[in->a]; b = r[in->b];
			j = a <= b;
			goto orderbranch;
		case Oguardgt: case Otestgt:
			a = r[in->a]; b = r[in->b];
			j = a > b;
			goto orderbranch;
		case Oguardge: case Otestge:
			a = r[in->a]; b = r[in->b];
			j = a >= b;
		orderbranch:
			/* Signed tagged integers preserve signed integer order. */
			if((a & NvTagmask) != NvTagint || (b & NvTagmask) != NvTagint ||
			   budget-used < 2)
				goto done;
			used++;
			if(j) goto next;
			in = f->insn + in->c;
			continue;
		case Otestatom:
			k = &e->module->konst[in->b];
			if(k->atom == NvNil) goto done;
			if(r[in->a] != k->atom){
				in = f->insn + in->c;
				continue;
			}
			break;
		case Ojump:
			in = f->insn + in->a;
			continue;
		case Orecur:
#ifdef NVAVLJIT
			if(Probe(e, f-e->module->func, JitLiveCall) && nvloopready(e, f, in))
				goto done;
#endif
			r[0] = NvNil;
			for(j = 1+in->b; j < f->nreg; j++)
				r[j] = NvNil;
#ifdef NVAVLJIT
			if(Probe(e, f-e->module->func, JitTryLoop)){
				int resume;

				used += loopstep(e, f, in, r, budget-used-1, &resume, 0);
				if(resume < 0 || r != curregs(e))
					return used+1; /* return or newly materialized child */
				if(e->loopresume){
					/* A direct child may now be the active frame. */
					setpc(e, resume);
					return used+1;
				}
				in = f->insn + resume;
			}else
#endif
				in = f->insn + in->a;
			/* Frame entry can reach a verified loop from its preheader. */
			if(in == header){
				used++; /* charge recur before offering the remaining quantum */
				goto batch;
			}
			continue;
		default:
			goto done;
		}
next:
		in++;
	}
done:
	setpc(e, in-f->insn);
	return used;
}

#ifdef NVAVLJIT
/* prepare checked the outer call. The JIT reserved capacity for the
 * whole chain before entry, so materialization cannot grow the stack. */
static uvlong
compiledcall(NvExec *e, NvInsn *in, NvTerm *r, ulong pc, uvlong budget)
{
	NvJitCall state;
	NvJitFrame *frame;
	NvTerm *dst;
	uvlong charge;
	int depth, i, j, live;
	ulong caller;

	live = in->op == Orecur;
	charge = nvloopcall(e, in, r+(live ? 1 : in->c), budget, &state);
	if(charge == 0)
		return 0;
	if(!live)
		setpc(e, pc+1);
	depth = state.r[1][0];
	if(depth == 0){
		if(live){
			caller = e->stack[e->fp+NvFramecaller];
			popresult(e, caller, state.r[0][1]);
		}else
			r[in->a] = state.r[0][1];
		return charge;
	}
	for(i = 0; i < depth; i++){
		frame = &state.map[i];
		if(!live || i != 0){
			if(pushframe(e, frame->fn, NvNil, e->fp, i == 0 ? in->a : frame->dst) < 0)
				sysfatal("JIT stack reservation");
			e->nframe++;
		}
		dst = curregs(e);
		if(i+1 == depth){
			memmove(dst+1, state.r[i]+1, frame->arity*sizeof *dst);
			setpc(e, frame->arity+1);
		}else{
			for(j = 1; j < JitRegs; j++)
				if(frame->live & (1<<j))
					dst[j] = state.r[i][j];
			setpc(e, frame->pc);
		}
	}
	return charge;
}
#endif

/* No instruction keeps a pointer to executable memory in a term. The
 * generation separates REPL loads. Each module has at most 65535 entries. */
static NvTerm
makeclosure(NvExec *e, int idx, NvTerm *env, int n)
{
	NvTerm *p;

	p = nvheapalloc(&e->heap, 2+n);
	if(p == nil) return NvNil;
	p[0] = NvHdr(Bfun, 1+n);
	p[1] = nvint(nil, ((vlong)e->module->generation << 16) | idx);
	if(n) memmove(p+2, env, n*sizeof *p);
	return (NvTerm)(uintptr)p;
}

/* A lifted clause has the free variables first, then the user patterns. */
static NvTerm
applyargs(NvExec *e, NvTerm fun, NvTerm *args, int n)
{
	NvTerm *p;
	int env;

	env = nvtuplelen(fun)-1;
	p = nvheapalloc(&e->heap, 1+env+n);
	if(p == nil) return NvNil;
	p[0] = NvHdr(Btuple, env+n);
	if(env) memmove(p+1, nvtupleelems(fun)+1, env*sizeof *p);
	if(n) memmove(p+1+env, args, n*sizeof *p);
	return (NvTerm)(uintptr)p;
}

/* No allocation or collection between the argument moves. The closure
 * lives on the heap, but even an in-place tail call may move the stack.
 * Move the overlapping actuals before installing captures or clearing r0. */
static int
applyregs(NvExec *e, NvInsn *in, int fn, int entry, ulong pc)
{
	NvTerm t, *src, *dst;
	ulong caller, top;
	int tail, count, env, i;

	tail = in->op == Otailapply;
	caller = e->fp;
	t = curregs(e)[tail ? in->a : in->b];
	count = tail ? in->c : in->d;
	env = entry-1-count;
	if(tail){
		top = caller+NvFramehdr+e->module->func[fn].nreg;
		if(growstack(e, top) < 0)
			return -1;
		e->sp = top;
		e->stack[caller+NvFramefunc] = fn;
	}else{
		if(pushframe(e, fn, NvNil, caller, in->a) < 0)
			return -1;
		e->stack[caller+NvFramepc] = pc+1;
		e->nframe++;
	}
	src = e->stack+caller+NvFramehdr+(tail ? in->b : in->c);
	dst = curregs(e);
	if(count)
		memmove(dst+1+env, src, count*sizeof *dst);
	if(env)
		memmove(dst+1, NvBoxptr(t)+2, env*sizeof *dst);
	if(tail){
		dst[0] = NvNil;
		for(i = entry; i < e->module->func[fn].nreg; i++)
			dst[i] = NvNil;
	}
	setpc(e, entry);
	return 0;
}

static int
run(NvExec *e, uvlong quantum, uvlong used)
{
	NvFunc *func, *target;
	NvTerm *frame, *regs, *r;
	NvInsn *insn;
	NvConst *k;
	NvTerm v, arg, bsubj;
	NvFrag *frag;
	char hosterr[128];
	char scratch[8];
	uvlong blen;
	vlong ir, bval, bsizev;
	uchar *bbytes;
	ulong pc, callerfp, newsp;
	double x;
	int detail; /* float flag, verified apply entry PC or accessor cost */
	int j, truth, eq, rc, found, targetidx, dstreg, bw, bflags;

	if(e->state != NvYield) return e->state;
	if(e->gcpending) return NvCollect;
	used += e->branchpending;
	e->reductions += e->branchpending;
	e->branchpending = 0;
	while(used < quantum){
		/* A call may grow the stack. Reload the active frame every iteration. */
		frame = e->stack + e->fp;
		func = &e->module->func[(int)frame[NvFramefunc]];
		regs = frame + NvFramehdr;
		pc = (ulong)frame[NvFramepc];
		insn = &func->insn[pc];
		hosterr[0] = 0;
		rc = prepare(e, insn, quantum-used, &ir, &detail, hosterr, sizeof hosterr);
		if(rc > 0){
			if(rc == PrepCollect) return NvCollect;
			if(rc == PrepFused){
				used += detail;
				e->reductions += detail;
				goto framechanged;
			}
			used += 3;
			e->reductions += 3;
			if(rc == PrepCompareLimit) return fault(e,"system_limit");
			goto chargework;
		}
		if(e->traceon && e->trace != nil)
			Bprint(e->trace, "%llud %s:%d %s\n", e->reductions, func->name, (int)pc, nvopname(insn->op));
		used++; e->reductions++;
		if(rc < 0)
			return fault(e, hosterr);
		switch(insn->op){
		case Oloadk:
			k = &e->module->konst[insn->b];
			if(k->kind == Kfloat){
				v = nvfloatbits(&e->heap,k->ival);
				if(v == NvNil) return fault(e, nvheapexhausted(&e->heap) ? "system_limit" : "out_of_memory");
			}else if(k->kind == Kint){
				v = nvint(&e->heap, k->ival);
				if(v == NvNil) return fault(e, nvheapexhausted(&e->heap) ? "system_limit" : "out_of_memory");
			}else if(k->kind == Katom){
				/* D062/D090: interned by nvexecinternmodule before any run;
				 * an interpreter path never writes the shared table. */
				v = (NvTerm)k->atom;
				if(v == NvNil) return fault(e,"bad_constant");
			}else{
				return fault(e,"bad_constant");
			}
			regs[insn->a] = v; setpc(e, pc+1); break;
		case Omove:
			regs[insn->a] = regs[insn->b]; setpc(e, pc+1); break;
		case Olistnil: case Ocons:
			v = insn->op == Olistnil ? nvlist(&e->heap,NvNil,NvNil) :
				nvlist(&e->heap,regs[insn->b],regs[insn->c]);
			if(v == NvNil) return fault(e, nvheapexhausted(&e->heap) ? "system_limit" : "out_of_memory");
			regs[insn->a] = v; setpc(e, pc+1); break;
		case Otestlist:
#ifdef NVNATIVE
			if(e->countedloops && func->loop.kind == LoopNative && pc == func->loop.pc){
				uvlong charged, nextcost;

				charged = nvnativerun(e, func, regs, quantum - used + 1, &nextcost);
				if(nextcost != 0 && nextcost <= quantum){
					/* The next iteration fits a fresh slice. Leave its header
					 * untouched and replace the speculative header charge with
					 * just the cost of iterations that actually committed. */
					e->reductions--;
					e->reductions += charged;
					return NvYield;
				}
				if(charged != 0){
					used += charged - 1;
					e->reductions += charged - 1;
					break;
				}
			}
#endif
			v = regs[insn->a];
			setpc(e, nvtermkind(v) == Vlist && nvtuplelen(v) == insn->b ? pc+1 : insn->c);
			break;
		case Olistget:
			v = regs[insn->b];
			if(nvtermkind(v) != Vlist || nvtuplelen(v) != 2) return fault(e,"bad_list");
			regs[insn->a] = nvtupleelem(v, insn->c);
			setpc(e, pc+1); break;
		case Otuple:
			/* D061: no depth check here any more -- copy/equal/print own it. */
			v = nvtuple(&e->heap, regs+insn->b, insn->c);
			if(v == NvNil) return fault(e, nvheapexhausted(&e->heap) ? "system_limit" : "out_of_memory");
			regs[insn->a] = v; setpc(e, pc+1); break;
		case Ojump:
			setpc(e, insn->a);
			if((ulong)insn->a > pc) break;
			goto fastdispatch;
		case Oclosure:
			v = makeclosure(e, e->module->konst[insn->b].call.index, regs+insn->c, insn->d);
			if(v == NvNil) return fault(e, nvheapexhausted(&e->heap) ? "system_limit" : "out_of_memory");
			regs[insn->a] = v;
			setpc(e, pc+1);
			break;
		case Oapply: case Otailapply:
			targetidx = ir;
			if(detail){
				if(applyregs(e, insn, targetidx, detail, pc) < 0)
					return fault(e, e->heap.exhausted ? "system_limit" : "out_of_memory");
				used += detail;
				e->reductions += detail;
				goto framechanged;
			}
			arg = insn->op == Oapply ?
				applyargs(e, regs[insn->b], regs+insn->c, insn->d) :
				applyargs(e, regs[insn->a], regs+insn->b, insn->c);
			if(arg == NvNil) return fault(e, nvheapexhausted(&e->heap) ? "system_limit" : "out_of_memory");
			if(insn->op == Otailapply) goto replaceframe;
			callerfp = e->fp;
			rc = pushframe(e, targetidx, arg, callerfp, insn->a);
			goto called;
		case Ocall:
			/* prepare has checked the target, frame limit and stack charge. */
			callerfp = e->fp;
			rc = pushframe(e, e->module->konst[insn->b].call.index,
				regs[insn->c], callerfp, insn->a);
			goto called;
		case Ocallregs:
#ifdef NVAVLJIT
			if(Probe(e, e->module->konst[insn->b].call.index, JitTryCall)){
				uvlong charge;

				charge = compiledcall(e, insn, regs, pc, quantum-used);
				if(charge){
					used += charge;
					e->reductions += charge;
					goto framechanged;
				}
			}
#endif
			callerfp = e->fp;
			rc = pushframe(e, e->module->konst[insn->b].call.index,
				NvNil, callerfp, insn->a);
			if(rc == 0){
				/* pushframe can relocate both frames. */
				memmove(curregs(e)+1, e->stack+callerfp+NvFramehdr+insn->c,
					insn->d*sizeof(NvTerm));
				setpc(e, insn->d+1);
			}
		called:
			if(rc < 0) return fault(e, e->heap.exhausted ? "system_limit" : "out_of_memory");
			e->stack[callerfp+NvFramepc] = pc+1;
			e->nframe++;
			if(insn->op == Ocallregs){
#ifdef NVAVLJIT
				NvInsn *entry;
				int resume;
				uvlong charge;

				entry = Probe(e, e->stack[e->fp+NvFramefunc], JitTryEntry) ?
					nvloopentry(e, curfunc(e), insn->d) : nil;
				if(entry == nil && used < quantum &&
				   Probe(e, e->stack[e->fp+NvFramefunc], JitRebuild)){
					charge = nvrebuildenter(e, quantum-used);
					used += charge;
					e->reductions += charge;
				}
				if(entry != nil && used < quantum){
					charge = loopstep(e, curfunc(e), entry, curregs(e), quantum-used, &resume, 1);
					if(resume >= 0)
						setpc(e, resume);
					used += charge;
					e->reductions += charge;
					if(e->loopresume)
						return NvYield;
				}
#endif
				goto framechanged;
			}
			break;
		case Orecur:
			/* Retain the next iteration's arguments and any immediate loop constants. */
			regs[0] = NvNil;
			for(j = 1+insn->b; j < func->nreg; j++)
				regs[j] = NvNil;
			setpc(e, insn->a);
#ifdef NVAVLJIT
			if(Probe(e, func-e->module->func, JitTryLoop | JitLiveCall)){
				uvlong charge;
				int resume;

				if(nvloopready(e, func, insn)){
					charge = compiledcall(e, insn, regs, pc, quantum-used);
					used += charge;
					e->reductions += charge;
					goto framechanged;
				}
				charge = loopstep(e, func, insn, regs, quantum-used, &resume, 0);
				if(resume >= 0)
					setpc(e, resume);
				used += charge;
				e->reductions += charge;
				if(e->loopresume)
					return NvYield;
				if(resume < 0 || regs != curregs(e))
					goto framechanged;
			}
#endif
		fastdispatch:
			if(used < quantum && !e->traceon && e->work.count < NvWorkunit){
				uvlong executed;

				executed = smallrun(e, func, regs, quantum-used);
				used += executed;
				e->reductions += executed;
#ifdef NVAVLJIT
				if(e->loopresume)
					return NvYield;
#endif
			}
			break;
		case Otailcall:
			/* D065/D047: overwrite the current frame in place; nframe unchanged. */
			k = &e->module->konst[insn->a];
			targetidx = k->call.index;
			if(targetidx < 0) return fault(e,"bad_function");
			arg = regs[insn->b];
		replaceframe:
			target = &e->module->func[targetidx];
			newsp = e->fp + NvFramehdr + target->nreg;
			if(growstack(e, newsp) < 0) return fault(e,"out_of_memory");
			e->stack[e->fp+NvFramefunc] = (NvTerm)targetidx;
			e->stack[e->fp+NvFramepc] = 0;
			e->sp = newsp;
			r = e->stack + e->fp + NvFramehdr;
			for(j = 0; j < target->nreg; j++)
				r[j] = NvNil;
			r[0] = arg;
#ifdef NVAVLJIT
			{
				NvInsn *entry;
				int resume, n;
				uvlong charge;

				entry = nvlooptail(e, target, arg, quantum-used);
				if(entry != nil){
					n = entry->b;
					memmove(r+1, NvBoxptr(arg)+1, n*sizeof *r);
					used += n+1;
					e->reductions += n+1;
					charge = loopstep(e, target, entry, r, quantum-used, &resume, 2);
					if(resume >= 0){
						if(charge)
							r[0] = NvNil;
						setpc(e, resume);
					}
					used += charge;
					e->reductions += charge;
					if(e->loopresume)
						return NvYield;
					goto framechanged;
				}
			}
#endif
			break;
		case Oreturn:
			callerfp = (ulong)e->stack[e->fp+NvFramecaller];
			if(callerfp == NvNoframe){
				rc = nvfragcopyw(regs[insn->a], ~0ULL, &e->work, &e->result);
				if(rc == NvTermlimit) return fault(e,"system_limit");
				if(rc < 0) return fault(e,"out_of_memory");
				e->state = NvDone;
				e->fp = NvNoframe;
				e->sp = 0;
				return NvDone;
			}
			dstreg = (int)e->stack[e->fp+NvFramedst];
			e->stack[callerfp+NvFramehdr+dstreg] = regs[insn->a];
			e->sp = e->fp;
			e->fp = callerfp;
			e->nframe--;
#ifdef NVAVLJIT
			if(Probe(e, e->stack[callerfp+NvFramefunc], JitAfterReturn)){
				uvlong charge;

				charge = afterreturn(e, dstreg, quantum-used);
				used += charge;
				e->reductions += charge;
				if(e->loopresume)
					return NvYield;
			}
#endif
		framechanged:
			/* Stack growth or a pop invalidates the previous register window. */
			func = curfunc(e);
			regs = curregs(e);
			goto fastdispatch;
		case Otestatom:
			k = &e->module->konst[insn->b];
			if(k->atom == NvNil) return fault(e,"bad_constant");	/* D090: see Oloadk */
			setpc(e, regs[insn->a] == (NvTerm)k->atom ? pc+1 : insn->c); break;
		case Otestfloat:
			k = &e->module->konst[insn->b];
			memmove(&x,&k->ival,sizeof x);
			setpc(e,nvtermkind(regs[insn->a])==Vfloat && nvtermfloat(regs[insn->a])==x ? pc+1 : insn->c);
			break;
		case Otestint:
			k = &e->module->konst[insn->b];
			setpc(e, nvtermkind(regs[insn->a]) == Vint && nvtermint(regs[insn->a]) == k->ival ? pc+1 : insn->c); break;
		case Ohput: case Ohget: case Ohremove: case Ohslot:
			regs[insn->a] = (NvTerm)ir;
			setpc(e, pc+1);
			break;
		case Otermcmp:
			eq = nvtermcomparew(regs[insn->b], regs[insn->c], &e->work);
			if(eq == NvTermlimit) return fault(e,"system_limit");
			regs[insn->a] = nvint(nil, eq);
			setpc(e, pc+1); break;
		case Oeqpair:
			eq = eqpair(e, insn, regs[insn->a]);
			if(eq < 0) return fault(e,"system_limit");
			regs[insn->a] = eq ? cachedtrue : cachedfalse;
			setpc(e, pc+1); break;
		case Oguardeq: case Oguardne:
		case Otesteq:
			/* D080: visits are charged below; over the ceiling is system_limit. */
			eq = nvtermequalw(regs[insn->a], regs[insn->b], &e->work);
			if(eq < 0 && insn->op == Otesteq) return fault(e,"system_limit");
			setpc(e, eq == (insn->op != Oguardne) ? pc+1 : insn->c); break;
		case Otestarity:
#ifdef NVAVLJIT
			if(pc == 6){
				uvlong n;

				n = nvavlwalk(e, func, regs, quantum-used+1);
				if(n != 0){
					setpc(e, 3);
					used += n-1;
					e->reductions += n-1;
					break;
				}
			}
#endif
			setpc(e, nvtermkind(regs[insn->a]) == Vtuple && nvtuplelen(regs[insn->a]) == insn->b ? pc+1 : insn->c); break;
		case Ogetelem:
			if(nvtermkind(regs[insn->b]) != Vtuple) return fault(e,"bad_tuple");
			if(insn->c >= nvtuplelen(regs[insn->b])) return fault(e,"bad_element");
			regs[insn->a] = nvtupleelem(regs[insn->b], insn->c);
			setpc(e, pc+1); break;
		case Oadd: case Osub: case Omul: case Odiv: case Orem:
		case Ofloatbits: case Obitsfloat:
			/* The preflight computed and reserved this dispatch's result. */
			if(detail)
				v = nvfloatbits(&e->heap,ir);
			else
				v = nvint(&e->heap,ir);
			if(v == NvNil) return fault(e, nvheapexhausted(&e->heap) ? "system_limit" : "out_of_memory");
			regs[insn->a] = v;
			setpc(e, pc+1); break;
		case Olt: case Ole: case Ogt: case Oge:
			truth = ordertruth(insn->op, regs[insn->b], regs[insn->c]);
			if(truth < 0) return fault(e,"badarith");
			if(boolatom(truth, &v) < 0) return fault(e,"bad_constant");
			regs[insn->a] = v;
			setpc(e, pc+1); break;
		case Oguardlt: case Oguardle: case Oguardgt: case Oguardge:
			truth = ordertruth(Olt + (insn->op-Oguardlt), regs[insn->a], regs[insn->b]);
			if(truth < 0){
				setpc(e, insn->c);
				break;
			}
			goto orderresult;
		case Otestlt: case Otestle: case Otestgt: case Otestge:
			truth = ordertruth(Olt + (insn->op-Otestlt), regs[insn->a], regs[insn->b]);
			if(truth < 0) return fault(e,"badarith");
		orderresult:
			setpc(e, truth ? pc+1 : insn->c);
			if(used == quantum)
				e->branchpending = 1;
			else{
				used++;
				e->reductions++;
			}
			break;
		case Ofail:
			k = &e->module->konst[insn->a];
			return fault(e, k->kind == Katom ? k->text : "explicit_fail");
		case Oself:
			if(e->host == nil || e->host->self == nil) return fault(e,"bad_process_context");
			hosterr[0] = 0;
			if(e->host->self(e, &v, hosterr, sizeof hosterr) < 0) return fault(e, hosterr[0] ? hosterr : "system_limit");
			regs[insn->a] = v; setpc(e, pc+1); break;
		case Omakeref:
			if(e->host == nil || e->host->makeref == nil) return fault(e,"bad_process_context");
			hosterr[0] = 0;
			if(e->host->makeref(e, &v, hosterr, sizeof hosterr) < 0) return fault(e, hosterr[0] ? hosterr : "system_limit");
			regs[insn->a] = v; setpc(e, pc+1); break;
		case Oarmdeadline:
			if(e->host == nil || e->host->armdeadline == nil) return fault(e,"bad_process_context");
			if(e->host->armdeadline(e, regs[insn->b], &v, hosterr, sizeof hosterr) < 0)
				return fault(e,hosterr[0] ? hosterr : "bad_state");
			regs[insn->a] = v; setpc(e,pc+1); break;
		case Ocleardeadline:
			if(e->host == nil || e->host->cleardeadline == nil) return fault(e,"bad_process_context");
			found = e->host->cleardeadline(e, regs[insn->b], hosterr, sizeof hosterr);
			if(found < 0) return fault(e,hosterr[0] ? hosterr : "bad_state");
			if(boolatom(found != 0, &v) < 0) return fault(e,"bad_constant");
			regs[insn->a] = v; setpc(e,pc+1); break;
		case Odemonitor:
			if(e->host == nil || e->host->demonitor == nil) return fault(e,"bad_process_context");
			found = e->host->demonitor(e, regs[insn->b], hosterr, sizeof hosterr);
			if(found < 0) return fault(e,hosterr[0] ? hosterr : "bad_state");
			if(boolatom(found != 0, &v) < 0) return fault(e,"bad_constant");
			regs[insn->a] = v; setpc(e,pc+1); break;
		case Omonitor:
			if(e->host == nil || e->host->monitor == nil) return fault(e,"bad_process_context");
			if(e->host->monitor(e, regs[insn->b], &v, hosterr, sizeof hosterr) < 0)
				return fault(e, hosterr[0] ? hosterr : "system_limit");
			regs[insn->a] = v; setpc(e,pc+1); break;
		case Osend:
			/* D061: reg[a] is a word copy of reg[c]; no value is copied on this side. */
			if(e->host == nil || e->host->send == nil) return fault(e,"bad_process_context");
			hosterr[0] = 0;
			if(e->host->send(e, regs[insn->b], regs[insn->c], hosterr, sizeof hosterr) < 0) return fault(e, hosterr[0] ? hosterr : "system_limit");
			regs[insn->a] = regs[insn->c]; setpc(e, pc+1); break;
		case Ospawnmonitor:
			if(e->host == nil || e->host->spawnmonitor == nil) return fault(e,"bad_process_context");
			k = &e->module->konst[insn->b];
			if(e->host->spawnmonitor(e,k->text,regs[insn->c],&v,hosterr,sizeof hosterr) < 0)
				return fault(e,hosterr[0] ? hosterr : "system_limit");
			regs[insn->a] = v; setpc(e,pc+1); break;
		case Ospawn:
			if(e->host == nil || e->host->spawn == nil) return fault(e,"bad_process_context");
			k = &e->module->konst[insn->b]; hosterr[0] = 0;
			if(e->host->spawn(e, k->text, regs[insn->c], &v, hosterr, sizeof hosterr) < 0) return fault(e, hosterr[0] ? hosterr : "system_limit");
			regs[insn->a] = v; setpc(e, pc+1); break;
		case Orecvbegin: case Orecvnext:
			if(e->host == nil || (insn->op == Orecvbegin ? e->host->recvbegin == nil : e->host->recvnext == nil))
				return fault(e,"bad_process_context");
			hosterr[0] = 0;
			found = insn->op == Orecvbegin ? e->host->recvbegin(e, &v, hosterr, sizeof hosterr)
			                               : e->host->recvnext(e, &v, hosterr, sizeof hosterr);
			if(found < 0) return fault(e, hosterr[0] ? hosterr : "system_limit");
			if(found == 0){
				if(fixedatom(&cachedundefined, &v) < 0) return fault(e,"bad_constant");
			}
			regs[insn->a] = v;
			if(boolatom(found != 0, &v) < 0) return fault(e,"bad_constant");
			regs[insn->b] = v;
			setpc(e, pc+1); break;
		case Orecvtake:
			if(e->host == nil || e->host->recvtake == nil) return fault(e,"bad_process_context");
			hosterr[0] = 0; frag = nil;
			if(e->host->recvtake(e, &frag, hosterr, sizeof hosterr) < 0) return fault(e, hosterr[0] ? hosterr : "bad_state");
			if(frag != nil && nvheapadopt(&e->heap, frag) < 0){
				nvfragfree(frag);
				return fault(e,"system_limit");
			}
			setpc(e, pc+1); break;
		case Orecvwait:
			if(e->host == nil || e->host->recvwait == nil) return fault(e,"bad_process_context");
			hosterr[0] = 0;
			if(e->host->recvwait(e, hosterr, sizeof hosterr) < 0) return fault(e, hosterr[0] ? hosterr : "bad_state");
			setpc(e, insn->a); return NvYield;
		case Orecvdeadline:
			if(e->host == nil || e->host->recvdeadline == nil) return fault(e,"bad_process_context");
			hosterr[0] = 0;
			if(e->host->recvdeadline(e, regs[insn->a], hosterr, sizeof hosterr) < 0) return fault(e, hosterr[0] ? hosterr : "bad_timeout");
			setpc(e, pc+1); break;
		case Orecvwaitdeadline:
			if(e->host == nil || e->host->recvwaitdeadline == nil) return fault(e,"bad_process_context");
			hosterr[0] = 0;
			found = e->host->recvwaitdeadline(e, hosterr, sizeof hosterr);
			if(found < 0) return fault(e, hosterr[0] ? hosterr : "bad_state");
			if(found == 0){ setpc(e, insn->a); return NvYield; }
			setpc(e, pc+1); break;
		case Oexit:
			rc = nvfragcopyw(regs[insn->a], ~0ULL, &e->work, &e->exitreason);
			if(rc == NvTermlimit) return fault(e,"system_limit");
			if(rc < 0) return fault(e,"out_of_memory");
			e->state = NvExit; return NvExit;
		case Oprint: case Oeprint:
			if(e->host == nil || (insn->op == Oprint ? e->host->print == nil : e->host->eprint == nil))
				return fault(e,"bad_process_context");
			hosterr[0] = 0;
			found = insn->op == Oprint ? e->host->print(e, regs[insn->b], hosterr, sizeof hosterr)
			                           : e->host->eprint(e, regs[insn->b], hosterr, sizeof hosterr);
			if(found < 0) return fault(e, hosterr[0] ? hosterr : "io_error");
			if(fixedatom(&cachedok, &v) < 0) return fault(e,"bad_constant");
			regs[insn->a] = v; setpc(e, pc+1); break;
		case Onop:
			setpc(e, pc+1); break;
		case Oguard:
			e->guardfail = insn->a; setpc(e, pc+1); break;
		case Oguardend:
			e->guardfail = -1; setpc(e, pc+1); break;
		case Oistype:
			if(boolatom(nvtermkind(regs[insn->b]) == insn->c, &v) < 0) return fault(e,"bad_constant");
			regs[insn->a] = v; setpc(e, pc+1); break;
		case Obinjoin:
			v = nvbin(&e->heap, nil, ir);
			if(v == NvNil) return fault(e, nvheapexhausted(&e->heap) ? "system_limit" : "out_of_memory");
			bbytes = nvbinbytes(v);
			for(arg = regs[insn->b]; (nvtermkind(arg) == Vtuple || nvtermkind(arg) == Vlist) && nvtuplelen(arg) == 2; arg = nvtupleelem(arg, 1)){
				bsubj = nvtupleelem(arg, 0);
				blen = nvbinlen(bsubj);
				memmove(bbytes, nvbinbytes(bsubj), blen);
				bbytes += blen;
			}
			regs[insn->a] = v;
			setpc(e, pc+1);
			break;
		case Obinalloc:
			/* D077: the running binary starts empty. */
			v = nvbin(&e->heap, nil, 0);
			if(v == NvNil) return fault(e, nvheapexhausted(&e->heap) ? "system_limit" : "out_of_memory");
			regs[insn->a] = v; setpc(e, pc+1); break;
		case Obinappint:
			/* D079: append width bytes encoding regs[c]. A non-integer
			 * value is badarith; one outside the width's range is overflow. */
			bw = insn->d>>2; bflags = insn->d&3;
			if(nvtermkind(regs[insn->b]) != Vbin) return fault(e,"bad_binary");
			if(nvtermkind(regs[insn->c]) != Vint) return fault(e,"badarith");
			bval = nvtermint(regs[insn->c]);
			if(!nvbinfits(bval, bw, bflags)) return fault(e,"overflow");
			nvbinenc(bval, bw, bflags, (uchar*)scratch);
			v = nvbinapp(&e->heap, regs[insn->b], scratch, (uvlong)bw);
			if(v == NvNil) return fault(e, nvheapexhausted(&e->heap) ? "system_limit" : "out_of_memory");
			regs[insn->a] = v; setpc(e, pc+1); break;
		case Obinappbin:
			/* D079: append regs[d] bytes of regs[c]. A non-integer size is
			 * badarith; a non-binary operand, a negative size, or more bytes
			 * than regs[c] holds is bad_binary. */
			if(nvtermkind(regs[insn->b]) != Vbin || nvtermkind(regs[insn->c]) != Vbin) return fault(e,"bad_binary");
			if(nvtermkind(regs[insn->d]) != Vint) return fault(e,"badarith");
			blen = nvbinlen(regs[insn->c]);
			bsizev = nvtermint(regs[insn->d]);
			if(bsizev < 0 || (uvlong)bsizev > blen) return fault(e,"bad_binary");
			v = nvbinapp(&e->heap, regs[insn->b], nvbinbytes(regs[insn->c]), (uvlong)bsizev);
			if(v == NvNil) return fault(e, nvheapexhausted(&e->heap) ? "system_limit" : "out_of_memory");
			regs[insn->a] = v; setpc(e, pc+1); break;
		case Obinappend:
			/* D079: append all of regs[c]'s bytes. */
			if(nvtermkind(regs[insn->b]) != Vbin || nvtermkind(regs[insn->c]) != Vbin) return fault(e,"bad_binary");
			v = nvbinapp(&e->heap, regs[insn->b], nvbinbytes(regs[insn->c]), nvbinlen(regs[insn->c]));
			if(v == NvNil) return fault(e, nvheapexhausted(&e->heap) ? "system_limit" : "out_of_memory");
			regs[insn->a] = v; setpc(e, pc+1); break;
		case Obinbyteat:
			bsubj = regs[insn->b];
			arg = regs[insn->c];
			if(nvtermkind(bsubj) != Vbin || nvtermkind(arg) != Vint ||
			   (uvlong)(bsizev = nvtermint(arg)) >= nvbinlen(bsubj)){
				setpc(e, insn->d);
				break;
			}
			bbytes = nvbinbytes(bsubj);
			regs[insn->a] = nvint(nil, bbytes[bsizev]);
			setpc(e, pc+1);
			break;
		case Obintestbinary:
			/* D077: begin a binary pattern match; a non-binary subject is a
			 * clause failure, not a fault. */
			if(nvtermkind(regs[insn->a]) != Vbin){
				setpc(e, insn->b);
				break;
			}
			e->binsubj = insn->a;
			e->binpos = 0;
			setpc(e, pc+1);
			break;
		case Obinintget:
			/* D077: decode width bytes at e->binpos; short subject is a
			 * mismatch. The subject register is re-read (it may have moved);
			 * binsubject faults bytecode that reached here without a valid
			 * bintestbinary. */
			bw = insn->c>>2; bflags = insn->c&3;
			if(binsubject(e, &bsubj) < 0) return fault(e,"bad_binary");
			bbytes = nvbinbytes(bsubj);
			blen = nvbinlen(bsubj);
			if((uvlong)bw > blen - e->binpos){
				setpc(e, insn->b);
				break;
			}
			nvbindec(bbytes+e->binpos, bw, bflags, &bval);
			v = nvint(&e->heap, bval);
			if(v == NvNil) return fault(e, nvheapexhausted(&e->heap) ? "system_limit" : "out_of_memory");
			e->binpos += (uvlong)bw;
			regs[insn->a] = v; setpc(e, pc+1); break;
		case Obinskip:
			if(binsubject(e, &bsubj) < 0) return fault(e,"bad_binary");
			bsizev = matchsize(regs[insn->a], nvbinlen(bsubj)-e->binpos);
			if(bsizev < 0){
				setpc(e, insn->b);
				break;
			}
			e->binpos += (uvlong)bsizev;
			setpc(e, pc+1);
			break;
		case Obinbinget:
			if(binsubject(e, &bsubj) < 0) return fault(e,"bad_binary");
			bsizev = matchsize(regs[insn->b], nvbinlen(bsubj)-e->binpos);
			if(bsizev < 0){
				setpc(e, insn->c);
				break;
			}
			bbytes = nvbinbytes(bsubj);
			v = nvbin(&e->heap, bbytes+e->binpos, (uvlong)bsizev);
			if(v == NvNil) return fault(e, nvheapexhausted(&e->heap) ? "system_limit" : "out_of_memory");
			e->binpos += (uvlong)bsizev;
			regs[insn->a] = v; setpc(e, pc+1); break;
		case Obinremget:
			/* D077: extract all remaining bytes (possibly zero); always
			 * succeeds once the subject is a binary. */
			if(binsubject(e, &bsubj) < 0) return fault(e,"bad_binary");
			bbytes = nvbinbytes(bsubj);
			blen = nvbinlen(bsubj);
			v = nvbin(&e->heap, bbytes+e->binpos, blen - e->binpos);
			if(v == NvNil) return fault(e, nvheapexhausted(&e->heap) ? "system_limit" : "out_of_memory");
			e->binpos = blen;
			regs[insn->a] = v; setpc(e, pc+1); break;
		case Obinend:
			/* D077: a pattern with no final remainder must consume the
			 * whole value; a trailing byte is a mismatch. */
			if(binsubject(e, &bsubj) < 0) return fault(e,"bad_binary");
			if(nvbinlen(bsubj) != e->binpos){
				setpc(e, insn->a);
				break;
			}
			setpc(e, pc+1);
			break;
		default:
			/*
			 * Unreachable for a verified module (nvverify rejects unknown
			 * opcodes), so this only fires if an opcode is added to nvbc.h
			 * without a case here. Faulting makes that a visible test
			 * failure instead of a silent spin on an unadvanced pc.
			 */
			return fault(e,"bad_opcode");
		}
		/*
		 * D080: charge the traversal work this instruction did (its own
		 * equality, or a print/spawn callback's copy or print) as whole
		 * reductions, keeping the remainder for the next instruction.
		 * This is what lets one expensive instruction end its quantum:
		 * `used` may now exceed `quantum`, and the loop condition sees
		 * it. Instructions that return above (yield, fault, done, exit)
		 * skip this; none of them charged work except the terminal
		 * return/exit copies, whose process is finished either way.
		 */
	chargework:
		if(e->work.count >= NvWorkunit){
			used += e->work.count/NvWorkunit;
			e->reductions += e->work.count/NvWorkunit;
			e->work.count %= NvWorkunit;
		}
	}
	return NvYield;
}

/*
 * D060: run() returns NvGuardfault when a fault inside a guard has already
 * redirected the frame to the guard's fail target; resume with whatever
 * quantum remains rather than reporting it. The reduction that faulted was
 * charged (run() counts before dispatch), so a guard that faults every
 * time still consumes its quantum.
 */
int
nvexecrun(NvExec *e, uvlong quantum)
{
	NvFunc *f;
	uvlong start, used, executed;
	int state;

	start = e->reductions;
#ifdef NVAVLJIT
	/* A suspended batch already charged recur and left its header in
	 * the frame. Reacquire registers after any intervening collection.
	 * An ineligible retry falls through with the original PC and grant. */
	if(e->loopresume && quantum && e->state == NvYield && !e->gcpending){
		int pc, resume;

		f = curfunc(e);
		if(e->loopresume < 0){
			/* The child returned. Its result is already rooted at
			 * the caller's return PC, even on interpreter fallback. */
			pc = -e->loopresume;
			if(pc > 0 && pc < f->ninsn && pc == curpc(e) &&
			   f->insn[pc-1].op == Ocallregs){
				executed = afterreturn(e, f->insn[pc-1].a, quantum);
				e->reductions += executed;
				if(e->loopresume)
					return NvYield;
			}else
				e->loopresume = 0;
		}else if((pc = e->loopresume-1) < f->ninsn && f->insn[pc].op == Orecur &&
		   f->insn[pc].a == curpc(e)){
			executed = loopstep(e, f, f->insn+pc, curregs(e), quantum, &resume, 0);
			if(resume >= 0)
				setpc(e, resume);
			e->reductions += executed;
			if(e->loopresume)
				return NvYield;
		}else
			e->loopresume = 0;
	}
#endif
	for(;;){
		used = e->reductions - start;
		if(used >= quantum)
			return e->state;
		/* Restart a verified loop at its saved PC with this quantum's budget.
		 * General dispatch owns deferred charges, tracing and collection retries. */
		if(e->state == NvYield && e->countedloops && !e->traceon &&
		   !e->gcpending && !e->gcretry && !e->branchpending && e->work.count < NvWorkunit){
			f = curfunc(e);
			if(f->loop.cost
#ifdef NVAVLJIT
			   || (used && curpc(e) < f->ninsn && f->insn[curpc(e)].op == Omove)
#endif
			){
				executed = smallrun(e, f, curregs(e), quantum-used);
				e->reductions += executed;
				used += executed;
#ifdef NVAVLJIT
				if(e->loopresume)
					return NvYield;
#endif
				if(used >= quantum) return e->state;
			}
		}
		state = run(e, quantum, used);
		if(state != NvGuardfault)
			return state;
	}
}

/*
 * Build a view of the complete D065 register root set before invoking
 * the collector. It sees neither NvExec nor module/frame metadata.
 * Capacity, rather than just sp, is charged: popped stack storage stays
 * allocated. Inactive slots are not roots. Up to eight frame views use
 * bounded C-stack scratch; deeper stacks malloc the views. The owner
 * must be stopped.
 */
int
nvexeccollect(NvExec *e, uvlong need)
{
	NvRoot *roots, local[8];
	NvTerm idx, caller;
	ulong fp, end, n, i;
	int rc;

	if(e == nil)
		return NvTermerror;
	e->heap.exhausted = 0;
	if(e->state != NvYield || e->module == nil ||
	   e->stack == nil || e->nframe == 0 || e->sp > e->nstack ||
	   e->nframe > (~0UL)/sizeof(NvRoot))
		return NvTermerror;
	roots = local;
	if(e->nframe > nelem(local)){
		roots = malloc(e->nframe*sizeof(NvRoot));
		if(roots == nil)
			return NvTermerror;
	}
	fp = e->fp;
	end = e->sp;
	rc = NvTermerror;
	for(i = 0; i < e->nframe; i++){
		if(fp > end || end-fp < NvFramehdr)
			goto out;
		idx = e->stack[fp+NvFramefunc];
		if(idx >= e->module->nfunc)
			goto out;
		n = e->module->func[idx].nreg;
		if(n != end-fp-NvFramehdr)
			goto out;
		roots[i].word = e->stack+fp+NvFramehdr;
		roots[i].nword = n;
		roots[i].next = i+1 < e->nframe ? &roots[i+1] : nil;
		caller = e->stack[fp+NvFramecaller];
		if(i+1 == e->nframe){
			if(fp != 0 || caller != NvNoframe)
				goto out;
		}else if(caller >= fp)
			goto out;
		end = fp;
		fp = caller;
	}
	rc = nvheapcollect(&e->heap, roots, e->nstack, need);
	if(rc == 0){
		e->collections++;
		e->livewords = e->heap.words;
	}
out:
	if(roots != local)
		free(roots);
	return rc;
}

void
nvexecgc(NvExec *e)
{
	int rc;

	if(!e->gcpending)
		return;
	rc = nvexeccollect(e, e->gcneed);
	e->gcpending = 0;
	e->gcretry = rc == 0 ? 1 : rc == NvTermlimit ? 2 : 3;
}

int
nvexecruninline(NvExec *e, uvlong quantum)
{
	uvlong start, used;
	int state;

	start = e->reductions;
	for(;;){
		used = e->reductions-start;
		if(used >= quantum)
			return e->state;
		state = nvexecrun(e, quantum-used);
		if(state != NvCollect)
			return state;
		nvexecgc(e);
	}
}

void
nvexecfree(NvExec *e)
{
	if(e == nil) return;
	if(e->loopcache != nil)
		free(e->loopcache);
	free(e->stack);
	nvheapfree(&e->heap);
	if(e->result != nil) nvfragfree(e->result);
	if(e->exitreason != nil) nvfragfree(e->exitreason);
	memset(e,0,sizeof *e);
}
