#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../include/nervous.h"

/*
 * Precedence levels (D016, D058). Binding and send are the two lowest
 * and both associate to the right; every other binary operator
 * associates to the left. Pmax is above every operator, so parsing
 * with min = Pmax yields exactly one primary or unary expression.
 */
enum {
	Pbind = 1,
	Psend,
	Por,
	Pand,
	Pequal,
	Porder,
	Padd,
	Pmul,
	Punary,
	Pmax,
};

static char *
xstrdup(char *s)
{
	char *d;

	d = strdup(s);
	if(d == nil)
		sysfatal("out of memory");
	return d;
}

static void
next(Parser *p)
{
	Comment *c, **q;

	tokenfree(&p->tok);
	for(;;){
		p->tok = lexnext(&p->lex);
		if(p->tok.kind != Tcomment)
			break;
		c = mallocz(sizeof *c, 1);
		if(c == nil)
			sysfatal("out of memory");
		c->span = p->tok.span;
		c->text = p->tok.text;
		p->tok.text = nil;
		for(q = &p->comments; *q != nil; q = &(*q)->next)
			;
		*q = c;
		tokenfree(&p->tok);
	}
	if(p->tok.kind == Tbad && p->err[0] == 0)
		snprint(p->err, sizeof p->err, "%s:%d:%d: %s", p->lex.name,
			p->tok.span.line, p->tok.span.col, p->lex.err);
}

static void
error(Parser *p, Span s, char *fmt, ...)
{
	va_list ap;
	char b[180];

	if(p->err[0] != 0)
		return;
	va_start(ap, fmt);
	vseprint(b, b+sizeof b, fmt, ap);
	va_end(ap);
	snprint(p->err, sizeof p->err, "%s:%d:%d: %s", p->lex.name,
		s.line, s.col, b);
}

static int
take(Parser *p, int k)
{
	if(p->tok.kind != k)
		return 0;
	next(p);
	return 1;
}

static int
expect(Parser *p, int k)
{
	if(p->tok.kind != k){
		error(p, p->tok.span, "expected %s, found %s",
			tokname(k), tokname(p->tok.kind));
		return 0;
	}
	next(p);
	return 1;
}

static void
commentsfree(Comment *c)
{
	Comment *n;

	while(c != nil){
		n = c->next;
		free(c->text);
		free(c);
		c = n;
	}
}

static void
exprsfree(Exprs *xs)
{
	Exprs *n;

	while(xs != nil){
		n = xs->next;
		exprfree(xs->expr);
		free(xs);
		xs = n;
	}
}

static void
clausefree(Clause *c)
{
	if(c == nil)
		return;
	exprsfree(c->patterns);
	exprfree(c->guard);
	exprfree(c->body);
	free(c);
}

static void
clausesfree(Clause *c)
{
	Clause *n;

	while(c != nil){
		n = c->next;
		clausefree(c);
		c = n;
	}
}

static void
fnfree(Fn *f)
{
	if(f == nil)
		return;
	free(f->name);
	clausesfree(f->clauses);
	free(f);
}

static Clause *
clausenew(Span sp)
{
	Clause *c;

	c = mallocz(sizeof *c, 1);
	if(c == nil)
		sysfatal("out of memory");
	c->span = sp;
	return c;
}

static Expr *parseexpr(Parser *, int);
static Expr *parseexpr1(Parser *, int);
static Expr *parsebinagg(Parser *, Span);
static int patternok(Parser *, Expr *);
static Clause *parsefnclause(Parser *, Span);

/* D060: an optional `when guard` after a clause head; nil when absent. */
static int
parseguard(Parser *p, Clause *c)
{
	if(!take(p, Twhen))
		return 0;
	c->guard = parseexpr(p, 0);
	return c->guard == nil ? -1 : 0;
}

/*
 * A block-like expression ends in its own closing brace, so a `;`
 * after it is optional both between block expressions and after a
 * clause body. Anything else must be followed by `;` unless the
 * enclosing construct closes immediately.
 */
int
exprblocklike(Expr *e)
{
	return e != nil && (e->kind == Eblock || e->kind == Ematch ||
		e->kind == Ereceive || e->kind == Eif);
}

static Expr *
parseblock(Parser *p)
{
	Expr *e, *x;
	Span sp;

	sp = p->tok.span;
	if(!expect(p, Tlbrace))
		return nil;
	e = exprnew(Eblock, sp);
	while(p->tok.kind != Trbrace && p->tok.kind != Teof && p->err[0] == 0){
		x = parseexpr(p, 0);
		if(x == nil){ exprfree(e); return nil; }
		exprappend(&e->list, x);
		if(take(p, Tsemi)){
			while(take(p, Tsemi))
				;
			continue;
		}
		if(p->tok.kind == Trbrace || exprblocklike(x))
			continue;
		error(p, p->tok.span, "expected ; or }");
		exprfree(e);
		return nil;
	}
	if(!expect(p, Trbrace)){ exprfree(e); return nil; }
	return e;
}

/* Comma-separated expressions up to, not including, the closing token. */
static int
parseitems(Parser *p, Exprs **list, int close, int patterns)
{
	Expr *x;

	if(p->tok.kind == close)
		return 0;
	for(;;){
		x = parseexpr(p, Psend);
		if(x == nil)
			return -1;
		if(patterns && !patternok(p, x)){
			exprfree(x);
			return -1;
		}
		exprappend(list, x);
		if(!take(p, Tcomma))
			break;
	}
	return 0;
}

/*
 * After a clause body: `;` is required after an expression body unless
 * the clause list closes right away, and optional after a block-like
 * body. `stop` is a second closing token (Tafter for receive) or -1.
 */
static int
clauseend(Parser *p, Expr *body, int stop)
{
	if(take(p, Tsemi))
		return 1;
	if(p->tok.kind == Trbrace || p->tok.kind == stop || exprblocklike(body))
		return 1;
	error(p, p->tok.span, "expected ; or }");
	return 0;
}

static Clause *
parseclause(Parser *p, int stop)
{
	Clause *c;
	Expr *x;

	c = clausenew(p->tok.span);
	x = parseexpr(p, 0);
	if(x == nil || !patternok(p, x)){
		exprfree(x);
		clausefree(c);
		return nil;
	}
	exprappend(&c->patterns, x);
	if(parseguard(p, c) < 0 || !expect(p, Tarrow)){ clausefree(c); return nil; }
	c->body = parseexpr(p, 0);
	if(c->body == nil || !clauseend(p, c->body, stop)){ clausefree(c); return nil; }
	return c;
}

static Expr *
parsematch(Parser *p, Span sp)
{
	Expr *e;
	Clause *c;

	e = exprnew(Ematch, sp);
	e->left = parseexpr(p, 0);
	if(e->left == nil || !expect(p, Tlbrace)){ exprfree(e); return nil; }
	while(p->tok.kind != Trbrace && p->tok.kind != Teof && p->err[0] == 0){
		c = parseclause(p, -1);
		if(c == nil){ exprfree(e); return nil; }
		clauseappend(&e->clauses, c);
	}
	if(!expect(p, Trbrace)){ exprfree(e); return nil; }
	return e;
}

static Expr *
parsereceive(Parser *p, Span sp)
{
	Expr *e;
	Clause *c;

	e = exprnew(Ereceive, sp);
	if(!expect(p, Tlbrace)){ exprfree(e); return nil; }
	while(p->tok.kind != Trbrace && p->tok.kind != Tafter && p->tok.kind != Teof && p->err[0] == 0){
		c = parseclause(p, Tafter);
		if(c == nil){ exprfree(e); return nil; }
		clauseappend(&e->clauses, c);
	}
	if(e->clauses == nil){
		error(p, sp, "receive requires at least one clause");
		exprfree(e);
		return nil;
	}
	/* D051: at most one trailing `after duration => body` clause. */
	if(take(p, Tafter)){
		e->left = parseexpr(p, 0);
		if(e->left == nil || !expect(p, Tarrow)){ exprfree(e); return nil; }
		e->right = parseexpr(p, 0);
		if(e->right == nil || !clauseend(p, e->right, -1)){ exprfree(e); return nil; }
	}
	if(!expect(p, Trbrace)){ exprfree(e); return nil; }
	return e;
}

static Expr *
parseif(Parser *p, Span sp)
{
	Expr *e, *x;

	e = exprnew(Eif, sp);
	e->left = parseexpr(p, 0);
	if(e->left == nil){ exprfree(e); return nil; }
	if(p->tok.kind != Tlbrace){
		error(p, p->tok.span, "expected { after if condition, found %s", tokname(p->tok.kind));
		exprfree(e);
		return nil;
	}
	e->right = parseblock(p);
	if(e->right == nil){ exprfree(e); return nil; }
	if(take(p, Telse)){
		if(p->tok.kind == Tif)
			x = parseexpr(p, Pmax);
		else if(p->tok.kind == Tlbrace)
			x = parseblock(p);
		else{
			error(p, p->tok.span, "expected { or if after else, found %s", tokname(p->tok.kind));
			exprfree(e);
			return nil;
		}
		if(x == nil){ exprfree(e); return nil; }
		exprappend(&e->list, x);
	}
	return e;
}

static char*
callname(Parser *p, int *indirect, int reference)
{
	char *name, *full;

	name = xstrdup(p->tok.text);
	next(p);
	if(!take(p,Tdot))
		return name;
	if(indirect != nil && p->tok.kind == Tlparen){
		*indirect = 1;
		return name;
	}
	if(p->tok.kind!=Tident){
		error(p,p->tok.span,"function name expected after .");
		free(name);
		return nil;
	}
	full = smprint("%s.%s",name,p->tok.text);
	if(full==nil) sysfatal("out of memory");
	free(name);
	next(p);
	if(!reference && p->tok.kind!=Tlparen){
		error(p,p->tok.span,"qualified name requires a call");
		free(full);
		return nil;
	}
	return full;
}

static Expr *
parsespawn(Parser *p, Span sp, int kind)
{
	Expr *e;

	e = exprnew(kind, sp);
	if(p->tok.kind != Tident){
		error(p, p->tok.span, "spawn requires a function name, found %s", tokname(p->tok.kind));
		exprfree(e);
		return nil;
	}
	e->text = callname(p, nil, 0);
	if(e->text==nil){ exprfree(e); return nil; }
	if(!expect(p, Tlparen) || parseitems(p, &e->list, Trparen, 0) < 0 || !expect(p, Trparen)){
		exprfree(e);
		return nil;
	}
	return e;
}

/*
 * Compat syntax spelled the process forms as calls of reserved names.
 * Rewrite them into the v3 node kinds so the formatter and compiler
 * see one AST. Anything not matching the intrinsic shape is left as
 * an ordinary call for the compiler to reject.
 */
static Expr *
compatintrinsic(Expr *e)
{
	Exprs *x;
	int n;

	for(n = 0, x = e->list; x != nil; x = x->next)
		n++;
	if(strcmp(e->text, "self") == 0 && n == 0)
		e->kind = Eself;
	else if(strcmp(e->text, "make_ref") == 0 && n == 0)
		e->kind = Emkref;
	else if(strcmp(e->text, "exit") == 0 && n == 1){
		e->kind = Eexit;
		e->left = e->list->expr;
		free(e->list);
		e->list = nil;
	}else if(strcmp(e->text, "send") == 0 && n == 2){
		e->kind = Esend;
		e->left = e->list->expr;
		e->right = e->list->next->expr;
		free(e->list->next);
		free(e->list);
		e->list = nil;
	}else if(strcmp(e->text, "spawn") == 0 && n >= 1 && e->list->expr->kind == Evar){
		e->kind = Espawn;
		x = e->list;
		e->list = x->next;
		free(e->text);
		e->text = x->expr->text;
		x->expr->text = nil;
		exprfree(x->expr);
		free(x);
	}else
		return e;
	if(e->kind != Espawn){
		free(e->text);
		e->text = nil;
	}
	return e;
}

/*
 * One segment of a binary aggregate (D076): value [ ':' operand ]
 * { '/' modifier }. The value and operand are primary expressions, so
 * the segment's ':' and '/' can never be read as operators; compound
 * values must be parenthesized. The class is decided once the modifier
 * list is read: ':' plus 'binary' is a sized binary, ':' plus a literal
 * width is an integer, and a bare 'binary' is the remainder.
 */
static Expr *
parsebinseg(Parser *p)
{
	Expr *v, *x, *e;
	Span sp;
	int hasx, sign, end, bin, nsign, nend;

	sp = p->tok.span;
	v = parseexpr(p, Pmax);
	if(v == nil)
		return nil;
	hasx = 0;
	x = nil;
	e = nil;
	if(take(p, Tcolon)){
		x = parseexpr(p, Pmax);
		if(x == nil){
			exprfree(v);
			return nil;
		}
		hasx = 1;
	}
	sign = 0;	/* 0 unsigned (default), 1 signed */
	end = 0;	/* 0 big (default), 1 little */
	bin = 0;
	nsign = 0;
	nend = 0;
	for(;;){
		if(!take(p, Tslash))
			break;
		if(p->tok.kind != Tident){
			error(p, p->tok.span, "expected segment modifier, found %s", tokname(p->tok.kind));
			goto fail;
		}
		if(strcmp(p->tok.text, "signed") == 0 || strcmp(p->tok.text, "unsigned") == 0){
			if(nsign++)
				goto dup;
			sign = strcmp(p->tok.text, "signed") == 0;
		}else if(strcmp(p->tok.text, "big") == 0 || strcmp(p->tok.text, "little") == 0){
			if(nend++)
				goto dup;
			end = strcmp(p->tok.text, "little") == 0;
		}else if(strcmp(p->tok.text, "binary") == 0){
			if(bin++)
				goto dup;
		}else{
			error(p, p->tok.span, "unknown segment modifier %s", p->tok.text);
			goto fail;
		}
		next(p);
	}
	e = exprnew(Ebinseg, sp);
	if(bin && (nsign || nend)){
		error(p, sp, "no signedness or endianness modifier with /binary");
		goto fail;
	}
	if(hasx && bin){
		e->ival = Binsegsized << 8;
		e->left = v;
		e->right = x;
		return e;
	}
	if(hasx){
		if(x->kind != Eint || (x->ival != 8 && x->ival != 16 && x->ival != 32 && x->ival != 64)){
			error(p, x->span, "binary width must be the literal 8, 16, 32 or 64");
			goto fail;
		}
		e->ival = (Binsegint << 8) | ((int)(x->ival/8) << 2) | (sign << 1) | end;
		e->left = v;
		exprfree(x);
		return e;
	}
	if(bin){
		e->ival = Binsegrest << 8;
		e->left = v;
		return e;
	}
	error(p, sp, "binary segment requires : width or /binary");
	goto fail;
dup:
	error(p, p->tok.span, "duplicate or conflicting segment modifier %s", p->tok.text);
fail:
	exprfree(v);
	if(x != nil)
		exprfree(x);
	if(e != nil)
		exprfree(e);
	return nil;
}

/*
 * A binary aggregate, << segment { , segment } >> (D076).
 * The empty aggregate is legal.
 */
static Expr *
parsebinagg(Parser *p, Span sp)
{
	Expr *e, *s;

	e = exprnew(Ebinagg, sp);
	if(p->tok.kind != Tbinclose){
		for(;;){
			s = parsebinseg(p);
			if(s == nil){
				exprfree(e);
				return nil;
			}
			exprappend(&e->list, s);
			if(!take(p, Tcomma))
				break;
		}
	}
	if(!expect(p, Tbinclose)){
		exprfree(e);
		return nil;
	}
	return e;
}

/* Constant segments also let the existing exact binary matcher handle
 * string patterns. Keep the source spelling for the formatter. */
static Expr *
parsestring(Parser *p)
{
	Expr *e, *seg;
	Exprs **tail;
	long i, left;
	int n, j;

	e = exprnew(Ebinagg,p->tok.span);
	e->text = xstrdup(p->tok.text);
	tail = &e->list;
	for(i=0; i<p->tok.ival; ){
		left = p->tok.ival-i;
		n = left>=4 ? 4 : (left>=2 ? 2 : 1);
		seg = exprnew(Ebinseg,e->span);
		seg->ival = (Binsegint<<8) | (n<<2);
		seg->left = exprnew(Eint,e->span);
		for(j=0; j<n; j++)
			seg->left->ival = seg->left->ival*256+p->tok.bytes[i++];
		tail = &exprappend(tail,seg)->next;
	}
	next(p);
	return e;
}

/* The explicit dot distinguishes a value call from a static name. */
static Expr *
parseapply(Parser *p, Expr *callee)
{
	Expr *e;

	e = exprnew(Eapply, callee->span);
	e->left = callee;
	if(!expect(p, Tlparen) || parseitems(p, &e->list, Trparen, 0) < 0 || !expect(p, Trparen)){
		exprfree(e);
		return nil;
	}
	return e;
}

static Expr *
parseprimary(Parser *p)
{
	Expr *e;
	Span sp;
	char *name;
	int indirect;

	sp = p->tok.span;
	switch(p->tok.kind){
	case Tstring: return parsestring(p);
	case Tfloat:
		e = exprnew(Efloat, sp);
		e->text = xstrdup(p->tok.text);
		e->ival = p->tok.ival;
		next(p);
		return e;
	case Tint:
		e = exprnew(Eint, sp);
		if(p->tok.text != nil)
			e->text = xstrdup(p->tok.text);
		e->ival = p->tok.ival;
		next(p);
		return e;
	case Tatom:
		e = exprnew(Eatom, sp);
		e->text = xstrdup(p->tok.text);
		next(p);
		return e;
	case Tfn:
		next(p);
		e = exprnew(Efun, sp);
		if(p->tok.kind == Tident)
			e->text = callname(p, nil, 1);
		else
			e->clauses = parsefnclause(p, sp);
		if(e->text == nil && e->clauses == nil){ exprfree(e); return nil; }
		return e;
	case Tident:
		indirect = 0;
		name = callname(p, &indirect, 0);
		if(name==nil) return nil;
		if(indirect){
			e = exprnew(Evar, sp);
			e->text = name;
			return parseapply(p, e);
		}
		if(!p->compat && p->tok.kind == Tident && strcmp(name, "spawn_monitor") == 0){
			free(name);
			return parsespawn(p, sp, Espawnmonitor);
		}
		if(take(p, Tlparen)){
			e = exprnew(Ecall, sp);
			e->text = name;
			if(parseitems(p, &e->list, Trparen, 0) < 0 || !expect(p, Trparen)){
				exprfree(e);
				return nil;
			}
			if(p->compat)
				e = compatintrinsic(e);
			return e;
		}
		e = exprnew(strcmp(name, "_") == 0 ? Ewild : Evar, sp);
		if(e->kind == Evar)
			e->text = name;
		else
			free(name);
		return e;
	case Tlparen:
		next(p);
		e = parseexpr(p, 0);
		if(!expect(p, Trparen)){ exprfree(e); return nil; }
		return e;
	case Tlbrace:
		return parseblock(p);
	case Tlbracket:
		next(p);
		e = exprnew(Elist, sp);
		if(parseitems(p, &e->list, Trbracket, 0) < 0 ||
		   (take(p, Tbar) && (e->right = parseexpr(p, Psend)) == nil) ||
		   !expect(p, Trbracket)){
			exprfree(e);
			return nil;
		}
		return e;
	case Ttupleopen:
		next(p);
		e = exprnew(Etuple, sp);
		if(parseitems(p, &e->list, Trbrace, 0) < 0 || !expect(p, Trbrace)){
			exprfree(e);
			return nil;
		}
		return e;
	case Tbinopen:
		next(p);
		return parsebinagg(p, sp);
	case Tmapopen:
		error(p, sp, "maps are reserved but not implemented");
		return nil;
	case Tmatch:
		next(p);
		return parsematch(p, sp);
	case Treceive:
		next(p);
		return parsereceive(p, sp);
	case Tif:
		next(p);
		return parseif(p, sp);
	case Tspawn:
		next(p);
		return parsespawn(p, sp, Espawn);
	case Tself:
		next(p);
		return exprnew(Eself, sp);
	case Tmkref:
		next(p);
		return exprnew(Emkref, sp);
	case Texit:
		next(p);
		e = exprnew(Eexit, sp);
		e->left = parseexpr(p, Por);
		if(e->left == nil){ exprfree(e); return nil; }
		return e;
	default:
		error(p, sp, "expected expression, found %s", tokname(p->tok.kind));
		return nil;
	}
}

static int
prec(int k)
{
	switch(k){
	case Tassign: return Pbind;
	case Tbang: return Psend;
	case Tor: return Por;
	case Tand: return Pand;
	case Teq: case Tne: return Pequal;
	case Tlt: case Tle: case Tgt: case Tge: return Porder;
	case Tplus: case Tminus: return Padd;
	case Tstar: case Tslash: case Tpercent: return Pmul;
	}
	return 0;
}

static Expr *
parseexpr(Parser *p, int min)
{
	Expr *e;

	if(p->depth >= NvMaxsourcedepth){
		error(p, p->tok.span, "nesting too deep");
		return nil;
	}
	p->depth++;
	e = parseexpr1(p, min);
	p->depth--;
	return e;
}

static Expr *
parseexpr1(Parser *p, int min)
{
	Expr *e, *r, *n;
	Span sp;
	int k, q, links, rightassoc;
	char *op;

	sp = p->tok.span;
	if(p->tok.kind == Tnot || p->tok.kind == Tminus || p->tok.kind == Tplus){
		op = xstrdup(tokname(p->tok.kind));
		next(p);
		e = exprnew(Eunary, sp);
		e->text = op;
		e->left = parseexpr(p, Punary);
		if(e->left == nil){ exprfree(e); return nil; }
	}else
		e = parseprimary(p);
	if(e == nil)
		return nil;
	/* Each left-associative link is one more AST level, built iteratively. */
	links = 0;
	while(take(p, Tdot)){
		if(p->depth + ++links >= NvMaxsourcedepth){
			error(p, p->tok.span, "nesting too deep");
			exprfree(e);
			return nil;
		}
		e = parseapply(p, e);
		if(e == nil) return nil;
	}
	while((q = prec(p->tok.kind)) >= min && q != 0){
		if(p->depth + ++links >= NvMaxsourcedepth){
			error(p, p->tok.span, "nesting too deep");
			exprfree(e);
			return nil;
		}
		k = p->tok.kind;
		sp = p->tok.span;
		rightassoc = k == Tassign || k == Tbang;
		next(p);
		r = parseexpr(p, rightassoc ? q : q + 1);
		if(r == nil){ exprfree(e); return nil; }
		if(k == Tassign && !patternok(p, e)){
			exprfree(e);
			exprfree(r);
			return nil;
		}
		if(k == Tassign)
			n = exprnew(Ebind, sp);
		else if(k == Tbang)
			n = exprnew(Esend, sp);
		else{
			n = exprnew(Ebinary, sp);
			n->text = xstrdup(tokname(k));
		}
		n->left = e;
		n->right = r;
		e = n;
	}
	return e;
}

static int
patternok(Parser *p, Expr *e)
{
	Expr *s;
	Exprs *x;

	if(e == nil)
		return 0;
	switch(e->kind){
	case Efloat:
	case Eint:
	case Eatom:
	case Evar:
	case Ewild:
		return 1;
	case Eunary:
		/* D060: a negative integer literal is a pattern. */
		if(strcmp(e->text, "-") == 0 && (e->left->kind == Eint || e->left->kind == Efloat))
			return 1;
		break;
	case Elist:
		if(e->right != nil && !patternok(p, e->right))
			return 0;
		/* fall through */
	case Etuple:
		for(x = e->list; x != nil; x = x->next)
			if(!patternok(p, x->expr))
				return 0;
		return 1;
	case Ebinagg:
		/*
		 * D076: binary pattern. Integer segment values are patterns
		 * (variable, _, literal, or negative literal); binary segment
		 * values bind (variable or _), a size is a literal or a
		 * variable, and the remainder must be the last segment.
		 */
		for(x = e->list; x != nil; x = x->next){
			s = x->expr;
			switch(s->ival >> 8){
			case Binsegint:
				if(s->left->kind != Evar && s->left->kind != Ewild && s->left->kind != Eint &&
				   !(s->left->kind == Eunary && s->left->text != nil && strcmp(s->left->text, "-") == 0 &&
				     s->left->left != nil && s->left->left->kind == Eint)){
					error(p, e->span, "expression is not a pattern");
					return 0;
				}
				break;
			case Binsegsized:
				if((s->left->kind != Evar && s->left->kind != Ewild) ||
				   s->right == nil || (s->right->kind != Eint && s->right->kind != Evar)){
					error(p, e->span, "expression is not a pattern");
					return 0;
				}
				break;
			default:
				if(s->left->kind != Evar && s->left->kind != Ewild){
					error(p, e->span, "expression is not a pattern");
					return 0;
				}
				if(x->next != nil){
					error(p, e->span, "rest segment must be the last segment of a binary pattern");
					return 0;
				}
				break;
			}
		}
		return 1;
	}
	error(p, e->span, "expression is not a pattern");
	return 0;
}

/* `fn name(patterns) { ... }`: one clause with a block body. */
static Clause *
parsefnclause(Parser *p, Span sp)
{
	Clause *c;

	c = clausenew(sp);
	if(!expect(p, Tlparen) || parseitems(p, &c->patterns, Trparen, 1) < 0 || !expect(p, Trparen) ||
	   parseguard(p, c) < 0){
		clausefree(c);
		return nil;
	}
	if(p->tok.kind != Tlbrace){
		error(p, p->tok.span, "expected { after function head, found %s", tokname(p->tok.kind));
		clausefree(c);
		return nil;
	}
	c->body = parseblock(p);
	if(c->body == nil){ clausefree(c); return nil; }
	return c;
}

/* Wrap a non-block clause body so every function clause body is an Eblock. */
static Expr *
blockify(Expr *e)
{
	Expr *b;

	if(e == nil || e->kind == Eblock)
		return e;
	b = exprnew(Eblock, e->span);
	exprappend(&b->list, e);
	return b;
}

/*
 * Compat function body: `fn name { ${..} => body; ... }` is clause
 * form when the body starts with a tuple followed by `=>`; otherwise
 * the whole brace is one zero-argument clause body.
 */
static int
parsecompatfn(Parser *p, Fn *f, Span sp)
{
	Clause *c;
	Expr *e, *body;

	if(!expect(p, Tlbrace))
		return -1;
	body = exprnew(Eblock, sp);
	if(p->tok.kind == Ttupleopen){
		e = parseexpr(p, 0);
		if(e == nil){ exprfree(body); return -1; }
		if(p->tok.kind == Tarrow){
			exprfree(body);
			for(;;){
				c = clausenew(e->span);
				if(e->kind != Etuple || !patternok(p, e)){
					if(e->kind != Etuple)
						error(p, e->span, "expected tuple clause head");
					exprfree(e);
					clausefree(c);
					return -1;
				}
				c->patterns = e->list;
				e->list = nil;
				exprfree(e);
				if(!expect(p, Tarrow)){ clausefree(c); return -1; }
				c->body = blockify(parseexpr(p, 0));
				if(c->body == nil || !clauseend(p, c->body, -1)){ clausefree(c); return -1; }
				clauseappend(&f->clauses, c);
				if(p->tok.kind == Trbrace || p->tok.kind == Teof || p->err[0] != 0)
					break;
				e = parseexpr(p, 0);
				if(e == nil)
					return -1;
			}
			return expect(p, Trbrace) ? 0 : -1;
		}
		exprappend(&body->list, e);
		if(!take(p, Tsemi) && p->tok.kind != Trbrace && !exprblocklike(e)){
			error(p, p->tok.span, "expected ; or }");
			exprfree(body);
			return -1;
		}
		while(take(p, Tsemi))
			;
	}
	while(p->tok.kind != Trbrace && p->tok.kind != Teof && p->err[0] == 0){
		e = parseexpr(p, 0);
		if(e == nil){ exprfree(body); return -1; }
		exprappend(&body->list, e);
		if(take(p, Tsemi)){
			while(take(p, Tsemi))
				;
			continue;
		}
		if(p->tok.kind == Trbrace || exprblocklike(e))
			continue;
		error(p, p->tok.span, "expected ; or }");
		exprfree(body);
		return -1;
	}
	if(!expect(p, Trbrace)){ exprfree(body); return -1; }
	c = clausenew(sp);
	c->body = body;
	clauseappend(&f->clauses, c);
	return 0;
}

Program *
parseprogrammode(Parser *p, char *name, char *src, long n, int compat)
{
	Program *pr;
	Fn *f, *last;
	Import **tail, *im;
	int exported;
	Clause *c;
	Span sp;

	memset(p, 0, sizeof *p);
	p->compat = compat;
	lexinit(&p->lex, name, src, n);
	p->lex.compat = compat;
	p->tok.kind = Teof;
	next(p);
	pr = mallocz(sizeof *pr, 1);
	if(pr == nil)
		sysfatal("out of memory");
	last = nil;
	tail = &pr->imports;
	while(!compat && p->tok.kind==Tident && strcmp(p->tok.text,"import")==0){
		sp = p->tok.span;
		next(p);
		if(p->tok.kind!=Tident){
			error(p,p->tok.span,"module name expected");
			break;
		}
		for(im=pr->imports; im!=nil; im=im->next)
			if(strcmp(im->name,p->tok.text)==0)
				error(p,sp,"duplicate import %s",im->name);
		im = mallocz(sizeof *im,1);
		if(im==nil) sysfatal("out of memory");
		im->name = xstrdup(p->tok.text);
		im->span = sp;
		*tail = im;
		tail = &im->next;
		next(p);
		if(!expect(p,Tsemi)) break;
	}
	while(p->tok.kind != Teof && p->err[0] == 0){
		sp = p->tok.span;
		exported = !compat && p->tok.kind==Tident && strcmp(p->tok.text,"export")==0;
		if(exported) next(p);
		if(!expect(p, Tfn))
			break;
		if(p->tok.kind != Tident){
			error(p, p->tok.span, "function name expected, found %s", tokname(p->tok.kind));
			break;
		}
		f = mallocz(sizeof *f, 1);
		if(f == nil)
			sysfatal("out of memory");
		f->span = sp;
		f->exported = exported;
		f->name = xstrdup(p->tok.text);
		next(p);
		if(compat){
			if(parsecompatfn(p, f, sp) < 0){
				fnfree(f);
				break;
			}
		}else{
			c = parsefnclause(p, sp);
			if(c == nil){
				fnfree(f);
				break;
			}
			clauseappend(&f->clauses, c);
		}
		/* Adjacent declarations of one name are that function's clauses. */
		if(last != nil && strcmp(last->name, f->name) == 0){
			last->exported |= f->exported;
			clauseappend(&last->clauses, f->clauses);
			f->clauses = nil;
			fnfree(f);
		}else{
			fnappend(&pr->fns, f);
			last = f;
		}
	}
	tokenfree(&p->tok);
	if(p->err[0] != 0){
		commentsfree(p->comments);
		p->comments = nil;
		programfree(pr);
		return nil;
	}
	pr->comments = p->comments;
	p->comments = nil;
	return pr;
}

Program *
parseprogram(Parser *p, char *name, char *src, long n)
{
	return parseprogrammode(p, name, src, n, 0);
}

Program *
parseprogramcompat(Parser *p, char *name, char *src, long n)
{
	return parseprogrammode(p, name, src, n, 1);
}
