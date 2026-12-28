#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../include/nvbc.h"
#include "../include/nvvm.h"
#ifdef NVNATIVE
#include "../include/nvnative.h"
#endif

enum {
	Nword = (NvMaxreg+31)/32,
};

/* D060: istype's immediate kind operand must name a real term kind. */
static int
kindok(int k)
{
	return k == Vint || k == Vatom || k == Vtuple || k == Vpid || k == Vref || k == Vbin || k == Vfloat || k == Vlist || k == Vfun;
}

/* D078: a binary integer segment's width is a compile-time byte count. */
static int
binwidthok(int w)
{
	return w == 1 || w == 2 || w == 4 || w == 8;
}

static int
bad(char *err, int nerr, NvFunc *f, int pc, char *s)
{
	snprint(err, nerr, "%s:%d: %s", f->name, pc, s);
	return -1;
}

static int
regok(NvFunc *f, int r)
{
	return r >= 0 && r < f->nreg;
}

static int
constok(NvModule *m, int k, int kind)
{
	return k >= 0 && k < m->nconst && m->konst[k].kind == kind;
}

static int
targetok(NvFunc *f, int pc)
{
	return pc >= 0 && pc < f->ninsn;
}

/* Verify portable operands before execution reaches host operations. */
static int
verifyinsn(NvModule *m, NvFunc *f, int pc, NvInsn *i, char *err, int nerr)
{
	if(i->op < 0 || i->op >= Nopcode)
		return bad(err, nerr, f, pc, "invalid opcode");
	switch(i->op){
	case Oloadk:
		if(!regok(f, i->a) || i->b < 0 || i->b >= m->nconst) return bad(err,nerr,f,pc,"bad loadk operand");
		break;
	case Obinjoin: case Ofloatbits: case Obitsfloat: case Omove:
		if(!regok(f, i->a) || !regok(f, i->b)) return bad(err,nerr,f,pc,"bad move register");
		break;
	case Ohput: case Ohget: case Ohremove: case Ohslot:
		if(i->c != (i->op == Ohput ? 3 : 2))
			return bad(err,nerr,f,pc,"bad HAMT arity");
		if(!regok(f, i->a) || i->b < 0 || i->b > f->nreg-i->c)
			return bad(err,nerr,f,pc,"bad HAMT range");
		break;
	case Otuple:
		if(!regok(f, i->a) || i->b < 0 || i->b > f->nreg ||
		   i->c < 0 || i->c > f->nreg-i->b)
			return bad(err,nerr,f,pc,"bad tuple range");
		break;
	case Orecur:
		if(!targetok(f,i->a) || i->b < 0 || i->b >= f->nreg)
			return bad(err,nerr,f,pc,"bad recur operand");
		break;
	case Ojump:
		if(!targetok(f, i->a)) return bad(err,nerr,f,pc,"bad jump target");
		break;
	case Oclosure: case Oapply:
		if(!regok(f,i->a) || i->c < 0 || i->c > f->nreg || i->d < 0 || i->d > f->nreg-i->c)
			return bad(err,nerr,f,pc,"bad function register range");
		if(i->op == Oclosure ? !constok(m,i->b,Kfunc) : !regok(f,i->b))
			return bad(err,nerr,f,pc,"bad function operand");
		break;
	case Otailapply:
		if(!regok(f,i->a) || i->b < 0 || i->b > f->nreg || i->c < 0 || i->c > f->nreg-i->b)
			return bad(err,nerr,f,pc,"bad tailapply register range");
		break;
	case Ocallregs:
		if(!regok(f,i->a) || !constok(m,i->b,Kfunc) || !regok(f,i->c) ||
		   i->d < 1 || i->d > f->nreg-i->c)
			return bad(err,nerr,f,pc,"bad callregs operand");
		break;
	case Ocall:
		if(!regok(f,i->a) || !constok(m,i->b,Kfunc) || !regok(f,i->c)) return bad(err,nerr,f,pc,"bad call operand");
		break;
	case Otailcall:
		if(!constok(m,i->a,Kfunc) || !regok(f,i->b)) return bad(err,nerr,f,pc,"bad tailcall operand");
		break;
	case Oreturn:
		if(!regok(f,i->a)) return bad(err,nerr,f,pc,"bad return register");
		break;
	case Otestatom:
		if(!regok(f,i->a) || !constok(m,i->b,Katom) || !targetok(f,i->c)) return bad(err,nerr,f,pc,"bad testatom operand");
		break;
	case Oeqpair:
		if(!regok(f,i->a) || !constok(m,i->b,Katom) || !constok(m,i->c,Kint) ||
		   m->konst[i->c].ival < NvMinsmall || m->konst[i->c].ival > NvMaxsmall)
			return bad(err,nerr,f,pc,"bad eqpair operand");
		break;
	case Otestfloat:
		if(!regok(f,i->a) || !constok(m,i->b,Kfloat) || !targetok(f,i->c)) return bad(err,nerr,f,pc,"bad testfloat operand");
		break;
	case Otestint:
		if(!regok(f,i->a) || !constok(m,i->b,Kint) || !targetok(f,i->c)) return bad(err,nerr,f,pc,"bad testint operand");
		break;
	case Oguardlt: case Oguardle: case Oguardgt: case Oguardge:
	case Oguardeq: case Oguardne:
	case Otestlt: case Otestle: case Otestgt: case Otestge:
		if(!regok(f,i->a) || !regok(f,i->b) || !targetok(f,i->c)) return bad(err,nerr,f,pc,"bad ordering branch operand");
		break;
	case Otesteq:
		if(!regok(f,i->a) || !regok(f,i->b) || !targetok(f,i->c)) return bad(err,nerr,f,pc,"bad testeq operand");
		break;
	case Otestlist:
		if(!regok(f,i->a) || (i->b != 0 && i->b != 2) || !targetok(f,i->c))
			return bad(err,nerr,f,pc,"bad testlist operand");
		break;
	case Olistget:
		if(!regok(f,i->a) || !regok(f,i->b) || (i->c != 0 && i->c != 1))
			return bad(err,nerr,f,pc,"bad listget operand");
		break;
	case Otestarity:
		if(!regok(f,i->a) || i->b < 0 || !targetok(f,i->c)) return bad(err,nerr,f,pc,"bad testarity operand");
		break;
	case Ogetelem:
		if(!regok(f,i->a) || !regok(f,i->b) || i->c < 0) return bad(err,nerr,f,pc,"bad getelem operand");
		break;
	case Otermcmp: case Ocons: case Oadd: case Osub: case Omul: case Odiv: case Orem:
	case Olt: case Ole: case Ogt: case Oge:
		if(!regok(f,i->a) || !regok(f,i->b) || !regok(f,i->c)) return bad(err,nerr,f,pc,"bad integer operation register");
		break;
	case Ofail:
		if(i->a < 0 || i->a >= m->nconst) return bad(err,nerr,f,pc,"bad fail constant");
		break;
	case Oself: case Omakeref:
		if(!regok(f,i->a)) return bad(err,nerr,f,pc,"bad process destination");
		break;
	case Osend:
		if(!regok(f,i->a) || !regok(f,i->b) || !regok(f,i->c)) return bad(err,nerr,f,pc,"bad send register");
		break;
	case Ospawn: case Ospawnmonitor:
		if(!regok(f,i->a) || !constok(m,i->b,Kfunc) || !regok(f,i->c)) return bad(err,nerr,f,pc,"bad spawn operand");
		break;
	case Orecvbegin: case Orecvnext:
		if(!regok(f,i->a) || !regok(f,i->b) || i->a == i->b) return bad(err,nerr,f,pc,"bad receive destinations");
		break;
	case Orecvtake:
		break;
	case Orecvwait:
		if(!targetok(f,i->a)) return bad(err,nerr,f,pc,"bad receive retry target");
		break;
	case Orecvdeadline:
		if(!regok(f,i->a)) return bad(err,nerr,f,pc,"bad recvdeadline duration register");
		break;
	case Orecvwaitdeadline:
		if(!targetok(f,i->a)) return bad(err,nerr,f,pc,"bad receive retry target");
		break;
	case Oexit:
		if(!regok(f,i->a)) return bad(err,nerr,f,pc,"bad exit register");
		break;
	case Oarmdeadline: case Ocleardeadline: case Odemonitor: case Omonitor:
		if(!regok(f,i->a) || !regok(f,i->b))
			return bad(err,nerr,f,pc,i->op == Odemonitor ? "bad demonitor register" :
				i->op == Omonitor ? "bad monitor register" : "bad execution deadline register");
		break;
	case Oprint: case Oeprint:
		if(!regok(f,i->a) || !regok(f,i->b))
			return bad(err,nerr,f,pc,i->op==Oprint?"bad print register":"bad eprint register");
		break;
	case Oguard:
		if(!targetok(f,i->a)) return bad(err,nerr,f,pc,"bad guard fail target");
		break;
	case Oguardend:
		break;
	case Oistype:
		if(!regok(f,i->a) || !regok(f,i->b) || !kindok(i->c)) return bad(err,nerr,f,pc,"bad istype operand");
		break;
	case Olistnil: case Obinalloc:
		if(!regok(f,i->a)) return bad(err,nerr,f,pc,i->op == Olistnil ? "bad listnil register" : "bad binalloc register");
		break;
	case Obinappint:
		if(!regok(f,i->a) || !regok(f,i->b) || !regok(f,i->c) ||
		   !binwidthok(i->d>>2))
			return bad(err,nerr,f,pc,"bad binappint operand");
		break;
	case Obinappbin:
		if(!regok(f,i->a) || !regok(f,i->b) || !regok(f,i->c) || !regok(f,i->d))
			return bad(err,nerr,f,pc,"bad binappbin operand");
		break;
	case Obinappend:
		if(!regok(f,i->a) || !regok(f,i->b) || !regok(f,i->c))
			return bad(err,nerr,f,pc,"bad binappend operand");
		break;
	case Obintestbinary:
		if(!regok(f,i->a) || !targetok(f,i->b)) return bad(err,nerr,f,pc,"bad bintestbinary operand");
		break;
	case Obinbyteat:
		if(!regok(f,i->a) || !regok(f,i->b) || !regok(f,i->c) || !targetok(f,i->d))
			return bad(err,nerr,f,pc,"bad binbyteat operand");
		break;
	case Obinskip:
		if(!regok(f,i->a) || !targetok(f,i->b)) return bad(err,nerr,f,pc,"bad binskip operand");
		break;
	case Obinintget:
		if(!regok(f,i->a) || !targetok(f,i->b) || !binwidthok(i->c>>2))
			return bad(err,nerr,f,pc,"bad binintget operand");
		break;
	case Obinbinget:
		if(!regok(f,i->a) || !regok(f,i->b) || !targetok(f,i->c))
			return bad(err,nerr,f,pc,"bad binbinget operand");
		break;
	case Obinremget:
		if(!regok(f,i->a)) return bad(err,nerr,f,pc,"bad binremget register");
		break;
	case Obinend:
		if(!targetok(f,i->a)) return bad(err,nerr,f,pc,"bad binend target");
		break;
	case Onop:
		break;
	}
	return 0;
}

/* D071: guards cannot call, leave the frame, or perform host operations. */
static int
guardop(int op)
{
	switch(op){
	case Oloadk: case Ofloatbits: case Obitsfloat: case Omove: case Otuple: case Ojump:
	case Oguardlt: case Oguardle: case Oguardgt: case Oguardge:
	case Oguardeq: case Oguardne:
	case Otestlt: case Otestle: case Otestgt: case Otestge:
	case Otestatom: case Otestint: case Otestfloat: case Otesteq: case Otestlist: case Otestarity:
	case Olistnil: case Olistget: case Ogetelem: case Ocons: case Oadd: case Osub: case Omul: case Odiv: case Orem:
	case Olt: case Ole: case Ogt: case Oge:
	case Ofail: case Onop: case Oeqpair: case Oistype: case Oguardend:
		return 1;
	}
	return 0;
}

static int
guardedge(NvFunc *f, int pc, int to, int active, int *region, char *err, int nerr)
{
	/* verifyinsn has already checked every explicit target's range. */
	if(region[to] != active)
		return bad(err, nerr, f, pc, "control flow crosses guard boundary");
	return 0;
}

/*
 * D071 / post-R2-F01: guardfail is execution-wide, not a frame field.
 * Establish that every entry to an instruction has the guard state its
 * lexical region describes, and that no frame or host operation runs
 * with guard mode active. The map records state BEFORE the instruction:
 * -1 outside, otherwise the pc of the owning guard. Thus the guard itself
 * is outside, while its guardend still belongs to the guarded region.
 *
 * Check all instructions, not only reachable ones, just as verifyinsn
 * does. A normal edge must preserve the region, except the fallthroughs
 * of guard and guardend. A fault clears guard mode, so a guard's failure
 * edge must lead outside. Entry pc 0 is always outside. Together these
 * rules prove guard state by induction over execution, including loops.
 */
static int
verifyguards(NvFunc *f, char *err, int nerr)
{
	int *region;
	int pc, active, out, fall;
	NvInsn *i;
	char msg[80];

	region = malloc(f->ninsn*sizeof *region);
	if(region == nil){
		snprint(err, nerr, "%s: out of memory", f->name);
		return -1;
	}
	active = -1;
	for(pc = 0; pc < f->ninsn; pc++){
		i = &f->insn[pc];
		region[pc] = active;
		if(i->op == Oguard){
			if(active >= 0){
				bad(err, nerr, f, pc, "nested guard");
				goto fail;
			}
			active = pc;
		}else if(i->op == Oguardend){
			if(active < 0){
				bad(err, nerr, f, pc, "guardend without guard");
				goto fail;
			}
			active = -1;
		}else if(active >= 0 && !guardop(i->op)){
			snprint(msg, sizeof msg, "%s not allowed in guard", nvopname(i->op));
			bad(err, nerr, f, pc, msg);
			goto fail;
		}
	}
	if(active >= 0){
		bad(err, nerr, f, active, "guard without guardend");
		goto fail;
	}
	for(pc = 0; pc < f->ninsn; pc++){
		i = &f->insn[pc];
		out = region[pc];
		fall = 1;
		switch(i->op){
		case Oguard:
			if(region[i->a] != -1){
				bad(err, nerr, f, pc, "guard failure target inside guard");
				goto fail;
			}
			out = pc;
			break;
		case Oguardend:
			out = -1;
			break;
		case Orecur: case Ojump: case Orecvwait: case Orecvwaitdeadline:
			if(guardedge(f, pc, i->a, out, region, err, nerr) < 0)
				goto fail;
			fall = i->op == Orecvwaitdeadline;
			break;
		case Oguardlt: case Oguardle: case Oguardgt: case Oguardge:
		case Oguardeq: case Oguardne:
		case Otestlt: case Otestle: case Otestgt: case Otestge:
		case Otestatom: case Otestint: case Otestfloat: case Otesteq: case Otestlist: case Otestarity:
		case Obinbinget:
			if(guardedge(f, pc, i->c, out, region, err, nerr) < 0)
				goto fail;
			break;
		case Obinbyteat:
			if(guardedge(f, pc, i->d, out, region, err, nerr) < 0)
				goto fail;
			break;
		case Obintestbinary: case Obinskip: case Obinintget:
			if(guardedge(f, pc, i->b, out, region, err, nerr) < 0)
				goto fail;
			break;
		case Obinend:
			if(guardedge(f, pc, i->a, out, region, err, nerr) < 0)
				goto fail;
			break;
		case Otailapply: case Otailcall: case Oreturn: case Ofail: case Oexit:
			fall = 0;
			break;
		}
		if(fall && pc+1 < f->ninsn &&
		   guardedge(f, pc, pc+1, out, region, err, nerr) < 0)
			goto fail;
	}
	free(region);
	return 0;
fail:
	free(region);
	return -1;
}

static void
setreg(ulong *s, int r)
{
	s[r/32] |= 1UL<<(r%32);
}

static int
hasreg(ulong *s, int r)
{
	return (s[r/32] & 1UL<<(r%32)) != 0;
}

static int
readreg(NvFunc *f, int pc, ulong *s, int r, char *err, int nerr)
{
	char b[64];

	if(hasreg(s, r))
		return 0;
	snprint(b, sizeof b, "register %d may be uninitialized", r);
	return bad(err, nerr, f, pc, b);
}

static int
checkreads(NvFunc *f, int pc, NvInsn *i, ulong *s, char *err, int nerr)
{
	int j;

	switch(i->op){
	case Orecur:
		for(j = 1; j <= i->b; j++)
			if(readreg(f, pc, s, j, err, nerr) < 0) return -1;
		break;
	case Obinjoin: case Ofloatbits: case Obitsfloat: case Omove:
		return readreg(f, pc, s, i->b, err, nerr);
	case Otailapply:
		if(readreg(f, pc, s, i->a, err, nerr) < 0) return -1;
		/* fall through */
	case Ohput: case Ohget: case Ohremove: case Ohslot:
	case Otuple:
		for(j = 0; j < i->c; j++)
			if(readreg(f, pc, s, i->b+j, err, nerr) < 0)
				return -1;
		break;
	case Oapply:
		if(readreg(f, pc, s, i->b, err, nerr) < 0) return -1;
		/* fall through */
	case Oclosure: case Ocallregs:
		for(j = 0; j < i->d; j++)
			if(readreg(f, pc, s, i->c+j, err, nerr) < 0) return -1;
		break;
	case Ocall:
		return readreg(f, pc, s, i->c, err, nerr);
	case Otailcall:
		return readreg(f, pc, s, i->b, err, nerr);
	case Oreturn: case Oeqpair: case Otestatom: case Otestint: case Otestfloat: case Otestlist: case Otestarity: case Oexit:
		return readreg(f, pc, s, i->a, err, nerr);
	case Oguardlt: case Oguardle: case Oguardgt: case Oguardge:
	case Oguardeq: case Oguardne:
	case Otestlt: case Otestle: case Otestgt: case Otestge:
	case Otesteq:
		if(readreg(f, pc, s, i->a, err, nerr) < 0)
			return -1;
		return readreg(f, pc, s, i->b, err, nerr);
	case Oarmdeadline: case Ocleardeadline: case Odemonitor: case Omonitor: case Olistget: case Ogetelem: case Oistype:
		return readreg(f, pc, s, i->b, err, nerr);
	case Otermcmp: case Ocons: case Oadd: case Osub: case Omul: case Odiv: case Orem:
	case Olt: case Ole: case Ogt: case Oge:
	case Osend:
		if(readreg(f, pc, s, i->b, err, nerr) < 0)
			return -1;
		return readreg(f, pc, s, i->c, err, nerr);
	case Ospawn: case Ospawnmonitor:
		return readreg(f, pc, s, i->c, err, nerr);
	case Orecvdeadline:
		return readreg(f, pc, s, i->a, err, nerr);
	case Oprint: case Oeprint:
		return readreg(f, pc, s, i->b, err, nerr);
	case Obintestbinary: case Obinskip:
		return readreg(f, pc, s, i->a, err, nerr);
	case Obinbinget:
		return readreg(f, pc, s, i->b, err, nerr);
	case Obinbyteat: case Obinappint: case Obinappend:
		if(readreg(f, pc, s, i->b, err, nerr) < 0)
			return -1;
		return readreg(f, pc, s, i->c, err, nerr);
	case Obinappbin:
		if(readreg(f, pc, s, i->b, err, nerr) < 0 ||
		   readreg(f, pc, s, i->c, err, nerr) < 0)
			return -1;
		return readreg(f, pc, s, i->d, err, nerr);
	}
	return 0;
}

static void
transfer(NvInsn *i, ulong *s)
{
	int j;

	switch(i->op){
	case Orecur:
		memset(s, 0, Nword*sizeof *s);
		for(j = 1; j <= i->b; j++)
			setreg(s, j);
		break;
	case Oloadk: case Ofloatbits: case Obitsfloat: case Omove: case Ohput: case Ohget: case Ohremove: case Ohslot:
	case Otuple: case Oclosure: case Oapply: case Ocall: case Ocallregs: case Olistget: case Ogetelem:
	case Otermcmp: case Ocons: case Oadd: case Osub: case Omul: case Odiv: case Orem:
	case Olt: case Ole: case Ogt: case Oge:
	case Oarmdeadline: case Ocleardeadline: case Odemonitor: case Omonitor: case Oself: case Omakeref: case Osend: case Ospawn: case Ospawnmonitor: case Oprint: case Oeprint:
	case Oistype: case Obinjoin:
	case Olistnil: case Obinalloc: case Obinappint: case Obinappbin: case Obinappend:
	case Obinbyteat: case Obinintget: case Obinbinget: case Obinremget:
		setreg(s, i->a);
		break;
	case Orecvbegin: case Orecvnext:
		setreg(s, i->a);
		setreg(s, i->b);
		break;
	}
}

static int
merge(ulong *dst, ulong *src, int first)
{
	ulong x;
	int i, changed;

	changed = 0;
	for(i = 0; i < Nword; i++){
		x = first ? src[i] : dst[i] & src[i];
		if(dst[i] != x){
			dst[i] = x;
			changed = 1;
		}
	}
	return changed;
}

static void
edge(NvFunc *f, int to, ulong *out, ulong *in, uchar *seen, int *queued, int *queue, int *qt, int *nq)
{
	int changed;

	changed = merge(in+to*Nword, out, !seen[to]);
	if(!seen[to] || changed){
		seen[to] = 1;
		if(!queued[to]){
			queue[*qt] = to;
			*qt = (*qt+1) % f->ninsn;
			(*nq)++;
			queued[to] = 1;
		}
	}
}

static int
verifyflow(NvFunc *f, int entry, char *err, int nerr)
{
	ulong *in, out[Nword];
	uchar *seen;
	int *queue, *queued;
	NvInsn *i;
	int qh, qt, nq, pc, j, fall;

	in = mallocz(f->ninsn*Nword*sizeof *in, 1);
	seen = mallocz(f->ninsn, 1);
	queue = malloc(f->ninsn*sizeof *queue);
	queued = mallocz(f->ninsn*sizeof *queued, 1);
	if(in == nil || seen == nil || queue == nil || queued == nil){
		free(in); free(seen); free(queue); free(queued);
		snprint(err, nerr, "%s: out of memory", f->name);
		return -2; /* never publish a different entry on allocation failure */
	}
	qh = 0;
	qt = f->ninsn == 1 ? 0 : 1;
	nq = 1;
	queue[0] = 0;
	queued[0] = 1;
	seen[0] = 1;
	setreg(in, 0);
	if(entry > 0){
		memset(out, 0, sizeof out);
		for(j = 1; j < entry; j++)
			setreg(out, j);
		edge(f, entry, out, in, seen, queued, queue, &qt, &nq);
	}
	while(nq > 0){
		pc = queue[qh];
		qh = (qh+1) % f->ninsn;
		nq--;
		queued[pc] = 0;
		memmove(out, in+pc*Nword, sizeof out);
		i = &f->insn[pc];
		transfer(i, out);
		fall = 1;
		switch(i->op){
		case Orecur: case Ojump:
			edge(f, i->a, out, in, seen, queued, queue, &qt, &nq);
			fall = 0;
			break;
		case Oguardlt: case Oguardle: case Oguardgt: case Oguardge:
		case Oguardeq: case Oguardne:
		case Otestlt: case Otestle: case Otestgt: case Otestge:
		case Otestatom: case Otestint: case Otestfloat: case Otesteq: case Otestlist: case Otestarity:
			edge(f, i->c, out, in, seen, queued, queue, &qt, &nq);
			break;
		/*
		 * D077: binary match mismatch edges. binintget/binbinget write
		 * their destination only on the fallthrough, so the mismatch
		 * edge carries the state from BEFORE the instruction.
		 */
		case Obintestbinary: case Obinskip:
			edge(f, i->b, out, in, seen, queued, queue, &qt, &nq);
			break;
		case Obinintget:
			edge(f, i->b, in+pc*Nword, in, seen, queued, queue, &qt, &nq);
			break;
		case Obinbyteat:
			edge(f, i->d, in+pc*Nword, in, seen, queued, queue, &qt, &nq);
			break;
		case Obinbinget:
			edge(f, i->c, in+pc*Nword, in, seen, queued, queue, &qt, &nq);
			break;
		case Obinend:
			edge(f, i->a, out, in, seen, queued, queue, &qt, &nq);
			break;
		case Oguard:
			/*
			 * D060: any instruction up to the matching guardend may
			 * transfer to the fail target on a fault. One edge from here
			 * suffices for definite initialization: registers are only
			 * ever set, so the set live at this guard is a subset of the
			 * set live at every instruction the fault could come from,
			 * and the merge at the target is an intersection.
			 */
			edge(f, i->a, out, in, seen, queued, queue, &qt, &nq);
			break;
		case Orecvwait:
			edge(f, i->a, out, in, seen, queued, queue, &qt, &nq);
			fall = 0;
			break;
		case Orecvwaitdeadline:
			/*
			 * D051: two successors, unlike recvwait. Blocking (or an
			 * exhausted-scan race rescan) resumes at the retry target;
			 * an expired deadline falls through into the timeout body.
			 * Leaving fall at 1 lets the ordinary fallthrough edge below
			 * cover that second successor, so the reachable-fallthrough
			 * check and definite-initialization merge both see it.
			 */
			edge(f, i->a, out, in, seen, queued, queue, &qt, &nq);
			break;
		case Otailapply: case Otailcall: case Oreturn: case Ofail: case Oexit:
			fall = 0;
			break;
		}
		if(fall){
			j = pc+1;
			if(j == f->ninsn){
				free(in); free(seen); free(queue); free(queued);
				return bad(err, nerr, f, pc, "reachable fallthrough at end");
			}
			edge(f, j, out, in, seen, queued, queue, &qt, &nq);
		}
	}
	for(pc = 0; pc < f->ninsn; pc++)
		if(seen[pc] && checkreads(f, pc, &f->insn[pc], in+pc*Nword, err, nerr) < 0){
			free(in); free(seen); free(queue); free(queued);
			return -1;
		}
	free(in); free(seen); free(queue); free(queued);
	return 0;
}

/* Follow only the edges taken by a complete continuing iteration. Either
 * successful test falls through to ordinary code, which may read scratch. */
static int
findsearch(NvFunc *f, int end, NvLoop *l)
{
	NvInsn *back, *add, *head, *bound, *calc, *test;
	int pc, kind, i, limit, step, criterion, keep;

	back = f->insn+end;
	pc = back->a;
	if(end-pc < 5)
		return 0;
	head = f->insn+pc;
	add = back-1;
	i = add->a;
	step = add->c;
	keep = back->b;
	if(add->op != Oadd || i != add->b || i < 1 || i > keep ||
	   step < 1 || step > keep || step == i)
		return 0;

	bound = head;
	if(head->op == Omul){
		if(head->b != i || head->c != i || head->a <= keep)
			return 0;
		bound++;
		if(bound->a != head->a)
			return 0;
		kind = LoopDivisorSearch;
	}else{
		if(bound->a != i)
			return 0;
		kind = LoopSquareSearch;
	}
	limit = bound->b;
	if(bound->op != Otestgt || limit < 1 || limit > keep || limit == i ||
	   bound->c <= bound-f->insn || bound->c > end-3)
		return 0;
	calc = f->insn+bound->c;
	test = calc+1;
	if(calc->a <= keep || test->a != calc->a || test->c != end-1)
		return 0;
	criterion = test->b;
	if(criterion < 1 || criterion > keep || criterion == i)
		return 0;
	if(kind == LoopDivisorSearch){
		if(calc->op != Orem || calc->b != limit || calc->c != i || test->op != Otesteq)
			return 0;
	}else if(calc->op != Omul || calc->b != i || calc->c != i || test->op != Otestge)
		return 0;

	l->kind = kind;
	l->pc = pc;
	l->cost = 7;
	l->keep = keep;
	l->index = i;
	l->step = step;
	l->limit = limit;
	l->criterion = criterion;
	return 1;
}

/* Match complete continuing iterations. All temporaries must be discarded
 * by recur and must not overwrite a live argument or loop invariant. */
static void
findloop(NvFunc *f, NvLoop *l)
{
	NvInsn *p, *step, *add, *move, *back;
	int pc, body, square, keep, acc, i, n, one, divisor;

	memset(l, 0, sizeof *l);
	for(pc=0; pc<f->ninsn; pc++){
		p = f->insn+pc;
		if(p->op == Orecur && findsearch(f, pc, l))
			return;
		if(p->op != Otestgt)
			continue;
		body = p->c;
		if(body <= pc || body > f->ninsn-4)
			continue;
		step = f->insn+body;
		square = step[1].op == Omul;
		if(square && body > f->ninsn-6)
			continue;
		add = step + (square ? 3 : 1);
		move = add+1;
		back = add+2;
		if(step->op != Oadd || add->op != Oadd || move->op != Omove ||
		   back->op != Orecur || back->a != pc)
			continue;
		keep = back->b;
		i = p->a; n = p->b; one = step->c; acc = add->a;
		if(i < 1 || n < 1 || one < 1 || acc < 1 ||
		   i > keep || n > keep || one > keep || acc > keep ||
		   i == n || i == one || i == acc || acc == n || acc == one ||
		   step->b != i || step->a <= keep || move->a != i ||
		   move->b != step->a || add->b != acc)
			continue;
		divisor = 0;
		if(square){
			divisor = step[2].c;
			if(step[1].b != i || step[1].c != i || step[1].a <= keep ||
			   step[1].a == step->a || step[2].op != Orem ||
			   step[2].b != step[1].a || step[2].a <= keep ||
			   step[2].a == step->a || add->c != step[2].a ||
			   divisor < 1 || divisor > keep || divisor == i || divisor == acc)
				continue;
		}else if(add->c != i)
			continue;
		l->pc = pc; l->cost = square ? 8 : 6; l->keep = keep;
		l->index = i; l->limit = n; l->step = one; l->acc = acc;
		l->divisor = divisor;
		return;
	}
}

/* Unlike callregs, apply can always use the original tuple entry.
 * The extra flow edge must prove that no path needs the missing X0,
 * including guard failure, a later clause or a jump into the prologue. */
static int
regentry(NvFunc *f)
{
	NvInsn *p;
	int i, n;

	p = f->insn;
	n = p->b;
	if(p->op != Otestarity || p->a != 0 || n < 0 || n >= f->nreg || n+1 >= f->ninsn)
		return 0;
	for(i = 0; i < n; i++){
		p++;
		if(p->op != Ogetelem || p->a != i+1 || p->b != 0 || p->c != i)
			return -1;
	}
	return n+1;
}

/* A register call skips only the arity test and ordered tuple projections.
 * Check both entry states in the ordinary definite-initialization analysis. */
static int
verifycalls(NvModule *m, ushort *entry, char *err, int nerr)
{
	NvFunc *f, *target;
	NvInsn *in;
	int j, pc, idx, start;

	for(j = 0; j < m->nfunc; j++){
		f = &m->func[j];
		for(pc = 0; pc < f->ninsn; pc++){
			in = f->insn+pc;
			if(in->op != Ocallregs) continue;
			idx = nvfuncindex(m, m->konst[in->b].text);
			if(idx < 0) return bad(err,nerr,f,pc,"missing callregs target");
			target = m->func+idx;
			start = entry[idx] ? entry[idx] : regentry(target);
			if(start < 0)
				return bad(err,nerr,f,pc,"bad callregs projection");
			if(start != in->d+1)
				return bad(err,nerr,f,pc,"bad callregs entry");
			entry[idx] = start;
		}
	}
	return 0;
}

/* Recognize two complete successful arms after the one-argument unpack.
 * The tuple test may fail to another clause. Never inline that edge. */
static int
accessarity(NvModule *m, NvFunc *f)
{
	NvInsn *p;
	NvConst *k;

	p = f->insn;
	if(f->applypc != 2 || f->ninsn < 8 ||
	   p[2].op != Otestatom || p[2].a != 1 || p[2].c != 5 ||
	   p[3].op != Oloadk || p[4].op != Oreturn || p[4].a != p[3].a ||
	   p[5].op != Otestarity || p[5].a != 1 ||
	   p[6].op != Ogetelem || p[6].b != 1 || p[6].c < 0 || p[6].c >= p[5].b ||
	   p[7].op != Oreturn || p[7].a != p[6].a)
		return 0;
	k = m->konst+p[3].b;
	if(k->kind != Kint || k->ival < NvMinsmall || k->ival > NvMaxsmall)
		return 0;
	return p[5].b;
}

int
nvverify(NvModule *m, char *err, int nerr)
{
	NvFunc *f;
	ushort *entry;
	char scratch[128];
	int ok, pc, arity;
	static Lock publish;
	NvLoop loop;
#ifdef NVNATIVE
	DerivedFunc *image;
#endif
	int i, j;

	if(m == nil){ snprint(err,nerr,"nil module"); return -1; }
	if(m->nconst < 0 || m->nconst > NvMaxitem || m->nfunc < 0 || m->nfunc > NvMaxitem){ snprint(err,nerr,"module limit exceeded"); return -1; }
	for(i = 0; i < m->nfunc; i++){
		f = &m->func[i];
		if(f->name == nil || f->nreg < 1 || f->nreg > NvMaxreg || f->ninsn < 1 || f->ninsn > NvMaxitem){ snprint(err,nerr,"bad function header %d",i); return -1; }
		for(j = 0; j < f->ninsn; j++)
			if(verifyinsn(m, f, j, &f->insn[j], err, nerr) < 0)
				return -1;
		if(verifyguards(f, err, nerr) < 0)
			return -1;
	}
	entry = mallocz((m->nfunc+1)*sizeof *entry, 1);
	if(entry == nil){ snprint(err,nerr,"out of memory"); return -1; }
	ok = verifycalls(m, entry, err, nerr);
	for(i = 0; ok == 0 && i < m->nfunc; i++){
		f = &m->func[i];
		if(!entry[i] && (pc = regentry(f)) > 0){
			ok = verifyflow(f, pc, scratch, sizeof scratch);
			if(ok == 0){
				entry[i] = pc;
				continue;
			}
			if(ok == -2){
				snprint(err, nerr, "%s", scratch);
				break;
			}
		}
		ok = verifyflow(f, entry[i], err, nerr);
	}
	if(ok < 0){
		free(entry);
		return -1;
	}
	/* A second scheduler can verify an already executing immutable module.
	 * Serialize first publication and never rewrite an identical descriptor. */
#ifdef NVNATIVE
	image = nvnativeimage(m);
#endif
	lock(&publish);
	for(i=0; i<m->nfunc; i++){
		f = &m->func[i];
		if(f->applypc != entry[i])
			f->applypc = entry[i];
		arity = accessarity(m, f);
		if(f->accessarity != arity)
			f->accessarity = arity;
		findloop(f, &loop);
#ifdef NVNATIVE
		if(loop.cost == 0 && image != nil && image[i].index >= 0){
			loop.kind = LoopNative;
			loop.pc = image[i].entry;
			loop.criterion = image[i].index;
		}
#endif
		if(memcmp(&f->loop, &loop, sizeof loop) != 0)
			f->loop = loop;
	}
	unlock(&publish);
	free(entry);
	return 0;
}
