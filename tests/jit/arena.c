/* Backend test. Only the backend object redirects the segment calls. */
#include <u.h>
#include <libc.h>
#include "../../lib/jitcode.h"

enum { Blocks = 256 };
static JitOp ops[Maxops];
static void *base, *failed, *flushend;
static ulong mapped;
#ifdef AMD64
#define Arch "AMD64"
static int faildetach;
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
	if(base == nil || addr != base)
		sysfatal("bad arena detach address");
#ifdef AMD64
	if(faildetach){
		if(faildetach++ != 1)
			sysfatal("retried failed detach");
		werrstr("injected detach failure");
		return -1;
	}
#endif
	if(segdetach(addr) < 0)
		sysfatal("bad arena detach: %r");
	base = nil;
	return 0;
}

static void*
generate(int value, int n, int kind)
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
	return nvjitgenerate(ops, n, kind);
}

static void*
block(int value, int n)
{
	return generate(value, n, JitLoop);
}

static void
expect(void *p, int value)
{
	if(base == nil || p == nil || ((uvlong(*)(void))p)() != value)
		sysfatal("bad code for %d", value);
}

#ifdef AMD64
/* Run last. Only the shim knows this mapping survived the failure. */
static void
checkdetach(void)
{
	void *pin, *a;
	uchar saved[64];

	pin = nvjitpin();
	a = block(17, 2);
	expect(a, 17);
	memmove(saved, a, sizeof saved);
	faildetach = 1;
	nvjitfree(a);
	if(pin == nil || faildetach != 1)
		sysfatal("detach with live pin");
	nvjitfree(pin);
	if(faildetach != 2 || nvjitroom() != 0 || nvjitpin() != nil)
		sysfatal("arena reusable after failed detach");
	if(block(18, 2) != nil || generate(19, 2, JitAvl) != nil ||
	   memcmp(saved, a, sizeof saved) != 0)
		sysfatal("wrote code after failed detach");
	if(segdetach(base) < 0)
		sysfatal("test mapping cleanup: %r");
	base = nil;
	print("ok - AMD64 failed detach disables pins, loops and AVL until exit\n");
}
#endif

void
main(void)
{
	void *text[Blocks], *avl[Maxavlsites], *a, *b;
	int i, run, n;
	ulong initial, room;

	n = 0;
	initial = nvjitroom();

	failattach = 1;
	if(nvjitpin() != nil || block(1, 2) != nil || base != nil)
		sysfatal("attach failure");
	failattach = 0;

	/* Simulate the independent AVL and loop references held before
	 * the scheduler fork. A failed first flush must leave both valid. */
	a = nvjitpin();
	b = nvjitpin();
	if(a == nil || a != b || base != a || nvjitroom() != initial)
		sysfatal("shared arena pin");
	failflush = 1;
	if(block(1, 2) != nil || base != a || nvjitroom() != initial)
		sysfatal("lost pinned mapping on first flush");
	nvjitfree(a);
	if(base != b)
		sysfatal("premature unpin");
	failflush = 0;
	text[0] = block(9, 2);
	expect(text[0], 9);
	nvjitfree(text[0]);
	if(base != b)
		sysfatal("lost last pin");
	nvjitfree(b);
	if(base != nil || nvjitroom() != initial)
		sysfatal("pinned arena leak");
	print("ok - %s shared arena survives failed first flush and partial release\n", Arch);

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
		if(nvjitroom() != initial)
			sysfatal("stale charge");
		/* Fill with large blocks, then use the tail for smaller ones. */
		n = 0;
		while(n < Blocks && (text[n] = block(n+1, Maxops)) != nil)
			n++;
		if(n <= 16)
			sysfatal("premature site limit");
		while(n < Blocks && (text[n] = block(n+1, 2)) != nil)
			n++;
		if(n == Blocks || block(42, 2) != nil)
			sysfatal("exceeded loop space");
		room = nvjitroom();
		if(generate(42, Maxops, JitAvl) != nil)
			sysfatal("oversize lookup");
		failflush = 1;
		if(generate(42, 26, JitAvl) != nil || nvjitroom() != room)
			sysfatal("failed flush consumed reserve");
		failflush = 0;
		for(i=0; i<Maxavlsites; i++){
			avl[i] = generate(i+1, 26, JitAvl);
			expect(avl[i], i+1);
		}
		if(generate(42, 2, JitAvl) != nil)
			sysfatal("extra AVL site");
		for(i=0; i<n; i++){
			expect(text[i], i+1);
			nvjitfree(text[i]);
		}
		for(i=0; i<Maxavlsites; i++){
			expect(avl[i], i+1);
			nvjitfree(avl[i]);
		}
		if(base != nil || nvjitroom() != initial)
			sysfatal("arena leak");
	}
	print("ok - %s arena: %d loops, %d reserved lookups, 8 lifetimes, failed attach and flush, partial release\n", Arch, n, Maxavlsites);
#ifdef AMD64
	checkdetach();
#endif
	exits(nil);
}
