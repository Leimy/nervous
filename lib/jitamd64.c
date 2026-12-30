#include <u.h>
#include <libc.h>
#include "jitcode.h"

/*
 * 6c passes the snapshot in BP and returns a uvlong in AX. Keep the
 * snapshot, R1..R9, fuel and scratch in hardware registers. R10..R15
 * live in six private stack slots. No calls, safepoints or red zone.
 * AX, CX and DX are temporaries, never live across an op boundary.
 */
enum {
	AX, CX, DX, BX, SP, BP, SI, DI, R8, R9, R10, R11, R12, R13, R14, R15,
	Firstslot = 10, Frame = 6*8, Page = 4096, Capacity = 4*Page,
};

static int regmap[] = {
	BP, BX, SI, DI, R8, R9, R10, R11, R12, R13,
	-1, -1, -1, -1, -1, -1, R14, R15,
};
static uchar cc[] = {
	[Eq] 0x84, [Ne] 0x85, [Hs] 0x83, [Lo] 0x82, [Vs] 0x80,
	[Ge] 0x8d, [Lt] 0x8c, [Gt] 0x8f, [Le] 0x8e,
};

typedef struct Code Code;
struct Code {
	int n;
	int at[Maxops+1];
	uchar buf[Capacity];
};

static void
put(Code *c, int byte)
{
	if(c->n < Capacity)
		c->buf[c->n++] = byte;
}

static void
put32(Code *c, u32int value)
{
	int i;

	for(i = 0; i < 4; i++, value >>= 8)
		put(c, value);
}

/* reg is the ModR/M reg field. base supplies r/m or a memory base. */
static void
opcode(Code *c, int op, int reg, int base)
{
	put(c, 0x48 | (reg>>3)<<2 | (base>>3));
	if(op > 255)
		put(c, op>>8);
	put(c, op);
}

static void
rr(Code *c, int op, int reg, int rm)
{
	opcode(c, op, reg, rm);
	put(c, 0xc0 | (reg&7)<<3 | (rm&7));
}

static void
mem(Code *c, int op, int reg, int base, int offset)
{
	int mod;

	opcode(c, op, reg, base);
	base &= 7;
	mod = offset == 0 && base != BP ? 0 : offset < 128 ? 1 : 2;
	put(c, mod<<6 | (reg&7)<<3 | base);
	if(base == SP)
		put(c, 0x24); /* SIB, no index */
	if(mod == 1)
		put(c, offset);
	else if(mod == 2)
		put32(c, offset);
}

static void
mov(Code *c, int dst, int src)
{
	if(dst != src)
		rr(c, 0x89, src, dst);
}

static int
readreg(Code *c, int v, int tmp)
{
	if(regmap[v] >= 0)
		return regmap[v];
	mem(c, 0x8b, tmp, SP, (v-Firstslot)*8);
	return tmp;
}

/* MOV preserves the condition flags even when the result spills. */
static void
writeback(Code *c, int v, int src)
{
	if(regmap[v] >= 0)
		mov(c, regmap[v], src);
	else
		mem(c, 0x89, src, SP, (v-Firstslot)*8);
}

static void
imm(Code *c, int op, int dst, int n)
{
	if(n >= -128 && n <= 127){
		rr(c, 0x83, op, dst);
		put(c, n);
	}else{
		rr(c, 0x81, op, dst);
		put32(c, n);
	}
}

static void
save(Code *c, int r, int pop)
{
	if(r >= 8)
		put(c, 0x41);
	put(c, (pop ? 0x58 : 0x50) | (r&7));
}

static int
encode(Code *c, JitOp *v, JitOp *limit)
{
	int a, b, d, dst, src, r;
	JitOp *part;
	uvlong value;

	a = v->a;
	b = v->b;
	d = v->d;
	if(v->op == Jjump || v->op == Jbranch){
		if(v->op == Jbranch){
			if(a < 0 || a >= nelem(cc) || cc[a] == 0)
				return 0;
			put(c, 0x0f);
			put(c, cc[a]);
		}else
			put(c, 0xe9);
		put32(c, 0); /* fixed-width displacement, patched after layout */
		return 1;
	}
	dst = regmap[a] < 0 ? AX : regmap[a];
	switch(v->op){
	case Jret:
		mov(c, AX, BP);
		imm(c, 0, SP, Frame);
		for(r = R15; r >= BX; r--)
			if(r != SP)
				save(c, r, 1);
		put(c, 0xc3);
		return 1;
	case Jload: case Jbyte:
		src = readreg(c, b, CX);
		mem(c, v->op == Jload ? 0x8b : 0x0fb6, dst, src, v->op == Jload ? d*8 : d);
		break;
	case Jstore:
		src = readreg(c, b, CX);
		mem(c, 0x89, readreg(c, a, AX), src, d*8);
		return 1;
	case Jliteral:
		/* A selector can materialize a literal between CMP and Jcc.
		 * Fold all pieces into one MOV so the flags survive. */
		value = b;
		for(part = v+1; part < limit && part->op == Jpart; part++)
			value |= (uvlong)part->b << (16*part->d);
		if(value <= 0x7fffffff){
			rr(c, 0xc7, 0, dst);
			put32(c, value);
		}else{
			put(c, 0x48 | (dst>>3));
			put(c, 0xb8 | (dst&7));
			put32(c, value);
			put32(c, value>>32);
		}
		break;
	case Jpart:
		return 1;
	case Jtest:
		rr(c, 0xf7, 0, readreg(c, a, AX));
		put32(c, 3);
		return 1;
	case Jcmp:
		src = readreg(c, b, CX);
		rr(c, 0x39, src, readreg(c, a, AX));
		return 1;
	case Jcmpi:
		imm(c, 7, readreg(c, a, AX), b);
		return 1;
	case Jfits32:
		src = readreg(c, a, AX);
		rr(c, 0x63, CX, src); /* movsxd */
		rr(c, 0x39, CX, src);
		return 1;
	case Jselectlt:
		mov(c, AX, readreg(c, d, DX));
		rr(c, 0x0f4c, AX, readreg(c, b, CX));
		dst = AX;
		break;
	case Jadd: case Jsub: case Jmul: case Jmadd: case Jand:
		/* MADD means a = a*b+d. Keep both sources intact until
		 * the last use, including a destination aliasing the RHS. */
		if(v->op == Jmadd || a == d)
			dst = AX;
		mov(c, dst, readreg(c, v->op == Jmadd ? a : b, CX));
		src = readreg(c, v->op == Jmadd ? b : d, DX);
		if(v->op == Jand)
			rr(c, 0x21, src, dst);
		else if(v->op == Jadd || v->op == Jsub)
			rr(c, v->op == Jadd ? 0x01 : 0x29, src, dst);
		else{
			rr(c, 0x0faf, dst, src);
			if(v->op == Jmadd)
				rr(c, 0x01, readreg(c, d, CX), dst);
		}
		break;
	case Jmove: case Jinvert: case Jmask: case Jaddi: case Jsubi:
	case Juntag: case Jshift: case Jhigh:
		mov(c, dst, readreg(c, b, CX));
		switch(v->op){
		case Jinvert: rr(c, 0xf7, 2, dst); break;
		case Jmask: imm(c, 4, dst, d); break;
		case Jaddi: imm(c, 0, dst, d); break;
		case Jsubi: imm(c, 5, dst, d); break;
		case Juntag: rr(c, 0xc1, 7, dst); put(c, 2); break;
		case Jshift: rr(c, 0xc1, 4, dst); put(c, 2); break;
		case Jhigh: rr(c, 0xc1, 5, dst); put(c, 32); break;
		}
		break;
	default:
		return 0;
	}
	writeback(c, a, dst);
	return 1;
}

/* Loop and AVL sites share one append-only arena. Keep one
 * leading page mapped for older kernels which round a flush down by
 * an extra page. Pack variable-length code without moving live sites. */
enum {
	Codealign = 64,
	Codebytes = 384*1024,
	Avlspan = 1024, /* includes prologue, spills and epilogue */
};
static uchar *arena;
static ulong top, live, navl;
static int detachfailed;

/* With several schedulers the arena must exist before rfork(RFMEM).
 * The shared compiler serializes subsequent appends. Single-scheduler
 * compilation can still attach lazily on the first eligible block. */
static int
ensurearena(void)
{
	void *p;

	if(detachfailed)
		return 0;
	if(arena == nil){
		p = segattach(SG_CEXEC, "memory", nil, Page+Codebytes);
		if(p == (void*)-1)
			return 0;
		arena = p;
	}
	return 1;
}

/* Each compiler holds its own reference through scheduler join, even
 * if its first publication fails and there are no live blocks yet. */
void*
nvjitpin(void)
{
#ifdef PLAN9PORT
	return nil;
#else
	if(!ensurearena())
		return nil;
	live++;
	return arena;
#endif
}

/* Hold space for each unpublished AVL lookup. A successful publication
 * consumes its actual span and releases any unused allowance to loops. */
ulong
nvjitroom(void)
{
	if(detachfailed)
		return 0;
	return Codebytes - top - (Maxavlsites-navl)*Avlspan;
}

static void
releasecode(void)
{
	if(live != 0 || arena == nil)
		return;
	/* Detach takes an address, not a handle. On error we cannot
	 * assume it is still ours to overwrite or detach again. */
	if(segdetach(arena) < 0){
		detachfailed = 1;
		fprint(2, "nervous: JIT disabled after segdetach failure: %r\n");
		return;
	}
	arena = nil;
	top = navl = 0;
}

static void*
build(Code *c, JitOp *ops, int n, int kind)
{
	int i, end;
	u32int delta;
	uchar *text;
	ulong span, offset;

	for(i = BX; i <= R15; i++)
		if(i != SP)
			save(c, i, 0);
	imm(c, 5, SP, Frame);
	for(i = 0; i < n; i++){
		c->at[i] = c->n;
		if(!encode(c, &ops[i], ops+n) || c->n == Capacity)
			return nil;
	}
	c->at[n] = c->n;
	for(i = 0; i < n; i++){
		if(ops[i].op != Jjump && ops[i].op != Jbranch)
			continue;
		if(ops[i].d < 0 || ops[i].d >= n)
			return nil;
		end = c->at[i+1];
		delta = c->at[ops[i].d]-end;
		memmove(c->buf+end-4, &delta, 4);
	}

	span = (c->n + Codealign-1) & ~(Codealign-1);
	if(kind == JitAvl){
		if(navl >= Maxavlsites || span > Avlspan)
			return nil;
	}else if(kind != JitLoop || span > nvjitroom())
		return nil;
	if(!ensurearena())
		return nil;
	text = arena+Page+top;
	memmove(text, c->buf, c->n);
	/* Start on a page boundary even when the block straddles pages. */
	offset = top & (Page-1);
	if(segflush(text-offset, offset+c->n) < 0){
		releasecode();
		return nil;
	}
	top += span;
	if(kind == JitAvl)
		navl++;
	live++;
	return text;
}

/* Fresh immutable code on AMD64 needs no ARM instruction barrier. */
void
nvjitsync(void)
{
}

int
nvjitcanlink(void)
{
	return 0;
}

void*
nvjitgenerate(JitOp *ops, int n, int kind)
{
	Code *c;
	void *text;

	if(n <= 0 || n > Maxops)
		return nil;
	c = mallocz(sizeof *c, 1);
	if(c == nil)
		return nil;
	text = build(c, ops, n, kind);
	free(c);
	return text;
}

void
nvjitfree(void *text)
{
	if(text == nil || live == 0)
		return;
	live--;
	releasecode();
}
