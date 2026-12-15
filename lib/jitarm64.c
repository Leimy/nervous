#include <u.h>
#include <libc.h>
#include "jitcode.h"

/* One word per op. Leaf registers map directly onto X0..X17. */
static u32int
encode(JitOp *v, int pc)
{
	int a, b, d;

	a = v->a;
	b = v->b;
	d = v->d;
	switch(v->op){
	case Jload: return 0xf9400000 | d<<10 | b<<5 | a;
	case Jstore: return 0xf9000000 | d<<10 | b<<5 | a;
	case Jbyte: return 0x39400000 | d<<10 | b<<5 | a;
	case Jmove: return 0xaa0003e0 | b<<16 | a;
	case Jinvert: return 0xaa2003e0 | b<<16 | a;
	case Jcallleaf: return 0xd63f0000 | a<<5; /* BLR */
	case Jret: return 0xd65f03c0;
	case Jliteral: return 0xd2800000 | (u32int)b<<5 | a;
	case Jpart: return 0xf2800000 | d<<21 | (u32int)b<<5 | a;
	case Jmask: return 0x92400000 | (d==3 ? 1 : 2)<<10 | b<<5 | a;
	case Jtest: return 0xf240041f | a<<5;
	case Jcmp: return 0xeb00001f | b<<16 | a<<5;
	case Jcmpi: return 0xf100001f | b<<10 | a<<5;
	case Jfits32: return 0xeb20c01f | a<<16 | a<<5;
	case Jadd: return 0xab000000 | d<<16 | b<<5 | a;
	case Jsub: return 0xeb000000 | d<<16 | b<<5 | a;
	case Jaddi: return 0x91000000 | d<<10 | b<<5 | a;
	case Jsubi: return 0xd1000000 | d<<10 | b<<5 | a;
	case Jmul: return 0x9b207c00 | d<<16 | b<<5 | a;
	case Jmadd: return 0x9b000000 | b<<16 | d<<10 | a<<5 | a;
	case Juntag: return 0x9342fc00 | b<<5 | a;
	case Jshift: return 0xd37ef400 | b<<5 | a;
	case Jhigh: return 0xd360fc00 | b<<5 | a;
	case Jbranch: return 0x54000000 | ((d-pc)&0x7ffff)<<5 | a;
	case Jjump: return 0x14000000 | ((d-pc)&0x3ffffff);
	case Jselectlt: return 0x9a80b000 | d<<16 | b<<5 | a;
	}
	return 0;
}

int
nvjitcanlink(void)
{
	return 1;
}

/* The loop and AVL backends are single-scheduler only. Both can
 * publish during a run and release their references at shutdown.
 * Keep absolute call targets stable until the last release. */
enum {
	Codealign = 64,
	Codeblocks = Maxloopsites + Maxavlsites,
	Codebytes = Codeblocks * Maxops * sizeof(u32int),
};
static uchar *arena;
static ulong top, live;

static void
releasecode(void)
{
	if(live == 0 && arena != nil && segdetach(arena) == 0){
		arena = nil;
		top = 0;
	}
}

void*
nvjitgenerate(JitOp *ops, int n)
{
	u32int words[Maxops];
	uchar *text;
	ulong size, span;
	int i;

	if(n <= 0 || n > Maxops)
		return nil;
	for(i = 0; i < n; i++){
		words[i] = encode(&ops[i], i);
		if(words[i] == 0)
			return nil;
	}
	size = n*sizeof *words;
	span = (size + Codealign-1) & ~(Codealign-1);
	if(span > Codebytes-top)
		return nil;
	if(arena == nil){
		text = segattach(SG_CEXEC, "memory", nil, Codebytes);
		if(text == (void*)-1)
			return nil;
		arena = text;
	}
	text = arena+top;
	memmove(text, words, size);
	if(segflush(text, size) < 0){
		releasecode();
		return nil;
	}
	top += span;
	live++;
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
