#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../include/nvbc.h"
#include "../include/nvvm.h"
#include "../include/nvexec.h"
#include "../include/nvavljit.h"
#include "gridmatch.h"
#include "jitcode.h"

/*
 * Compile one iteration from a verified recur target. R0 points at the
 * register snapshot, R1..R15 hold tagged VM registers, R16 is remaining
 * fuel in work units, R17 is scratch. No calls or allocation in the leaf.
 * The snapshot is updated only after charging the committed instructions.
 */
enum {
	Hot = 64,
	Minprefix = 8, /* avoid a round trip for a few guards and moves */
	Maxsites = 16,
	Regs = JitRegs,
	AtomRegs = 32,
	Maxpaths = 64,
	Done = 1, ShortGrant = 3,
};

typedef struct LoopSite LoopSite;
typedef struct Path Path;
typedef struct Compiler Compiler;
struct LoopSite {
	int hits, pc, keep, binary, tagged, framewords;
	void *text;
};
typedef struct CallSite CallSite;
struct CallSite {
	LoopSite loops[JitDepth];
	NvJitFrame map[JitDepth];
	int depth, words;
};
struct Path {
	int pc, fuel, branch;
	int depth, start;
	uint ints, bins, terms, dirty;
	int shape[Regs]; /* exact boxed header on the successful test arm */
	uchar loc[NvMaxreg], owner[Regs];
	uint busy;
	int mapped; /* scratch layout differs from VM, commit only at recur */
	int atom[AtomRegs]; /* constant index plus one, for compile-time tests */
};
struct Compiler {
	JitOp code[Maxops];
	int n, backedges, prefixes, pending;
	CallSite *chain;
	Path parent[JitDepth];
	int returns, inlined;
	NvFunc *func;
	int keep, spills, reloads, grids;
	Path paths[Maxpaths];
};

static NvModule *module;
static LoopSite *sites;
static CallSite *calls;
static int published;
static uvlong completed, suspended, nested;
static uvlong batches, reductions, pauses, resumes;
static int grids, spills, reloads;

void
nvloopstart(NvModule *m, int schedulers)
{
	char *flag;

	if(schedulers != 1)
		return;
	flag = getenv("nervous_loopjit");
	if(flag != nil && strcmp(flag, "1") == 0){
		sites = mallocz(m->nfunc * sizeof *sites, 1);
		if(sites != nil){
			module = m;
			calls = mallocz(m->nfunc * sizeof *calls, 1);
		}
	}
	free(flag);
}

void
nvloopstop(int stats)
{
	int i;

	if(stats)
		fprint(2, "stats: loop JIT %d sites, %llud batches, %llud reductions\n",
			published, batches, reductions);
	if(stats && sites != nil){
		fprint(2, "stats: JIT code %d grid reads, %d spills, %d reloads\n", grids, spills, reloads);
		fprint(2, "stats: JIT slices %llud paused, %llud resumed\n", pauses, resumes);
	}
	if(stats && calls != nil)
		fprint(2, "stats: JIT calls %llud returned, %llud suspended, %llud inside child\n",
			completed, suspended, nested);
	if(calls != nil){
		for(i = 0; i < module->nfunc; i++)
			if(calls[i].loops[0].text != nil)
				nvjitfree(calls[i].loops[0].text);
		free(calls);
		calls = nil;
	}
	completed = suspended = nested = 0;
	if(sites != nil){
		for(i = 0; i < module->nfunc; i++)
			if(sites[i].text != nil)
				nvjitfree(sites[i].text);
		free(sites);
	}
	sites = nil;
	module = nil;
	grids = spills = reloads = published = 0;
	batches = reductions = pauses = resumes = 0;
}

static void
emit(Compiler *c, int op, int a, int b, int d)
{
	if(c->n < Maxops)
		c->code[c->n++] = (JitOp){op, a, b, d};
}

static void
branch(Compiler *c, int cond, int target)
{
	emit(c, Jbranch, cond, 0, target);
}

static void
jump(Compiler *c, int target)
{
	emit(c, Jjump, 0, 0, target);
}

static int
integer(Path *p, int reg)
{
	return reg > 0 && reg < Regs && (p->ints & (1<<reg)) != 0;
}

static int
term(Path *p, int reg)
{
	return reg > 0 && reg < Regs && ((p->ints | p->bins | p->terms) & (1<<reg));
}

/* Only refine the current path. Every backedge runs the header guards
 * again, so a different term kind can safely arrive on the next trip. */
static int
small(Compiler *c, Path *p, int reg)
{
	if(integer(p, reg))
		return 1;
	if(!term(p, reg) || !(p->terms & (1<<reg)))
		return 0;
	emit(c, Jmask, 17, reg, 3);
	emit(c, Jcmpi, 17, 1, 0);
	branch(c, Ne, Done);
	p->terms &= ~(1<<reg);
	p->ints |= 1<<reg;
	return 1;
}

static void
boxheader(Compiler *c, int reg)
{
	emit(c, Jcmpi, reg, 0, 0);
	branch(c, Eq, Done);
	emit(c, Jtest, reg, 0, 0);
	branch(c, Ne, Done);
	emit(c, Jload, 17, reg, 0);
}

/* Record the false path before adding any type fact from the test. */
static int
forkpath(Compiler *c, Path *p, int cond, int target)
{
	Path *other;

	if(target < p->pc || c->pending == Maxpaths)
		return 0;
	other = &c->paths[c->pending++];
	*other = *p;
	other->pc = target;
	other->branch = c->n;
	emit(c, Jbranch, cond^1, 0, 0);
	return 1;
}

static int
condition(int op)
{
	switch(op){
	case Otesteq: case Oguardeq: return Eq;
	case Oguardne: return Ne;
	case Otestlt: case Oguardlt: return Lt;
	case Otestle: case Oguardle: return Le;
	case Otestgt: case Oguardgt: return Gt;
	case Otestge: case Oguardge: return Ge;
	}
	return -1;
}

static void
literal(Compiler *c, int reg, uvlong value)
{
	int i;

	emit(c, Jliteral, reg, value&65535, 0);
	for(i = 1; i < 4; i++){
		value >>= 16;
		if(value & 65535)
			emit(c, Jpart, reg, value&65535, i);
	}
}

static void
charge(Compiler *c, int fuel)
{
	if(fuel > 4095){
		jump(c, Done);
		return;
	}
	emit(c, Jcmpi, 16, fuel, 0);
	branch(c, Lo, c->chain == nil ? ShortGrant : Done);
	emit(c, Jsubi, 16, 16, fuel);
}

/* r[0][0] is the incoming grant. r[1][0] records how many frames
 * to restore. Zero means the whole call returned into r[0][1]. */
static void
checkpoint(Compiler *c, int depth)
{
	if(c->chain != nil){
		literal(c, 17, depth);
		emit(c, Jstore, 17, 0, Regs);
	}
}

static void
spill(Compiler *c, int depth, int reg)
{
	emit(c, Jstore, reg, 0, depth*Regs+reg);
}

/* A single path into each child keeps its suspended register map
 * unambiguous. Stage arguments in ascending order, since src >= dst. */
static int
descend(Compiler *c, Path *p, NvInsn *in)
{
	NvJitFrame *frame, *child;
	int i, src, depth;
	uint live;

	depth = p->depth;
	if(c->chain == nil || depth+1 >= c->chain->depth ||
	   c->inlined != depth || in->c < 1 || in->c+in->d > Regs ||
	   in->a <= c->chain->loops[depth].binary || in->a >= Regs)
		return 0;
	frame = &c->chain->map[depth];
	child = frame+1;
	if(in->d != child->arity || module->konst[in->b].call.index != child->fn)
		return 0;
	for(i = 0; i < in->d; i++){
		src = in->c+i;
		if(c->chain->loops[depth+1].tagged){
			if(!term(p, src))
				return 0;
		}else if(i == 0 && c->chain->loops[depth+1].binary){
			if(!(p->bins & (1<<src)))
				return 0;
		}else if(!integer(p, src))
			return 0;
	}
	/* Compiler-only atom temporaries have no machine register. */
	for(i = 1; i < AtomRegs; i++)
		if(p->atom[i])
			return 0;
	charge(c, p->fuel);
	live = p->ints | p->bins | p->terms;
	frame->live = live;
	frame->pc = p->pc;
	child->dst = in->a;
	c->parent[depth] = *p;
	for(i = 1; i < Regs; i++)
		if((live & p->dirty) & (1<<i))
			spill(c, depth, i);
	memset(p, 0, sizeof *p);
	p->depth = depth+1;
	p->pc = child->arity+1;
	for(i = 1; i <= child->arity; i++){
		src = in->c+i-1;
		if(src != i)
			emit(c, Jmove, i, src, 0);
		spill(c, depth+1, i);
		if(c->chain->loops[depth+1].tagged)
			p->terms |= 1<<i;
		else if(i == 1 && c->chain->loops[depth+1].binary)
			p->bins |= 1<<i;
		else
			p->ints |= 1<<i;
	}
	checkpoint(c, depth+2);
	p->start = c->n;
	c->inlined++;
	return 1;
}

/* The child return stays speculative until the parent commits. If the
 * suffix cannot finish, the child's last header remains the checkpoint. */
static int
resumeparent(Compiler *c, Path *p, int reg)
{
	int atom, dst, i, fuel, depth;

	if(c->chain == nil || reg <= 0 || reg >= AtomRegs)
		return 0;
	atom = p->atom[reg];
	if(!atom && !(c->chain->loops[p->depth].tagged ? term(p, reg) : integer(p, reg)))
		return 0;
	if(p->depth == 0){
		charge(c, p->fuel);
		if(atom){
			literal(c, 17, module->konst[atom-1].atom);
			reg = 17;
		}
		emit(c, Jstore, reg, 0, 1);
		checkpoint(c, 0);
		c->returns++;
		return 0;
	}
	depth = p->depth-1;
	dst = c->chain->map[depth+1].dst;
	fuel = p->fuel;
	*p = c->parent[depth];
	p->fuel = fuel;
	if(!atom)
		emit(c, Jmove, dst, reg, 0);
	for(i = 1; i < Regs; i++)
		if(i != dst && term(p, i))
			emit(c, Jload, i, 0, depth*Regs+i);
	p->shape[dst] = 0;
	p->terms &= ~(1<<dst);
	p->atom[dst] = atom;
	p->bins &= ~(1<<dst);
	p->dirty |= 1<<dst;
	if(atom || c->chain->loops[depth].tagged){
		p->ints &= ~(1<<dst);
		if(!atom)
			p->terms |= 1<<dst;
	}
	else
		p->ints |= 1<<dst;
	return 1;
}

/*
 * Allocate scratch values independently along each forward path. Recur
 * arguments stay in their ABI registers. A fork copies both maps, so
 * spills on a rejected path can never be mistaken for committed roots.
 * The next-use scan overestimates liveness (including literal operands).
 */
enum { Spilled = Regs, Slots = Regs+2 };

static int
nextuse(NvFunc *f, int pc, int v)
{
	NvInsn *in;
	int end;

	/* Bound the compiler's work on long functions. Beyond this window
	 * assume the value is live and preserve it in a spill slot. */
	end = pc+64;
	for(; pc < f->ninsn && pc < end; pc++){
		in = f->insn+pc;
		if(v == in->a || v == in->b || v == in->c ||
		   (in->op == Otuple && v >= in->b && v-in->b < in->c) ||
		   (in->op == Ocallregs && v >= in->c && v-in->c < in->d))
			return pc;
	}
	return pc < f->ninsn ? end : -1;
}

static void
forget(Path *p, int r)
{
	p->ints &= ~(1<<r);
	p->bins &= ~(1<<r);
	p->terms &= ~(1<<r);
	p->dirty &= ~(1<<r);
	p->atom[r] = 0;
	p->shape[r] = 0;
}

/* Prefer an empty slot, then a dead value, then the most distant use.
 * No eviction can overwrite this instruction's source operands. */
static int
take(Compiler *c, Path *p)
{
	int i, r, far, when, v;

	r = far = 0;
	for(i = c->keep+1; i < Regs; i++){
		if(p->busy & (1<<i))
			continue;
		if(!p->owner[i]){
			r = i;
			break;
		}
	}
	if(!r){
		for(i = c->keep+1; i < Regs; i++){
			if(p->busy & (1<<i))
				continue;
			when = nextuse(c->func, p->pc, p->owner[i]);
			if(when < 0){
				r = i;
				far = 0;
				break;
			}
			if(when > far){
				far = when;
				r = i;
			}
		}
		if(!r)
			return 0;
		v = p->owner[r];
		p->loc[v] = 0;
		p->mapped = 1;
		if(far){
			if(!term(p, r))
				return 0;
			emit(c, Jstore, r, 0, Slots+v);
			p->loc[v] = Spilled;
			c->spills++;
		}
	}
	p->owner[r] = 0;
	p->busy |= 1<<r;
	forget(p, r);
	return r;
}

static int
physical(Compiler *c, Path *p, int v, int write)
{
	int r, old;

	if(v < 1 || v >= c->func->nreg)
		return 0;
	if(v <= c->keep)
		return v;
	old = p->loc[v];
	if(old && old != Spilled){
		p->busy |= 1<<old;
		return old;
	}
	if(!old && !write)
		return 0;
	r = take(c, p);
	if(!r)
		return 0;
	p->owner[r] = v;
	p->loc[v] = r;
	if(v != r)
		p->mapped = 1;
	if(!write){
		emit(c, Jload, r, 0, Slots+v);
		p->terms |= 1<<r;
		c->reloads++;
	}
	return r;
}

/* Pin every already-resident operand before reloading the first spill. */
static void
pin(Path *p, int v)
{
	if(v > 0 && v < NvMaxreg && p->loc[v] < Regs)
		p->busy |= 1<<p->loc[v];
}

static int
allocate(Compiler *c, Path *p, int op, int *a, int *b, int *d)
{
	p->busy = 0;
	pin(p, *a);
	pin(p, *b);
	pin(p, *d);
	if(condition(op) >= 0){
		*a = physical(c, p, *a, 0);
		*b = physical(c, p, *b, 0);
		return *a && *b;
	}
	switch(op){
	case Otestarity: case Otestlist: case Otestint: case Otestatom:
		*a = physical(c, p, *a, 0);
		return *a != 0;
	case Oadd: case Osub: case Omul: case Obinbyteat:
		*d = physical(c, p, *d, 0);
		if(!*d)
			return 0;
		/* fall through */
	case Omove: case Ogetelem: case Olistget:
		*b = physical(c, p, *b, 0);
		if(!*b)
			return 0;
		/* fall through */
	case Oloadk:
		*a = physical(c, p, *a, 1);
		return *a != 0;
	}
	return 0;
}

/* Inlining can only replace a call that fits its ordinary frame limits. */
static void
requireframe(LoopSite *site, NvFunc *f)
{
	if(site->framewords < NvFramehdr+f->nreg)
		site->framewords = NvFramehdr+f->nreg;
}

/* callregs skips the argument prologue. Match a checked projection of
 * a triple by instructions, independent of its source name. */
static int
projection(Compiler *c, LoopSite *site, Path *p, NvInsn *in)
{
	int fn, src, dst;
	NvFunc *f;
	NvInsn *v;

	fn = module->konst[in->b].call.index;
	if(in->d != 1 || fn < 0)
		return 0;
	f = &module->func[fn];
	v = f->insn;
	if(f->ninsn < 5 || v[2].op != Otestarity || v[2].a != 1 || v[2].b != 3 ||
	   v[3].op != Ogetelem || v[3].b != 1 || v[3].c < 0 || v[3].c >= 3 ||
	   v[4].op != Oreturn || v[4].a != v[3].a)
		return 0;
	p->busy = 0;
	src = physical(c, p, in->c, 0);
	dst = physical(c, p, in->a, 1);
	if(!term(p, src) || !dst || dst <= site->binary)
		return 0;
	boxheader(c, src);
	emit(c, Jcmpi, 17, NvHdr(Btuple,3), 0);
	branch(c, Ne, Done);
	emit(c, Jload, dst, src, v[3].c+1);
	forget(p, dst);
	p->terms |= 1<<dst;
	p->dirty |= 1<<dst;
	p->fuel += 3*NvWorkunit;
	requireframe(site, f);
	return 1;
}

/* Resolve a straight-line return to one of the arguments (1 or 2) or
 * a small literal (-(constant index+1)). Count even the elided moves.
 * The only legal jumps are forward and both arms must end in return. */
static int
choicearm(NvFunc *f, int pc, int *cost)
{
	int source[Regs], n;
	NvInsn *v;
	NvConst *k;

	memset(source, 0, sizeof source);
	source[1] = 1;
	source[2] = 2;
	for(n = 1; n <= 8 && pc < f->ninsn; n++){
		v = &f->insn[pc++];
		switch(v->op){
		case Oloadk:
			k = &module->konst[v->b];
			if(k->kind != Kint || k->ival < NvMinsmall || k->ival > NvMaxsmall)
				return 0;
			source[v->a] = -v->b-1;
			break;
		case Omove:
			if(!source[v->b])
				return 0;
			source[v->a] = source[v->b];
			break;
		case Ojump:
			if(v->a < pc)
				return 0;
			pc = v->a;
			break;
		case Oreturn:
			*cost = n*NvWorkunit;
			return source[v->a];
		default:
			return 0;
		}
	}
	return 0;
}

static void
choicevalue(Compiler *c, int dst, int src)
{
	if(src < 0)
		literal(c, dst, ((uvlong)module->konst[-src-1].ival<<2) | NvTagint);
	else if(src != dst)
		emit(c, Jmove, dst, src, 0);
}

/* Inline a two-argument comparison returning a small integer. Each arm
 * owns its exact charge, including any jump over the other arm. */
static int
choice(Compiler *c, LoopSite *site, Path *p, NvInsn *in)
{
	NvFunc *f;
	NvInsn *v;
	int fn, yes, no, ycost, ncost, cond, dst, src[3], tmp;

	fn = module->konst[in->b].call.index;
	if(in->d != 2 || fn < 0)
		return 0;
	f = &module->func[fn];
	if(f->nreg > Regs || f->ninsn <= 3)
		return 0;
	v = f->insn+3; /* verified callregs entry */
	if(v->op != Otesteq && v->op != Otestlt && v->op != Otestle &&
	   v->op != Otestgt && v->op != Otestge)
		return 0;
	if(v->a < 1 || v->a > 2 || v->b < 1 || v->b > 2 || v->c <= 3)
		return 0;
	yes = choicearm(f, 4, &ycost);
	no = choicearm(f, v->c, &ncost);
	if(!yes || !no)
		return 0;

	p->busy = 0;
	pin(p, in->c);
	pin(p, in->c+1);
	src[1] = physical(c, p, in->c, 0);
	src[2] = physical(c, p, in->c+1, 0);
	if(!small(c, p, src[1]) || !small(c, p, src[2]))
		return 0;
	dst = physical(c, p, in->a, 1);
	if(dst <= site->binary)
		return 0;
	if(yes > 0)
		yes = src[yes];
	if(no > 0)
		no = src[no];
	cond = condition(v->op);
	emit(c, Jcmp, src[v->a], src[v->b], 0);
	p->fuel += NvWorkunit + (cond == Eq ? 1 : NvWorkunit);
	/* Preload the false result without changing flags or destroying a
	 * still-needed source if the caller overwrites an argument. */
	if(yes == dst){
		tmp = yes; yes = no; no = tmp;
		tmp = ycost; ycost = ncost; ncost = tmp;
		cond ^= 1;
	}
	choicevalue(c, dst, no);
	forget(p, dst);
	p->ints |= 1<<dst;
	p->dirty |= 1<<dst;
	if(!forkpath(c, p, cond, p->pc))
		return 0;
	c->paths[c->pending-1].fuel += ncost;
	choicevalue(c, dst, yes);
	p->fuel += ycost;
	requireframe(site, f);
	return 1;
}

static int
atomis(int k, char *name)
{
	return module->konst[k].kind == Katom && strcmp(module->konst[k].text, name) == 0;
}

/* Elided tuples and tags have no machine value. A later use of one
 * rejects this path. No partial checkpoint can expose an elided value. */
static void
discard(Path *p, int v)
{
	int r;

	r = p->loc[v];
	if(r && r != Spilled){
		forget(p, r);
		p->owner[r] = 0;
	}
	p->loc[v] = 0;
}

/* Checked, flat, three-argument get followed by a literal pair comparison
 * or immediate projection. Match both resolved callees, including constants.
 * Invalid grids, row maps, large dimensions and short data exit to the VM. */
static int
gridread(Compiler *c, LoopSite *site, Path *p, NvInsn *arg)
{
	NvInsn *v;
	NvFunc *get, *at;
	int fn, eq, i, g, x, y, w, data, index, dst, result, test;
	vlong byte;

	if(arg->c != 3 || arg->a <= site->keep || p->pc+4 >= c->func->ninsn)
		return 0;
	v = c->func->insn+p->pc;
	if(v[0].op != Ocall || v[0].c != arg->a || v[0].a <= site->keep)
		return 0;
	fn = module->konst[v[0].b].call.index;
	if(fn < 0)
		return 0;
	get = &module->func[fn];
	if(!gridmatch(module, get, getshape, nelem(getshape), getshapeconst, nelem(getshapeconst)))
		return 0;
	fn = module->konst[get->insn[29].a].call.index;
	if(fn < 0)
		return 0;
	at = &module->func[fn];
	if(!gridmatch(module, at, byteshape, nelem(byteshape), byteshapeconst, nelem(byteshapeconst)))
		return 0;
	result = v[0].a;
	eq = v[1].op == Oeqpair;
	byte = 0;
	if(eq){
		if(v[1].a != result || !atomis(v[1].b, "ok") ||
		   module->konst[v[1].c].kind != Kint || v[2].op != Otestatom ||
		   v[2].a != result || !atomis(v[2].b, "true"))
			return 0;
		byte = module->konst[v[1].c].ival;
		if(byte < 0 || byte > 255)
			return 0;
	}else if(v[1].op != Otestarity || v[1].a != result || v[1].b != 2 ||
	         v[2].op != Ogetelem || v[2].b != result || v[2].c != 0 ||
	         v[2].a == result || v[2].a <= site->keep ||
	         v[3].op != Otestatom || v[3].a != v[2].a || !atomis(v[3].b, "ok") ||
	         v[4].op != Ogetelem || v[4].b != result || v[4].c != 1 ||
	         v[4].a <= site->keep)
		return 0;
	p->mapped = 1;
	p->busy = 0;
	for(i = 0; i < 3; i++)
		pin(p, arg->b+i);
	g = physical(c, p, arg->b, 0);
	x = physical(c, p, arg->b+1, 0);
	y = physical(c, p, arg->b+2, 0);
	if(!term(p, g) || !small(c, p, x) || !small(c, p, y))
		return 0;
	w = take(c, p);
	data = take(c, p);
	index = take(c, p);
	if(!w || !data || !index)
		return 0;

	boxheader(c, g);
	emit(c, Jcmpi, 17, NvHdr(Btuple,3), 0);
	branch(c, Ne, Done);
	for(i = 0; i < 2; i++){
		dst = i ? data : w;
		test = i ? y : x;
		emit(c, Jload, dst, g, i+1);
		p->terms |= 1<<dst;
		if(!small(c, p, dst))
			return 0;
		/* A positive dimension below 2^30 keeps y*w+x in range.
		 * Unsigned comparison against it rejects negative coordinates. */
		emit(c, Jhigh, 17, dst, 0);
		emit(c, Jcmpi, 17, 0, 0);
		branch(c, Ne, Done);
		emit(c, Jcmp, test, dst, 0);
		branch(c, Hs, Done);
	}
	emit(c, Juntag, w, w, 0);
	emit(c, Juntag, index, y, 0);
	emit(c, Juntag, data, x, 0);
	emit(c, Jmadd, index, w, data);
	emit(c, Jload, data, g, 3);
	boxheader(c, data);
	emit(c, Jmask, 17, 17, 7);
	emit(c, Jcmpi, 17, Bbin, 0);
	branch(c, Ne, Done);
	emit(c, Jload, 17, data, 1);
	emit(c, Jcmp, index, 17, 0);
	branch(c, Hs, Done);
	emit(c, Jadd, 17, data, index);
	emit(c, Jbyte, index, 17, 16);
	forget(p, w);
	forget(p, data);
	forget(p, index);
	discard(p, arg->a);
	discard(p, result);
	requireframe(site, get);
	requireframe(site, at);
	c->grids++;
	/* Tuple already counted. Call + 29 get instructions + four order
	 * charges + 10 byte_at instructions, including tuple and return. */
	p->fuel += 44*NvWorkunit;
	if(eq){
		p->pc += 3;
		p->fuel += 2*NvWorkunit + 3; /* eqpair visits pair, tag, byte */
		emit(c, Jcmpi, index, byte, 0);
		return forkpath(c, p, Eq, v[2].c);
	}
	discard(p, v[2].a);
	discard(p, v[4].a);
	p->loc[v[4].a] = index;
	p->owner[index] = v[4].a;
	emit(c, Jshift, index, index, 0);
	emit(c, Jaddi, index, index, 1);
	p->ints |= 1<<index;
	p->dirty |= 1<<index;
	p->pc += 5;
	p->fuel += 4*NvWorkunit;
	return 1;
}

/* Hand an allocation to ordinary dispatch while the map is identity. The
 * retained registers are in the snapshot already. Scratch registers
 * are clear at recur, so write only live values and tell the executor
 * which slots to restore. No allocation or raw pointer crosses this exit. */
static void
prefix(Compiler *c, LoopSite *site, Path *p)
{
	int i, cost;
	uint live;

	cost = p->fuel-NvWorkunit; /* leave the current instruction uncharged */
	if(c->chain != nil || !site->tagged || p->mapped || cost < Minprefix*NvWorkunit)
		return;
	for(i = 1; i < AtomRegs; i++)
		if(p->atom[i])
			return;
	charge(c, cost);
	live = p->ints | p->bins | p->terms;
	for(i = 1; i < Regs; i++)
		if(live & p->dirty & (1<<i))
			spill(c, 0, i);
	literal(c, 17, p->pc); /* resume PC plus one */
	emit(c, Jstore, 17, 0, Regs);
	literal(c, 17, live);
	emit(c, Jstore, 17, 0, Regs+1);
	c->prefixes++;
}

/* Each path owns its charge and type information. Conditional branches
 * defer their false arm. Unsupported paths return to the last checkpoint. */
static void
lower(Compiler *c, LoopSite *site, NvFunc *f, Path *p)
{
	NvInsn *in;
	NvConst *k;
	int a, b, d, cond, i, kind, shape;
	uvlong value;

	while(c->n < Maxops && p->fuel < 4000){
		if(c->chain != nil){
			site = &c->chain->loops[p->depth];
			f = &module->func[c->chain->map[p->depth].fn];
		}
		if(p->pc >= f->ninsn)
			break;
		in = &f->insn[p->pc++];
		a = in->a;
		b = in->b;
		d = in->c;
		p->fuel += NvWorkunit;
		if(in->op == Orecur){
			if(a != site->pc || b != site->keep)
				break;
			for(i = 1+site->binary; i <= b; i++)
				if(site->tagged ? !term(p, i) : !integer(p, i))
					goto stop;
			charge(c, p->fuel);
			for(i = 1; i <= b; i++)
				if(p->dirty & (1<<i))
					spill(c, p->depth, i);
			checkpoint(c, p->depth+1);
			jump(c, p->start);
			c->backedges++;
			return;
		}
		if(in->op == Ocallregs){
			if(c->chain == nil && (projection(c, site, p, in) || choice(c, site, p, in)))
				continue;
			if(!descend(c, p, in))
				break;
			continue;
		}
		if(in->op == Oreturn){
			if(!resumeparent(c, p, a))
				break;
			continue;
		}
		if(in->op == Ojump){
			if(a < p->pc)
				break;
			p->pc = a;
			continue;
		}
		if(in->op == Otuple || in->op == Ocons || in->op == Olistnil){
			if(c->chain == nil && in->op == Otuple && gridread(c, site, p, in))
				continue;
			prefix(c, site, p);
			break;
		}
		if(c->chain == nil && !allocate(c, p, in->op, &a, &b, &d))
			break;
		if(in->op == Otestatom){
			if(a >= AtomRegs || !p->atom[a] || d < p->pc)
				break;
			if(module->konst[p->atom[a]-1].atom != module->konst[b].atom)
				p->pc = d;
			continue;
		}
		if(in->op == Otestlist || in->op == Otestarity){
			if(!term(p, a) || b < 0 || b > 15)
				break;
			kind = in->op == Otestlist ? Blist : Btuple;
			shape = NvHdr(kind, b);
			boxheader(c, a);
			emit(c, Jcmpi, 17, shape, 0);
			if(!forkpath(c, p, Eq, d))
				break;
			p->shape[a] = shape;
			continue;
		}
		if(in->op == Otestint){
			k = &module->konst[b];
			if(k->kind != Kint || k->ival < NvMinsmall || k->ival > NvMaxsmall ||
			   !small(c, p, a))
				break;
			literal(c, 17, ((uvlong)k->ival<<2) | NvTagint);
			emit(c, Jcmp, a, 17, 0);
			if(!forkpath(c, p, Eq, d))
				break;
			continue;
		}
		cond = condition(in->op);
		if(cond >= 0){
			if(!small(c, p, a) || !small(c, p, b))
				break;
			p->fuel += cond == Eq || cond == Ne ? 1 : NvWorkunit;
			emit(c, Jcmp, a, b, 0);
			if(!forkpath(c, p, cond, d))
				break;
			continue;
		}
		if(a <= site->binary || a >= AtomRegs)
			break;
		if(in->op == Oloadk && module->konst[b].kind == Katom && module->konst[b].atom != NvNil)
			p->atom[a] = b+1;
		else if(in->op == Omove && b < AtomRegs && p->atom[b])
			p->atom[a] = p->atom[b];
		else if(a >= Regs)
			break;
		else
			p->atom[a] = 0;
		if(p->atom[a]){
			if(a < Regs)
				p->shape[a] = 0;
			p->terms &= ~(1U<<a);
			p->ints &= ~(1U<<a);
			p->bins &= ~(1U<<a);
			continue;
		}
		switch(in->op){
		case Oloadk:
			k = &module->konst[b];
			if(k->kind != Kint || k->ival < NvMinsmall || k->ival > NvMaxsmall)
				goto stop;
			value = ((uvlong)k->ival<<2) | NvTagint;
			literal(c, a, value);
			break;
		case Olistget: case Ogetelem:
			kind = in->op == Olistget ? Blist : Btuple;
			if(!term(p, b) || NvHdrkind(p->shape[b]) != kind ||
			   d < 0 || d >= NvHdrlen(p->shape[b]))
				goto stop;
			emit(c, Jload, a, b, d+1);
			p->shape[a] = 0;
			p->terms |= 1<<a;
			p->ints &= ~(1<<a);
			p->bins &= ~(1<<a);
			p->dirty |= 1<<a;
			continue;
		case Omove:
			if(term(p, b) && (p->terms & (1<<b))){
				emit(c, Jmove, a, b, 0);
				p->shape[a] = p->shape[b];
				p->terms |= 1<<a;
				p->ints &= ~(1<<a);
				p->bins &= ~(1<<a);
				p->dirty |= 1<<a;
				continue;
			}
			if(b < Regs && (p->bins & (1<<b))){
				emit(c, Jmove, a, b, 0);
				p->bins |= 1<<a;
				p->shape[a] = 0;
				p->terms &= ~(1<<a);
				p->ints &= ~(1<<a);
				p->dirty |= 1<<a;
				continue;
			}
			if(!integer(p, b))
				goto stop;
			emit(c, Jmove, a, b, 0);
			break;
		case Oadd: case Osub:
			if(!small(c, p, b) || !small(c, p, d))
				goto stop;
			/* Remove one tag before signed addition or subtraction. */
			emit(c, Jsubi, 17, d, 1);
			emit(c, in->op == Oadd ? Jadd : Jsub, a, b, 17);
			branch(c, Vs, Done);
			break;
		case Omul:
			if(!small(c, p, b) || !small(c, p, d))
				goto stop;
			/* ASR, then require signed 32-bit factors before SMULL. */
			emit(c, Juntag, 17, b, 0);
			emit(c, Jfits32, 17, 0, 0);
			branch(c, Ne, Done);
			emit(c, Juntag, a, d, 0);
			emit(c, Jfits32, a, 0, 0);
			branch(c, Ne, Done);
			emit(c, Jmul, a, 17, a);
			for(i = 0; i < 2; i++){
				emit(c, Jadd, a, a, a);
				branch(c, Vs, Done);
			}
			emit(c, Jaddi, a, a, 1);
			break;
		case Obinbyteat:
			if(!term(p, b) || a == b || !small(c, p, d))
				goto stop;
			if(!(p->bins & (1<<b))){
				boxheader(c, b);
				emit(c, Jmask, 17, 17, 7);
				emit(c, Jcmpi, 17, Bbin, 0);
				branch(c, Ne, Done);
			}
			emit(c, Juntag, 17, d, 0);
			emit(c, Jload, a, b, 1);
			emit(c, Jcmp, 17, a, 0);
			branch(c, Hs, Done); /* unsigned comparison rejects negative indices */
			emit(c, Jadd, 17, b, 17);
			emit(c, Jbyte, a, 17, 16);
			emit(c, Jshift, a, a, 0);
			emit(c, Jaddi, a, a, 1);
			break;
		default:
			goto stop;
		}
		p->shape[a] = 0;
		p->terms &= ~(1<<a);
		p->bins &= ~(1<<a);
		p->ints |= 1<<a;
		p->dirty |= 1<<a;
	}
stop:
	jump(c, Done);
}

static void
compile(LoopSite *site, NvFunc *f, CallSite *chain)
{
	Compiler *c;
	Path path;
	int i;

	if(site->keep < 1 || site->keep >= Regs)
		return;
	for(i = site->pc; i < f->ninsn; i++)
		if(!site->tagged && f->insn[i].op == Obinbyteat && f->insn[i].b == 1)
			site->binary = 1;
	c = mallocz(sizeof *c, 1);
	if(c == nil)
		return;
	c->chain = chain;
	c->func = f;
	c->keep = site->keep;
	jump(c, chain == nil ? ShortGrant+2 : Done+2);
	emit(c, Jmove, 0, 16, 0);
	emit(c, Jret, 0, 0, 0);
	/* Only a budget check can reach ShortGrant. Return the complement
	 * of the unspent work to distinguish it from a guard or path exit.
	 * The entry bound keeps ordinary work well below bit 63. */
	if(chain == nil){
		emit(c, Jinvert, 0, 16, 0);
		emit(c, Jret, 0, 0, 0);
	}
	emit(c, Jload, 16, 0, 0);
	memset(&path, 0, sizeof path);
	path.pc = site->pc;
	for(i = 1; i <= site->keep; i++){
		emit(c, Jload, i, 0, i);
		if(site->tagged)
			path.terms |= 1<<i;
		else if(i > site->binary)
			path.ints |= 1<<i;
	}
	if(site->binary)
		path.bins = 1<<1;
	path.start = c->n;
	lower(c, site, f, &path);
	while(c->pending && c->n < Maxops){
		path = c->paths[--c->pending];
		c->code[path.branch].d = c->n;
		lower(c, site, f, &path);
	}
	if((c->backedges || c->prefixes) && c->n < Maxops &&
	   (chain == nil || (c->returns && c->inlined == chain->depth-1))){
		site->text = nvjitgenerate(c->code, c->n);
		if(site->text != nil){
			published++;
			grids += c->grids;
			spills += c->spills;
			reloads += c->reloads;
		}
	}
	free(c);
}

uvlong
nvlooprun(NvExec *e, NvFunc *f, NvInsn *in, NvTerm *r, uvlong budget, int *resume)
{
	LoopSite *site;
	NvTerm snapshot[Slots+NvMaxreg];
	uvlong left, work, cost;
	int i, shortgrant, retry;

	retry = e->loopresume;
	e->loopresume = 0;
	*resume = in->a;
	if(sites == nil || e->module != module || !e->countedloops || budget == 0 ||
	   budget > 0x7fffffff || e->traceon || e->gcstress || e->gcpending ||
	   e->gcretry || e->guardfail >= 0 || e->heap.maxwords || e->work.max ||
	   e->branchpending || e->work.count >= NvWorkunit)
		return 0;
	site = &sites[f-module->func];
	if(site->text == nil){
		if(site->hits >= Hot || ++site->hits < Hot || published >= Maxsites)
			return 0;
		site->pc = in->a;
		site->keep = in->b;
		for(i = 1; i <= site->keep; i++)
			if((r[i]&NvTagmask) != NvTagint && !(i == 1 && nvtermkind(r[i]) == Vbin))
				site->tagged = 1;
		for(i = site->pc; i < f->ninsn; i++)
			if(f->insn[i].op == Otestlist || f->insn[i].op == Otestarity ||
			   (f->insn[i].op == Obinbyteat && f->insn[i].b != 1))
				site->tagged = 1;
		compile(site, f, nil);
		if(site->text == nil)
			return 0;
	}
	if(site->framewords && (e->nframe >= e->maxframe || e->sp+site->framewords > e->nstack))
		return 0;
	if(site->pc != in->a || site->keep != in->b)
		return 0;
	if(site->binary && (!NvBoxed(r[1]) || NvHdrkind(NvBoxptr(r[1])[0]) != Bbin))
		return 0;
	for(i = 1+site->binary; !site->tagged && i <= site->keep; i++)
		if((r[i]&NvTagmask) != NvTagint)
			return 0;
	memmove(snapshot+1, r+1, site->keep*sizeof *r);
	snapshot[Regs] = 0;
	snapshot[0] = (budget+1)*NvWorkunit - 1 - e->work.count;
	left = ((uvlong(*)(NvTerm*))site->text)(snapshot);
	shortgrant = left > snapshot[0];
	if(shortgrant)
		left = ~left;
	/* With no completed work, fall through to dispatch. Even repeated
	 * one-reduction grants must advance the interrupted iteration. */
	if(left == snapshot[0])
		return 0;
	if(snapshot[Regs]){
		*resume = snapshot[Regs]-1;
		for(i = 1; i < Regs; i++)
			if(snapshot[Regs+1] & (1<<i))
				r[i] = snapshot[i];
	}else
		memmove(r+1, snapshot+1, site->keep*sizeof *r);
	work = e->work.count + snapshot[0]-left;
	e->work.count = work%NvWorkunit;
	cost = work/NvWorkunit;
	/* Only scheduled executions can trade the unused tail of a slice
	 * for a fresh grant. Standalone callers retain exact stepping. */
	if(shortgrant && e->sched != nil){
		e->loopresume = (in-f->insn)+1;
		pauses++;
	}
	if(retry)
		resumes++;
	batches++;
	reductions += cost;
	return cost;
}

/* Bound expansion to a linear chain of distinct verified register calls.
 * Every header must be the normal callregs entry (no skipped prelude). */
static void
compilecall(CallSite *chain, int fn, int arity)
{
	NvFunc *f;
	NvInsn *in, *call;
	LoopSite *loop;
	int i, d, binary, recur, tagged;

	binary = tagged = 0;
	call = nil;
	for(d = 0; d < JitDepth; d++){
		if(fn < 0 || fn >= module->nfunc || arity < 1 || arity >= Regs)
			return;
		for(i = 0; i < d; i++)
			if(chain->map[i].fn == fn)
				return;
		f = &module->func[fn];
		loop = &chain->loops[d];
		loop->pc = arity+1;
		loop->keep = arity;
		call = nil;
		recur = 0;
		for(i = loop->pc; i < f->ninsn; i++){
			in = &f->insn[i];
			if(in->op == Ocallregs){
				if(call != nil)
					return;
				call = in;
			}
			if(in->op == Obinbyteat && in->b == 1)
				binary = 1;
			if(in->op == Otestlist || in->op == Otestarity ||
			   (in->op == Obinbyteat && in->b != 1))
				tagged = 1;
			if(in->op == Orecur && in->a == loop->pc && in->b == arity)
				recur++;
		}
		if(!recur)
			return;
		chain->map[d].fn = fn;
		chain->map[d].arity = arity;
		chain->words += NvFramehdr + f->nreg;
		chain->depth++;
		if(call == nil)
			break;
		fn = module->konst[call->b].call.index;
		arity = call->d;
	}
	if((chain->depth < 2 && !binary && !tagged) || call != nil)
		return;
	for(i = 0; i < chain->depth; i++){
		chain->loops[i].binary = binary && !tagged;
		chain->loops[i].tagged = tagged;
	}
	compile(chain->loops, &module->func[chain->map[0].fn], chain);
}

/* A suspended caller may reach its next backedge through smallrun.
 * Dispatch that recur in the general executor, where frames can change. */
int
nvloopready(NvExec *e, NvFunc *f, NvInsn *in)
{
	LoopSite *site;

	if(calls == nil || e->module != module || e->nframe <= 1)
		return 0;
	site = calls[f-module->func].loops;
	return site->text != nil && in->a == site->pc && in->b == site->keep;
}

uvlong
nvloopcall(NvExec *e, NvInsn *in, NvTerm *args, uvlong budget, NvJitCall *state)
{
	CallSite *chain;
	LoopSite *site;
	int i, fn, live, arity;
	uvlong left, work;

	if(calls == nil || e->module != module || !e->countedloops || budget == 0 ||
	   budget > 0x7fffffff || e->traceon || e->gcstress || e->gcpending ||
	   e->gcretry || e->guardfail >= 0 || e->heap.maxwords || e->work.max ||
	   e->work.count >= NvWorkunit)
		return 0;
	live = in->op == Orecur;
	arity = live ? in->b : in->d;
	fn = live ? e->stack[e->fp+NvFramefunc] : module->konst[in->b].call.index;
	chain = &calls[fn];
	site = chain->loops;
	if(site->text == nil){
		if(site->hits >= Hot || ++site->hits < Hot || published >= Maxsites)
			return 0;
		compilecall(chain, fn, arity);
		if(site->text == nil)
			return 0;
	}
	if(arity != site->keep || e->nframe+chain->depth-live > e->maxframe ||
	   (live ? e->fp : e->sp)+chain->words > e->nstack)
		return 0;
	if(site->binary && (!NvBoxed(args[0]) || NvHdrkind(NvBoxptr(args[0])[0]) != Bbin))
		return 0;
	for(i = site->binary; !site->tagged && i < arity; i++)
		if((args[i]&NvTagmask) != NvTagint)
			return 0;
	state->map = chain->map;
	memmove(state->r[0]+1, args, arity*sizeof *args);
	state->r[0][0] = (budget+1)*NvWorkunit - 1 - e->work.count;
	state->r[1][0] = 1;
	left = ((uvlong(*)(NvTerm*))site->text)(state->r[0]);
	if(left == state->r[0][0])
		return 0;
	work = e->work.count + state->r[0][0]-left;
	e->work.count = work%NvWorkunit;
	if(state->r[1][0] == 0)
		completed++;
	else{
		suspended++;
		if(state->r[1][0] > 1)
			nested++;
	}
	batches++;
	reductions += work/NvWorkunit;
	return work/NvWorkunit;
}
