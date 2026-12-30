#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../include/nvbc.h"
#include "../include/nvvm.h"
#include "../include/nvexec.h"
#include "../include/nvavljit.h"
#include "../include/nvproc.h"
#include "../include/nvsched.h"
#include "jitcode.h"

enum { Hot = 1024, Maxsites = Maxavlsites, Header = 3, Arity = 6 };

typedef struct Site Site;
typedef struct Span Span;
struct Site {
	uint hits;
	void *text;
};
struct Span {
	NvTerm node, key;
	uvlong limit;
};

/* One CLI machine. Only the dispatching scheduler may execute a leaf. */
static void *pin;
static int nworker;
static struct {
	uvlong steps;
	int synced;
	uchar pad[116];
} workers[NvMaxsched];
static int matches(NvFunc*);
static void *publish(NvFunc*);

int
nvjitworker(NvExec *e)
{
	return e->sched ? ((NvSched*)e->sched)->index : -1;
}

void*
nvjitshare(int n)
{
	char *s;
	int on;

	if(n < 2 || n > NvMaxsched)
		return nil;
	s = getenv("nervous_multijit");
	on = s && strcmp(s, "1") == 0;
	free(s);
	return on ? nvjitpin() : nil;
}

static NvModule *module;
static Site *sites;
static int published;
static uvlong descents;

void
nvavlstart(NvModule *m, int schedulers)
{
	char *flag;
	int requested, i;

	flag = getenv("nervous_avljit");
	requested = flag != nil && strcmp(flag, "1") == 0;
	free(flag);
	if(!requested || (schedulers != 1 && (pin = nvjitshare(schedulers)) == nil))
		return;
	sites = mallocz(m->nfunc * sizeof *sites, 1);
	if(!sites){
		nvjitfree(pin);
		pin = nil;
		return;
	}
	module = m;
	/* These bounded fixed templates need no operand sample. Publish once
	 * before workers fork. The table stays read-only until they join. */
	if(pin){
		nworker = schedulers;
		for(i = 0; i < m->nfunc && published < Maxsites; i++)
			if(matches(m->func+i) && (sites[i].text = publish(m->func+i)) != nil)
				published++;
	}
}

void
nvavlstop(int stats)
{
	int i;

	for(i = 0; i < nworker; i++){
		descents += workers[i].steps;
		workers[i].steps = 0;
		workers[i].synced = 0;
	}
	nworker = 0;
	nvjitfree(pin);
	pin = nil;
	if(stats)
		fprint(2, "stats: AVL JIT %d sites, %llud descents\n", published, descents);
	if(sites != nil){
		for(i = 0; i < module->nfunc; i++)
			if(sites[i].text != nil)
				nvjitfree(sites[i].text);
		free(sites);
	}
	module = nil;
	sites = nil;
	published = 0;
	descents = 0;
}

/* Only the nonmatching, small-integer path is compiled. The sibling
 * arms can contain arbitrary verified instructions and remain interpreted. */
static int
matches(NvFunc *f)
{
	NvInsn *v;
	int i;

	v = f->insn;
	if(f->ninsn < 24 || f->nreg < 7 ||
	   v[3].op != Otestatom || v[3].a != 1 || v[3].c != Arity ||
	   v[6].op != Otestarity || v[6].a != 1 || v[6].b != 5)
		return 0;
	for(i = 0; i < 4; i++)
		if(v[7+i].op != Ogetelem || v[7+i].a != 3+i || v[7+i].b != 1 ||
		   v[7+i].c < 0 || v[7+i].c >= 5)
			return 0;
	return v[11].op == Otesteq && v[11].a == 2 && v[11].b == 3 && v[11].c == 18 &&
	       v[18].op == Otestlt && v[18].a == 2 && v[18].b == 3 && v[18].c == 21 &&
	       v[19].op == Omove && v[19].a == 1 && v[19].b == 5 &&
	       v[21].op == Omove && v[21].a == 1 && v[21].b == 6 &&
	       v[20].op == Orecur && v[20].a == Header && v[20].b == 2 &&
	       v[22].op == Orecur && v[22].a == Header && v[22].b == 2;
}

/* Keep the dedicated integer descent reachable while it warms up.
 * Called during loop compilation only, never on the dispatch path. */
int
nvavlowns(NvModule *m, NvFunc *f)
{
	return sites != nil && m == module && matches(f);
}

static void*
publish(NvFunc *f)
{
	/* Span in R0. A nonmatching key advances one edge per iteration.
	 * The three field offsets come from the verified lookup body. */
	enum { Loop = 4, Done = 23 };
	JitOp ops[] = {
		{Jload, 1, 0, 0},
		{Jload, 2, 0, 1},
		{Jload, 3, 0, 2},
		{Jliteral, 4, 0, 0},
		{Jcmpi, 1, 0, 0},
		{Jbranch, Eq, 0, Done},
		{Jtest, 1, 0, 0},
		{Jbranch, Ne, 0, Done},
		{Jload, 5, 1, 0},
		{Jcmpi, 5, NvHdr(Btuple, 5), 0},
		{Jbranch, Ne, 0, Done},
		{Jload, 6, 1, 0},
		{Jmask, 7, 6, 3},
		{Jcmpi, 7, 1, 0},
		{Jbranch, Ne, 0, Done},
		{Jcmp, 2, 6, 0},
		{Jbranch, Eq, 0, Done},
		{Jload, 7, 1, 0},
		{Jload, 8, 1, 0},
		{Jselectlt, 1, 7, 8},
		{Jaddi, 4, 4, 1},
		{Jcmp, 4, 3, 0},
		{Jbranch, Lo, 0, Loop},
		{Jstore, 1, 0, 0},
		{Jmove, 0, 4, 0},
		{Jret, 0, 0, 0},
	};

	ops[11].d = 1+f->insn[7].c;
	ops[17].d = 1+f->insn[9].c;
	ops[18].d = 1+f->insn[10].c;
	return nvjitgenerate(ops, nelem(ops), JitAvl);
}

uvlong
nvavlwalk(NvExec *e, NvFunc *f, NvTerm *regs, uvlong budget)
{
	Site *site;
	Span span;
	uvlong n, visits;
	int id;

	if(sites == nil || e->module != module || budget < 12 || e->guardfail >= 0 ||
	   e->traceon || e->gcstress || e->gcpending || e->work.max ||
	   e->work.count >= NvWorkunit)
		return 0;
	site = &sites[f-module->func];
	id = 0;
	if(pin){
		id = nvjitworker(e);
		if(!site->text || id < 0 || id >= nworker || e->heap.maxwords || e->gcretry)
			return 0;
	}else if(site->text == nil){
		if(site->hits >= Hot || ++site->hits < Hot || published >= Maxsites || !matches(f))
			return 0;
		site->text = publish(f);
		if(site->text == nil)
			return 0;
		published++;
	}
	if((regs[2] & NvTagmask) != NvTagint)
		return 0;
	span.node = regs[1];
	span.key = regs[2];
	span.limit = budget / 12;
	/* All shared templates were published together before rfork. */
	if(pin && !workers[id].synced){
		nvjitsync();
		workers[id].synced = 1;
	}
	n = ((uvlong(*)(Span*))site->text)(&span);
	if(n == 0)
		return 0;
	/* Every completed step ends in recur 3 2. No allocation or
	 * safepoint intervenes before the live register is restored. */
	regs[0] = NvNil;
	regs[1] = span.node;
	memset(regs+3, 0, (f->nreg-3) * sizeof *regs);
	if(pin)
		workers[id].steps += n;
	else
		descents += n;
	visits = e->work.count + n;
	e->work.count = visits % NvWorkunit;
	/* First step enters at the arity test; its atom test was charged. */
	return 11*n - 1 + visits/NvWorkunit;
}
