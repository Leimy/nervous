#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../include/nvbc.h"
#include "../include/nvvm.h"
#include "../include/nvexec.h"
#include "../include/nvavljit.h"

enum { Hot = 1024, Maxsites = 8, Header = 3, Arity = 6 };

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

/* One CLI machine, one scheduler. Collectors never enter this module. */
static NvModule *module;
static Site *sites;
static int published;
static uvlong descents;

static int
labkernel(void)
{
	char buf[40];
	int fd, n, i;

	fd = open("#c/jitprobe", OREAD);
	if(fd < 0)
		return 0;
	n = read(fd, buf, sizeof buf);
	close(fd);
	if(n < 9 || n == sizeof buf || memcmp(buf, "jitlab1 ", 8) != 0)
		return 0;
	for(i = 8; i < n; i++)
		if(buf[i] < '0' || buf[i] > '9')
			return 0;
	return 1;
}

void
nvavlstart(NvModule *m, int schedulers)
{
	char *flag;
	int requested;

	if(schedulers != 1)
		return;
	flag = getenv("nervous_avljit");
	requested = flag != nil && strcmp(flag, "1") == 0;
	free(flag);
	if(requested && labkernel()){
		sites = mallocz(m->nfunc * sizeof *sites, 1);
		if(sites != nil)
			module = m;
	}
}

void
nvavlstop(int stats)
{
	int i;

	if(stats)
		fprint(2, "stats: AVL JIT %d sites, %llud descents\n", published, descents);
	if(sites != nil){
		for(i = 0; i < module->nfunc; i++)
			if(sites[i].text != nil)
				segdetach(sites[i].text);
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

static void*
publish(NvFunc *f)
{
	/* ARM64 leaf, annotated in tools/jit/walk.s. Specialize the tuple
	 * header comparison and the three field loads, preserving branch offsets. */
	u32int words[] = {
		0xf9400001, 0xf9400402, 0xf9400803, 0xd2800004, 0xb4000241,
		0xf240043f, 0x54000201, 0xf9400025, 0xf11404bf, 0x540001a1,
		0xf9400426, 0x924004c7, 0xf10004ff, 0x54000121, 0xeb06005f,
		0x540000e0, 0xf9401027, 0xf9401428, 0x9a88b0e1, 0x91000484,
		0xeb03009f, 0x54fffde3, 0xf9000001, 0xaa0403e0, 0xd65f03c0
	};
	void *text;

	words[8] = 0xf10000bf | (NvHdr(Btuple, 5)<<10);
	words[10] = 0xf9400026 | ((1+f->insn[7].c)<<10);
	words[16] = 0xf9400027 | ((1+f->insn[9].c)<<10);
	words[17] = 0xf9400028 | ((1+f->insn[10].c)<<10);
	text = segattach(SG_CEXEC, "memory", nil, 4096);
	if(text == (void*)-1)
		return nil;
	memmove(text, words, sizeof words);
	if(segflush(text, sizeof words) < 0){
		segdetach(text);
		return nil;
	}
	return text;
}

uvlong
nvavlwalk(NvExec *e, NvFunc *f, NvTerm *regs, uvlong budget)
{
	Site *site;
	Span span;
	uvlong n, visits;

	if(sites == nil || e->module != module || budget < 12 || e->guardfail >= 0 ||
	   e->traceon || e->gcstress || e->gcpending || e->work.max ||
	   e->work.count >= NvWorkunit)
		return 0;
	site = &sites[f-module->func];
	if(site->text == nil){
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
	n = ((uvlong(*)(Span*))site->text)(&span);
	if(n == 0)
		return 0;
	/* Every completed step ends in recur 3 2. No allocation or
	 * safepoint intervenes before the live register is restored. */
	regs[0] = NvNil;
	regs[1] = span.node;
	memset(regs+3, 0, (f->nreg-3) * sizeof *regs);
	descents += n;
	visits = e->work.count + n;
	e->work.count = visits % NvWorkunit;
	/* First step enters at the arity test; its atom test was charged. */
	return 11*n - 1 + visits/NvWorkunit;
}
