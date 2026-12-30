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
 * fuel in work units, R17 is scratch. Only generated leaves may be called. No GC.
 * The snapshot is updated only after charging the committed instructions.
 */
enum {
	Hot = 64,
	MinTrial = 250, /* one quarter of the launcher quantum */
	Minprefix = 8, /* avoid a round trip for a few guards and moves */
	Regs = JitRegs,
	CompareRequest = 2, /* descent returned two terms in scratch */
	CompareVisits = 8*NvWorkunit, /* cap speculative comparison work */
	AtomRegs = 32,
	Maxpaths = 64,
	Done = 1, ShortGrant = 3,
};

typedef struct Arm Arm;
struct Arm {
	int pc, downcost, visits, upcost, words, stack, child;
	int tailcost, target;
	void *down, *up;
};
typedef struct Rebuild Rebuild;
static void freerebuild(Rebuild*);
static uvlong rebuilddown, rebuildreturns, constructed, constructcost;
static int rebuild, keycompare;
static uvlong keydescents, keyvisits, keylimits;
typedef struct LoopSite LoopSite;
typedef struct Path Path;
typedef struct Compiler Compiler;
struct LoopSite {
	Rebuild *rebuild;
	Arm *constructor;
	int hits, pc, keep, binary, tagged, framewords, builds, linked;
	int grids, helperarity;
	NvInsn *update; /* terminal allocating primitive, owned by module */
	int updateDst; /* retained register receiving its result */
	int callback; /* sampled kept register and function index, never a heap pointer */
	int suspendpc, childfn, childentry; /* verified direct-call restart map */
	uint savemask;
	LoopSite *helper; /* resolved only for the lifetime of this module */
	int entry; /* cached recur index + 1, -1 if unavailable */
	int unpack; /* zero unknown, -1 ineligible, otherwise tuple arity */
	uchar tried, useful; /* scheduled direct edge before chain promotion */
	int selfpc; /* return PC of a compiled recursive register call */
	int post; /* nonzero for a continuation starting after callregs */
	void *text;
};
typedef struct CallSite CallSite;
struct CallSite {
	LoopSite loops[JitDepth];
	NvJitFrame map[JitDepth];
	int depth, words;
	uchar adaptive;
};
struct Path {
	int pc, fuel, branch;
	int depth, start, direct;
	int words; /* unpublished constructor words since the last recur */
	uint ints, bins, terms, dirty;
	int shape[Regs]; /* exact boxed header on the successful test arm */
	uchar loc[NvMaxreg], owner[Regs];
	uint busy;
	int mapped; /* scratch layout differs from VM */
	int lost; /* an earlier temporary cannot be reconstructed */
	int pair; /* PC of checked get with a virtual result pair, or zero */
	int tags[8], ntags; /* elided tag projections on this path */
	int atom[AtomRegs]; /* constant index plus one, for compile-time tests */
};
struct Compiler {
	JitOp code[Maxops];
	int n, backedges, prefixes, pending;
	CallSite *chain;
	Path parent[JitDepth];
	int returns, inlined, hasapply;
	NvFunc *func;
	int keep, spills, reloads, grids;
	Path paths[Maxpaths];
};

static void freepairs(int);
static void initpairs(void);
static uvlong pairtail(NvExec*, NvFunc*, NvTerm*, int, uvlong, int*);
static NvModule *module;
NvJitProbes nvjitprobes;
static LoopSite *sites, *posts;
static uvlong entries, returned, continued, tails, handoffs, rematches;
static CallSite *calls;
static int attempts, limited;
static uvlong selfbatches, selfcost;
static int published, selfcalls, direct, nestedgrid, childresume;
static uvlong savedchild, savedsuffix;
static uvlong linkedruns, nestedruns, retries;
static uvlong completed, suspended, nested;
static uvlong updates, batches, reductions, pauses, resumes, builtwords;
static int grids, spills, reloads, callbacks, callbacksites;

/* A scheduler samples a hot callback privately. One compiler publishes
 * a fully initialized, flushed site. No scheduler waits for it. */
typedef struct Warm Warm;
typedef struct Batch Batch;
struct Warm {
	ushort hits, synced; /* hot at 64; one sync bit per immutable variant */
	int callback;
};
struct Batch {
	uvlong count, work, words, updates, pauses, resumes;
	uvlong returned, handoffs, rematches, migrations, shifted;
	Warm *warm;
	uchar pad[64];
};
static Batch solo, *workers;
static int nworker;
static void *arenaref;
static Along compiling;
static int variants;
typedef struct Shared Shared;
struct Shared {
	Along state;
	LoopSite *other; /* read only after acquiring Dual */
};
static Shared *shared;
enum { Cold, Ready, Rejected, Dual, Sealed };

/* Readers acquire state without taking the compiler lock. On 9front
 * ARM64 aswapl fences only after its store. Order all preceding writes
 * before exposing a site or releasing the compiler to the next writer.
 * The hosted exchange is already sequentially consistent. */
static void
releaseword(Along *word, long value)
{
#ifndef PLAN9PORT
	coherence();
#endif
	aswapl(word, value);
}

static int
sharedstart(NvModule *m, int n)
{
	int i;

	arenaref = nvjitshare(n);
	if(!arenaref)
		return 0;
	workers = mallocz(n*sizeof *workers, 1);
	shared = mallocz(m->nfunc*sizeof *shared, 1);
	if(workers && shared){
		for(i = 0; i < n; i++){
			workers[i].warm = mallocz(m->nfunc*sizeof(Warm), 1);
			if(!workers[i].warm)
				break;
		}
		if(i == n){
			nworker = n;
			return 1;
		}
		while(i)
			free(workers[--i].warm);
	}
	free(workers);
	workers = nil;
	free(shared);
	shared = nil;
	nvjitfree(arenaref);
	arenaref = nil;
	return 0;
}

/* No reader remains. Include single-scheduler batches in the same
 * aggregate diagnostics as the other single-scheduler compilers. */
static void
finishbatches(int stats)
{
	int i;
	Batch *b;

	for(i = 0; i < (workers ? nworker : 1); i++){
		b = workers ? workers+i : &solo;
		if(workers && stats)
			fprint(2, "stats: JIT worker %d %llud batches, %llud reductions, %llud migrations, %llud migrated resumes\n",
				i, b->count, b->work, b->migrations, b->shifted);
		batches += b->count;
		reductions += b->work;
		builtwords += b->words;
		updates += b->updates;
		pauses += b->pauses;
		resumes += b->resumes;
		returned += b->returned;
		handoffs += b->handoffs;
		rematches += b->rematches;
		free(b->warm);
	}
	memset(&solo, 0, sizeof solo);
	free(workers);
	workers = nil;
	if(shared){
		for(i = 0; i < module->nfunc; i++)
			if(shared[i].other){
				nvjitfree(shared[i].other->text);
				free(shared[i].other);
			}
		free(shared);
		shared = nil;
	}
	variants = 0;
	nworker = 0;
	nvjitfree(arenaref);
	arenaref = nil;
}

/* These controls apply only inside the opt-in JIT. */
static int
enabled(char *name)
{
	char *flag;
	int on;

	flag = getenv(name);
	on = flag == nil || *flag == 0 || strcmp(flag, "1") == 0;
	free(flag);
	return on;
}

/* Decide once per image. Only small, nonrecursive helpers with a
 * register entry, a tuple result and optional verified accessors are
 * worth probing. The emitter still has to prove every compiled path. */
static int
tuplecandidate(NvModule *m, NvFunc *f)
{
	NvInsn *v;
	int pc, fn, found;

	if(f->applypc < 2 || f->ninsn > 64)
		return 0;
	found = 0;
	for(pc = f->applypc; pc < f->ninsn; pc++){
		v = f->insn+pc;
		switch(v->op){
		case Otuple:
			found = 1;
			break;
		case Ocallregs:
			fn = m->konst[v->b].call.index;
			if(fn < 0 || !m->func[fn].accessarity)
				return 0;
			break;
		case Orecur: case Otailcall: case Ocall: case Oapply: case Otailapply:
			return 0;
		}
	}
	return found;
}

void
nvloopstart(NvModule *m, int schedulers)
{
	char *flag;
	int i;

	flag = getenv("nervous_loopjit");
	if(flag != nil && strcmp(flag, "1") == 0){
		/* Keep probe state with the sites, outside the immutable module. */
		sites = mallocz(m->nfunc * (sizeof *sites + 1), 1);
		if(sites != nil){
			module = m;
			/* A recursive walk branches inside one block and uses
			 * the actor stack. Only cross-block calls need Jcallleaf. */
			callbacks = enabled("nervous_callbackjit");
			if(schedulers != 1){
				if(!sharedstart(m, schedulers)){
					free(sites);
					sites = nil;
					module = nil;
					callbacks = 0;
				}else{
					variants = callbacks && enabled("nervous_callbackvariants");
					/* Only recur probes. Entry caches, call chains, pair
					 * promotion and post-call compilation remain private
					 * to the single-scheduler mode. */
					nvjitprobes.flags = (uchar*)(sites+m->nfunc);
					memset(nvjitprobes.flags, JitTryLoop, m->nfunc);
					nvjitprobes.image = m;
				}
				free(flag);
				return;
			}
			selfcalls = enabled("nervous_direct");
			direct = selfcalls && nvjitcanlink();
			rebuild = direct && enabled("nervous_rebuild");
			keycompare = rebuild && enabled("nervous_termjit");
			nestedgrid = direct && enabled("nervous_nested");
			if(direct){
				char *opt;

				opt = getenv("nervous_child");
				childresume = opt != nil && strcmp(opt, "1") == 0;
				free(opt);
			}
			posts = mallocz(m->nfunc * sizeof *posts, 1);
			calls = mallocz(m->nfunc * sizeof *calls, 1);
			if(direct && calls && enabled("nervous_pairs"))
				initpairs();
			nvjitprobes.flags = (uchar*)(sites+m->nfunc);
			memset(nvjitprobes.flags, JitTryLoop | JitTryEntry |
				(calls ? JitTryCall : 0) | (posts ? JitTryPost : 0), m->nfunc);
			if(direct && enabled("nervous_tuplejit"))
				for(i = 0; i < m->nfunc; i++)
					if(tuplecandidate(m, m->func+i))
						nvjitprobes.flags[i] |= JitTuple;
			nvjitprobes.image = m;
		}
	}
	free(flag);
}

void
nvloopstop(int stats)
{
	int i;

	finishbatches(stats);
	nvjitprobes.image = nil;
	nvjitprobes.flags = nil;
	freepairs(stats);
	if(stats && (rebuilddown || rebuildreturns))
		fprint(2, "stats: JIT rebuild %llud descents, %llud returns\n", rebuilddown, rebuildreturns);
	if(stats && constructed)
		fprint(2, "stats: JIT tuples %llud returns, %llud reductions\n", constructed, constructcost);
	constructed = constructcost = 0;
	rebuilddown = rebuildreturns = 0;
	if(stats && (keydescents || keylimits))
		fprint(2, "stats: JIT termcmp %llud descents, %llud visits, %llud limited\n",
			keydescents, keyvisits, keylimits);
	keydescents = keyvisits = keylimits = 0;
	rebuild = keycompare = 0;
	if(stats && selfbatches)
		fprint(2, "stats: JIT recursion %llud batches, %llud reductions\n", selfbatches, selfcost);
	selfbatches = selfcost = 0;
	if(stats && sites != nil)
		fprint(2, "stats: JIT direct %llud completed, %llud grid, %llud retries\n",
			linkedruns, nestedruns, retries);
	if(stats && sites != nil)
		fprint(2, "stats: JIT child %llud saved, %llud suffix\n", savedchild, savedsuffix);
	savedchild = savedsuffix = 0;
	selfcalls = direct = nestedgrid = childresume = 0;
	linkedruns = nestedruns = retries = 0;
	if(stats)
		fprint(2, "stats: loop JIT %d sites, %llud batches, %llud reductions\n",
			published, batches, reductions);
	if(stats && updates)
		fprint(2, "stats: JIT updates %llud committed\n", updates);
	updates = 0;
	if(stats)
		fprint(2, "stats: JIT heap %llud words committed\n", builtwords);
	if(stats && sites != nil){
		fprint(2, "stats: JIT admission %d attempts, %d limited, %lud loop bytes free\n",
			attempts, limited, nvjitroom());
		fprint(2, "stats: JIT callbacks %d sites\n", callbacksites);
		fprint(2, "stats: JIT code %d grid reads, %d spills, %d reloads\n", grids, spills, reloads);
		fprint(2, "stats: JIT slices %llud paused, %llud resumed\n", pauses, resumes);
	}
	if(stats && sites != nil)
		fprint(2, "stats: JIT frames %llud entered, %llud returned, %llud continued\n",
			entries, returned, continued);
	if(stats && sites != nil)
		fprint(2, "stats: JIT tail %llud entered\n", tails);
	if(stats && sites != nil)
		fprint(2, "stats: JIT matches %llud call exits, %llud after another arm\n",
			handoffs, rematches);
	handoffs = rematches = 0;
	if(posts != nil){
		for(i = 0; i < module->nfunc; i++)
			if(posts[i].text != nil)
				nvjitfree(posts[i].text);
		free(posts);
		posts = nil;
	}
	entries = returned = continued = tails = 0;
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
		for(i = 0; i < module->nfunc; i++){
			if(sites[i].rebuild)
				freerebuild(sites[i].rebuild);
			if(sites[i].constructor){
				nvjitfree(sites[i].constructor->up);
				free(sites[i].constructor);
			}
		}
		for(i = 0; i < module->nfunc; i++)
			if(sites[i].text != nil)
				nvjitfree(sites[i].text);
		free(sites);
	}
	sites = nil;
	module = nil;
	attempts = limited = 0;
	callbacks = callbacksites = 0;
	grids = spills = reloads = published = 0;
	batches = reductions = pauses = resumes = builtwords = 0;
}

#ifdef NVJITTEST
/* The grant oracle samples commits before and after a moving collection. */
void
nvloopcounts(uvlong *all, uvlong *grid, uvlong *discarded)
{
	*all = linkedruns;
	*grid = nestedruns;
	*discarded = retries;
}
#endif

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
enum { Spilled = Regs, Cursor = Regs+2, Room, Result, Slots, Window = Regs+1 };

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
		   ((in->op == Otuple || in->op == Ohslot || in->op == Ohput ||
		     in->op == Ohget || in->op == Ohremove) && v >= in->b && v-in->b < in->c) ||
		   ((in->op == Ocallregs || in->op == Oapply) && v >= in->c && v-in->c < in->d))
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
		/* Even dead scratch values are observable at a call boundary. */
		if(far || p->pair){
			if(!term(p, r))
				return 0;
			emit(c, Jstore, r, 0, Slots+v);
			p->loc[v] = Spilled;
			c->spills++;
		}else
			p->lost = 1;
	}
	p->owner[r] = 0;
	p->busy |= 1<<r;
	forget(p, r);
	return r;
}

/* The argument tuple, result pair and prior projections can be rebuilt
 * only while their source registers still denote the original values. */
static int
reserved(Compiler *c, Path *p, int v)
{
	NvInsn *get;
	int i;

	get = c->func->insn+p->pair;
	if(v == get[-1].a || (v >= get[-1].b && v-get[-1].b < 3) ||
	   v == get->a || v == get[4].a)
		return 1;
	for(i = 0; i < p->ntags; i++)
		if(p->tags[i] == v)
			return 1;
	return 0;
}

static int
physical(Compiler *c, Path *p, int v, int write)
{
	int r, old;

	if(write && p->pair && reserved(c, p, v)){
		p->pair = 0;
		p->lost = 1;
	}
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
	case Ohslot: case Oadd: case Osub: case Omul: case Obinbyteat:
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

/* Elided tuples and tags have no machine register. Only the checked
 * projection and materialization paths below may recover them. */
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

/* Recognize the same two projections on every arm. A subsequent
 * literal test can branch here without allocating the pair. */
static int
okarm(NvInsn *v, int result, int keep)
{
	return v[0].op == Otestarity && v[0].a == result && v[0].b == 2 &&
		v[1].op == Ogetelem && v[1].b == result && v[1].c == 0 &&
		v[1].a != result && v[1].a > keep &&
		v[2].op == Otestatom && v[2].a == v[1].a && atomis(v[2].b, "ok") &&
		v[3].op == Ogetelem && v[3].b == result && v[3].c == 1 && v[3].a > keep;
}

static int
nextarm(Compiler *c, Path *p, NvInsn *v)
{
	NvInsn *get;
	int src, dst;

	get = c->func->insn+p->pair;
	if(p->pc+2 >= c->func->ninsn || p->ntags == nelem(p->tags) ||
	   !okarm(v, get->a, c->keep) || v[1].a == v[3].a ||
	   reserved(c, p, v[1].a) || reserved(c, p, v[3].a))
		return 0;
	discard(p, v[1].a);
	p->busy = 0;
	src = physical(c, p, get[4].a, 0);
	dst = physical(c, p, v[3].a, 1);
	if(!term(p, src) || !dst)
		return 0;
	emit(c, Jmove, dst, src, 0);
	forget(p, dst);
	p->ints |= 1<<dst;
	p->dirty |= 1<<dst;
	p->tags[p->ntags++] = v[1].a;
	p->pc += 3;
	p->fuel += 3*NvWorkunit;
	return 1;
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
	}else if(!okarm(v+1, result, site->keep))
		return 0;
	if(p->pair || eq)
		p->lost = 1;
	p->pair = 0;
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
	/* Keep one exact reconstruction recipe per path. Reject aliases
	 * between any of the virtual writes and the original arguments. */
	if(!p->lost && arg->a != result && result != v[4].a &&
	   arg->a != v[2].a && arg->a != v[4].a && v[2].a != v[4].a &&
	   (uint)(arg->a-arg->b) >= 3 && (uint)(result-arg->b) >= 3 &&
	   (uint)(v[2].a-arg->b) >= 3 && (uint)(v[4].a-arg->b) >= 3){
		p->pair = p->pc;
		p->tags[0] = v[2].a;
		p->ntags = 1;
	}else
		p->lost = 1;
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

/* Bound the straight-line suffix ending at this site's recur. A single
 * check covers every constructor, including a tuple followed by a cons.
 * Calls, branches and non-loop exits keep the interpreter prefix path. */
static int
suffixwords(NvFunc *f, int pc, LoopSite *site)
{
	NvInsn *in;
	int words, end;

	words = 0;
	end = pc+64;
	for(; pc < f->ninsn && pc < end; pc++){
		in = &f->insn[pc];
		switch(in->op){
		case Otuple:
			if(in->c > 15)
				return 0;
			words += 1+in->c;
			break;
		case Ocons: words += 3; break;
		case Olistnil: words++; break;
		case Omove: case Oloadk: case Oadd: case Osub: case Omul:
			break;
		case Orecur:
			if(in->a == site->pc && in->b == site->keep && words <= 4095/sizeof(NvTerm))
				return words;
			return 0;
		default:
			return 0;
		}
	}
	return 0;
}

/* Reserve against the actor's current chunk only. R17 addresses unused
 * space. Write all fields before reusing the destination, which can also
 * be a source (in particular, the tail of a list under construction). */
static int
construct(Compiler *c, LoopSite *site, Path *p, NvInsn *in, int words)
{
	int i, n, kind, dst, src[Regs];

	if(words){
		emit(c, Jload, 17, 0, Room);
		emit(c, Jcmpi, 17, words, 0);
		branch(c, Lo, Done);
		site->builds = 1;
	}
	kind = in->op == Otuple ? Btuple : Blist;
	n = kind == Btuple ? in->c : in->op == Ocons ? 2 : 0;
	p->busy = 0;
	for(i = 0; i < n; i++){
		src[i] = kind == Btuple ? in->b+i : i == 0 ? in->b : in->c;
		pin(p, src[i]);
	}
	for(i = 0; i < n; i++){
		src[i] = physical(c, p, src[i], 0);
		if(src[i] && p->atom[src[i]]){
			/* Tests can keep an interned atom symbolic. A heap field
			 * needs the actual immediate term. */
			literal(c, src[i], module->konst[p->atom[src[i]]-1].atom);
			p->terms |= 1<<src[i];
			p->dirty |= 1<<src[i];
		}
		if(!term(p, src[i]))
			return 0;
	}
	dst = physical(c, p, in->a, 1);
	if(dst <= site->binary)
		return 0;
	if(in->op == Ocons){
		emit(c, Jcmpi, src[0], 0, 0);
		branch(c, Eq, Done);
		boxheader(c, src[1]);
		emit(c, Jmask, 17, 17, 7);
		emit(c, Jcmpi, 17, Blist, 0);
		branch(c, Ne, Done);
	}
	emit(c, Jload, 17, 0, Cursor);
	if(p->words)
		emit(c, Jaddi, 17, 17, p->words*sizeof(NvTerm));
	for(i = 0; i < n; i++)
		emit(c, Jstore, src[i], 17, 1+i);
	literal(c, dst, NvHdr(kind, n));
	emit(c, Jstore, dst, 17, 0);
	emit(c, Jmove, dst, 17, 0);
	forget(p, dst);
	p->shape[dst] = NvHdr(kind, n);
	p->terms |= 1<<dst;
	p->dirty |= 1<<dst;
	p->words += 1+n;
	return 1;
}

/* Nothing between the charge and the backedge can fail. A side exit
 * before the charge leaves both heap cursors at their last checkpoint. */
static void
commitwords(Compiler *c, int words)
{
	emit(c, Jload, 17, 0, Cursor);
	emit(c, Jaddi, 17, 17, words*sizeof(NvTerm));
	emit(c, Jstore, 17, 0, Cursor);
	emit(c, Jload, 17, 0, Room);
	emit(c, Jsubi, 17, 17, words);
	emit(c, Jstore, 17, 0, Room);
}

/* Commit the whole caller immediately before a call, including its
 * mapped and spilled temporaries. No failure or GC is possible after
 * charge. Window points into the live VM stack only during this leaf.
 * The VM still checks and charges the call itself. */
static void
callprefix(Compiler *c, LoopSite *site, Path *p)
{
	NvInsn *get, *arg;
	int i, r;

	if(!p->pair || p->lost || p->words || site->post || c->chain != nil)
		return;
	get = c->func->insn+p->pair;
	arg = get-1;
	for(i = 1; i < c->func->nreg; i++){
		r = i <= c->keep ? i : p->loc[i];
		if(r && r != Spilled && !term(p, r))
			return;
	}
	/* The argument triple and the returned pair are still visible.
	 * The helper's internal tuple was never exposed to this frame. */
	site->builds = 1;
	emit(c, Jload, 17, 0, Room);
	emit(c, Jcmpi, 17, 7, 0);
	branch(c, Lo, Done);
	charge(c, p->fuel-NvWorkunit);
	emit(c, Jload, 17, 0, Window);
	for(i = 1; i < c->func->nreg; i++){
		r = i <= c->keep ? i : p->loc[i];
		if(r && r != Spilled)
			emit(c, Jstore, r, 17, i);
	}
	for(i = c->keep+1; i < c->func->nreg; i++)
		if(p->loc[i] == Spilled){
			emit(c, Jload, 1, 0, Slots+i);
			emit(c, Jstore, 1, 17, i);
		}
	emit(c, Jload, 1, 0, Cursor);
	literal(c, 2, NvHdr(Btuple,3));
	emit(c, Jstore, 2, 1, 0);
	for(i = 0; i < 3; i++){
		emit(c, Jload, 2, 17, arg->b+i);
		emit(c, Jstore, 2, 1, 1+i);
	}
	emit(c, Jstore, 1, 17, arg->a);
	emit(c, Jaddi, 1, 1, 4*sizeof(NvTerm));
	literal(c, 2, NvHdr(Btuple,2));
	emit(c, Jstore, 2, 1, 0);
	literal(c, 2, module->konst[get[3].b].atom);
	emit(c, Jstore, 2, 1, 1);
	for(i = 0; i < p->ntags; i++)
		emit(c, Jstore, 2, 17, p->tags[i]);
	emit(c, Jload, 2, 17, get[4].a);
	emit(c, Jstore, 2, 1, 2);
	emit(c, Jstore, 1, 17, get->a);
	commitwords(c, 7);
	literal(c, 17, p->pc);
	emit(c, Jstore, 17, 0, Regs);
	/* Bit zero is never part of an ordinary prefix register mask. */
	literal(c, 17, p->ntags > 1 ? 3 : 1);
	emit(c, Jstore, 17, 0, Regs+1);
	c->prefixes++;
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
	if(c->chain != nil || site->post || p->direct || !site->tagged || p->mapped || cost < Minprefix*NvWorkunit)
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

/* A direct caller owns one private child snapshot beyond all of its
 * spills. The child may spill too, but cannot publish a prefix, allocate
 * or link another call. A failed attempt leaves no extra GC roots. */
enum {
	Savefuel = Slots+NvMaxreg, Savebase, Savelink, Commits, Child,
	Childregs = 32, Helper = Child+Slots+Childregs, Attempts, Snapwords,
	/* A rejected nested attempt can replay at most this much work. */
	Maxchild = 1000*NvWorkunit,
};
static void lower(Compiler*, LoopSite*, NvFunc*, Path*);

/* Only the verified callregs entry can be used as a child header. */
static int
linkable(LoopSite *child, int arity)
{
	int fn;

	fn = child - sites;
	return child->text != nil && child->pc == arity+1 && child->keep == arity &&
		child->tagged && !child->binary && !child->builds && !child->linked &&
		child->unpack >= 0 && (calls == nil || calls[fn].loops[0].text == nil);
}

/* Accept only a forward, straight-line continuation ending in a
 * constructing recur. In particular no calls, branch forks or exits can
 * publish a partial continuation. Lowering still checks every source. */
static int
directsuffix(NvFunc *f, int pc, LoopSite *site)
{
	NvInsn *in;
	int n;

	for(n = 0; n < 64 && pc < f->ninsn; n++){
		in = f->insn+pc++;
		switch(in->op){
		case Ojump:
			if(in->a < pc)
				return 0;
			pc = in->a;
			break;
		case Omove: case Oloadk: case Oadd: case Osub: case Omul:
			break;
		case Otuple: case Ocons: case Olistnil:
			return suffixwords(f, pc-1, site);
		default:
			return 0;
		}
	}
	return 0;
}

/* Parent fuel is saved before charging the prefix and the call.
 * Return the rollback target for any guard in the caller's suffix. */
static int
invokechild(Compiler *c, LoopSite *site, Path *p, LoopSite *child, int grid, int *shortundo)
{
	int i, n, miss, undo;

	if(grid){
		emit(c, Jload, 17, 0, Attempts);
		emit(c, Jaddi, 17, 17, 1);
		emit(c, Jstore, 17, 0, Attempts);
		literal(c, 17, Maxchild);
		emit(c, Jcmp, 16, 17, 0);
		branch(c, Lo, c->n+2);
		emit(c, Jmove, 16, 17, 0);
	}
	emit(c, Jstore, 16, 0, Child);
	literal(c, 17, 0);
	emit(c, Jstore, 17, 0, Child+Regs);
	literal(c, 17, 1);
	emit(c, Jstore, 17, 0, Child+Result);
	/* The private leaf ABI touches X0..X17 only. Preserve both the
	 * incoming X19 and LR, and keep the parent base in X19 across BLR. */
	emit(c, Jstore, 19, 0, Savebase);
	emit(c, Jstore, 30, 0, Savelink);
	emit(c, Jmove, 19, 0, 0);
	if(grid)
		emit(c, Jload, 17, 0, Helper);
	else
		literal(c, 17, (uintptr)child->text);
	emit(c, Jaddi, 0, 0, Child*sizeof(NvTerm));
	emit(c, Jcallleaf, 17, 0, 0);
	emit(c, Jmove, 16, 0, 0);
	emit(c, Jmove, 0, 19, 0);
	emit(c, Jload, 30, 0, Savelink);
	emit(c, Jload, 19, 0, Savebase);
	/* Only a charged return sets the child marker to one. */
	emit(c, Jload, 17, 0, Child+Regs);
	emit(c, Jcmpi, 17, 1, 0);
	n = c->n;
	branch(c, Eq, Done);
	/* A short child returns a complemented remainder, greater than
	 * its grant. Roll the whole uncommitted iteration back to the
	 * parent header. execute() rejects a yield without progress. */
	emit(c, Jload, 17, 0, Child);
	emit(c, Jcmp, 17, 16, 0);
	miss = c->n;
	branch(c, Hs, Done);
	*shortundo = c->n;
	/* A short child returns ~left, a short suffix has ordinary left.
	 * Retain both the precise remainder and the old rollback exit for
	 * standalone execution. Guard failures skip this block. */
	if(!grid && site->suspendpc){
		emit(c, Jstore, 16, 0, Helper);
		literal(c, 17, 1);
		emit(c, Jstore, 17, 0, Attempts);
	}
	emit(c, Jload, 16, 0, Savefuel);
	if(grid){
		/* With no committed work, reconstruct the grid match below. */
		emit(c, Jload, 17, 0, 0);
		emit(c, Jcmp, 16, 17, 0);
		branch(c, Lo, ShortGrant);
	}else
		jump(c, ShortGrant);
	if(miss < Maxops)
		c->code[miss].d = c->n;
	undo = c->n;
	emit(c, Jload, 16, 0, Savefuel);
	if(grid){
		/* Reconstruct the pre-call match from the last charged header.
		 * Disable further attempts for this invocation so the second
		 * pass takes callprefix, even on a permanent child guard miss. */
		literal(c, 17, 0);
		emit(c, Jstore, 17, 0, Helper);
		for(i = 1; i <= site->keep; i++)
			emit(c, Jload, i, 0, i);
		jump(c, p->start);
	}else
		jump(c, Done);
	if(n < Maxops)
		c->code[n].d = c->n;
	if(grid){
		/* Child[0] is its original bounded grant. Restore any work
		 * withheld from the child without rounding the remainder. */
		emit(c, Jload, 1, 0, Savefuel);
		emit(c, Jsubi, 1, 1, p->fuel);
		emit(c, Jload, 17, 0, Child);
		emit(c, Jsub, 1, 1, 17);
		emit(c, Jadd, 16, 16, 1);
	}
	return undo;
}

/* A suspended direct call needs every scratch register visible at
 * callregs, including dead arguments. The parent header occupies 1..keep.
 * Its unused slots through Regs-1 can hold the unchanged register map.
 * Refuse virtual atoms, remapped temporaries and checked grid paths. */
static void
childmap(Compiler *c, LoopSite *site, Path *p, int fn)
{
	NvFunc *callee;
	NvInsn *v;
	LoopSite *child;
	int i;

	if(!childresume || p->mapped || c->func->nreg > Regs || p->ntags)
		return;
	for(i = 1; i < AtomRegs; i++)
		if(p->atom[i])
			return;
	child = sites+fn;
	callee = module->func+fn;
	for(i = child->pc; i < callee->ninsn; i++){
		v = callee->insn+i;
		if(v->op == Orecur && v->a == child->pc && v->b == child->keep)
			break;
	}
	if(i == callee->ninsn)
		return;
	site->childfn = fn;
	site->childentry = i+1;
	site->suspendpc = p->pc;
	site->savemask = p->dirty;
	for(i = site->keep+1; i < c->func->nreg; i++)
		if(p->dirty & (1U<<i))
			spill(c, 0, i);
}

static int
directcall(Compiler *c, LoopSite *site, Path *p, NvInsn *in)
{
	NvFunc *callee;
	LoopSite *child;
	Path post;
	JitOp *op;
	int fn, i, r, first, undo, shortundo, n, before, need, grid;

	grid = p->pair != 0;

	if(!direct || c->chain || site->post || !site->tagged || site->binary ||
	   (grid && !nestedgrid) || p->words || p->lost || p->fuel > 4095 ||
	   in->a <= site->keep || in->d < 1 || in->d >= Regs ||
	   (p->dirty & ((1U<<(site->keep+1))-1)))
		return 0;
	fn = module->konst[in->b].call.index;
	if(fn < 0 || fn >= module->nfunc)
		return 0;
	callee = module->func+fn;
	child = sites+fn;
	if(grid){
		if(callee == c->func || callee->nreg > Childregs ||
		   (site->helper && (site->helper != child || site->helperarity != in->d)))
			return 0;
		/* Don't emit a second path for a non-loop callee. */
		for(i = in->d+1; i < callee->ninsn; i++)
			if(callee->insn[i].op == Orecur && callee->insn[i].a == in->d+1 &&
			   callee->insn[i].b == in->d)
				break;
		if(i == callee->ninsn)
			return 0;
	}else if(!linkable(child, in->d) || child->framewords || callee->nreg > Childregs)
		return 0;
	for(i = 1; i <= site->keep; i++)
		if(!term(p, i) || p->atom[i])
			return 0;
	need = directsuffix(c->func, p->pc, site);
	if(!need)
		return 0;
	/* One compiled parent may acquire its child after warming up. */
	if(site->linked && (!grid || !site->helper))
		return 0;
	/* The child snapshot cannot overlap any caller spill. */
	p->busy = 0;
	for(i = 0; i < in->d; i++){
		r = physical(c, p, in->c+i, 0);
		if(!term(p, r) || p->atom[r])
			return 0;
		emit(c, Jstore, r, 0, Child+i+1);
	}
	/* Decline before calling if the suffix cannot fit. The caller still
	 * owns both the heap and the last completely charged backedge. */
	site->builds = 1;
	site->linked = 1;
	if(!grid){
		requireframe(site, callee);
		childmap(c, site, p, fn);
	}else{
		site->helper = child;
		site->helperarity = in->d;
	}
	emit(c, Jload, 17, 0, Room);
	emit(c, Jcmpi, 17, need, 0);
	branch(c, Lo, Done);
	emit(c, Jstore, 16, 0, Savefuel);
	charge(c, p->fuel);
	shortundo = 0;
	undo = invokechild(c, site, p, child, grid, &shortundo);
	memset(&post, 0, sizeof post);
	post.start = p->start;
	post.pc = p->pc;
	post.direct = 1;
	for(i = 1; i <= site->keep; i++){
		emit(c, Jload, i, 0, i);
		post.terms |= 1U<<i;
	}
	r = physical(c, &post, in->a, 1);
	if(!r){
		jump(c, undo);
		return 1;
	}
	emit(c, Jload, r, 0, Child+1);
	post.terms |= 1U<<r;
	first = c->n;
	before = c->backedges;
	lower(c, site, c->func, &post);
	/* A checked arithmetic failure, invalid tail or short suffix must
	 * undo the child charge too. No suffix can fail after commitwords. */
	n = c->n;
	for(i = first; i < n; i++){
		op = c->code+i;
		if(op->op != Jbranch && op->op != Jjump)
			continue;
		if(op->d == ShortGrant && !grid)
			op->d = shortundo;
		else if(op->d == Done || op->d == ShortGrant)
			op->d = undo;
	}
	if(before == c->backedges)
		jump(c, undo);
	return 1;
}

/* Loop arithmetic and inlined leaves must take identical side exits. */
static int
arithmetic(Compiler *c, Path *p, int op, int a, int b, int d)
{
	int i;

	switch(op){
	case Oadd: case Osub:
		if(!small(c, p, b) || !small(c, p, d))
			return 0;
		/* Remove one tag before signed addition or subtraction. */
		emit(c, Jsubi, 17, d, 1);
		emit(c, op == Oadd ? Jadd : Jsub, a, b, 17);
		branch(c, Vs, Done);
		break;
	case Omul:
		if(!small(c, p, b) || !small(c, p, d))
			return 0;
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
	default:
		return 0;
	}
	return 1;
}

/* Keep only the register and function number. A later call can have
 * a different environment, even when the function is the same. */
static int
callbackkey(NvTerm *r, int i)
{
	vlong id;

	if(nvtermkind(r[i]) != Vfun)
		return 0;
	id = nvtermint(NvBoxptr(r[i])[1]);
	if(id>>16 != module->generation || (id&65535) >= module->nfunc)
		return 0;
	return (i<<16) | (id&65535);
}

/* Sample the same loop-carried function twice at warmup. Dynamic guards
 * below are still required on every visit. Different actors can share
 * the same loop and a single actor can change callbacks mid-loop. */
static int
candidate(NvTerm *r, int keep)
{
	int i, key;

	for(i = 1; i <= keep && i < Regs; i++){
		key = callbackkey(r, i);
		if(key)
			return key;
	}
	return 0;
}

/* A terminal update can only be followed by moves and the exact
 * backedge. Stage the arguments and next header in private scratch.
 * Reject the path unless the last move installs the callback result.
 * Only the runtime can authorize the allocation and commit the header. */
static int
updateexit(Compiler *c, LoopSite *site, Path *p, NvInsn *op, int *args, int dst, int fuel)
{
	NvInsn *v;
	int pc, i, result, next[Regs];

	if(c->chain || !site->tagged || site->update || site->selfpc || site->post ||
	   p->direct || p->pair || p->words || dst <= site->keep)
		return 0;
	for(i = 0; i < op->c; i++)
		if(!term(p, args[i]))
			return 0;
	for(i = 1; i <= site->keep; i++)
		next[i] = i;
	result = 0;
	for(pc = p->pc; pc < c->func->ninsn && pc-p->pc <= Regs; pc++){
		v = c->func->insn+pc;
		fuel += NvWorkunit;
		if(v->op == Orecur){
			if(!result || v->a != site->pc || v->b != site->keep || fuel > 4095)
				return 0;
			for(i = 1; i <= site->keep; i++)
				if(i != result && !term(p, next[i]))
					return 0;
			charge(c, fuel);
			for(i = 0; i < op->c; i++)
				emit(c, Jstore, args[i], 0, Child+i);
			for(i = 1; i <= site->keep; i++)
				if(i != result)
					emit(c, Jstore, next[i], 0, Child+3+i);
			site->update = op;
			site->updateDst = result;
			c->prefixes++;
			return 1;
		}
		if(result || v->op != Omove || !v->a || v->a > site->keep || !v->b)
			return 0;
		if(v->b == dst)
			result = v->a;
		else
			next[v->a] = v->b <= site->keep ? next[v->b] : p->loc[v->b];
	}
	return 0;
}

/* Fold a positive wide constant into a checked tagged multiply.
 * An unsigned guard also rejects negative inputs. A nonnegative
 * remainder modulo a power of two can keep its tag while masking. */
static int
leafarith(Compiler *c, Path *p, int op, int a, int b, int d, vlong k)
{
	if(op == Omul && k > 0x7fffffffLL){
		if(!small(c, p, b))
			return 0;
		literal(c, 17, (((uvlong)NvMaxsmall/k+1)<<2) | NvTagint);
		emit(c, Jcmp, b, 17, 0);
		branch(c, Hs, Done);
		/* (k-1)*(4*x) + (4*x+1) */
		literal(c, a, k-1);
		emit(c, Jsubi, 17, b, 1);
		emit(c, Jmadd, a, 17, b);
		return 1;
	}
	if(op == Orem && k > 0 && !(k & (k-1))){
		if(!small(c, p, b))
			return 0;
		emit(c, Jcmpi, b, 0, 0);
		branch(c, Lt, Done);
		emit(c, Jsubi, 17, d, 2); /* tagged k minus two is 4*k-1 */
		emit(c, Jand, a, b, 17);
		return 1;
	}
	return arithmetic(c, p, op, a, b, d);
}

/* Inline a verified straight-line leaf. Keep its temporaries disjoint
 * from the caller until the backedge or a terminal update exit. */
static int
inlineleaf(Compiler *c, LoopSite *site, Path *p, NvInsn *in)
{
	NvFunc *f;
	NvInsn *v;
	NvConst *k;
	int fn, n, env, src, dst, i, a, b, d, pc, reg[Regs];
	vlong constants[Regs];
	uint temps;
	uvlong id;

	if(!callbacks || c->chain || site->post || p->pair || p->words ||
	   in->a <= site->keep || (in->a >= in->c && in->a-in->c < in->d))
		return 0;
	src = 0;
	if(in->op == Oapply){
		src = in->b;
		if(!site->callback || src != (site->callback>>16) || !term(p, src))
			return 0;
		fn = site->callback & 65535;
	}else{
		/* A verified callregs already has a fixed target and enters
		 * beyond the prologue. It has no environment to validate. */
		fn = module->konst[in->b].call.index;
		if(fn < 0 || fn >= module->nfunc)
			return 0;
	}
	f = module->func+fn;
	n = f->applypc-1;
	env = n-in->d;
	/* A closure header must fit the 12-bit compare immediate. */
	if(env < 0 || env+1 > 15 || (!src && env != 0) || f->nreg > Regs)
		return 0;
	p->busy = 0;
	for(i = 0; i < in->d; i++)
		pin(p, in->c+i);
	memset(reg, 0, sizeof reg);
	for(i = 0; i < in->d; i++){
		b = physical(c, p, in->c+i, 0);
		if(!term(p, b))
			return 0;
		reg[1+env+i] = b;
	}
	dst = physical(c, p, in->a, 1);
	if(!dst)
		return 0;
	if(src){
		/* Compare the full tagged identity. The captured terms themselves
		 * must be loaded from this invocation, even on a cache hit. */
		boxheader(c, src);
		emit(c, Jcmpi, 17, NvHdr(Bfun, env+1), 0);
		branch(c, Ne, Done);
		id = ((uvlong)module->generation<<16) | fn;
		literal(c, dst, (id<<2) | NvTagint);
		emit(c, Jload, 17, src, 1);
		emit(c, Jcmp, 17, dst, 0);
		branch(c, Ne, Done);
	}
	memset(constants, 0, sizeof constants);
	temps = 0;
	for(i = 1; i <= env; i++){
		a = take(c, p);
		if(!a)
			return 0;
		reg[i] = a;
		temps |= 1U<<a;
		emit(c, Jload, a, src, i+1);
		p->terms |= 1U<<a;
	}
	for(pc = f->applypc; pc < f->ninsn && pc <= 2*Regs; pc++){
		v = f->insn+pc;
		if(src && (v->op == Ohput || v->op == Ohremove) &&
		   pc+1 < f->ninsn && v[1].op == Oreturn && v[1].a == v->a){
			if(updateexit(c, site, p, v, reg+v->b, in->a, p->fuel+(pc+2)*NvWorkunit)){
				requireframe(site, f);
				c->hasapply = 1;
			}
			return 0; /* stop lowering this path at the runtime exit */
		}
		if(v->op == Oreturn){
			b = reg[v->a];
			if(!term(p, b))
				return 0;
			emit(c, Jmove, dst, b, 0);
			for(i = 1; i < Regs; i++)
				if(temps & (1U<<i))
					forget(p, i);
			forget(p, dst);
			p->terms |= 1U<<dst;
			p->dirty |= 1U<<dst;
			p->busy = 0;
			/* lower charged the call. Both include the body and
			 * return. Only apply also executes the unpack sequence. */
			p->fuel += (pc+1 - (src ? 0 : f->applypc))*NvWorkunit;
			requireframe(site, f);
			if(src)
				c->hasapply = 1;
			return 1;
		}
		if(v->op != Oloadk && v->op != Omove && v->op != Oadd &&
		   v->op != Osub && v->op != Omul && v->op != Orem)
			return 0;
		if(!v->a || reg[v->a])
			return 0;
		if(v->op == Omove){
			if(!term(p, reg[v->b]))
				return 0;
			reg[v->a] = reg[v->b];
			constants[v->a] = constants[v->b];
			continue;
		}
		a = take(c, p);
		if(!a)
			return 0;
		reg[v->a] = a;
		temps |= 1U<<a;
		if(v->op == Oloadk){
			k = module->konst+v->b;
			if(k->kind != Kint || k->ival < NvMinsmall || k->ival > NvMaxsmall)
				return 0;
			constants[v->a] = k->ival;
			literal(c, a, ((uvlong)k->ival<<2) | NvTagint);
		}else{
			b = reg[v->b];
			d = reg[v->c];
			if(!leafarith(c, p, v->op, a, b, d, constants[v->c]))
				return 0;
		}
		p->ints |= 1U<<a;
	}
	return 0;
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
		if(site->selfpc && in->op != Orecur && in->op != Omove && in->op != Ojump &&
		   in->op != Oloadk && in->op != Oadd && in->op != Osub && in->op != Omul &&
		   in->op != Oapply && in->op != Ocallregs)
			break;
		if(in->op == Orecur){
			if(a != site->pc || b != site->keep)
				break;
			for(i = 1+site->binary; i <= b; i++)
				if(site->tagged ? !term(p, i) : !integer(p, i))
					goto stop;
			charge(c, p->fuel);
			if(site->selfpc){
				emit(c, Jload, 17, 0, Window);
				emit(c, Jsubi, 17, 17, (NvFramehdr+f->nreg)*sizeof(NvTerm));
				emit(c, Jstore, 17, 0, Window);
				for(i = 1; i <= b; i++)
					spill(c, 0, i);
				jump(c, p->start);
				c->backedges++;
				return;
			}
			if(p->words)
				commitwords(c, p->words);
			if(p->direct){
				emit(c, Jload, 17, 0, Commits);
				emit(c, Jaddi, 17, 17, 1);
				emit(c, Jstore, 17, 0, Commits);
			}
			for(i = 1; i <= b; i++)
				if(p->dirty & (1<<i))
					spill(c, p->depth, i);
			checkpoint(c, p->depth+1);
			jump(c, p->start);
			c->backedges++;
			return;
		}
		if(p->pair && in->op == Otestarity && nextarm(c, p, in))
			continue;
		if(p->pair && (in->op == Ocallregs || in->op == Ocall)){
			if(nestedgrid && c->n+3 < Maxops && in->op == Ocallregs &&
			   c->chain == nil && !site->post){
				/* Keep the normal pre-call checkpoint for an unavailable
				 * child, including the virtual pair and all projections.
				 * Once the child is linked the matched byte dies at recur. */
				Path candidate;
				int skip;

				candidate = *p;
				emit(c, Jload, 17, 0, Helper);
				emit(c, Jcmpi, 17, 0, 0);
				skip = c->n;
				branch(c, Eq, Done);
				if(!directcall(c, site, &candidate, in))
					c->n = skip-2;
				else if(skip < Maxops)
					c->code[skip].d = c->n;
			}
			callprefix(c, site, p);
			break;
		}
		if(in->op == Ohput || in->op == Ohremove){
			int args[3];

			/* Verified ranges have exactly two or three operands. */
			p->busy = 0;
			for(i = 0; i < d; i++)
				pin(p, b+i);
			for(i = 0; i < d; i++)
				args[i] = physical(c, p, b+i, 0);
			updateexit(c, site, p, in, args, a, p->fuel);
			break;
		}
		if(in->op == Oapply || (site->selfpc && in->op == Ocallregs)){
			if(!inlineleaf(c, site, p, in))
				break;
			continue;
		}
		if(in->op == Ocallregs){
			if(site->post)
				break;
			if(c->chain == nil && (projection(c, site, p, in) || choice(c, site, p, in)))
				continue;
			if(directcall(c, site, p, in))
				return;
			if(site->tagged && inlineleaf(c, site, p, in))
				continue;
			if(!descend(c, p, in))
				break;
			continue;
		}
		if(in->op == Oreturn){
			if(c->chain == nil && !site->post){
				/* A root return still requires fragment copying. A normal
				 * return commits just the value and the exact path cost. */
				a = physical(c, p, a, 0);
				if(!term(p, a))
					break;
				emit(c, Jload, 17, 0, Result);
				emit(c, Jcmpi, 17, 0, 0);
				branch(c, Eq, Done);
				charge(c, p->fuel);
				emit(c, Jstore, a, 0, 1);
				literal(c, 17, 1);
				emit(c, Jstore, 17, 0, Regs);
				break;
			}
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
			if(c->chain == nil && !site->post && !p->words && in->op == Otuple && gridread(c, site, p, in))
				continue;
			if(c->chain == nil && site->tagged){
				int words;

				words = p->words ? 0 : suffixwords(f, p->pc-1, site);
				if(p->words || words){
					if(!construct(c, site, p, in, words))
						break;
					continue;
				}
			}
			prefix(c, site, p);
			break;
		}
		if(in->op == Ohslot){
			if(c->chain != nil || !site->tagged || p->direct) break;
			d = b+1;
		}
		if(c->chain == nil && !allocate(c, p, in->op, &a, &b, &d))
			break;
		if(in->op == Otestatom){
			if(a >= AtomRegs || d < p->pc || module->konst[b].atom == NvNil)
				break;
			if(p->atom[a]){
				if(module->konst[p->atom[a]-1].atom != module->konst[b].atom)
					p->pc = d;
			}else{
				/* A direct child commit cannot be unwound by a
				 * deferred failure arm in the parent. */
				if(p->direct || !term(p, a) || nvavlowns(module, f))
					break;
				literal(c, 17, module->konst[b].atom);
				emit(c, Jcmp, a, 17, 0);
				if(!forkpath(c, p, Eq, d))
					break;
			}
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
		case Oadd: case Osub: case Omul:
			if(!arithmetic(c, p, in->op, a, b, d))
				goto stop;
			break;
		case Ohslot:
			if(!term(p, b) || a == b || a == d || !small(c, p, d))
				goto stop;
			boxheader(c, b);
			emit(c, Jmask, a, 17, 7);
			emit(c, Jcmpi, a, Btuple, 0);
			branch(c, Ne, Done);
			/* length << 8, shifted down six, versus 4*index+1.
			 * The unsigned comparison also rejects negative indices. */
			emit(c, Juntag, 17, 17, 0);
			emit(c, Juntag, 17, 17, 0);
			emit(c, Juntag, 17, 17, 0);
			value = nvatomlookup("false");
			if(!value || c->n+12 >= Maxops) goto stop;
			literal(c, a, value);
			emit(c, Jcmp, d, 17, 0);
			i = c->n;
			branch(c, Hs, Done);
			emit(c, Jadd, 17, d, d);
			emit(c, Jsubi, 17, 17, 2);
			emit(c, Jadd, 17, b, 17);
			emit(c, Jload, a, 17, 1);
			c->code[i].d = c->n;
			p->shape[a] = 0;
			p->terms |= 1<<a;
			p->ints &= ~(1<<a);
			p->bins &= ~(1<<a);
			p->dirty |= 1<<a;
			continue;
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

/* A verified self call followed by a tail recurrence has just one return
 * layout, however many times it nests. Accept a guarded tuple split and
 * a straight-line, nonallocating suffix. Registers below the destination
 * are exactly the initialized parent window, including dead temporaries.
 * Require a single definition of each scratch register before the call. */
static int
selfcall(NvFunc *f, LoopSite *site)
{
	NvInsn *v, *in;
	int pc, next, k, node, arity;

	pc = site->pc;
	k = site->keep;
	if(!selfcalls || site->post || !site->tagged || site->binary ||
	   pc != k+1 || pc+3 >= f->ninsn)
		return 0;
	v = f->insn+pc;
	node = v[0].a;
	if(v[0].op != Otestatom || node < 1 || node > k || v[0].c != pc+2 ||
	   module->konst[v[0].b].atom == NvNil ||
	   v[1].op != Oreturn || v[1].a < 1 || v[1].a > k ||
	   v[2].op != Otestarity || v[2].a != node || v[2].b > 15)
		return 0;
	arity = v[2].b;
	next = k+1;
	for(pc += 3; pc < f->ninsn && next < Regs; pc++, next++){
		in = f->insn+pc;
		if(in->a != next)
			return 0;
		if(in->op == Ocallregs){
			if(module->konst[in->b].call.index != f-module->func ||
			   in->d != k || in->c < 1 || in->c+k > next)
				return 0;
			return pc+1;
		}
		if(in->op == Ogetelem && in->b == node && in->c >= 0 && in->c < arity)
			continue;
		if(in->op != Omove || in->b < 1 || in->b >= next)
			return 0;
	}
	return 0;
}

/* Window points into the existing actor stack. Save a complete caller
 * before descending. On return keep the child checkpoint untouched until
 * every guard and the entire suffix charge succeed. The native stack
 * never grows. No allocation, runtime call or collection occurs here. */
static void
selfloop(Compiler *c, LoopSite *site, NvFunc *f, Path *p)
{
	NvInsn *v, *call, *in;
	int i, k, back, bytes;

	k = site->keep;
	bytes = (NvFramehdr+f->nreg)*sizeof(NvTerm);
	v = f->insn+site->pc;
	call = f->insn+site->selfpc-1;
	literal(c, 17, module->konst[v->b].atom);
	emit(c, Jcmp, v->a, 17, 0);
	back = c->n;
	branch(c, Eq, Done);
	boxheader(c, v->a);
	emit(c, Jcmpi, 17, NvHdr(Btuple,v[2].b), 0);
	branch(c, Ne, Done);
	emit(c, Jload, 17, 0, Window);
	emit(c, Jload, k+1, 0, Result);
	emit(c, Jcmp, 17, k+1, 0);
	branch(c, Hs, Done);
	/* Skip the base return. callregs enters after the unpack prologue. */
	charge(c, (site->selfpc-site->pc-1)*NvWorkunit);
	for(in = v+3; in < call; in++)
		if(in->op == Ogetelem)
			emit(c, Jload, in->a, in->b, in->c+1);
		else
			emit(c, Jmove, in->a, in->b, 0);
	for(i = 1; i < call->a; i++)
		emit(c, Jstore, i, 17, i);
	emit(c, Jaddi, 17, 17, bytes);
	emit(c, Jstore, 17, 0, Window);
	for(i = 1; i <= k; i++){
		emit(c, Jmove, i, call->c+i-1, 0);
		spill(c, 0, i);
	}
	jump(c, p->start);

	/* Stop at the outer base case. An ordinary return may need to
	 * copy a root result, or its caller may have a different layout. */
	if(back >= Maxops)
		return;
	c->code[back].d = c->n;
	emit(c, Jload, 17, 0, Window);
	emit(c, Jload, k+1, 0, Room);
	emit(c, Jcmp, 17, k+1, 0);
	branch(c, Eq, Done);
	emit(c, Jsubi, 17, 17, bytes);
	emit(c, Jmove, call->a, v[1].a, 0);
	for(i = 1; i <= call->a; i++){
		if(i < call->a)
			emit(c, Jload, i, 17, i);
		if(i > k){
			p->loc[i] = i;
			p->owner[i] = i;
		}
		p->terms |= 1U<<i;
	}
	p->pc = site->selfpc;
	p->fuel = 2*NvWorkunit; /* testatom and return */
	lower(c, site, f, p);
}

/* Called once when a candidate reaches Hot. Charge before scanning
 * bytecode, including failed matches, oversized code and failed flushes.
 * AVL recognition and publication have their own independent limits. */
static int
trycompile(void)
{
	if(attempts >= Maxlooptries || nvjitroom() == 0){
		limited++;
		return 0;
	}
	attempts++;
	return 1;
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
	if(site->post){
		/* All non-retained temporaries except the call result start
		 * unmapped. Reading one rejects the path before any commit. */
		path.pc = site->post;
		path.start = Done;
		i = physical(c, &path, f->insn[site->post-1].a, 1);
		if(!i){
			free(c);
			return;
		}
		emit(c, Jload, i, 0, Result);
		path.terms |= 1<<i;
		path.dirty |= 1<<i;
	}
	if(chain == nil && (site->selfpc = selfcall(f, site)) != 0){
		site->unpack = -1;
		selfloop(c, site, f, &path);
	}else
		lower(c, site, f, &path);
	while(c->pending && c->n < Maxops){
		path = c->paths[--c->pending];
		c->code[path.branch].d = c->n;
		lower(c, site, f, &path);
	}
	/* An update site has exactly one committing exit and cannot
	 * borrow the heap cursor, link another loop or publish a prefix. */
	if((c->backedges || c->prefixes) && c->n < Maxops &&
	   (!site->update || (!c->backedges && c->prefixes == 1 && !site->builds && !site->linked)) &&
	   (chain == nil || (c->returns && c->inlined == chain->depth-1))){
		site->grids = c->grids;
		site->text = nvjitgenerate(c->code, c->n, JitLoop);
		if(site->text != nil){
			published++;
			callbacksites += c->hasapply;
			if(!c->hasapply)
				site->callback = 0;
			if(c->prefixes)
				site->unpack = -1;
			grids += c->grids;
			spills += c->spills;
			reloads += c->reloads;
		}
	}
	free(c);
}

static int
eligible(NvExec *e, uvlong budget)
{
	return !(sites == nil || e->module != module || !e->countedloops || budget == 0 ||
	   budget > 0x7fffffff || e->traceon || e->gcstress || e->gcpending ||
	   e->gcretry || e->guardfail >= 0 || e->heap.maxwords || e->work.max ||
	   e->branchpending || e->work.count >= NvWorkunit);
}

/* A recursive register call without a recur backedge can still be hot.
 * Compile one guarded descent and one constructor ending in return per
 * call site. Keep the real frame as the checkpoint until the last guard.
 * Never embed an actor address or call a helper on the native stack. */
typedef struct Trace Trace;
typedef struct Split Split;
struct Rebuild {
	int hits, n, recent;
	Arm arm[2], leaf;
};
struct Trace {
	Path types;
	int reg[NvMaxreg];
	uchar dirty[NvMaxreg];
	int next, helper;
};
/* A standalone constructor may fork once. Both paths must prove the
 * same reservation, but can return different reduction charges. */
struct Split {
	Trace other;
	int pc, branch, cost;
};

/* R1 points to the current frame registers. Moves only change the
 * compile-time bindings. A tail helper has no access to its old frame. */
static int
readslot(Compiler *c, Trace *t, int v)
{
	int a;

	if(t->reg[v])
		return t->reg[v];
	if(t->helper || t->next >= Regs)
		return 0;
	a = t->next++;
	emit(c, Jload, a, 1, v);
	t->types.terms |= 1U<<a;
	return t->reg[v] = a;
}

static int
projectable(Compiler *c, Trace *t, int a, int n)
{
	if(!a || n < 0 || n > 15)
		return 0;
	if(t->types.shape[a] != NvHdr(Btuple,n)){
		boxheader(c, a);
		emit(c, Jcmpi, 17, NvHdr(Btuple,n), 0);
		branch(c, Ne, Done);
		t->types.shape[a] = NvHdr(Btuple,n);
	}
	return 1;
}

/* Prove that the constructor is the result. No effect, failure, GC
 * point or branch depending on the allocated value may follow it. */
static int
finaltuple(Compiler *c, Trace *t, NvFunc *f, int pc, Arm *arm, int standalone)
{
	int i, src[Regs], result, n;
	NvInsn *v, *in;

	v = f->insn+pc;
	n = v->c;
	if(n < 1 || n > nelem(src))
		return 0;
	result = v->a;
	for(;;){
		if(++pc >= f->ninsn || pc-(v-f->insn) > 16)
			return 0;
		in = f->insn+pc;
		arm->upcost++;
		if(in->op == Omove && in->b == result)
			result = in->a;
		else if(in->op == Ojump && in->a > pc)
			pc = in->a-1;
		else if(in->op == Oreturn && in->a == result)
			break;
		else
			return 0;
	}
	for(i = 0; i < n; i++)
		if(!(src[i] = readslot(c, t, v->b+i)))
			return 0;
	/* The caller checked the entire reservation. No exits after here. */
	emit(c, Jload, 0, 0, 1);
	literal(c, 17, NvHdr(Btuple,n));
	emit(c, Jstore, 17, 0, 0);
	for(i = 0; i < n; i++)
		emit(c, Jstore, src[i], 0, i+1);
	if(standalone){
		/* R16 counts one saved instruction per atom accessor arm. */
		literal(c, 0, arm->upcost);
		emit(c, Jsub, 0, 0, 16);
	}
	emit(c, Jret, 0, 0, 0);
	arm->words = 1+n;
	return 1;
}

/* A failed ordering test may select a different tail helper. Forward
 * its four arguments to the executor if the entire arm consists of
 * moves, tuple, tailcall. Returning 1 requests that transfer. */
static int
tailarm(Compiler *c, Trace *t, NvFunc *f, int pc, Arm *arm)
{
	int i, j, fn, src[4];
	NvInsn *v;

	if(!t->helper || arm->tailcost || pc+5 >= f->ninsn)
		return 0;
	v = f->insn+pc;
	if(v[4].op != Otuple || v[4].c != 4 ||
	   v[5].op != Otailcall || v[5].b != v[4].a)
		return 0;
	fn = module->konst[v[5].a].call.index;
	if(fn < 0 || module->func[fn].applypc != 5)
		return 0;
	for(i = 0; i < 4; i++){
		if(v[i].op != Omove || v[i].a != v[4].b+i)
			return 0;
		j = v[i].b-v[4].b;
		src[i] = j >= 0 && j < i ? src[j] : t->reg[v[i].b];
		if(!src[i])
			return 0;
	}
	for(i = 0; i < 4; i++)
		emit(c, Jstore, src[i], 0, 2+i);
	literal(c, 0, 1);
	emit(c, Jret, 0, 0, 0);
	arm->target = fn;
	arm->tailcost = arm->upcost+4+7;
	return 1;
}

/* A descent is read-only until its final stores. For the first termcmp
 * only, ask the executor to compare other terms using the language's
 * order. On reentry use the tagged result only for the exact same two
 * operands. A sibling trace may share that comparison at this depth.
 * Later termcmp instructions still require two small integers. */
static int
descentcmp(Compiler *c, Trace *t, Arm *arm, int a, int b, int d)
{
	int general, cached, left, right, end;

	cached = left = right = 0;
	general = keycompare && !arm->visits;
	if(general){
		if(!term(&t->types, b) || !term(&t->types, d) || c->n+32 >= Maxops)
			return 0;
		emit(c, Jload, a, 0, 1);
		emit(c, Jcmpi, a, 0, 0);
		cached = c->n;
		branch(c, Ne, Done);
		emit(c, Jmask, 17, b, 3);
		emit(c, Jcmpi, 17, NvTagint, 0);
		left = c->n;
		branch(c, Ne, Done);
		emit(c, Jmask, 17, d, 3);
		emit(c, Jcmpi, 17, NvTagint, 0);
		right = c->n;
		branch(c, Ne, Done);
	}else if(!small(c, &t->types, b) || !small(c, &t->types, d))
		return 0;

	/* Every comparison costs at least one visit. Only the result
	 * is known to be a small integer on both paths. */
	arm->visits++;
	t->types.ints |= 1U<<a;
	literal(c, a, NvTagint);
	emit(c, Jcmp, b, d, 0);
	branch(c, Eq, c->n+5);
	branch(c, Lt, c->n+3);
	emit(c, Jaddi, a, a, 4);
	jump(c, c->n+2);
	emit(c, Jsubi, a, a, 4);
	if(general){
		end = c->n;
		jump(c, Done);
		c->code[left].d = c->code[right].d = c->n;
		emit(c, Jstore, b, 0, 2);
		emit(c, Jstore, d, 0, 3);
		literal(c, 0, CompareRequest);
		emit(c, Jret, 0, 0, 0);
		c->code[cached].d = c->n;
		emit(c, Jload, 17, 0, 2);
		emit(c, Jcmp, b, 17, 0);
		branch(c, Ne, Done);
		emit(c, Jload, 17, 0, 3);
		emit(c, Jcmp, d, 17, 0);
		branch(c, Ne, Done);
		c->code[end].d = c->n;
	}
	return 1;
}

/* Argument 0 points to the registers and, for constructors, a heap
 * cursor. Recursive returns also have four slots for tail arguments.
 * Descents have a comparison result slot and two operand slots.
 * A guard miss returns nil. Recursive paths return CompareRequest,
 * 1 for a descent or tail transfer, or a new tuple. Standalone paths
 * (split != nil) return their charge and use the supplied heap cursor. */
static int
rebuildpath(Compiler *c, NvFunc *f, Arm *arm, int up, Split *split)
{
	Trace trace, *t;
	NvInsn *in, *call;
	NvFunc *g;
	NvConst *k;
	int i, pc, stop, a, b, d, args[4], *cost, steps, take;
	int maxcost, words, atom;

	t = &trace;
	memset(t, 0, sizeof *t);
	t->next = 2;
	maxcost = words = 0;
	pc = up ? arm->pc : f->applypc;
	stop = up ? -1 : arm->pc-1;
	cost = up ? &arm->upcost : &arm->downcost;
	c->n = 0;
	jump(c, 3);
	literal(c, 0, 0);	/* Done: leave the VM state unchanged. */
	emit(c, Jret, 0, 0, 0);
	emit(c, Jload, 1, 0, 0);
	if(split)
		literal(c, 16, 0);
	for(steps = 0; steps < 80 && pc < f->ninsn && c->n < Maxops; steps++){
		in = f->insn+pc;
		(*cost)++;
		if(pc == stop){
			/* Match pushframe exactly, including initialized scratch
			 * roots the collector will see in this suspended parent. */
			for(i = 0; i < f->nreg; i++)
				if(t->dirty[i])
					emit(c, Jstore, t->reg[i], 1, i);
			literal(c, 0, 1);
			emit(c, Jret, 0, 0, 0);
			return 1;
		}
		pc++;
		switch(in->op){
		case Ojump:
			if(in->a < pc)
				return 0;
			pc = in->a;
			continue;
		case Otestatom: case Otestint:
			b = readslot(c, t, in->a);
			k = module->konst+in->b;
			if(!b || in->c < pc)
				return 0;
			if(in->op == Otestatom){
				if(!k->atom)
					return 0;
				literal(c, 17, k->atom);
			}else{
				if(k->ival < NvMinsmall || k->ival > NvMaxsmall || !small(c, &t->types, b))
					return 0;
				literal(c, 17, ((NvTerm)k->ival<<2)|NvTagint);
			}
			emit(c, Jcmp, b, 17, 0);
			take = in->c <= stop;
			branch(c, take ? Eq : Ne, Done);
			if(take)
				pc = in->c;
			continue;
		case Otestarity:
			if(!projectable(c, t, readslot(c, t, in->a), in->b))
				return 0;
			continue;
		case Otestlt: case Otestle: case Otestgt: case Otestge:
			b = readslot(c, t, in->a);
			d = readslot(c, t, in->b);
			if(!small(c, &t->types, b) || !small(c, &t->types, d))
				return 0;
			emit(c, Jcmp, b, d, 0);
			(*cost)++; /* ordering branch charge */
			if(split){
				if(split->branch || in->c < pc || c->n >= Maxops)
					return 0;
				split->pc = in->c;
				split->branch = c->n;
				split->cost = *cost;
				split->other = *t;
				branch(c, condition(in->op)^1, Done);
				continue;
			}
			i = c->n;
			branch(c, condition(in->op)^1, Done);
			if(tailarm(c, t, f, in->c, arm)){
				c->code[i].a ^= 1;
				c->code[i].d = c->n;
			}
			continue;
		case Otuple:
			if(!up)
				return 0;
			if(in->c != 4 || pc >= f->ninsn || f->insn[pc].op != Otailcall){
				if(!finaltuple(c, t, f, pc-1, arm, split != nil))
					return 0;
				if(!split || !split->branch)
					return 1;
				if(words){
					if(*cost < maxcost)
						*cost = maxcost;
					return words == arm->words;
				}
				/* Emit the false arm from the pre-branch bindings. */
				words = arm->words;
				maxcost = *cost;
				*cost = split->cost;
				pc = split->pc;
				c->code[split->branch].d = c->n;
				*t = split->other;
				continue;
			}
			/* Use precisely the executor's four-register tail ABI. */
			call = f->insn+pc;
			if(t->helper || call->b != in->a || module->konst[call->a].call.index < 0)
				return 0;
			g = module->func+module->konst[call->a].call.index;
			if(g->applypc != 5)
				return 0;
			for(i = 0; i < 4; i++)
				if(!(args[i] = readslot(c, t, in->b+i)))
					return 0;
			memset(t->reg, 0, sizeof t->reg);
			memmove(t->reg+1, args, sizeof args);
			t->helper = 1;
			f = g;
			pc = f->applypc;
			arm->stack = NvFramehdr+f->nreg;
			*cost += 1+pc;
			continue;
		case Omove:
			a = readslot(c, t, in->b);
			if(!a)
				return 0;
			break;
		default:
			if(t->next >= Regs)
				return 0;
			a = t->next++;
			t->types.terms |= 1U<<a;
			switch(in->op){
			case Ogetelem:
				b = readslot(c, t, in->b);
				if(!b || in->c < 0 || in->c >= NvHdrlen(t->types.shape[b]))
					return 0;
				emit(c, Jload, a, b, 1+in->c);
				break;
			case Oloadk:
				k = module->konst+in->b;
				if(k->kind == Katom && k->atom)
					literal(c, a, k->atom);
				else if(k->kind == Kint && k->ival >= NvMinsmall && k->ival <= NvMaxsmall)
					literal(c, a, ((NvTerm)k->ival<<2)|NvTagint);
				else
					return 0;
				break;
			case Oadd: case Osub:
				b = readslot(c, t, in->b);
				d = readslot(c, t, in->c);
				if(!arithmetic(c, &t->types, in->op, a, b, d))
					return 0;
				t->types.ints |= 1U<<a;
				break;
			case Otermcmp:
				b = readslot(c, t, in->b);
				d = readslot(c, t, in->c);
				if(up || !descentcmp(c, t, arm, a, b, d))
					return 0;
				break;
			case Ocallregs:
				if(!up || in->d != 1 || module->konst[in->b].call.index < 0)
					return 0;
				g = module->func+module->konst[in->b].call.index;
				b = readslot(c, t, in->c);
				if(!b || !g->accessarity || !module->konst[g->insn[2].b].atom)
					return 0;
				atom = 0;
				if(split){
					literal(c, 17, module->konst[g->insn[2].b].atom);
					emit(c, Jcmp, b, 17, 0);
					atom = c->n;
					branch(c, Eq, Done);
				}
				if(!projectable(c, t, b, g->accessarity))
					return 0;
				emit(c, Jload, a, b, g->insn[6].c+1);
				if(split){
					i = c->n;
					jump(c, Done);
					if(c->n >= Maxops)
						return 0;
					c->code[atom].d = c->n;
					choicevalue(c, a, -1-g->insn[3].b);
					emit(c, Jaddi, 16, 16, 1);
					c->code[i].d = c->n;
					/* The atom arm did not prove a tuple shape. */
					t->types.shape[b] = 0;
				}
				i = 2*NvFramehdr+f->nreg+g->nreg;
				if(arm->stack < i)
					arm->stack = i;
				arm->child = 1;
				*cost += 4;
				break;
			default:
				return 0;
			}
		}
		t->reg[in->a] = a;
		t->dirty[in->a] = 1;
	}
	return 0;
}

static void
freerebuild(Rebuild *s)
{
	int i;

	for(i = 0; i < s->n; i++){
		nvjitfree(s->arm[i].up);
		if(s->arm[i].down)
			nvjitfree(s->arm[i].down);
	}
	if(s->leaf.up)
		nvjitfree(s->leaf.up);
	free(s);
}

/* The verified caller's PC distinguishes the two children even after
 * stack relocation, a scheduler turn or a tail call by the child. */
static void
rebuildcompile(NvFunc *f, Rebuild *s)
{
	Compiler *c;
	Arm *a;
	NvInsn *in;
	int i;

	if(!trycompile())
		return;
	c = mallocz(sizeof *c, 1);
	if(!c)
		return;
	for(i = f->applypc; i < f->ninsn && s->n < nelem(s->arm); i++){
		in = f->insn+i;
		if(in->op != Ocallregs || module->konst[in->b].call.index != f-module->func)
			continue;
		a = &s->arm[s->n];
		memset(a, 0, sizeof *a);
		a->pc = i+1;
		if(!rebuildpath(c, f, a, 1, nil) || c->n >= Maxops)
			continue;
		a->up = nvjitgenerate(c->code, c->n, JitLoop);
		if(!a->up)
			break;
		published++;
		s->n++;
		if(rebuildpath(c, f, a, 0, nil) && c->n < Maxops){
			a->down = nvjitgenerate(c->code, c->n, JitLoop);
			if(a->down)
				published++;
		}
	}
	/* The same constructor rules cover a terminal arm at entry. */
	a = &s->leaf;
	a->pc = f->applypc;
	if(s->n && rebuildpath(c, f, a, 1, nil) && c->n < Maxops){
		a->up = nvjitgenerate(c->code, c->n, JitLoop);
		if(a->up)
			published++;
	}
	free(c);
}

static Arm*
compiletuple(NvFunc *f)
{
	Arm *a;
	Split *split;
	Compiler *c;

	if(!trycompile())
		return nil;
	a = mallocz(sizeof *a, 1);
	if(!a)
		return nil;
	c = mallocz(sizeof *c, 1);
	split = mallocz(sizeof *split, 1);
	a->pc = f->applypc;
	if(c && split && rebuildpath(c, f, a, 1, split) && c->n < Maxops)
		a->up = nvjitgenerate(c->code, c->n, JitLoop);
	free(split);
	free(c);
	if(!a->up){
		free(a);
		return nil;
	}
	published++;
	return a;
}

/* The executor has already entered the real frame. Reserve for the
 * longest path, then charge exactly the path taken. Nil means no
 * stores and no charge. The executor owns the pop and continuation. */
uvlong
nvloopconstruct(NvExec *e, NvFunc *f, uvlong budget, NvTerm *value)
{
	LoopSite *site;
	Arm *a;
	NvChunk *h;
	NvTerm *caller, snap[2];
	uvlong used;
	int fn;

	if(!eligible(e, budget) || !e->heap.managed || e->nframe < 2)
		return 0;
	fn = f-module->func;
	site = sites+fn;
	a = site->constructor;
	if(!a){
		if(++site->hits < Hot)
			return 0;
		a = site->constructor = compiletuple(f);
		if(!a){
			nvjitprobes.flags[fn] &= ~JitTuple;
			return 0;
		}
	}
	h = e->heap.cur;
	if(!h || e->heap.words >= h->cap || a->upcost > budget ||
	   a->words > h->cap-h->top || a->words > h->cap-e->heap.words ||
	   a->stack > e->nstack-e->fp || (a->child && e->nframe >= e->maxframe))
		return 0;
	if(a->words == 3){
		caller = e->stack+e->stack[e->fp+NvFramecaller];
		if(module->func[caller[NvFramefunc]].insn[caller[NvFramepc]].op == Oeqpair)
			return 0;
	}
	snap[0] = (uintptr)(e->stack+e->fp+NvFramehdr);
	snap[1] = (uintptr)(h->word+h->top);
	used = ((NvTerm(*)(NvTerm*))a->up)(snap);
	if(used){
		*value = snap[1];
		h->top += a->words;
		e->heap.words += a->words;
		e->heap.exhausted = 0;
		builtwords += a->words;
		constructed++;
		constructcost += used;
		batches++;
		reductions += used;
	}
	return used;
}

static uvlong rebuildup(NvExec*, NvFunc*, int, uvlong, int*);

/* Each successful path is indivisible and bounded. Push only into
 * existing frame capacity. The next child starts at its verified PC.
 * No pointer into this window is retained after the batch. */
uvlong
nvrebuildenter(NvExec *e, uvlong budget)
{
	NvTerm *frame, *r, snap[4], status;
	NvWork visits;
	NvFunc *f;
	NvInsn *call;
	Rebuild *s;
	Arm *a;
	int i, fn, stride, resume, cmp;
	uvlong used, cost, work, extra;

	if(!eligible(e, budget) || !e->heap.cur || e->heap.words > e->heap.cur->cap)
		return 0;
	fn = e->stack[e->fp+NvFramefunc];
	s = sites[fn].rebuild;
	f = module->func+fn;
	if(s->hits < Hot){
		if(++s->hits < Hot)
			return 0;
		rebuildcompile(f, s);
		if(!s->n){
			nvjitprobes.flags[fn] &= ~JitRebuild;
			return 0;
		}
	}
	used = cost = work = 0;
	a = nil;
	stride = NvFramehdr+f->nreg;
	while(e->nframe < e->maxframe && stride <= e->nstack-e->sp && used < budget){
		r = e->stack+e->fp+NvFramehdr;
		snap[0] = (uintptr)r;
		snap[1] = NvNil;
		extra = 0;
		for(i = 0; i < s->n; i++){
			a = &s->arm[i^s->recent];
			work = e->work.count+a->visits+(a->visits ? extra : 0);
			cost = a->downcost+work/NvWorkunit;
			if(!a->down || cost > budget-used)
				continue;
			status = ((NvTerm(*)(NvTerm*))a->down)(snap);
			if(status == CompareRequest){
				/* No allocation, yield or actor work debit while the
				 * operands are borrowed. A short grant or traversal
				 * limit leaves the original interpreter PC intact. */
				visits.count = 0;
				visits.max = CompareVisits;
				cmp = nvtermcomparew(snap[2], snap[3], &visits);
				if(cmp == NvTermlimit){
					keylimits++;
					goto stop;
				}
				snap[1] = nvint(nil, cmp);
				extra = visits.count-1;
				work += extra;
				cost = a->downcost+work/NvWorkunit;
				if(cost > budget-used)
					continue;
				status = ((NvTerm(*)(NvTerm*))a->down)(snap);
			}
			if(status == 1)
				break;
		}
		if(i == s->n)
			break;
		if(snap[1] && a->visits){
			keydescents++;
			keyvisits += extra+1;
		}
		s->recent ^= i;
		call = f->insn+a->pc-1;
		e->stack[e->fp+NvFramepc] = a->pc;
		frame = e->stack+e->sp;
		frame[NvFramefunc] = fn;
		frame[NvFramecaller] = e->fp;
		frame[NvFramedst] = call->a;
		frame[NvFramepc] = f->applypc;
		frame += NvFramehdr;
		frame[0] = NvNil;
		memmove(frame+1, r+call->c, call->d*sizeof *r);
		memset(frame+f->applypc, 0, (f->nreg-f->applypc)*sizeof *r);
		e->fp = e->sp;
		e->sp += stride;
		e->nframe++;
		e->work.count = work%NvWorkunit;
		used += cost;
		rebuilddown++;
	}
stop:
	if(used){
		batches++;
		reductions += used;
	}
	if(s->leaf.up && used < budget)
		used += rebuildup(e, f, f->applypc, budget-used, &resume);
	return used;
}

/* A successful arm ends at a real, non-root return. Check both bump
 * space and adopted-word pressure exactly as prepare does. On a miss
 * keep the caller's result in its original slot and retry in dispatch. */
static uvlong
rebuildup(NvExec *e, NvFunc *f, int pc, uvlong budget, int *resume)
{
	NvChunk *h;
	NvTerm *frame, snap[6], result, *caller;
	Rebuild *s;
	Arm *a;
	uvlong used;
	int i, fn;

	h = e->heap.cur;
	fn = f-module->func;
	s = sites[fn].rebuild;
	if(!s || !s->n || !h || !e->heap.managed || e->heap.words >= h->cap)
		return 0;
	used = 0;
	while(e->nframe > 1 && used < budget){
		if(pc == f->applypc){
			a = &s->leaf;
			if(!a->up)
				break;
		}else{
			for(i = 0; i < s->n && s->arm[i].pc != pc; i++)
				;
			if(i == s->n)
				break;
			a = &s->arm[i];
		}
		if(a->upcost > budget-used || a->stack > e->nstack-e->fp ||
		   (a->child && e->nframe >= e->maxframe) ||
		   a->words > h->cap-h->top || a->words > h->cap-e->heap.words)
			break;
		frame = e->stack+e->fp;
		caller = e->stack+frame[NvFramecaller];
		/* Preserve the executor's allocation-free equality pair. */
		if(a->words == 3 && module->func[caller[NvFramefunc]].insn[caller[NvFramepc]].op == Oeqpair)
			break;
		snap[0] = (uintptr)(frame+NvFramehdr);
		snap[1] = (uintptr)(h->word+h->top);
		result = ((NvTerm(*)(NvTerm*))a->up)(snap);
		if(result == NvNil)
			break;
		if(result == 1){
			/* Only the argument snapshot has changed. A rejected
			 * tail transfer falls back at the original return PC. */
			f = module->func+a->target;
			if(a->tailcost > budget-used || NvFramehdr+f->nreg > e->nstack-e->fp)
				break;
			frame[NvFramefunc] = a->target;
			frame[NvFramepc] = pc = f->applypc;
			frame[NvFramehdr] = NvNil;
			memmove(frame+NvFramehdr+1, snap+2, 4*sizeof *frame);
			memset(frame+NvFramehdr+5, 0, (f->nreg-5)*sizeof *frame);
			e->sp = e->fp+NvFramehdr+f->nreg;
			used += a->tailcost;
			break;
		}
		h->top += a->words;
		e->heap.words += a->words;
		e->heap.exhausted = 0;
		builtwords += a->words;
		caller[NvFramehdr+frame[NvFramedst]] = result;
		e->sp = e->fp;
		e->fp = frame[NvFramecaller];
		e->nframe--;
		pc = caller[NvFramepc];
		used += a->upcost;
		rebuildreturns++;
		if(caller[NvFramefunc] != fn)
			break;
	}
	if(used){
		*resume = pc;
		batches++;
		reductions += used;
	}
	return used;
}

/* Accept only a tagged child with inlined, checked reads. The
 * parent's VM stack must accommodate the child AND its helper, even
 * though their machine code doesn't push either frame. */
static void*
gridtarget(LoopSite *site, NvExec *e)
{
	LoopSite *child;
	NvFunc *f;
	int fn;

	child = site->helper;
	fn = child - sites;
	f = module->func+fn;
	if(!linkable(child, site->helperarity) || !child->grids ||
	   e->nframe+1 >= e->maxframe ||
	   e->sp+NvFramehdr+f->nreg+child->framewords > e->nstack)
		return nil;
	return child->text;
}

/* Install only normal, GC-scanned registers. execute() checked frame
 * limits and reserved stack capacity before entering the generated code.
 * No address into the snapshot or heap survives a scheduler turn. */
static void
parkchild(LoopSite *site, NvExec *e, NvFunc *f, NvTerm *r, NvTerm *snap, int *resume)
{
	NvInsn *call;
	NvTerm *frame;
	NvFunc *child;
	int i;

	call = &f->insn[site->suspendpc-1];
	memmove(r+1, snap+1, site->keep*sizeof *r);
	r[0] = NvNil;
	for(i = site->keep+1; i < f->nreg; i++)
		r[i] = site->savemask & (1U<<i) ? snap[i] : NvNil;
	e->stack[e->fp+NvFramepc] = site->suspendpc;
	if(snap[Child+Regs] == 1){
		r[call->a] = snap[Child+1];
		*resume = site->suspendpc;
		e->loopresume = -site->suspendpc;
		savedsuffix++;
		return;
	}
	child = &module->func[site->childfn];
	frame = e->stack+e->sp;
	frame[NvFramefunc] = site->childfn;
	frame[NvFramepc] = call->d+1;
	frame[NvFramecaller] = e->fp;
	frame[NvFramedst] = call->a;
	frame += NvFramehdr;
	frame[0] = NvNil;
	memmove(frame+1, snap+Child+1, call->d*sizeof *frame);
	memset(frame+1+call->d, 0, (child->nreg-1-call->d)*sizeof *frame);
	e->fp = e->sp;
	e->sp += NvFramehdr+child->nreg;
	e->nframe++;
	*resume = call->d+1;
	e->loopresume = site->childentry;
	savedchild++;
}

/* History is private to this executor and its immutable module.
 * Only a fresh call can reorder entries or request storage. */
typedef NvLoopHint Hint;

#ifdef NVJITTEST
static int failhint;
#endif

static Hint*
findhint(NvExec *e, int fn, int enter)
{
	Hint *h, tmp;
	int i;

	h = e->loopcache;
	if(h == nil){
		if(!enter)
			return nil;
		if(e->loopretry){
			e->loopretry--;
			return nil;
		}
#ifdef NVJITTEST
		if(!failhint)
#endif
			h = mallocz(NvLoopSlots*sizeof *h, 1);
		if(h == nil){
			/* Try again after 1, 2, 4, 8, then every 16 calls. */
			e->loopretry = (1 << e->loopshift) - 1;
			if(e->loopshift < 4)
				e->loopshift++;
			return nil;
		}
		e->loopshift = 0;
		e->loopcache = h;
	}
	if(h[0].key == fn+1)
		return h;
	for(i = 1; i < NvLoopSlots; i++)
		if(h[i].key == fn+1)
			break;
	if(!enter)
		return i == NvLoopSlots ? nil : h+i;
	if(i < NvLoopSlots)
		tmp = h[i];
	else{
		i--;
		memset(&tmp, 0, sizeof tmp);
		tmp.key = fn+1;
		tmp.prefer = 1;
	}
	for(; i > 0; i--)
		h[i] = h[i-1];
	h[0] = tmp;
	return h;
}

static void
observe(NvExec *e, int fn, int progress, uvlong budget, int unchanged)
{
	Hint *h;

	/* A late commit is useful. A short miss or an immediate fallback
	 * (e.g. no heap room for the suffix) says little about cost. */
	if(!progress && (unchanged || budget < MinTrial))
		return;
	h = findhint(e, fn, 0);
	if(h && h->trials < Hot){
		h->trials++;
		if(progress)
			h->useful++;
	}
}

static int
preferred(NvExec *e, int fn)
{
	Hint *h;

	h = findhint(e, fn, 0);
	return h && h->prefer;
}

/* A new actor tries the existing direct loop once. A failed allocation
 * uses the compiled chain for this call. Sample again after Hot chain calls. */
static int
selectloop(NvExec *e, int fn)
{
	Hint *h;

	h = findhint(e, fn, 1);
	if(h == nil)
		return 0;
	if(h->delay){
		if(--h->delay)
			return 0;
		h->prefer = 1;
	}else if(h->trials){
		h->prefer = 2*h->useful > h->trials;
		if(!h->prefer)
			h->delay = Hot;
		h->trials = h->useful = 0;
	}
	return h->prefer;
}

/* Run only whole updates. The generated leaf reserves the instruction
 * cost, then the primitive checks variable work and space before writing.
 * No collector or yield can run here. A guard, space miss or short grant
 * resumes bytecode at the last committed header, with all roots live. */
static uvlong
runupdates(LoopSite *site, NvExec *e, NvTerm *r, NvTerm *snap, uvlong budget, Batch *counts)
{
	uvlong start, left, after, work;
	NvTerm *next;
	int i;

	if(!e->heap.managed)
		return 0;
	next = snap+Child+3;
	snap[Result] = 0; /* leave the final function return to bytecode */
	start = left = (budget+1)*NvWorkunit - 1 - e->work.count;
	for(;;){
		snap[0] = left;
		after = ((uvlong(*)(NvTerm*))site->text)(snap);
		if(after >= left || !nvexecupdate(e, site->update, snap+Child, &after, next+site->updateDst))
			break;
		for(i = 1; i <= site->keep; i++)
			snap[i] = next[i];
		left = after;
		counts->updates++;
	}
	if(left == start)
		return 0;
	memmove(r+1, snap+1, site->keep*sizeof *r);
	work = e->work.count + start-left;
	e->work.count = work%NvWorkunit;
	counts->count++;
	counts->work += work/NvWorkunit;
	return work/NvWorkunit;
}

static uvlong
execute(LoopSite *site, NvExec *e, NvFunc *f, NvInsn *in, NvTerm *r,
	uvlong budget, int *resume, int canreturn, Batch *counts)
{
	NvTerm snapshot[Snapwords];
	NvChunk *chunk;
	ulong room, used;
	uvlong left, work, cost;
	int i, shortgrant, park;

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
	if(site->update)
		return runupdates(site, e, r, snapshot, budget, counts);
	snapshot[Regs] = 0;
	if(site->suspendpc)
		snapshot[Attempts] = 0;
	if(site->linked)
		snapshot[Commits] = 0;
	if(site->helper){
		snapshot[Helper] = (uintptr)gridtarget(site, e);
		snapshot[Attempts] = 0;
	}
	snapshot[Result] = site->post ? r[f->insn[site->post-1].a] : canreturn;
	/* Account for adopted fragments as prepare() does. No raw pointer
	 * survives this invocation, even when the actor resumes after GC. */
	room = 0;
	chunk = e->heap.cur;
	if(site->builds){
		/* A call exit consumes the borrowed window before publishing
		 * its mask. Other prefix exits only write this slot. */
		snapshot[Window] = (uintptr)r;
		if(chunk != nil && e->heap.managed && e->heap.words < chunk->cap &&
		   chunk->top < chunk->cap){
			room = chunk->cap-chunk->top;
			if(room > chunk->cap-e->heap.words)
				room = chunk->cap-e->heap.words;
			snapshot[Cursor] = (uintptr)(chunk->word+chunk->top);
		}
		snapshot[Room] = room;
	}
	snapshot[0] = (budget+1)*NvWorkunit - 1 - e->work.count;
	left = ((uvlong(*)(NvTerm*))site->text)(snapshot);
	if(site->linked)
		linkedruns += snapshot[Commits];
	if(site->helper){
		nestedruns += snapshot[Commits];
		retries += snapshot[Attempts]-snapshot[Commits];
	}
	/* When the parent has already completed a batch, preserve its
	 * cheap header-only yield. Park only an otherwise empty grant. */
	park = site->suspendpc && snapshot[Attempts] && e->sched != nil &&
		r[0] == NvNil && snapshot[Commits] == 0;
	if(site->linked && e->sched && !site->helper && calls){
		if(calls[f-module->func].adaptive)
			observe(e, f-module->func, snapshot[Commits] || park,
				budget, left == snapshot[0]);
		else if(calls[f-module->func].loops[0].hits < Hot){
			site->tried = 1;
			if(snapshot[Commits] || park)
				site->useful = 1;
		}
	}
	if(park)
		left = snapshot[Child+Regs] == 1 ? ~snapshot[Helper] : snapshot[Helper];
	shortgrant = left > snapshot[0];
	if(shortgrant)
		left = ~left;
	/* With no completed work, fall through to dispatch. Even repeated
	 * one-reduction grants must advance the interrupted iteration. */
	if(left == snapshot[0])
		return 0;
	if(site->builds && snapshot[Room] != room){
		used = room-snapshot[Room];
		chunk->top += used;
		e->heap.words += used;
		e->heap.exhausted = 0;
		counts->words += used;
	}
	/* Zero denotes a header, one a return. Prefix PCs are stored
	 * plus one and always follow a nonempty sequence. */
	if(park)
		parkchild(site, e, f, r, snapshot, resume);
	else if(snapshot[Regs] == 1){
		*resume = -1;
		r[1] = snapshot[1];
		counts->returned++;
	}else if(snapshot[Regs]){
		*resume = snapshot[Regs]-1;
		if(snapshot[Regs+1] & 1){
			counts->handoffs++;
			if(snapshot[Regs+1] & 2)
				counts->rematches++;
		}else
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
		if(!park)
			e->loopresume = (in-f->insn)+1;
		counts->pauses++;
	}
	counts->count++;
	counts->work += cost;
	return cost;
}

/* The stack cannot grow during a batch. A callback reuses the just
 * returned child's depth, but its register window may be larger.
 * Restore every pending frame before yielding, even on a failed guard. */
static uvlong
runself(LoopSite *site, NvExec *e, NvFunc *f, NvTerm *r, uvlong budget)
{
	NvTerm snap[Slots+NvMaxreg], *end, *frame;
	NvInsn *call;
	ulong stride, room, depth;
	uvlong left, cost;

	if(r[0] != NvNil || !e->heap.cur || e->heap.words > e->heap.cur->cap ||
	   e->nframe >= e->maxframe || e->sp > e->nstack)
		return 0;
	stride = NvFramehdr+f->nreg;
	room = e->nstack-e->sp;
	if(room < site->framewords)
		return 0;
	if(site->framewords > stride)
		room -= site->framewords-stride;
	depth = room/stride;
	if(depth > e->maxframe-e->nframe)
		depth = e->maxframe-e->nframe;
	if(!depth)
		return 0;
	snap[0] = budget*NvWorkunit;
	memmove(snap+1, r+1, site->keep*sizeof *r);
	snap[Window] = snap[Room] = (uintptr)r;
	snap[Result] = (uintptr)(r+depth*stride);
	left = ((uvlong(*)(NvTerm*))site->text)(snap);
	if(left > snap[0])
		left = ~left;
	if(left == snap[0])
		return 0;
	end = (NvTerm*)(uintptr)snap[Window];
	call = f->insn+site->selfpc-1;
	while(r < end){
		r[0] = NvNil;
		memset(r+call->a, 0, (f->nreg-call->a)*sizeof *r);
		e->stack[e->fp+NvFramepc] = site->selfpc;
		frame = e->stack+e->sp;
		frame[NvFramefunc] = f-module->func;
		frame[NvFramecaller] = e->fp;
		frame[NvFramedst] = call->a;
		frame[NvFramepc] = site->pc;
		e->fp = e->sp;
		e->sp += stride;
		e->nframe++;
		r = frame+NvFramehdr;
	}
	r[0] = NvNil;
	memmove(r+1, snap+1, site->keep*sizeof *r);
	memset(r+1+site->keep, 0, (f->nreg-1-site->keep)*sizeof *r);
	cost = (snap[0]-left)/NvWorkunit;
	batches++;
	reductions += cost;
	selfbatches++;
	selfcost += cost;
	return cost;
}

static void
compileloop(LoopSite *site, NvFunc *f, NvInsn *in, NvTerm *r)
{
	int i;

	if(!trycompile())
		return;
	site->pc = in->a;
	site->keep = in->b;
	for(i = 1; i <= site->keep; i++)
		if((r[i]&NvTagmask) != NvTagint && !(i == 1 && nvtermkind(r[i]) == Vbin))
			site->tagged = 1;
	for(i = site->pc; i < f->ninsn; i++)
		if(f->insn[i].op == Otestlist || f->insn[i].op == Otestarity ||
		   f->insn[i].op == Ocons || f->insn[i].op == Olistnil || f->insn[i].op == Otuple ||
		   (f->insn[i].op == Obinbyteat && f->insn[i].b != 1))
			site->tagged = 1;
	compile(site, f, nil);
}

/* A warm site never changes. On a repeated miss, publish at most one
 * separate block with its own guards, frame requirement and update exit.
 * Only the winning compiler spends an arena attempt. Failed compilation
 * seals this slot, leaving the first block usable. No waiter spins. */
static LoopSite*
secondloop(Shared *s, Warm *w, NvFunc *f, NvInsn *in, NvTerm *r, int key)
{
	LoopSite *alt;
	int state;

	if(w->callback != key){
		w->callback = key;
		w->hits = 1;
		return nil;
	}
	if(w->hits < Hot-1){
		w->hits++;
		return nil;
	}
	if(!acasl(&compiling, 0, 1))
		return nil;
	state = agetl(&s->state);
	if(state == Ready){
		state = Sealed;
		alt = mallocz(sizeof *alt, 1);
		if(alt){
			alt->callback = key;
			compileloop(alt, f, in, r);
			if(alt->text && alt->callback){
				s->other = alt;
				state = Dual;
			}else{
				if(alt->text)
					nvjitfree(alt->text);
				free(alt);
			}
		}
		releaseword(&s->state, state);
	}
	releaseword(&compiling, 0);
	if(state == Dual && s->other->callback == key)
		return s->other;
	return nil;
}

/* Read only the publication word until the compiler has flushed and
 * published the corresponding code. Warmup samples are scheduler-local.
 * Every selected block still guards the full closure at the apply. */
static LoopSite*
sharedloop(int fn, Batch *b, NvFunc *f, NvInsn *in, NvTerm *r)
{
	Shared *s;
	LoopSite *site;
	Warm *w;
	int state, key;

	s = shared+fn;
	site = sites+fn;
	w = b->warm+fn;
	state = agetl(&s->state);
	if(state == Cold){
		if(w->hits < Hot-1){
			if(++w->hits == Hot-1 && callbacks)
				w->callback = candidate(r, in->b);
			return nil;
		}
		if(!acasl(&compiling, 0, 1))
			return nil;
		state = agetl(&s->state);
		if(state == Cold){
			if(w->callback && w->callback == candidate(r, in->b))
				site->callback = w->callback;
			compileloop(site, f, in, r);
			state = site->text ? Ready : Rejected;
			releaseword(&s->state, state);
		}
		releaseword(&compiling, 0);
	}
	if(state == Rejected)
		return nil;
	if(!variants || !site->callback)
		return site;
	if(in->a != site->pc || in->b != site->keep)
		return nil;
	key = callbackkey(r, site->callback>>16);
	if(key == site->callback)
		return site;
	if(!key || state == Sealed)
		return nil;
	if(state == Dual)
		return s->other->callback == key ? s->other : nil;
	return secondloop(s, w, f, in, r, key);
}

uvlong
nvlooprun(NvExec *e, NvFunc *f, NvInsn *in, NvTerm *r, uvlong budget, int *resume, int entering)
{
	LoopSite *site;
	uvlong cost;
	int id, retry, fn, bit;
	Batch *counts;
	Warm *w;

	retry = e->loopresume;
	e->loopresume = 0;
	*resume = in->a;
	if(!eligible(e, budget))
		return 0;
	fn = f-module->func;
	site = sites+fn;
	counts = &solo;
	id = 0;
	if(workers){
		id = nvjitworker(e);
		if(id < 0 || id >= nworker)
			return 0;
		counts = workers+id;
		site = sharedloop(fn, counts, f, in, r);
		if(!site)
			return 0;
		/* Acquire the selected publication before synchronizing fetch.
		 * Both blocks are immutable until join. Warm belongs to this
		 * scheduler, never to the migrating actor or to the arena. */
		w = counts->warm+fn;
		bit = site == sites+fn ? 1 : 2;
		if(!(w->synced & bit)){
			nvjitsync();
			w->synced |= bit;
		}
	}else if(site->text == nil){
		if(site->hits >= Hot)
			return 0;
		if(++site->hits < Hot){
			if(callbacks && site->hits == Hot-1)
				site->callback = candidate(r, in->b);
			return 0;
		}
		if(site->callback && site->callback != candidate(r, in->b))
			site->callback = 0;
		compileloop(site, f, in, r);
		if(site->text == nil)
			goto rejected;
	}
	if(site->selfpc){
		if(site->pc != in->a || site->keep != in->b)
			return 0;
		return runself(site, e, f, r, budget);
	}
	cost = execute(site, e, f, in, r, budget, resume, e->nframe > 1, counts);
	if(workers && cost){
		if(e->loopowner && e->loopowner != id+1){
			counts->migrations++;
			if(retry)
				counts->shifted++;
		}
		e->loopowner = id+1;
	}
	if(retry && cost)
		counts->resumes++;
	if(entering == 1 && cost)
		entries++;
	if(entering == 2 && cost)
		tails++;
	return cost;

rejected:
	/* Hot has already consumed the only attempt. Never remember a
	 * temporary budget, GC, trace or operand guard failure here. */
	nvjitprobes.flags[f-module->func] &= ~(JitTryLoop | JitTryEntry);
	return 0;
}

/* A verified register call starts just beyond the unpack prologue.
 * Never skip an initialization between that entry and a loop header. */
NvInsn*
nvloopentry(NvExec *e, NvFunc *f, int arity)
{
	LoopSite *site;
	NvInsn *in;
	int pc, self;

	if(workers || sites == nil || module != e->module || arity < 1 || arity >= Regs)
		return nil;
	site = &sites[f-module->func];
	if(site->entry == 0){
		site->entry = -1;
		self = 0;
		for(pc = arity+1; pc < f->ninsn; pc++){
			in = f->insn+pc;
			if(in->op == Ocallregs && module->konst[in->b].call.index == f-module->func)
				self = 1;
			if(in->op == Orecur && in->a == arity+1 && in->b == arity){
				site->entry = pc+1;
				break;
			}
		}
		if(rebuild && self && site->entry < 0 && f->applypc == arity+1 && f->ninsn <= 128){
			site->rebuild = mallocz(sizeof(Rebuild), 1);
			if(site->rebuild)
				nvjitprobes.flags[f-module->func] |= JitRebuild;
		}
	}
	if(site->entry < 0){
		nvjitprobes.flags[f-module->func] &= ~JitTryEntry;
		return nil;
	}
	in = f->insn+site->entry-1;
	if(in->b != arity || nvloopready(e, f, in))
		return nil;
	return in;
}

/* A tail call leaves the argument tuple in R0 until its first recur.
 * Only enter a previously compiled loop with an exact unpack prologue
 * and no partial-prefix checkpoint. Then any positive non-return charge
 * includes at least one complete recur, which discards that tuple. */
NvInsn*
nvlooptail(NvExec *e, NvFunc *f, NvTerm arg, uvlong budget)
{
	LoopSite *site;
	NvInsn *v;
	int n, i;

	if(workers || !eligible(e, budget))
		return nil;
	site = &sites[f-module->func];
	if(site->text == nil || site->unpack < 0)
		return nil;
	n = site->keep;
	if(!site->unpack){
		site->unpack = -1;
		v = f->insn;
		if(site->pc != n+1 || n+1 >= f->ninsn ||
		   v[0].op != Otestarity || v[0].a != 0 || v[0].b != n)
			return nil;
		for(i = 1; i <= n; i++)
			if(v[i].op != Ogetelem || v[i].a != i || v[i].b != 0 || v[i].c != i-1)
				return nil;
		site->unpack = n;
	}
	if(budget <= n+1 || !NvBoxed(arg) || NvBoxptr(arg)[0] != NvHdr(Btuple,n))
		return nil;
	return nvloopentry(e, f, n);
}

/* The frame already holds the real result. Compile a single hot
 * return PC per caller, ending at its next recur. A failed check or a
 * short grant leaves that frame intact at the original return PC. */
uvlong
nvloopafter(NvExec *e, NvFunc *f, NvTerm *r, int pc, int dst, uvlong budget, int *resume)
{
	LoopSite *site;
	NvInsn *in;
	uvlong cost;
	int i, retry;

	retry = e->loopresume < 0;
	if(retry)
		e->loopresume = 0;
	*resume = pc;
	if(posts == nil || !eligible(e, budget) || pc <= 0 || pc >= f->ninsn ||
	   f->insn[pc-1].op != Ocallregs || f->insn[pc-1].a != dst || dst <= 0)
		return 0;
	if(sites[f-module->func].rebuild && sites[f-module->func].rebuild->n)
		return rebuildup(e, f, pc, budget, resume);
	cost = pairtail(e, f, r, pc, budget, resume);
	if(cost)
		return cost;
	site = &posts[f-module->func];
	if(!site->post){
		if(site->hits >= Hot || ++site->hits < Hot)
			return 0;
		/* A pair can still publish independently of this suffix. */
		nvjitprobes.flags[f-module->func] &= ~JitTryPost;
		if(!trycompile())
			return 0;
		site->post = pc;
		for(i = pc; i < f->ninsn && i-pc < 64; i++){
			in = f->insn+i;
			if(in->op == Orecur && in->a < pc && in->b > 0 && in->b < Regs){
				site->entry = i+1;
				site->pc = in->a;
				site->keep = in->b;
				site->tagged = 1;
				compile(site, f, nil);
				if(site->text)
					nvjitprobes.flags[f-module->func] |= JitTryPost;
				break;
			}
		}
	}
	if(site->text == nil || site->post != pc)
		return 0;
	for(i = 1; i <= site->keep; i++)
		if(r[i] == NvNil)
			return 0;
	in = f->insn+site->entry-1;
	cost = execute(site, e, f, in, r, budget, resume, 0, &solo);
	if(cost == 0)
		return 0;
	continued++;
	if(retry)
		resumes++;
	*resume = in->a;
	r[0] = NvNil;
	memset(r+1+in->b, 0, (f->nreg-1-in->b)*sizeof *r);
	/* Stay in generated code at the new header. No recursive C calls,
	 * even when the parent itself has a compiled return. */
	site = &sites[f-module->func];
	if(cost < budget && site->text && !site->selfpc && !nvloopready(e, f, in))
		cost += execute(site, e, f, in, r, budget-cost, resume, 0, &solo);
	return cost;
}

/* The chain stops before the caller's constructor. A matching direct
 * loop can commit that allocation. With a working child restart map
 * it can also keep the work of an unfinished child. Otherwise compare
 * the two paths at function entries, never inside a native batch. */
static int
keepdirect(CallSite *chain, LoopSite *loop, int arity)
{
	if(!loop->text || !loop->linked || loop->helper ||
	   loop->pc != arity+1 || loop->keep != arity || !loop->tried)
		return 0;
	if(loop->suspendpc && loop->useful)
		return 1;
	chain->adaptive = 1;
	return 0;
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
	if(calls[f-module->func].adaptive && preferred(e, f-module->func))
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
		if(site->hits >= Hot || ++site->hits < Hot)
			return 0;
		if(!keepdirect(chain, sites+fn, arity) && trycompile())
			compilecall(chain, fn, arity);
		if(site->text == nil){
			nvjitprobes.flags[fn] &= ~JitTryCall;
			return 0;
		}
		nvjitprobes.flags[fn] |= JitLiveCall;
	}
	if(arity != site->keep || e->nframe+chain->depth-live > e->maxframe ||
	   (live ? e->fp : e->sp)+chain->words > e->nstack)
		return 0;
	if(site->binary && (!NvBoxed(args[0]) || NvHdrkind(NvBoxptr(args[0])[0]) != Bbin))
		return 0;
	for(i = site->binary; !site->tagged && i < arity; i++)
		if((args[i]&NvTagmask) != NvTagint)
			return 0;
	if(chain->adaptive && !live && e->sched && selectloop(e, fn))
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

/* Join two adjacent register calls. The first builds a value with a
 * linked loop, the second consumes it with a tagged leaf chain.
 * Stage arguments in the actual caller window, in bytecode order.
 * Even dead registers must be exact if the next instruction yields. */
typedef struct Pair Pair;
struct Pair {
	NvInsn *start, *first, *last;
	int hits, words, recur, tailcost;
	void *text;
};
enum {
	Caller = Snapwords, Base, Link, Stage, Pairwords,
	First = 1, Between, Second, Finished,
	PairSlots = 64, Maxstage = 16,
};
static Pair *pairs;
static uvlong pairruns, pairdone, pairfirst, pairsecond, pairtails;

static void
freepairs(int stats)
{
	int i;

	if(stats && pairs)
		fprint(2, "stats: JIT pairs %llud entered, %llud returned, %llud first, %llud second, %llud resumed\n",
			pairruns, pairdone, pairfirst, pairsecond, pairtails);
	if(pairs){
		for(i = 0; i < PairSlots; i++)
			if(pairs[i].text)
				nvjitfree(pairs[i].text);
		free(pairs);
		pairs = nil;
	}
	pairruns = pairdone = pairfirst = pairsecond = pairtails = 0;
}

static NvInsn*
nextcall(NvFunc *f, NvInsn *in, int *cost)
{
	int n;

	for(n = 0; n < Maxstage && in < f->insn+f->ninsn; n++, in++){
		if(in->op == Ocallregs){
			if(cost)
				*cost = n+1;
			return in;
		}
		if(cost && in->op == Ojump && in->a > in-f->insn){
			in = f->insn+in->a-1;
			continue;
		}
		if(in->op != Omove)
			break;
	}
	return nil;
}

/* X19 holds the snapshot across both calls. The linked loop already
 * preserves it around its own leaf. Neither target may enter C. */
static void
paircall(Compiler *c, NvFunc *f, NvInsn *in, NvInsn *call, void *text)
{
	int i;

	emit(c, Jload, 1, 19, Caller);
	for(; in < call; in++){
		if(in->op == Ojump){
			in = f->insn+in->a-1;
			continue;
		}
		emit(c, Jload, 2, 1, in->b);
		emit(c, Jstore, 2, 1, in->a);
	}
	for(i = 0; i < call->d; i++){
		emit(c, Jload, 2, 1, call->c+i);
		emit(c, Jstore, 2, 19, i+1);
	}
	literal(c, 17, (uintptr)text);
	emit(c, Jmove, 0, 19, 0);
	emit(c, Jcallleaf, 17, 0, 0);
}

static void
pairresult(Compiler *c, NvInsn *call)
{
	emit(c, Jload, 1, 19, Caller);
	emit(c, Jload, 2, 19, 1);
	emit(c, Jstore, 2, 1, call->a);
}

static void
compilepair(Pair *p, NvFunc *f)
{
	NvInsn *a, *b;
	LoopSite *loop;
	CallSite *leaf;
	Compiler *c;
	NvFunc *first;
	int fn, gn, need, tail, nofirst, gap, nosecond;

	a = nextcall(f, p->start+1, nil);
	if(a == nil || (b = nextcall(f, a+1, &p->tailcost)) == nil)
		return;
	fn = module->konst[a->b].call.index;
	gn = module->konst[b->b].call.index;
	if(fn < 0 || fn >= module->nfunc || gn < 0 || gn >= module->nfunc)
		return;
	loop = sites+fn;
	leaf = calls+gn;
	if(!loop->text || !loop->linked || loop->helper || loop->suspendpc ||
	   loop->unpack < 0 || !loop->tagged || loop->binary ||
	   loop->entry <= 0 || loop->keep != a->d || loop->pc != a->d+1 ||
	   !calls[fn].adaptive || !calls[fn].loops[0].text ||
	   leaf->depth != 1 || !leaf->loops[0].text || !leaf->loops[0].tagged ||
	   leaf->loops[0].binary || leaf->loops[0].keep != b->d || !trycompile())
		return;
	first = module->func+fn;
	p->first = a;
	p->last = b;
	p->recur = loop->entry;
	p->words = NvFramehdr+first->nreg+loop->framewords;
	if(p->words < leaf->words)
		p->words = leaf->words;
	c = mallocz(sizeof *c, 1);
	if(c == nil)
		return;
	/* Each side has at most 15 moves and 15 arguments. Even with
	 * four-word literals the two calls fit well within Maxops. */
	emit(c, Jstore, 19, 0, Base);
	emit(c, Jstore, 30, 0, Link);
	emit(c, Jmove, 19, 0, 0);
	emit(c, Jload, 1, 19, Stage);
	emit(c, Jcmpi, 1, Between, 0);
	tail = c->n;
	branch(c, Eq, 0);
	paircall(c, f, p->start+1, a, loop->text);
	literal(c, 3, First);
	emit(c, Jload, 17, 19, Regs);
	emit(c, Jcmpi, 17, 1, 0);
	nofirst = c->n;
	branch(c, Ne, 0);
	pairresult(c, a);
	/* A returned loop leaves one in the marker, exactly the initial
	 * depth of a one-frame chain. Its successful return clears it. */
	emit(c, Jstore, 0, 19, 0);
	c->code[tail].d = c->n;
	emit(c, Jload, 0, 19, 0);
	literal(c, 3, Between);
	need = p->tailcost*NvWorkunit;
	emit(c, Jcmpi, 0, need, 0);
	gap = c->n;
	branch(c, Lo, 0);
	emit(c, Jsubi, 0, 0, need);
	emit(c, Jstore, 0, 19, 0);
	paircall(c, f, a+1, b, leaf->loops[0].text);
	literal(c, 3, Second);
	emit(c, Jload, 17, 19, Regs);
	emit(c, Jcmpi, 17, 0, 0);
	nosecond = c->n;
	branch(c, Ne, 0);
	pairresult(c, b);
	literal(c, 3, Finished);
	c->code[nofirst].d = c->code[gap].d = c->code[nosecond].d = c->n;
	emit(c, Jstore, 3, 19, Stage);
	emit(c, Jload, 30, 19, Link);
	emit(c, Jload, 19, 19, Base);
	emit(c, Jret, 0, 0, 0);
	p->text = nvjitgenerate(c->code, c->n, JitLoop);
	if(p->text){
		nvjitprobes.flags[f-module->func] |= JitPairTail;
		published++;
	}
	free(c);
}

static void
initpairs(void)
{
	pairs = mallocz(PairSlots*sizeof *pairs, 1);
}

/* Reconstruct only an incomplete call. The caller already contains
 * the staged moves and any prior result. Stack space was checked
 * before entry. No collection can intervene before publication. */
static void
pairframe(NvExec *e, NvInsn *call, NvTerm *snap)
{
	int fn, n;
	NvTerm *frame;

	fn = module->konst[call->b].call.index;
	n = module->func[fn].nreg;
	frame = e->stack+e->sp;
	frame[NvFramefunc] = fn;
	frame[NvFramepc] = call->d+1;
	frame[NvFramecaller] = e->fp;
	frame[NvFramedst] = call->a;
	frame[NvFramehdr] = NvNil;
	memmove(frame+NvFramehdr+1, snap+1, call->d*sizeof *snap);
	memset(frame+NvFramehdr+1+call->d, 0, (n-1-call->d)*sizeof *snap);
	e->fp = e->sp;
	e->sp += NvFramehdr+n;
	e->nframe++;
}

uvlong
nvlooppair(NvExec *e, NvFunc *f, NvInsn **next, NvTerm *r, uvlong budget)
{
	NvTerm s[Pairwords];
	NvChunk *chunk;
	NvInsn *in, *call;
	Pair *p;
	Hint *h;
	int fn, cost, stage, shortgrant;
	ulong room, words;
	uvlong fuel, left, work;

	if(!pairs || !eligible(e, budget) || !e->sched || e->nframe+2 > e->maxframe)
		return 0;
	in = *next;
	p = pairs+(((uintptr)in>>2)%PairSlots);
	/* A collision always uses normal dispatch. Give the original
	 * call path its Hot entries before considering the pair once. */
	if(!p->text){
		if(p->start == nil)
			p->start = in;
		if(p->start != in || p->hits > Hot || ++p->hits <= Hot)
			return 0;
		compilepair(p, f);
		if(!p->text)
			return 0;
	}
	if(p->start != in || e->sp+p->words > e->nstack)
		return 0;
	cost = p->first-in+1;
	if(budget <= cost)
		return 0;
	chunk = e->heap.cur;
	if(!chunk || !e->heap.managed || e->heap.words >= chunk->cap || chunk->top >= chunk->cap)
		return 0;
	room = chunk->cap-chunk->top;
	if(room > chunk->cap-e->heap.words)
		room = chunk->cap-e->heap.words;
	fn = module->konst[p->first->b].call.index;
	h = findhint(e, fn, 0);
	if(!h || !h->prefer || (h->trials && 2*h->useful <= h->trials))
		return 0;
	selectloop(e, fn);
	/* The verified empty list and all moves up to the first call
	 * fit. Publish the heap cursor when generated code returns. */
	chunk->word[chunk->top] = NvHdr(Blist, 0);
	r[in->a] = (NvTerm)(uintptr)(chunk->word+chunk->top);
	s[Cursor] = (uintptr)(chunk->word+chunk->top+1);
	s[Room] = room-1;
	s[Stage] = First;
	s[Regs] = s[Commits] = 0;
	s[Result] = 1;
	s[Caller] = (uintptr)r;
	fuel = (budget+1)*NvWorkunit-1-e->work.count;
	s[0] = fuel-cost*NvWorkunit;
	left = ((uvlong(*)(NvTerm*))p->text)(s);
	stage = s[Stage];
	shortgrant = left > fuel;
	if(shortgrant)
		left = ~left;
	words = room-s[Room];
	chunk->top += words;
	e->heap.words += words;
	e->heap.exhausted = 0;
	builtwords += words;
	linkedruns += s[Commits];
	observe(e, fn, s[Commits]!=0, budget-cost, stage==First && left==s[0]);
	pairruns++;
	if(stage == Finished){
		pairdone++;
		*next = p->last+1;
	}else if(stage == Between)
		*next = p->first+1;
	else{
		call = stage == First ? p->first : p->last;
		e->stack[e->fp+NvFramepc] = call-f->insn+1;
		pairframe(e, call, s);
		*next = nil;
		if(stage == First){
			pairfirst++;
			/* The call itself made progress even if its first
			 * iteration did not fit. Never park an empty turn. */
			if(shortgrant){
				e->loopresume = p->recur;
				pauses++;
			}
		}else
			pairsecond++;
	}
	work = e->work.count + fuel-left;
	e->work.count = work%NvWorkunit;
	batches++;
	reductions += work/NvWorkunit;
	return work/NvWorkunit;
}

/* A call can finish on a later turn or in the interpreter. Lookup by
 * the actual return PC instead of retaining a code pointer in the actor. */
static uvlong
pairtail(NvExec *e, NvFunc *f, NvTerm *r, int pc, uvlong budget, int *resume)
{
	NvTerm s[Pairwords];
	NvInsn *a, *start;
	Pair *p;
	int n;
	uvlong fuel, left, work;

	if(!pairs || !e->sched || e->nframe >= e->maxframe || pc < 2 ||
	   pc >= f->ninsn || !e->heap.cur || e->heap.words > e->heap.cur->cap)
		return 0;
	a = f->insn+pc-1;
	start = a-1;
	for(n = 0; n < Maxstage && start > f->insn && start->op == Omove; n++)
		start--;
	if(start->op != Olistnil)
		return 0;
	p = pairs+(((uintptr)start>>2)%PairSlots);
	if(p->first != a || !p->text || budget < p->tailcost || e->sp+p->words > e->nstack)
		return 0;
	s[Stage] = Between;
	s[Regs] = 1;
	s[Caller] = (uintptr)r;
	s[0] = fuel = (budget+1)*NvWorkunit-1-e->work.count;
	left = ((uvlong(*)(NvTerm*))p->text)(s);
	pairtails++;
	if(s[Stage] == Finished)
		*resume = p->last-f->insn+1;
	else{
		e->stack[e->fp+NvFramepc] = p->last-f->insn+1;
		pairframe(e, p->last, s);
		*resume = p->last->d+1;
	}
	work = e->work.count + fuel-left;
	e->work.count = work%NvWorkunit;
	batches++;
	reductions += work/NvWorkunit;
	return work/NvWorkunit;
}
