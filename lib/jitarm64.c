#include <u.h>
#include <libc.h>
#include "jitcode.h"
#ifdef NVDARWIN
#include "../platform/darwin/jitmem.h"
#endif

#ifdef PLAN9PORT
/* Native Apple Silicon. The shipping runner uses one scheduler. */
void
nvjitsync(void)
{
	__asm__ volatile("isb" ::: "memory");
}
#endif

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
	case Jand: return 0x8a000000 | d<<16 | b<<5 | a;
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

/* Keep addresses stable until all schedulers join. The shared compiler
 * serializes appends. Published blocks are never overwritten. */
enum {
	Codealign = 64,
	Codebytes = 96*1024,
	Avlspan = 128, /* 26 ARM64 instructions, rounded to 64 bytes */
};
static uchar *arena;
static ulong top, live, navl;

/* RFMEM shares a memory segment present at rfork. Attaching it later
 * would leave sibling schedulers without the mapping. Hold a reference
 * even if the first compilation or segflush fails. */
void*
nvjitpin(void)
{
#ifdef PLAN9PORT
	return nil;
#else
	void *p;

	if(arena == nil){
		p = segattach(SG_CEXEC, "memory", nil, Codebytes);
		if(p == (void*)-1)
			return nil;
		arena = p;
	}
	live++;
	return arena;
#endif
}

/* Hold space for each unpublished AVL lookup. A successful publication
 * consumes its actual span and releases any unused allowance to loops. */
ulong
nvjitroom(void)
{
	return Codebytes - top - (Maxavlsites-navl)*Avlspan;
}

static void
releasecode(void)
{
	if(live != 0 || arena == nil)
		return;
#ifdef NVDARWIN
	if(darwinjitfree(arena, Codebytes) == 0){
#else
	if(segdetach(arena) == 0){
#endif
		arena = nil;
		top = navl = 0;
	}
}

void*
nvjitgenerate(JitOp *ops, int n, int kind)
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
	if(kind == JitAvl){
		if(navl >= Maxavlsites || span > Avlspan)
			return nil;
	}else if(kind != JitLoop || span > nvjitroom())
		return nil;
	if(arena == nil){
#ifdef NVDARWIN
		text = darwinjitalloc(Codebytes);
		if(text == nil)
			return nil;
#else
		text = segattach(SG_CEXEC, "memory", nil, Codebytes);
		if(text == (void*)-1)
			return nil;
#endif
		arena = text;
	}
	text = arena+top;
#ifdef NVDARWIN
	darwinjitpublish(text, words, size);
#else
	memmove(text, words, size);
	if(segflush(text, size) < 0){
		releasecode();
		return nil;
	}
#endif
	top += span;
	if(kind == JitAvl)
		navl++;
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
