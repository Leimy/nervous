/* Backend test. Only the backend object redirects the segment calls. */
#include <u.h>
#include <libc.h>
#include "../../lib/jitcode.h"

enum { Blocks = Maxloopsites + Maxavlsites };
static JitOp ops[Maxops];
static void *base, *failed, *flushend;
static ulong mapped;
#ifdef AMD64
#define Arch "AMD64"
#else
#define Arch "ARM64"
#endif
static int failattach, failflush;

void*
arenaattach(int flags, char *name, void *addr, ulong size)
{
	if(base != nil)
		sysfatal("second code segment");
	if(failattach)
		return (void*)-1;
	mapped = size;
	base = segattach(flags, name, addr, size);
	if(base == (void*)-1)
		sysfatal("attach: %r");
	return base;
}

int
arenaflush(void *addr, ulong size)
{
	if(base == nil || (uchar*)addr < (uchar*)base || (uchar*)addr+size > (uchar*)base+mapped)
		sysfatal("flush outside segment");
#ifdef AMD64
	if((uchar*)addr < (uchar*)base+4096 || (uintptr)addr%4096)
		sysfatal("missing leading page or unaligned flush");
#endif
	flushend = (uchar*)addr+size;
	if(failflush){
		failed = flushend;
		return -1;
	}
	return segflush(addr, size);
}

int
arenadetach(void *addr)
{
	if(base == nil || addr != base || segdetach(addr) < 0)
		sysfatal("bad arena detach: %r");
	base = nil;
	return 0;
}

static void*
block(int value, int n)
{
	int i;

	for(i=0; i<n; i++){
		ops[i].op = Jliteral;
		ops[i].a = 1;
		ops[i].b = 0;
	}
	ops[0].a = ops[n-1].a = 0;
	ops[0].op = Jliteral;
	ops[0].b = value;
	ops[n-1].op = Jret;
	return nvjitgenerate(ops, n);
}

static void
expect(void *p, int value)
{
	if(base == nil || p == nil || ((uvlong(*)(void))p)() != value)
		sysfatal("bad code for %d", value);
}

void
main(void)
{
	void *text[Blocks], *a, *b;
	int i, run;

	failattach = 1;
	if(block(1, 2) != nil || base != nil)
		sysfatal("attach failure");
	failattach = 0;
	failflush = 1;
	if(block(2, 2) != nil || base != nil)
		sysfatal("first flush failure");
	failflush = 0;
	a = block(3, 2);
	expect(a, 3);
	failflush = 1;
	if(block(4, Maxops) != nil)
		sysfatal("published after failed flush");
	expect(a, 3);
	failflush = 0;
	b = block(5, Maxops);
	if(b == nil || (uintptr)b%64 || (uchar*)b != (uchar*)a+64 ||
	   failed != flushend)
		sysfatal("did not reuse unpublished space");
	expect(b, 5);
	nvjitfree(a);
	expect(b, 5);
	nvjitfree(b);
	if(base != nil)
		sysfatal("arena leak after retry");

	for(run=0; run<8; run++){
		for(i=0; i<Blocks; i++){
			text[i] = block(100*run+i+1, Maxops);
			expect(text[i], 100*run+i+1);
		}
		if(block(42, 2) != nil)
			sysfatal("exceeded arena capacity");
		for(i=0; i<Blocks; i+=2)
			nvjitfree(text[i]);
		for(i=1; i<Blocks; i+=2){
			expect(text[i], 100*run+i+1);
			nvjitfree(text[i]);
		}
		if(base != nil)
			sysfatal("arena leak");
	}
	print("ok - %s arena: %d full blocks, 8 lifetimes, attach and flush failures, partial release\n", Arch, Blocks);
	exits(nil);
}
