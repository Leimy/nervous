#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../include/nervous.h"
#include "../include/nvbc.h"
#include "../include/nvvm.h"
#include "../include/nvpat.h"
#include "../include/nvpatbc.h"
#include "../include/nvcompile.h"
#include "../include/nvalloc.h"

#define malloc nvmalloc
#define mallocz nvmallocz
#define realloc nvrealloc
#define strdup nvstrdup

typedef struct Binding Binding;
typedef struct Compiler Compiler;
typedef struct Fcomp Fcomp;

struct Binding {
	char *name;
	int reg;
};

/* A lifted clause borrows its source head, guard and body. Only the
 * synthetic capture prefix and the hidden name belong to this queue. */
typedef struct Lift Lift;
struct Lift {
	Fn fn;
	Clause clause;
	Exprs *original;
	char name[32];
	Lift *next;
};

struct Compiler {
	Lift *pending, **end;
	int serial;
	Fn *functions;
	NvModule *module;
	char *err;
	int nerr;
};

struct Fcomp {
	Compiler *compiler;
	NvFunc *func;
	int nextreg;
	int looparity, nloopint, looploads;
	vlong loopint[NvMaxreg]; /* invariant immediate integers, after the arguments */
	int nbind;
	Binding *bind;
	int entry[NvMaxreg]; /* register-entry PC by arity, -1 absent, -2 pending */
};

/*
 * compileexpr returns the register holding the expression's value, or -1
 * on error. When asked to compile in tail position (tail != 0), a call
 * becomes Otailcall, which replaces the current frame and never yields a
 * value to this function; such an expression returns Rnone instead of a
 * register so the enclosing if/match/receive/function can omit the
 * move/jump/return that nothing could ever reach. Rnone only ever comes
 * back from a tail-position compile, so callers passing tail == 0 need
 * not check for it.
 */
enum {
	Rnone = -2,
};

static int compileexpr(Fcomp *, Expr *, int);
static int compilecond(Fcomp *, Expr *, int *, int *);
static void patchcond(Fcomp *, int, int);
static int compileguard(Fcomp *, Expr *, int *, int *);
static void patchguard(Fcomp *, int, int, int);

static int
seterr(Fcomp *f, Expr *e, char *s)
{
	if(f->compiler->err[0] == 0)
		snprint(f->compiler->err, f->compiler->nerr, "%d:%d: %s", e->span.line, e->span.col, s);
	return -1;
}

static int
newreg(Fcomp *f, Expr *e)
{
	if(f->nextreg >= NvMaxreg)
		return seterr(f, e, "register limit exceeded");
	return f->nextreg++;
}

static int
emit(Fcomp *f, int op, int a, int b, int c)
{
	NvInsn *p;
	int pc;

	if(f->func->ninsn == NvMaxitem){
		snprint(f->compiler->err, f->compiler->nerr, "instruction limit exceeded");
		return -1;
	}
	p = realloc(f->func->insn, (f->func->ninsn+1)*sizeof *p);
	if(p == nil){
		snprint(f->compiler->err, f->compiler->nerr, "out_of_memory");
		return -1;
	}
	f->func->insn = p;
	pc = f->func->ninsn++;
	memset(&p[pc], 0, sizeof p[pc]);
	p[pc].op = op;
	p[pc].a = a;
	p[pc].b = b;
	p[pc].c = c;
	return pc;
}

static int
constant(Compiler *c, int kind, vlong n, char *s)
{
	NvConst *k, *p;
	int i;

	for(i = 0; i < c->module->nconst; i++){
		k = &c->module->konst[i];
		if(k->kind == kind && ((kind == Kint || kind == Kfloat) ? k->ival == n : strcmp(k->text, s) == 0))
			return i;
	}
	if(c->module->nconst == NvMaxitem){
		snprint(c->err, c->nerr, "constant limit exceeded");
		return -1;
	}
	p = realloc(c->module->konst, (c->module->nconst+1)*sizeof *p);
	if(p == nil){
		snprint(c->err, c->nerr, "out_of_memory");
		return -1;
	}
	c->module->konst = p;
	k = &p[c->module->nconst];
	memset(k, 0, sizeof *k);
	k->kind = kind;
	k->ival = n;
	if(kind != Kint && kind != Kfloat){
		k->text = strdup(s);
		if(k->text == nil){
			snprint(c->err, c->nerr, "out_of_memory");
			return -1;
		}
	}
	return c->module->nconst++;
}

static int
findbind(Fcomp *f, char *name)
{
	int i;

	for(i = f->nbind-1; i >= 0; i--)
		if(strcmp(f->bind[i].name, name) == 0)
			return f->bind[i].reg;
	return -1;
}

static int
addbind(Fcomp *f, char *name, int reg)
{
	Binding *p;

	if(findbind(f, name) >= 0)
		return -1;
	p = realloc(f->bind, (f->nbind+1)*sizeof *p);
	if(p == nil)
		return -1;
	f->bind = p;
	p[f->nbind].name = strdup(name);
	if(p[f->nbind].name == nil)
		return -1;
	p[f->nbind].reg = reg;
	f->nbind++;
	return 0;
}

static void
trimenv(Fcomp *f, int n)
{
	while(f->nbind > n)
		free(f->bind[--f->nbind].name);
}

static int
loopintreg(Fcomp *f, vlong n)
{
	int i;

	for(i = 0; i < f->nloopint; i++)
		if(f->loopint[i] == n)
			return f->looparity+1+i;
	return -1;
}

static int
loadliteral(Fcomp *f, Expr *e, int kind, vlong n, char *s)
{
	int r, k;

	k = constant(f->compiler, kind, n, s);
	if(k < 0) return -1;
	if(kind == Kint){
		r = loopintreg(f, n);
		if(r >= 0){
			/* Intern at the original use so pattern constants keep their
			 * indices and a full constant pool needs no extra entry. */
			f->func->insn[f->looploads+r-f->looparity-1].b = k;
			return r;
		}
	}
	r = newreg(f, e);
	if(r < 0 || emit(f, Oloadk, r, k, 0) < 0)
		return -1;
	return r;
}

static int
compilelist(Fcomp *f, Exprs *x, int *first, int *count, Expr *owner)
{
	Exprs *q;
	int *reg;
	int i, n, r, dst;

	for(n = 0, q = x; q != nil; q = q->next)
		n++;
	reg = malloc(n*sizeof *reg);
	if(n != 0 && reg == nil)
		return seterr(f, owner, "out_of_memory");
	for(i = 0; x != nil; i++, x = x->next){
		r = compileexpr(f, x->expr, 0);
		if(r < 0){ free(reg); return -1; }
		reg[i] = r;
	}
	*first = f->nextreg;
	for(i = 0; i < n; i++){
		dst = newreg(f, owner);
		if(dst < 0 || emit(f, Omove, dst, reg[i], 0) < 0){ free(reg); return -1; }
	}
	free(reg);
	*count = n;
	return 0;
}

static void
patchtests(NvFunc *f, int start, int end, int target)
{
	NvInsn *i;
	int pc;

	for(pc = start; pc < end; pc++){
		i = &f->insn[pc];
		switch(i->op){
		case Otestatom: case Otestint: case Otestfloat: case Otesteq: case Otestlist: case Otestarity:
		case Obinbinget:
			i->c = target;
			break;
		/* D077: the binary matching ops keep their fail target elsewhere. */
		case Obintestbinary: case Obinskip: case Obinintget:
			i->b = target;
			break;
		case Obinbyteat:
			i->d = target;
			break;
		case Obinend:
			i->a = target;
			break;
		}
	}
}

static int
compilepattern(Fcomp *f, Expr *pattern, int src, int failpc)
{
	NvPattern *p;
	NvPatCode code;
	NvInsn *insn;
	NvConst *konst;
	NvPatReg *known;
	int i, oldn, base, oldbind, oldreg;
	char err[128];

	p = nvpatternfromexpr(pattern, err, sizeof err);
	if(p == nil)
		return seterr(f, pattern, err);
	base = f->compiler->module->nconst;
	oldbind = f->nbind;
	oldreg = f->nextreg;
	known = mallocz(f->nbind*sizeof *known, 1);
	if(f->nbind != 0 && known == nil){ nvpatternfree(p); return seterr(f, pattern, "out_of_memory"); }
	for(i = 0; i < f->nbind; i++){
		known[i].name = f->bind[i].name;
		known[i].reg = f->bind[i].reg;
	}
	if(nvpatterncode(p, known, f->nbind, src, f->nextreg, base, failpc, &code, err, sizeof err) < 0){
		free(known);
		nvpatternfree(p);
		return seterr(f, pattern, err);
	}
	free(known);
	nvpatternfree(p);
	oldn = f->func->ninsn;
	insn = realloc(f->func->insn, (oldn+code.ninsn)*sizeof *insn);
	if(insn == nil && code.ninsn != 0){ nvpatterncodefree(&code); return seterr(f, pattern, "out_of_memory"); }
	f->func->insn = insn;
	for(i = 0; i < code.ninsn; i++)
		f->func->insn[oldn+i] = code.insn[i];
	f->func->ninsn += code.ninsn;
	if(code.nconst != 0){
		konst = realloc(f->compiler->module->konst, (base+code.nconst)*sizeof *konst);
		if(konst == nil){
			f->func->ninsn = oldn;
			nvpatterncodefree(&code);
			return seterr(f, pattern, "out_of_memory");
		}
		f->compiler->module->konst = konst;
		for(i = 0; i < code.nconst; i++){
			konst[base+i] = code.konst[i];
			code.konst[i].text = nil;
		}
		f->compiler->module->nconst += code.nconst;
	}
	for(i = code.nknown; i < code.nbind; i++)
		if(addbind(f, code.bind[i].name, code.bind[i].reg) < 0){
			while(f->compiler->module->nconst > base)
				free(f->compiler->module->konst[--f->compiler->module->nconst].text);
			f->func->ninsn = oldn;
			trimenv(f, oldbind);
			f->nextreg = oldreg;
			nvpatterncodefree(&code);
			return seterr(f, pattern, "duplicate binding or out_of_memory");
		}
	f->nextreg = code.nextreg;
	nvpatterncodefree(&code);
	return 0;
}

/* Only the block's final expression inherits the block's tail position. */
static int
compileblock(Fcomp *f, Expr *e, int tail)
{
	Exprs *x;
	int r;

	if(e->list == nil)
		return seterr(f, e, "empty block has no value");
	r = -1;
	for(x = e->list; x != nil; x = x->next){
		r = compileexpr(f, x->expr, x->next == nil ? tail : 0);
		if(r < 0 && r != Rnone)
			return -1;
	}
	return r;
}

/*
 * `==` and `!=` are D028 structural equality, which the pattern test
 * Otesteq already implements; lower them to that test selecting one of
 * the two boolean atoms rather than adding a value-producing opcode.
 */
static int
compileequality(Fcomp *f, Expr *e, int l, int r, int d)
{
	int ktrue, kfalse, test, jump, eq;

	eq = strcmp(e->text, "==") == 0;
	ktrue = constant(f->compiler, Katom, 0, "true");
	kfalse = constant(f->compiler, Katom, 0, "false");
	if(ktrue < 0 || kfalse < 0)
		return -1;
	test = emit(f, Otesteq, l, r, 0);
	if(test < 0 || emit(f, Oloadk, d, eq ? ktrue : kfalse, 0) < 0)
		return -1;
	jump = emit(f, Ojump, 0, 0, 0);
	if(jump < 0)
		return -1;
	f->func->insn[test].c = f->func->ninsn;
	if(emit(f, Oloadk, d, eq ? kfalse : ktrue, 0) < 0)
		return -1;
	f->func->insn[jump].a = f->func->ninsn;
	return d;
}

/*
 * Emit "d = a boolean derived from the boolean in r, or fault match_fail
 * if r is not a boolean":
 *
 *	testatom r 'true  -> L1
 *	loadk d <iftrue>; jump END
 *	L1: testatom r 'false -> FAIL
 *	loadk d <iffalse>; jump END
 *
 * iftrue/iffalse are the constants to load when r is 'true/'false: pass
 * ('true, 'false) to copy and ('false, 'true) to negate. FAIL and END are
 * the caller's labels: *failtest receives the second testatom (patch its
 * .c to FAIL) and the return value is the first jump; the second jump is
 * always the last instruction emitted. Both jumps must be patched to END.
 */
static int
boolcopy(Fcomp *f, int r, int d, int ktrue, int kfalse, int iftrue, int iffalse, int *failtest)
{
	int t1, j1, t2, j2;

	t1 = emit(f, Otestatom, r, ktrue, 0);
	if(t1 < 0 || emit(f, Oloadk, d, iftrue, 0) < 0)
		return -1;
	j1 = emit(f, Ojump, 0, 0, 0);
	if(j1 < 0)
		return -1;
	f->func->insn[t1].c = f->func->ninsn;
	t2 = emit(f, Otestatom, r, kfalse, 0);
	if(t2 < 0 || emit(f, Oloadk, d, iffalse, 0) < 0)
		return -1;
	j2 = emit(f, Ojump, 0, 0, 0);
	if(j2 < 0)
		return -1;
	*failtest = t2;
	return j1;
}

/*
 * D014/D016/D058: `and` and `or` short-circuit, and like `if` they accept
 * exactly 'true and 'false, faulting match_fail on anything else -- there
 * is no truthiness. The right operand is evaluated only when the left one
 * does not decide the result, so a binding made inside it exists on only
 * one path; as with an `if` branch (D013), such bindings are local to the
 * operand and do not escape.
 *
 *	a and b:  testatom a 'true -> L1 ; <b> ; boolcopy(b) ; L1: testatom a 'false -> FAIL ; d='false
 *	a or  b:  testatom a 'true -> L1 ; d='true ; L1: testatom a 'false -> FAIL ; <b> ; boolcopy(b)
 */
static int
compilelogical(Fcomp *f, Expr *e, int l, int d)
{
	int isand, ktrue, kfalse, reason, env, r, t1, t2, j1, j2, j3, failtest, fail, end;

	isand = strcmp(e->text, "and") == 0;
	ktrue = constant(f->compiler, Katom, 0, "true");
	kfalse = constant(f->compiler, Katom, 0, "false");
	reason = constant(f->compiler, Katom, 0, "match_fail");
	if(ktrue < 0 || kfalse < 0 || reason < 0)
		return -1;
	j2 = -1;	/* set on the and-path above or the or-path below; never both */
	t1 = emit(f, Otestatom, l, ktrue, 0);
	if(t1 < 0)
		return -1;
	if(isand){
		env = f->nbind;
		r = compileexpr(f, e->right, 0);
		if(r < 0)
			return -1;
		j1 = boolcopy(f, r, d, ktrue, kfalse, ktrue, kfalse, &failtest);
		if(j1 < 0)
			return -1;
		j2 = f->func->ninsn-1;
		trimenv(f, env);
	}else{
		if(emit(f, Oloadk, d, ktrue, 0) < 0)
			return -1;
		j1 = emit(f, Ojump, 0, 0, 0);
		if(j1 < 0)
			return -1;
	}
	f->func->insn[t1].c = f->func->ninsn;
	t2 = emit(f, Otestatom, l, kfalse, 0);
	if(t2 < 0)
		return -1;
	if(isand){
		if(emit(f, Oloadk, d, kfalse, 0) < 0)
			return -1;
		j3 = emit(f, Ojump, 0, 0, 0);
		if(j3 < 0)
			return -1;
	}else{
		env = f->nbind;
		r = compileexpr(f, e->right, 0);
		if(r < 0)
			return -1;
		j2 = boolcopy(f, r, d, ktrue, kfalse, ktrue, kfalse, &failtest);
		if(j2 < 0)
			return -1;
		j3 = f->func->ninsn-1;
		trimenv(f, env);
	}
	fail = f->func->ninsn;
	if(emit(f, Ofail, reason, 0, 0) < 0)
		return -1;
	end = f->func->ninsn;
	f->func->insn[t2].c = fail;
	f->func->insn[failtest].c = fail;
	f->func->insn[j1].a = end;
	f->func->insn[j2].a = end;
	f->func->insn[j3].a = end;
	return d;
}

/*
 * D016: `not` requires a boolean like `and`/`or`; unary `-` is checked
 * numeric negation (so negating the minimum integer faults overflow,
 * D007) and a negative literal folds to a constant; unary `+` is the
 * numeric identity. Multiplication by a signed unit preserves signed zero.
 */
static int
compileunary(Fcomp *f, Expr *e)
{
	int r, d, unit, ktrue, kfalse, reason, j1, failtest, fail, end;

	if(strcmp(e->text, "-") == 0 && e->left->kind == Efloat)
		return loadliteral(f,e,Kfloat,e->left->ival ^ (1ULL<<63),nil);
	if(strcmp(e->text, "-") == 0 && e->left->kind == Eint)
		return loadliteral(f, e, Kint, -e->left->ival, nil);
	r = compileexpr(f, e->left, 0);
	if(r < 0)
		return -1;
	if(strcmp(e->text, "not") == 0){
		d = newreg(f, e);
		ktrue = constant(f->compiler, Katom, 0, "true");
		kfalse = constant(f->compiler, Katom, 0, "false");
		reason = constant(f->compiler, Katom, 0, "match_fail");
		if(d < 0 || ktrue < 0 || kfalse < 0 || reason < 0)
			return -1;
		/* Load 'false where r is 'true and vice versa: the negation. */
		j1 = boolcopy(f, r, d, ktrue, kfalse, kfalse, ktrue, &failtest);
		if(j1 < 0)
			return -1;
		fail = f->func->ninsn;
		if(emit(f, Ofail, reason, 0, 0) < 0)
			return -1;
		end = f->func->ninsn;
		f->func->insn[failtest].c = fail;
		f->func->insn[j1].a = end;
		f->func->insn[fail-1].a = end;
		return d;
	}
	unit = loadliteral(f, e, Kint, strcmp(e->text,"-")==0 ? -1 : 1, nil);
	d = newreg(f, e);
	if(unit < 0 || d < 0 || emit(f, Omul, d, r, unit) < 0)
		return -1;
	return d;
}

static int
orderop(char *op)
{
	if(strcmp(op, "<") == 0) return Olt;
	if(strcmp(op, "<=") == 0) return Ole;
	if(strcmp(op, ">") == 0) return Ogt;
	if(strcmp(op, ">=") == 0) return Oge;
	return -1;
}

/* A direct call produces a fresh result register. Only a pair of immediate
 * literals can be compared there without evaluating or allocating the RHS. */
static int
literalpaircall(Expr *e)
{
	Exprs *xs;
	Expr *value;

	if(e->kind != Ebinary || strcmp(e->text, "==") != 0 ||
	   e->left->kind != Ecall || nvreserved(e->left->text) || e->right->kind != Etuple)
		return 0;
	xs = e->right->list;
	if(xs == nil || xs->expr->kind != Eatom || xs->next == nil || xs->next->next != nil)
		return 0;
	value = xs->next->expr;
	return value->kind == Eint && value->ival >= NvMinsmall && value->ival <= NvMaxsmall;
}

static int
compilebinary(Fcomp *f, Expr *e)
{
	int l, r, d, op;

	l = compileexpr(f, e->left, 0);
	if(l < 0)
		return -1;
	if(literalpaircall(e)){
		r = constant(f->compiler, Katom, 0, e->right->list->expr->text);
		d = constant(f->compiler, Kint, e->right->list->next->expr->ival, nil);
		if(r < 0 || d < 0 || emit(f, Oeqpair, l, r, d) < 0) return -1;
		return l;
	}
	if(strcmp(e->text, "and") == 0 || strcmp(e->text, "or") == 0){
		d = newreg(f, e);
		if(d < 0)
			return -1;
		return compilelogical(f, e, l, d);
	}
	r = compileexpr(f, e->right, 0);
	d = newreg(f, e);
	if(r < 0 || d < 0)
		return -1;
	if(strcmp(e->text, "==") == 0 || strcmp(e->text, "!=") == 0)
		return compileequality(f, e, l, r, d);
	if(strcmp(e->text, "+") == 0) op = Oadd;
	else if(strcmp(e->text, "-") == 0) op = Osub;
	else if(strcmp(e->text, "*") == 0) op = Omul;
	else if(strcmp(e->text, "/") == 0) op = Odiv;
	else if(strcmp(e->text, "%") == 0) op = Orem;
	else if((op = orderop(e->text)) < 0)
		return seterr(f, e, "operator not yet supported by compiler");
	if(emit(f, op, d, l, r) < 0)
		return -1;
	return d;
}

static int
compilebind(Fcomp *f, Expr *e)
{
	int src, start, successjump, failpc, reason, end;

	src = compileexpr(f, e->right, 0);
	if(src < 0)
		return -1;
	start = f->func->ninsn;
	if(compilepattern(f, e->left, src, 0) < 0)
		return -1;
	successjump = emit(f, Ojump, 0, 0, 0);
	if(successjump < 0)
		return -1;
	failpc = f->func->ninsn;
	reason = constant(f->compiler, Katom, 0, "match_fail");
	if(reason < 0 || emit(f, Ofail, reason, 0, 0) < 0)
		return -1;
	end = f->func->ninsn;
	patchtests(f->func, start, successjump, failpc);
	f->func->insn[successjump].a = end;
	return src;
}

/*
 * Clause bodies inherit the match's tail position. A body that tail-calls
 * (Rnone) emits no move/jump, since control has left the frame; if every
 * clause does so, nothing can reach the join point and the whole match is
 * itself Rnone, so the caller omits its return as well.
 */
static int
compilematch(Fcomp *f, Expr *e, int tail)
{
	Clause *cl;
	NvInsn *i;
	int src, dst, env, start, patend, body, next, move, jump, reason, nclause, guardpc, testpc;
	int *done, ndone, *p, j;

	src = compileexpr(f, e->left, 0);
	dst = newreg(f, e);
	if(src < 0 || dst < 0)
		return -1;
	done = nil;
	ndone = 0;
	nclause = 0;
	for(cl = e->clauses; cl != nil; cl = cl->next){
		nclause++;
		env = f->nbind;
		start = f->func->ninsn;
		if(cl->patterns == nil || cl->patterns->next != nil){
			free(done);
			return seterr(f, e, "match clause must have one pattern");
		}
		if(compilepattern(f, cl->patterns->expr, src, 0) < 0){ free(done); return -1; }
		patend = f->func->ninsn;
		guardpc = testpc = -1;
		if(cl->guard != nil && compileguard(f, cl->guard, &guardpc, &testpc) < 0){ free(done); return -1; }
		body = compileexpr(f, cl->body, tail);
		if(body < 0 && body != Rnone){ free(done); return -1; }
		if(body != Rnone){
			move = emit(f, Omove, dst, body, 0);
			jump = emit(f, Ojump, 0, 0, 0);
			if(move < 0 || jump < 0){ free(done); return -1; }
			p = realloc(done, (ndone+1)*sizeof *p);
			if(p == nil){ free(done); return seterr(f, e, "out_of_memory"); }
			done = p;
			done[ndone++] = jump;
		}
		next = f->func->ninsn;
		patchtests(f->func, start, patend, next);
		patchguard(f, guardpc, testpc, next);
		trimenv(f, env);
	}
	reason = constant(f->compiler, Katom, 0, "match_fail");
	if(reason < 0 || emit(f, Ofail, reason, 0, 0) < 0){ free(done); return -1; }
	next = f->func->ninsn;
	for(j = 0; j < ndone; j++){
		i = &f->func->insn[done[j]];
		i->a = next;
	}
	free(done);
	return tail && nclause > 0 && ndone == 0 ? Rnone : dst;
}

static int
exprcount(Exprs *x)
{
	int n;

	for(n = 0; x != nil; x = x->next)
		n++;
	return n;
}

/*
 * D053/D054: print and eprint are the only call-shaped intrinsics left
 * after D058 gave the process forms their own syntax. They stay calls
 * because they belong in a future io module, not in the language core.
 */
/*
 * D060: the type-test intrinsics. Ordinary expressions anywhere, and the
 * only calls a guard may contain. Returns the term kind for a name, or -1.
 */
static int
typetest(char *name)
{
	if(strcmp(name, "is_function") == 0) return Vfun;
	if(strcmp(name, "is_float") == 0) return Vfloat;
	if(strcmp(name, "is_int") == 0) return Vint;
	if(strcmp(name, "is_atom") == 0) return Vatom;
	if(strcmp(name, "is_list") == 0) return Vlist;
	if(strcmp(name, "is_tuple") == 0) return Vtuple;
	if(strcmp(name, "is_pid") == 0) return Vpid;
	if(strcmp(name, "is_ref") == 0) return Vref;
	if(strcmp(name, "is_binary") == 0) return Vbin;
	return -1;
}

/*
 * D077: `<<seg, ...>>` evaluates every segment value (and size) left to
 * right first, then builds the binary as binalloc followed by one append
 * per segment. Each append is its own GC-safe instruction writing a
 * fresh register, so a collection before any of them re-executes it
 * from a clean state (D079). Encoding faults (badarith, overflow,
 * bad_binary) therefore come after every operand has been evaluated.
 * guardok rejects Ebinagg, so construction never runs in a guard (D079).
 */
static int
compilebinagg(Fcomp *f, Expr *e)
{
	Exprs *x;
	Expr *s;
	int n, i, cur, d, pc, *val, *size;

	/* Literal segments have no effects. Reuse the two temporary registers
	 * so ordinary paths and messages can exceed the register count. */
	if(e->text != nil){
		int k, tmp;
		cur = newreg(f,e);
		if(cur<0 || emit(f,Obinalloc,cur,0,0)<0) return -1;
		if(e->list == nil) return cur;
		tmp = newreg(f,e);
		if(tmp<0) return -1;
		for(x=e->list; x!=nil; x=x->next){
			s = x->expr;
			k = constant(f->compiler,Kint,s->left->ival,nil);
			if(k<0 || emit(f,Oloadk,tmp,k,0)<0) return -1;
			pc = emit(f,Obinappint,cur,cur,tmp);
			if(pc<0) return -1;
			f->func->insn[pc].d = s->ival & 255;
		}
		return cur;
	}
	n = exprcount(e->list);
	val = mallocz((n+1)*sizeof *val, 1);
	size = mallocz((n+1)*sizeof *size, 1);
	if(val == nil || size == nil){
		free(val);
		free(size);
		return seterr(f, e, "out_of_memory");
	}
	for(i = 0, x = e->list; x != nil; i++, x = x->next){
		s = x->expr;
		val[i] = compileexpr(f, s->left, 0);
		if(val[i] < 0)
			goto err;
		if((s->ival >> 8) == Binsegsized){
			size[i] = compileexpr(f, s->right, 0);
			if(size[i] < 0)
				goto err;
		}
	}
	cur = newreg(f, e);
	if(cur < 0 || emit(f, Obinalloc, cur, 0, 0) < 0)
		goto err;
	for(i = 0, x = e->list; x != nil; i++, x = x->next){
		s = x->expr;
		d = newreg(f, e);
		if(d < 0)
			goto err;
		switch(s->ival >> 8){
		case Binsegint:
			pc = emit(f, Obinappint, d, cur, val[i]);
			if(pc < 0)
				goto err;
			/* the parser's width field is bytes; bit 1 signed, bit 0 little */
			f->func->insn[pc].d = (((s->ival >> 2) & 0x3f) << 2) |
				((s->ival & 2) ? 1 : 0) | ((s->ival & 1) ? 2 : 0);
			break;
		case Binsegsized:
			pc = emit(f, Obinappbin, d, cur, val[i]);
			if(pc < 0)
				goto err;
			f->func->insn[pc].d = size[i];
			break;
		default:
			if(emit(f, Obinappend, d, cur, val[i]) < 0)
				goto err;
			break;
		}
		cur = d;
	}
	free(val);
	free(size);
	return cur;
err:
	free(val);
	free(size);
	return -1;
}

static int
hamtintrinsic(char *s)
{
	if(strcmp(s, "hamt_put") == 0) return Ohput;
	if(strcmp(s, "hamt_get") == 0) return Ohget;
	if(strcmp(s, "hamt_remove") == 0) return Ohremove;
	if(strcmp(s, "hamt_slot") == 0) return Ohslot;
	return -1;
}

/* A one-clause forwarder can use the same argument window as the
 * intrinsic. Repeated variables, patterns, guards and argument
 * permutations all require ordinary clause dispatch. */
static int
hamtforward(Fn *fn, int count)
{
	Expr *body, *call;
	Exprs *x, *y, *z;
	Clause *cl;
	int op;

	cl = fn->clauses;
	if((count != 2 && count != 3) || !cl || cl->next || cl->guard || count != exprcount(cl->patterns))
		return -1;
	body = cl->body;
	if(body->kind!=Eblock || !body->list || body->list->next)
		return -1;
	call = body->list->expr;
	if(call->kind!=Ecall || count!=exprcount(call->list))
		return -1;
	op = hamtintrinsic(call->text);
	if(op<0 || count!=(op==Ohput ? 3 : 2)) return -1;
	for(x=cl->patterns, y=call->list; x; x=x->next, y=y->next){
		if(x->expr->kind!=Evar || y->expr->kind!=Evar ||
		   strcmp(x->expr->text,y->expr->text)!=0)
			return -1;
		for(z=cl->patterns; z!=x; z=z->next)
			if(strcmp(x->expr->text,z->expr->text)==0) return -1;
	}
	return op;
}

static int
compileintrinsic(Fcomp *f, Expr *e)
{
	int n, a, d, kind;

	kind = hamtintrinsic(e->text);
	if(kind >= 0){
		if(exprcount(e->list) != (kind == Ohput ? 3 : 2))
			return seterr(f,e,"wrong HAMT arity");
		if(compilelist(f,e->list,&a,&n,e) < 0) return -1;
		d = newreg(f,e);
		if(d < 0 || emit(f,kind,d,a,n) < 0) return -1;
		return d;
	}
	kind = typetest(e->text);
	if(kind >= 0){
		n = exprcount(e->list);
		if(n != 1) return seterr(f,e,"type test expects one value");
		a = compileexpr(f,e->list->expr,0);
		d = newreg(f,e);
		if(a < 0 || d < 0 || emit(f, Oistype, d, a, kind) < 0) return -1;
		return d;
	}
	if(strcmp(e->text, "term_compare") == 0){
		int b;

		if(exprcount(e->list) != 2)
			return seterr(f, e, "term_compare expects two values");
		a = compileexpr(f, e->list->expr, 0);
		if(a < 0) return -1;
		b = compileexpr(f, e->list->next->expr, 0);
		d = newreg(f, e);
		if(b < 0 || d < 0 || emit(f, Otermcmp, d, a, b) < 0)
			return -1;
		return d;
	}
	if(strcmp(e->text, "binary_join") == 0){
		if(exprcount(e->list) != 1)
			return seterr(f, e, "binary_join expects one chain of binaries");
		a = compileexpr(f, e->list->expr, 0);
		d = newreg(f, e);
		if(a < 0 || d < 0 || emit(f, Obinjoin, d, a, 0) < 0)
			return -1;
		return d;
	}
	if(strcmp(e->text,"float_bits")==0 || strcmp(e->text,"bits_float")==0){
		if(exprcount(e->list)!=1) return seterr(f,e,"float bit conversion expects one argument");
		a = compileexpr(f,e->list->expr,0);
		d = newreg(f,e);
		if(a<0 || d<0 || emit(f,strcmp(e->text,"float_bits")==0 ? Ofloatbits : Obitsfloat,d,a,0)<0) return -1;
		return d;
	}
	if(strcmp(e->text,"monitor") == 0 || strcmp(e->text,"demonitor") == 0 ||
	   strcmp(e->text,"arm_deadline") == 0 || strcmp(e->text,"clear_deadline") == 0){
		int op;

		op = strcmp(e->text,"monitor") == 0 ? Omonitor :
			strcmp(e->text,"demonitor") == 0 ? Odemonitor :
			strcmp(e->text,"arm_deadline") == 0 ? Oarmdeadline : Ocleardeadline;
		if(exprcount(e->list) != 1)
			return seterr(f,e,op == Omonitor ? "monitor expects one pid" :
				op == Odemonitor ? "demonitor expects one ref" :
				op == Oarmdeadline ? "arm_deadline expects one duration" : "clear_deadline expects one ref");
		a = compileexpr(f,e->list->expr,0);
		d = newreg(f,e);
		if(a < 0 || d < 0 || emit(f,op,d,a,0) < 0) return -1;
		return d;
	}
	if(strcmp(e->text, "print") != 0 && strcmp(e->text, "eprint") != 0)
		return -2;
	n = exprcount(e->list);
	if(n != 1) return seterr(f,e,"print/eprint expects one value");
	a = compileexpr(f,e->list->expr,0);
	d = newreg(f,e);
	if(a < 0 || d < 0 || emit(f, strcmp(e->text,"print") == 0 ? Oprint : Oeprint, d, a, 0) < 0) return -1;
	return d;
}

/*
 * D060: a guard may contain only forms that cannot do anything but
 * compute a value or fault: literals, variables, tuple construction,
 * operators, and the type tests. Everything else is rejected here with a
 * position, before any code is emitted.
 */
static int
guardok(Fcomp *f, Expr *e)
{
	Exprs *x;

	switch(e->kind){
	case Efloat: case Eint: case Eatom: case Evar:
		return 0;
	case Elist:
		if(e->right != nil && guardok(f, e->right) < 0)
			return -1;
		/* fall through */
	case Etuple:
		for(x = e->list; x != nil; x = x->next)
			if(guardok(f, x->expr) < 0)
				return -1;
		return 0;
	case Eunary:
		return guardok(f, e->left);
	case Ebinary:
		if(guardok(f, e->left) < 0)
			return -1;
		return guardok(f, e->right);
	case Ecall:
		if(typetest(e->text) < 0)
			return seterr(f, e, "only type tests may be called in a guard");
		for(x = e->list; x != nil; x = x->next)
			if(guardok(f, x->expr) < 0)
				return -1;
		return 0;
	}
	return seterr(f, e, "expression not allowed in a guard");
}

/* A guard selects its clause only for 'true. A conjunct that yields 'false,
 * a nonboolean, or a fault therefore takes the same failure edge. Keep the
 * conditional branches and their shared fail inside the verified guard
 * region. fault() clears guard mode before entering the next clause. */
static int
compileguard(Fcomp *f, Expr *g, int *guardpc, int *testpc)
{
	int miss, reason, r, ktrue, op, left, right;

	if(guardok(f, g) < 0)
		return -1;
	/* The final comparison can take its own clause-failure edge. Keep
	 * operand evaluation protected if it can emit any instructions. */
	if(g->kind == Ebinary){
		op = orderop(g->text);
		if(op >= 0)
			op = Oguardlt + (op-Olt);
		else if(strcmp(g->text, "==") == 0)
			op = Oguardeq;
		else if(strcmp(g->text, "!=") == 0)
			op = Oguardne;
		if(op >= 0){
			*guardpc = -1;
			if(g->left->kind != Evar || g->right->kind != Evar){
				*guardpc = emit(f, Oguard, 0, 0, 0);
				if(*guardpc < 0) return -1;
			}
			left = compileexpr(f, g->left, 0);
			if(left < 0) return -1;
			right = compileexpr(f, g->right, 0);
			if(right < 0) return -1;
			if(*guardpc >= 0 && emit(f, Oguardend, 0, 0, 0) < 0)
				return -1;
			*testpc = emit(f, op, left, right, 0);
			return *testpc < 0 ? -1 : 0;
		}
	}
	*guardpc = emit(f, Oguard, 0, 0, 0);
	if(*guardpc < 0)
		return -1;
	if(g->kind == Ebinary && strcmp(g->text, "and") == 0){
		miss = -1;
		if(compilecond(f, g, &miss, &miss) < 0)
			return -1;
		/* True skips the fail instruction and executes guardend. */
		if(emit(f, Ojump, f->func->ninsn + 2, 0, 0) < 0)
			return -1;
		patchcond(f, miss, f->func->ninsn);
		reason = constant(f->compiler, Katom, 0, "match_fail");
		if(reason < 0 || emit(f, Ofail, reason, 0, 0) < 0)
			return -1;
		*testpc = -1;
		return emit(f, Oguardend, 0, 0, 0) < 0 ? -1 : 0;
	}
	ktrue = constant(f->compiler, Katom, 0, "true");
	if(ktrue < 0)
		return -1;
	r = compileexpr(f, g, 0);
	if(r < 0 || emit(f, Oguardend, 0, 0, 0) < 0)
		return -1;
	*testpc = emit(f, Otestatom, r, ktrue, 0);
	return *testpc < 0 ? -1 : 0;
}

static void
patchguard(Fcomp *f, int guardpc, int testpc, int target)
{
	if(guardpc >= 0)
		f->func->insn[guardpc].a = target;
	if(testpc >= 0)
		f->func->insn[testpc].c = target;
}

static int
compilespawn(Fcomp *f, Expr *e)
{
	int a, d, first, count, k;

	if(compilelist(f,e->list,&first,&count,e) < 0) return -1;
	a = newreg(f,e);
	if(a < 0 || emit(f,Otuple,a,first,count) < 0) return -1;
	d = newreg(f,e);
	k = constant(f->compiler,Kfunc,0,e->text);
	if(d < 0 || k < 0 || emit(f,e->kind == Espawn ? Ospawn : Ospawnmonitor,d,k,a) < 0) return -1;
	return d;
}

static int
compilesend(Fcomp *f, Expr *e)
{
	int a, b, d;

	a = compileexpr(f,e->left,0);
	b = compileexpr(f,e->right,0);
	d = newreg(f,e);
	if(a < 0 || b < 0 || d < 0 || emit(f,Osend,d,a,b) < 0) return -1;
	return d;
}

/* Pending branches use their target slot as a list link until the label is known. */
static void
patchcond(Fcomp *f, int pc, int target)
{
	NvInsn *in;
	int *link;

	while(pc >= 0){
		in = &f->func->insn[pc];
		link = in->op == Ojump ? &in->a : &in->c;
		pc = *link;
		*link = target;
	}
}

/* True falls through. Comparisons have a known false edge; other operands
 * need a false-atom check on the edge where the true-atom test missed. */
static int
compilecond(Fcomp *f, Expr *e, int *onfalse, int *onatom)
{
	int op, left, right, pc, env, src, ktrue;

	if(e->kind == Ebinary && strcmp(e->text, "and") == 0){
		if(compilecond(f, e->left, onfalse, onatom) < 0)
			return -1;
		env = f->nbind;
		if(compilecond(f, e->right, onfalse, onatom) < 0)
			return -1;
		trimenv(f, env);
		return 0;
	}
	if(literalpaircall(e)){
		src = compilebinary(f, e);
		ktrue = constant(f->compiler, Katom, 0, "true");
		if(src < 0 || ktrue < 0) return -1;
		*onfalse = emit(f, Otestatom, src, ktrue, *onfalse);
		return *onfalse < 0 ? -1 : 0;
	}
	op = e->kind == Ebinary ? orderop(e->text) : -1;
	if(op >= 0)
		op = Otestlt + (op-Olt);
	else if(e->kind == Ebinary && (strcmp(e->text, "==") == 0 || strcmp(e->text, "!=") == 0))
		op = Otesteq;
	else{
		src = compileexpr(f, e, 0);
		ktrue = constant(f->compiler, Katom, 0, "true");
		if(src < 0 || ktrue < 0)
			return -1;
		*onatom = emit(f, Otestatom, src, ktrue, *onatom);
		return *onatom < 0 ? -1 : 0;
	}
	left = compileexpr(f, e->left, 0);
	if(left < 0)
		return -1;
	right = compileexpr(f, e->right, 0);
	if(right < 0)
		return -1;
	pc = emit(f, op, left, right, *onfalse);
	if(pc < 0)
		return -1;
	if(op == Otesteq && strcmp(e->text, "!=") == 0){
		f->func->insn[pc].c = f->func->ninsn+1;
		pc = emit(f, Ojump, *onfalse, 0, 0);
		if(pc < 0)
			return -1;
	}
	*onfalse = pc;
	return 0;
}

/*
 * D058: `if` is sugar over the boolean atoms. The condition must be
 * exactly 'true or 'false; anything else faults match_fail, so no
 * truthiness rule enters the language. A missing else yields 'ok.
 * Branch bindings are local to the branch, as match clause bindings
 * are (D013).
 */
static int
compileif(Fcomp *f, Expr *e, int tail)
{
	int dst, kfalse, kok, reason, env, body, jthen, jelse;
	int onfalse, onatom, onbad, src, next;

	onfalse = onatom = onbad = -1;
	if(compilecond(f, e->left, &onfalse, &onatom) < 0)
		return -1;
	dst = newreg(f, e);
	if(dst < 0)
		return -1;
	env = f->nbind;
	/*
	 * Both branches inherit the if's tail position. A branch that
	 * tail-calls (Rnone) has already left the frame, so it gets no move
	 * into dst and no jump to the join.
	 */
	jthen = -1;
	body = compileexpr(f, e->right, tail);
	if(body < 0 && body != Rnone)
		return -1;
	if(body != Rnone){
		if(emit(f, Omove, dst, body, 0) < 0)
			return -1;
		jthen = emit(f, Ojump, 0, 0, 0);
		if(jthen < 0)
			return -1;
	}
	trimenv(f, env);
	if(onatom >= 0){
		kfalse = constant(f->compiler, Katom, 0, "false");
		if(kfalse < 0) return -1;
		/* Each miss carries its own source register. A valid false value
		 * joins the comparison exits; a non-boolean goes to match_fail. */
		while(onatom >= 0){
			src = f->func->insn[onatom].a;
			next = f->func->insn[onatom].c;
			f->func->insn[onatom].c = f->func->ninsn;
			onbad = emit(f, Otestatom, src, kfalse, onbad);
			if(onbad < 0) return -1;
			if(next >= 0){
				onfalse = emit(f, Ojump, onfalse, 0, 0);
				if(onfalse < 0) return -1;
			}
			onatom = next;
		}
	}
	patchcond(f, onfalse, f->func->ninsn);
	jelse = -1;
	if(e->list != nil){
		body = compileexpr(f, e->list->expr, tail);
		if(body < 0 && body != Rnone)
			return -1;
		if(body != Rnone && emit(f, Omove, dst, body, 0) < 0)
			return -1;
	}else{
		kok = constant(f->compiler, Katom, 0, "ok");
		if(kok < 0 || emit(f, Oloadk, dst, kok, 0) < 0)
			return -1;
		body = dst;
	}
	trimenv(f, env);
	if(onbad >= 0){
		if(body != Rnone){
			jelse = emit(f, Ojump, 0, 0, 0);
			if(jelse < 0) return -1;
		}
		patchcond(f, onbad, f->func->ninsn);
		reason = constant(f->compiler, Katom, 0, "match_fail");
		if(reason < 0 || emit(f, Ofail, reason, 0, 0) < 0)
			return -1;
		if(jelse >= 0)
			f->func->insn[jelse].a = f->func->ninsn;
	}
	if(jthen >= 0)
		f->func->insn[jthen].a = f->func->ninsn;
	/* No branch produced a value here: nothing reaches the join point. */
	return jthen < 0 && body == Rnone ? Rnone : dst;
}

/*
 * D049: a literal duration out of the accepted domain is a compile-time
 * error with source position. A non-literal duration (variable, call,
 * ...) defers to the runtime bad_timeout fault in nvprocarmdeadline.
 */
static int
checkdurationliteral(Fcomp *f, Expr *e)
{
	if(e->kind == Efloat)
		return seterr(f,e,"bad_timeout: expected integer nanoseconds");
	if(e->kind == Eint){
		if(e->ival < 0 || e->ival > NvMaxduration)
			return seterr(f, e, "bad_timeout: duration literal out of range");
		return 0;
	}
	if(e->kind == Eatom){
		if(strcmp(e->text, "infinity") != 0)
			return seterr(f, e, "bad_timeout: duration atom must be 'infinity");
		return 0;
	}
	return 0;
}

/*
 * Clause bodies and the `after` timeout body inherit the receive's tail
 * position, exactly as match clause bodies do; a body that tail-calls
 * (Rnone) has consumed its message via recvtake and left the frame, so it
 * emits no move/jump to the join. This is what lets an Erlang-style
 * message loop (`fn loop(s) { receive { m => loop(s2) } }`) run in one
 * frame instead of growing by one frame per message received.
 */
static int
compilereceive(Fcomp *f, Expr *e, int tail)
{
	Clause *cl;
	NvInsn *i;
	int candidate, found, dst, truth, begin, check, env, start, patend, take, body, move, jump, next, advance, wait, end;
	int *done, ndone, *p, j, nvalue, guardpc, testpc;
	int dur, timeout;

	if(e->left != nil && checkdurationliteral(f, e->left) < 0)
		return -1;
	candidate = newreg(f,e);
	found = newreg(f,e);
	dst = newreg(f,e);
	truth = constant(f->compiler,Katom,0,"true");
	if(candidate < 0 || found < 0 || dst < 0 || truth < 0)
		return -1;
	if(e->left != nil){
		dur = compileexpr(f, e->left, 0);
		if(dur < 0 || emit(f,Orecvdeadline,dur,0,0) < 0)
			return -1;
	}
	begin = emit(f,Orecvbegin,candidate,found,0);
	check = emit(f,Otestatom,found,truth,0);
	if(begin < 0 || check < 0)
		return -1;
	done = nil;
	ndone = 0;
	nvalue = 0;
	for(cl = e->clauses; cl != nil; cl = cl->next){
		env = f->nbind;
		start = f->func->ninsn;
		if(cl->patterns == nil || cl->patterns->next != nil){ free(done); return seterr(f,e,"receive clause must have one pattern"); }
		if(compilepattern(f,cl->patterns->expr,candidate,0) < 0){ free(done); return -1; }
		patend = f->func->ninsn;
		/*
		 * D060: the guard runs on the tentative bindings before the
		 * candidate is taken, so a failing guard leaves the message in
		 * the mailbox for the next clause or the next candidate.
		 */
		guardpc = testpc = -1;
		if(cl->guard != nil && compileguard(f, cl->guard, &guardpc, &testpc) < 0){ free(done); return -1; }
		take = emit(f,Orecvtake,0,0,0);
		if(take < 0){ free(done); return -1; }
		body = compileexpr(f,cl->body,tail);
		if(body < 0 && body != Rnone){ free(done); return -1; }
		if(body != Rnone){
			nvalue++;
			move = emit(f,Omove,dst,body,0);
			jump = emit(f,Ojump,0,0,0);
			if(move < 0 || jump < 0){ free(done); return -1; }
			p = realloc(done,(ndone+1)*sizeof *p);
			if(p == nil){ free(done); return seterr(f,e,"out_of_memory"); }
			done = p;
			done[ndone++] = jump;
		}
		next = f->func->ninsn;
		/* Pattern tests only: a guard's own tests carry their own targets and must not be repatched. */
		patchtests(f->func,start,patend,next);
		patchguard(f, guardpc, testpc, next);
		trimenv(f,env);
	}
	advance = emit(f,Orecvnext,candidate,found,0);
	if(advance < 0 || emit(f,Ojump,check,0,0) < 0){ free(done); return -1; }
	if(e->left != nil){
		/*
		 * D051: recvwaitdeadline has two successors. Blocking (or an
		 * exhausted-scan race rescan) resumes at begin; an expired
		 * deadline falls through into the timeout body compiled right
		 * after it, which cannot read any receive-clause binding
		 * because every clause's tentative bindings were already
		 * trimmed back to the pre-receive environment above.
		 */
		wait = emit(f,Orecvwaitdeadline,begin,0,0);
		if(wait < 0){ free(done); return -1; }
		f->func->insn[check].c = wait;
		timeout = compileexpr(f, e->right, tail);
		if(timeout < 0 && timeout != Rnone){ free(done); return -1; }
		if(timeout != Rnone){
			nvalue++;
			if(emit(f,Omove,dst,timeout,0) < 0){ free(done); return -1; }
		}
	}else{
		wait = emit(f,Orecvwait,begin,0,0);
		if(wait < 0){ free(done); return -1; }
		f->func->insn[check].c = wait;
	}
	end = f->func->ninsn;
	for(j = 0; j < ndone; j++){
		i = &f->func->insn[done[j]];
		i->a = end;
	}
	free(done);
	/*
	 * Without an after clause, recvwait always loops back to begin, so
	 * if every clause body tail-called nothing can fall through to end
	 * and the receive as a whole is Rnone. With an after clause the
	 * timeout body is the extra path that must also have tail-called.
	 */
	return tail && e->clauses != nil && nvalue == 0 ? Rnone : dst;
}

/* Evaluate left to right before assigning r1..rn. Save a source if an
 * earlier assignment would overwrite it (swaps and longer cycles). */
static int
compilerecur(Fcomp *f, Expr *e, int n)
{
	int reg[NvMaxreg], i, src, tmp, j;
	NvInsn *last;
	Exprs *x;

	for(i = 0, x = e->list; x != nil; i++, x = x->next){
		reg[i] = compileexpr(f, x->expr, 0);
		if(reg[i] < 0) return -1;
		/* The last arithmetic argument may write its incoming slot directly
		 * once all operands are evaluated. Keep the move if another
		 * pending assignment still needs the old value of that slot. */
		if(i+1 == n && x->expr->kind == Ebinary){
			last = &f->func->insn[f->func->ninsn-1];
			if(last->op >= Oadd && last->op <= Oge && last->a == reg[i]){
				for(j = 0; j < i && reg[j] != n; j++)
					;
				if(j == i)
					last->a = reg[i] = n;
			}
		}
	}
	if(f->nextreg <= n) f->nextreg = n+1;
	for(i = 0; i < n; i++){
		src = reg[i];
		if(src >= 1 && src <= i && reg[src-1] != src){
			tmp = newreg(f, e);
			if(tmp < 0 || emit(f, Omove, tmp, src, 0) < 0) return -1;
			reg[i] = tmp;
		}
	}
	for(i = 0; i < n; i++)
		if(reg[i] != i+1 && emit(f, Omove, i+1, reg[i], 0) < 0) return -1;
	/* Forward register entries are fixed after all clauses are emitted. */
	return emit(f, Orecur, 0, n, 0) < 0 ? -1 : Rnone;
}

/* A parameter introduces a fresh binding, including inside a pattern.
 * A size in a binary pattern reads a binding instead. Body patterns
 * follow the usual single-assignment rule and can test an outer value. */
static int
usesname(Expr *e, char *name, int binding)
{
	Exprs *x;
	Clause *cl;

	if(e == nil) return 0;
	if(e->kind == Evar) return strcmp(e->text, name) == 0;
	if(usesname(e->left, name, binding)) return 1;
	if(!(binding && e->kind == Ebinseg) && usesname(e->right, name, binding)) return 1;
	for(x=e->list; x!=nil; x=x->next)
		if(usesname(x->expr, name, binding)) return 1;
	for(cl=e->clauses; cl!=nil; cl=cl->next){
		if(e->kind == Efun)
			for(x=cl->patterns; x!=nil; x=x->next)
				if(usesname(x->expr, name, 1)) return 0;
		for(x=cl->patterns; x!=nil; x=x->next)
			if(usesname(x->expr, name, 0)) return 1;
		if(usesname(cl->guard, name, 0) || usesname(cl->body, name, 0)) return 1;
	}
	return 0;
}

static void
freelift(Lift *l)
{
	Exprs *x;

	while(l->clause.patterns != l->original){
		x = l->clause.patterns;
		l->clause.patterns = x->next;
		exprfree(x->expr);
		free(x);
	}
	free(l);
}

static int
compilefun(Fcomp *f, Expr *e)
{
	Compiler *c;
	Lift *l;
	Exprs *x;
	int i, r, k, first, n, pc;
	char *name;

	c = f->compiler;
	name = e->text;
	first = f->nextreg;
	if(name == nil){
		if(c->serial == NvMaxitem) return seterr(f,e,"function limit exceeded");
		l = mallocz(sizeof *l, 1);
		if(l == nil) return seterr(f,e,"out_of_memory");
		*c->end = l;
		c->end = &l->next;
		l->fn.name = l->name;
		l->fn.clauses = &l->clause;
		l->clause = *e->clauses;
		l->original = l->clause.patterns;
		snprint(l->name, sizeof l->name, "$lambda%d", c->serial++);
		name = l->name;
		/* Prepend in reverse binding order, then stage in head order.
		 * The queued compiler must not borrow this frame's bindings. */
		for(i=f->nbind-1; i>=0; i--){
			if(!usesname(e, f->bind[i].name, 0)) continue;
			x = mallocz(sizeof *x, 1);
			if(x == nil) return seterr(f,e,"out_of_memory");
			x->next = l->clause.patterns;
			l->clause.patterns = x;
			x->expr = mallocz(sizeof *x->expr, 1);
			if(x->expr == nil) return seterr(f,e,"out_of_memory");
			x->expr->kind = Evar;
			x->expr->span = e->span;
			x->expr->text = strdup(f->bind[i].name);
			if(x->expr->text == nil) return seterr(f,e,"out_of_memory");
		}
		for(x=l->clause.patterns; x!=l->original; x=x->next){
			r = newreg(f,e);
			if(r < 0 || emit(f, Omove, r, findbind(f,x->expr->text), 0) < 0) return -1;
		}
	}
	n = f->nextreg-first;
	k = constant(c, Kfunc, 0, name);
	r = newreg(f,e);
	if(k < 0 || r < 0) return -1;
	pc = emit(f, Oclosure, r, k, first);
	if(pc < 0) return -1;
	f->func->insn[pc].d = n;
	return r;
}

static int
compileexpr(Fcomp *f, Expr *e, int tail)
{
	int r, d, first, count, k, pc;
	Fn *callee;

	switch(e->kind){
	case Efloat: return loadliteral(f, e, Kfloat, e->ival, nil);
	case Eint: return loadliteral(f, e, Kint, e->ival, nil);
	case Eatom: return loadliteral(f, e, Katom, 0, e->text);
	case Evar:
		r = findbind(f, e->text);
		return r >= 0 ? r : seterr(f, e, "unbound variable");
	case Elist:
		/* Evaluate heads and the explicit tail in source order, then prepend. */
		if(compilelist(f, e->list, &first, &count, e) < 0) return -1;
		d = newreg(f, e);
		if(d < 0) return -1;
		if(e->right != nil){
			r = compileexpr(f, e->right, 0);
			if(r < 0) return -1;
		}else{
			if(emit(f, Olistnil, d, 0, 0) < 0) return -1;
			r = d;
		}
		while(count > 0){
			count--;
			if(emit(f, Ocons, d, first+count, r) < 0) return -1;
			r = d;
		}
		return d;
	case Etuple:
		if(compilelist(f, e->list, &first, &count, e) < 0) return -1;
		d = newreg(f, e);
		if(d < 0 || emit(f, Otuple, d, first, count) < 0) return -1;
		return d;
	case Eblock: return compileblock(f, e, tail);
	case Ebinary: return compilebinary(f, e);
	case Efun:
		return compilefun(f, e);
	case Eapply:
		r = compileexpr(f, e->left, 0);
		if(r < 0 || compilelist(f, e->list, &first, &count, e) < 0) return -1;
		if(tail)
			return emit(f, Otailapply, r, first, count) < 0 ? -1 : Rnone;
		d = newreg(f,e);
		if(d < 0) return -1;
		pc = emit(f, Oapply, d, r, first);
		if(pc < 0) return -1;
		f->func->insn[pc].d = count;
		return d;
	case Ecall:
		r = compileintrinsic(f,e);
		if(r != -2) return r;
		if(tail && strcmp(e->text, f->func->name) == 0){
			count = exprcount(e->list);
			if(count < NvMaxreg && f->entry[count] != -1)
				return compilerecur(f, e, count);
		}
		if(compilelist(f, e->list, &first, &count, e) < 0) return -1;
		for(callee = f->compiler->functions; callee != nil; callee = callee->next)
			if(strcmp(callee->name, e->text) == 0) break;
		if(callee != nil && (pc = hamtforward(callee, count)) >= 0){
			d = newreg(f,e);
			if(d<0 || emit(f,pc,d,first,count)<0) return -1;
			return d;
		}
		k = constant(f->compiler, Kfunc, 0, e->text);
		if(k < 0) return -1;
		if(!tail && count > 0){
			if(callee != nil && callee->regarity == count){
				d = newreg(f, e);
				if(d < 0) return -1;
				pc = emit(f, Ocallregs, d, k, first);
				if(pc < 0) return -1;
				f->func->insn[pc].d = count;
				return d;
			}
		}
		r = newreg(f, e);
		if(r < 0 || emit(f, Otuple, r, first, count) < 0) return -1;
		/*
		 * A call whose value would be returned unchanged is a tail call:
		 * the callee replaces this frame (exec.c Otailcall), so recursion
		 * in tail position runs in constant frame depth rather than
		 * counting against maxframe once per iteration. There is no
		 * result register because this frame no longer exists.
		 */
		if(tail){
			if(emit(f, Otailcall, k, r, 0) < 0) return -1;
			return Rnone;
		}
		d = newreg(f, e);
		if(d < 0 || emit(f, Ocall, d, k, r) < 0) return -1;
		return d;
	case Ebind:
		return compilebind(f, e);
	case Ematch:
		return compilematch(f, e, tail);
	case Ereceive:
		return compilereceive(f, e, tail);
	case Eif:
		return compileif(f, e, tail);
	case Eself:
		d = newreg(f, e);
		if(d < 0 || emit(f, Oself, d, 0, 0) < 0) return -1;
		return d;
	case Emkref:
		d = newreg(f, e);
		if(d < 0 || emit(f, Omakeref, d, 0, 0) < 0) return -1;
		return d;
	case Espawn: case Espawnmonitor:
		return compilespawn(f, e);
	case Esend:
		return compilesend(f, e);
	case Eexit:
		r = compileexpr(f, e->left, 0);
		if(r < 0 || emit(f, Oexit, r, 0, 0) < 0) return -1;
		return r;
	case Eunary:
		return compileunary(f, e);
	case Ewild:
		return seterr(f, e, "wildcard is not an expression");
	case Ebinagg:
		return compilebinagg(f, e);
	}
	return seterr(f, e, "unsupported expression");
}

static Expr *
clausetuple(Clause *c)
{
	Expr *e;
	Span s;

	/* Report head-pattern errors at the first parameter, not 0:0. */
	memset(&s, 0, sizeof s);
	if(c->patterns != nil)
		s = c->patterns->expr->span;
	e = mallocz(sizeof *e, 1);
	if(e == nil)
		return nil;
	e->kind = Etuple;
	e->span = s;
	e->list = c->patterns;
	return e;
}

static void
fcompfree(Fcomp *f)
{
	trimenv(f, 0);
	free(f->bind);
}

/* Collect immediate integers in a direct self-tail call or its condition. Calls, matches,
 * aggregate construction and other expressions keep their ordinary lowering.
 * Every chosen value replaces at least one fresh literal register in this
 * clause. Only immediates may move ahead of effects, faults and GC. */
static void
collectloopints(Fcomp *f, Expr *e)
{
	vlong n;

	switch(e->kind){
	case Ebinary:
		collectloopints(f, e->left);
		collectloopints(f, e->right);
		return;
	case Eint:
		n = e->ival;
		break;
	case Eunary:
		if(strcmp(e->text, "-") != 0 || e->left->kind != Eint ||
		   e->left->ival < 0 || e->left->ival > -NvMinsmall)
			return;
		n = -e->left->ival;
		break;
	default:
		return;
	}
	if(n >= NvMinsmall && n <= NvMaxsmall && loopintreg(f, n) < 0 &&
	   f->looparity+1+f->nloopint < NvMaxreg)
		f->loopint[f->nloopint++] = n;
}

/* Visit tail positions. Return whether this subtree recurs at looparity,
 * so only conditions on a path back to the loop get invariant registers. */
static int
markrecur(Fcomp *f, Expr *e)
{
	Exprs *x;
	Clause *cl;
	Expr *cond;
	int n, loops;

	if(e == nil) return 0;
	loops = 0;
	switch(e->kind){
	case Ecall:
		n = exprcount(e->list);
		if(n < NvMaxreg && strcmp(e->text, f->func->name) == 0){
			f->entry[n] = -2;
			if(n == f->looparity){
				for(x = e->list; x != nil; x = x->next)
					collectloopints(f, x->expr);
				return 1;
			}
		}
		break;
	case Eblock:
		for(x = e->list; x != nil && x->next != nil; x = x->next)
			;
		if(x != nil) return markrecur(f, x->expr);
		break;
	case Eif:
		loops = markrecur(f, e->right);
		if(e->list != nil)
			loops |= markrecur(f, e->list->expr);
		cond = e->left;
		if(loops && cond->kind == Ebinary &&
		   (strcmp(cond->text,"==") == 0 || strcmp(cond->text,"!=") == 0)){
			if(cond->left->kind == Eint || cond->left->kind == Eunary)
				collectloopints(f, cond->left);
			if(cond->right->kind == Eint || cond->right->kind == Eunary)
				collectloopints(f, cond->right);
		}
		break;
	case Ereceive:
		loops = markrecur(f, e->right);
		/* fall through */
	case Ematch:
		for(cl = e->clauses; cl != nil; cl = cl->next)
			loops |= markrecur(f, cl->body);
		break;
	}
	return loops;
}

/* Previous call layout, retained when materializing every argument would
 * exhaust a bytecode resource that the tuple entry does not need. */
static int
loopregarity(Fn *source)
{
	Fcomp f;
	NvFunc target;
	int n;

	if(source->clauses == nil || source->clauses->next != nil)
		return 0;
	n = exprcount(source->clauses->patterns);
	if(n == 0 || n >= NvMaxreg)
		return 0;
	memset(&f, 0, sizeof f);
	target.name = source->name;
	f.func = &target;
	f.looparity = n;
	return markrecur(&f, source->clauses->body) ? n : 0;
}

/* External tuple callers and register callers share the clause matcher. */
static int
regarity(Fn *source)
{
	Clause *cl;
	int n;
	if(source->clauses == nil) return 0;
	n = exprcount(source->clauses->patterns);
	if(n == 0 || n >= NvMaxreg) return 0;
	for(cl = source->clauses->next; cl != nil; cl = cl->next)
		if(exprcount(cl->patterns) != n) return 0;
	return n;
}

static int
compileclause(Fcomp *f, Clause *cl, int registerargs)
{
	Expr *p;
	Exprs *x;
	int r, start, patend, guardpc, testpc;

	start = f->func->ninsn;
	if(registerargs){
		for(r = 1, x = cl->patterns; x != nil; x = x->next, r++){
			p = x->expr;
			if(p->kind == Evar && findbind(f, p->text) < 0){
				if(addbind(f, p->text, r) < 0) return seterr(f,p,"out_of_memory");
			}else if(compilepattern(f, p, r, 0) < 0)
				return -1;
		}
	}else{
		p = clausetuple(cl);
		if(p == nil){ snprint(f->compiler->err,f->compiler->nerr,"out_of_memory"); return -1; }
		r = compilepattern(f, p, 0, 0);
		p->list = nil;
		exprfree(p);
		if(r < 0) return -1;
	}
	patend = f->func->ninsn;
	guardpc = testpc = -1;
	if(cl->guard != nil && compileguard(f, cl->guard, &guardpc, &testpc) < 0) return -1;
	r = compileexpr(f, cl->body, 1);
	if(r < 0 && r != Rnone) return -1;
	if(r != Rnone && emit(f, Oreturn, r, 0, 0) < 0) return -1;
	patchtests(f->func, start, patend, f->func->ninsn);
	patchguard(f, guardpc, testpc, f->func->ninsn);
	trimenv(f, 0);
	return 0;
}

static int
compilefunction(Compiler *c, Fn *source, NvFunc *out)
{
	Fcomp f;
	Clause *cl, *alt;
	int i, n, check, reason;

	memset(&f, 0, sizeof f);
	f.compiler = c;
	f.func = out;
	out->name = strdup(source->name);
	if(out->name == nil){ snprint(c->err,c->nerr,"out_of_memory"); return -1; }
	/* With one clause the register allocator grows monotonically. Moving
	 * its own literal registers forward cannot crowd out another clause. */
	f.looparity = source->clauses != nil && source->clauses->next == nil ?
		exprcount(source->clauses->patterns) : -1;
	memset(f.entry, -1, sizeof f.entry);
	if(source->regarity > 0)
		f.entry[source->regarity] = -2;
	for(cl = source->clauses; cl != nil; cl = cl->next)
		markrecur(&f, cl->body);
	for(i = 0; i < NvMaxreg; i++)
		if(i != f.looparity && f.entry[i] == -2)
			f.nloopint = 0;
	f.nextreg = 1;
	for(cl = source->clauses; cl != nil; cl = cl->next){
		n = exprcount(cl->patterns);
		if(n >= NvMaxreg || f.entry[n] == -1){
			if(compileclause(&f, cl, 0) < 0) goto fail;
		}else{
			if(f.entry[n] >= 0) continue;
			/* Ordinary callers enter with a tuple. Recursion enters after
			 * unpacking. Only clauses of this arity can match either path. */
			check = emit(&f, Otestarity, 0, n, 0);
			if(check < 0) goto fail;
			for(i = 0; i < n; i++)
				if(emit(&f, Ogetelem, i+1, 0, i) < 0) goto fail;
			f.looploads = out->ninsn;
			for(i = 0; i < f.nloopint; i++)
				if(emit(&f, Oloadk, n+1+i, -1, 0) < 0) goto fail;
			f.entry[n] = out->ninsn;
			for(alt = cl; alt != nil; alt = alt->next){
				if(exprcount(alt->patterns) != n) continue;
				f.nextreg = n+1+f.nloopint;
				if(compileclause(&f, alt, 1) < 0) goto fail;
				if(f.nextreg > out->nreg) out->nreg = f.nextreg;
			}
			reason = constant(c, Katom, 0, "function_clause");
			if(reason < 0 || emit(&f, Ofail, reason, 0, 0) < 0) goto fail;
			out->insn[check].c = out->ninsn;
		}
		if(f.nextreg > out->nreg) out->nreg = f.nextreg;
	}
	reason = constant(c, Katom, 0, "function_clause");
	if(reason < 0 || emit(&f, Ofail, reason, 0, 0) < 0) goto fail;
	for(i = 0; i < out->ninsn; i++){
		if(out->insn[i].op == Orecur){
			n = out->insn[i].b;
			/* A self call of undeclared arity still evaluates all arguments,
			 * then faults exactly as an ordinary clause lookup would. */
			out->insn[i].a = f.entry[n] < 0 ? out->ninsn-1 : f.entry[n];
			if(n == f.looparity)
				out->insn[i].b += f.nloopint;
			if(out->nreg <= n) out->nreg = n+1;
		}
	}
	fcompfree(&f);
	return 0;
fail:
	fcompfree(&f);
	return -1;
}

/*
 * D058: self, mkref, spawn, send, and exit are keywords now, so the
 * lexer keeps them out of function names. Only the call-shaped I/O
 * intrinsics still need a compiler-level reservation.
 */
int
nvreserved(char *s)
{
	return hamtintrinsic(s) >= 0 || strcmp(s,"term_compare") == 0 || strcmp(s,"binary_join") == 0 || strcmp(s,"float_bits") == 0 || strcmp(s,"bits_float") == 0 ||
		strcmp(s,"arm_deadline") == 0 || strcmp(s,"clear_deadline") == 0 ||
		strcmp(s,"demonitor") == 0 || strcmp(s,"monitor") == 0 || strcmp(s,"print") == 0 || strcmp(s,"eprint") == 0 || typetest(s) >= 0;
}

static int
validatemodule(NvModule *m, char *err, int nerr)
{
	int i, j, found;

	for(i = 0; i < m->nfunc; i++)
		if(nvreserved(m->func[i].name)){
			snprint(err,nerr,"reserved intrinsic %s",m->func[i].name);
			return -1;
		}
	for(i = 0; i < m->nfunc; i++)
		for(j = i+1; j < m->nfunc; j++)
			if(strcmp(m->func[i].name, m->func[j].name) == 0){
				snprint(err, nerr, "duplicate function %s", m->func[i].name);
				return -1;
			}
	for(i = 0; i < m->nconst; i++)
		if(m->konst[i].kind == Kfunc){
			found = 0;
			for(j = 0; j < m->nfunc; j++)
				if(strcmp(m->konst[i].text, m->func[j].name) == 0)
					found++;
			if(found != 1){
				snprint(err, nerr, "undefined function %s", m->konst[i].text);
				return -1;
			}
		}
	if(nvverify(m, err, nerr) < 0)
		return -1;
	return 0;
}

#include "gridopt.h"

/* Drain the queue between source functions. No pointer to m->func is
 * held over its realloc, even for a deeply nested anonymous function. */
static int
appendfunction(Compiler *c, Fn *f)
{
	NvModule *m;
	NvFunc *p;

	m = c->module;
	if(m->nfunc == NvMaxitem){ snprint(c->err,c->nerr,"function limit exceeded"); return -1; }
	p = realloc(m->func, (m->nfunc+1)*sizeof *p);
	if(p == nil){ snprint(c->err,c->nerr,"out_of_memory"); return -1; }
	m->func = p;
	p = &m->func[m->nfunc++];
	memset(p, 0, sizeof *p);
	return compilefunction(c, f, p);
}

static NvModule *
compilelayout(Program *program, char *keep, int extended, char *err, int nerr)
{
	Compiler c;
	NvModule *m;
	Lift *l;
	Fn *f;
	int i, rc;

	err[0] = 0;
	m = mallocz(sizeof *m, 1);
	if(m == nil){ snprint(err,nerr,"out_of_memory"); return nil; }
	c.module = m;
	c.functions = program->fns;
	for(f = program->fns; f != nil; f = f->next)
		f->regarity = extended ? regarity(f) : loopregarity(f);
	c.err = err;
	c.nerr = nerr;
	c.serial = 0;
	for(f = program->fns; f != nil; f = f->next){
		c.pending = nil;
		c.end = &c.pending;
		rc = appendfunction(&c, f);
		while((l = c.pending) != nil){
			if(rc == 0) rc = appendfunction(&c, &l->fn);
			c.pending = l->next;
			freelift(l);
		}
		if(rc < 0){ nvmodulefree(m); return nil; }
	}
	for(i = 0; i < m->nfunc; i++)
		if(m->func[i].ninsn == 0){ snprint(err,nerr,"empty compiled function"); nvmodulefree(m); return nil; }
	if(keep != nil && gridspecialize(m, keep) < 0){ snprint(err,nerr,"out_of_memory"); nvmodulefree(m); return nil; }
	if(validatemodule(m, err, nerr) < 0){
		nvmodulefree(m);
		return nil;
	}
	return m;
}

NvModule *
nvcompilegrid(Program *program, char *keep, char *err, int nerr)
{
	NvModule *m;
	char diag[256];

	m = compilelayout(program, keep, 1, diag, sizeof diag);
	/* In particular, wildcard arguments used to need no projection.
	 * Rebuild the entire module so forward call sites and entries agree. */
	if(m == nil && (strstr(diag, "register limit exceeded") != nil ||
	   strstr(diag, "instruction limit exceeded") != nil ||
	   strstr(diag, "constant limit exceeded") != nil))
		return compilelayout(program, keep, 0, err, nerr);
	snprint(err, nerr, "%s", diag);
	return m;
}

NvModule *
nvcompile(Program *program, char *err, int nerr)
{
	return nvcompilegrid(program, nil, err, nerr);
}
