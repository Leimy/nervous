#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../../include/nvalloc.h"
#include "../../include/nvbc.h"
#include "../../include/nvvm.h"

/* Only gc-fail is built with these substitutions. Pin the trial buffer so
 * opaque payloads can contain an exact address in the range being moved. */
static void *trial;
static int calls, failgrow, failretry;

static void
check(int ok, char *why)
{
	if(!ok)
		sysfatal("collector growth: %s", why);
}

void*
nvmalloc(ulong n)
{
	void *p;

	calls++;
	if(trial != nil){
		check(n == 128*sizeof(NvTerm), "unexpected trial size");
		p = trial;
		trial = nil;
		return p;
	}
	if(failgrow && calls == 3)
		return nil;
	if(failretry == 1 && calls == 4)
		return nil;
	return malloc(n);
}

void*
nvmallocz(ulong n, int clear)
{
	calls++;
	if(failretry == 2 && calls == 5)
		return nil;
	return mallocz(n, clear);
}

static void
start(NvHeap *h)
{
	failgrow = failretry = 0;
	nvheapinit(h, 0);
	check(nvheapcollect(h, nil, 0, 64) == 0 && h->cur->cap == 128, "initial sizing");
	h->managed = 1;
	calls = 0;
}

static void
boundary(void)
{
	NvHeap h;
	NvTerm t, v;
	NvRoot r;

	start(&h);
	v = nvint(nil, 17);
	t = nvtuple(&h, &v, 1);
	r.word = &t;
	r.nword = 1;
	r.next = nil;
	check(t != NvNil && nvheapcollect(&h, &r, 0, 62) == 0, "half full");
	check(h.cur->cap == 128 && h.words == 2 && calls == 2, "exact half grew");
	calls = 0;
	check(nvheapcollect(&h, &r, 0, 63) == 0 && nvtupleelem(t, 0) == v, "one over half");
	check(h.cur->cap == 256 && calls == 3, "expected a single relocation");
	t = v;
	check(nvheapcollect(&h, &r, 0, 0) == 0 && t == v, "empty copy changed root");
	check(h.words == 0 && h.cur->top == 0 && h.cur->cap == 256, "empty copy commit");
	nvheapfree(&h);
	print("ok - heap half-capacity boundary, relocation and empty commit\n");
}

/* Check ownership before dereferencing. Freed trial storage can
 * still contain a perfectly plausible object. */
static int
moved(NvHeap *h, NvTerm t)
{
	return NvBoxed(t) && t-(uintptr)h->cur->word < h->words*sizeof(NvTerm);
}

/* A 128-word managed trial allocates words, scratch, then a larger
 * destination. If that fails, retry allocates words and scratch again. */
static void
growth(int fail, int retry)
{
	NvHeap h, other;
	NvChunk *old;
	NvFrag *f;
	NvRoot r;
	NvTerm *source, root[2], a[6], saved[128], bits, before, ext, cell, tail;
	uvlong words;
	ulong top;
	int i, rc;

	start(&h);
	nvheapinit(&other, 0);
	ext = nvtuple(&other, nil, 0);
	check(ext != NvNil && nvfragcopy(ext, ~0ULL, &f) == 0 && nvheapadopt(&h, f) == 0, "adopt");
	trial = malloc(128*sizeof(NvTerm));
	check(trial != nil, "trial allocation");
	bits = (uintptr)trial;
	a[0] = nvtuple(&h, nil, 0);
	tail = nvlist(&h, NvNil, NvNil);
	a[1] = nvlist(&h, a[0], tail);
	a[2] = nvbin(&h, &bits, sizeof bits);
	a[3] = nvref(&h, bits, bits);
	a[4] = ext;
	a[5] = f->root;
	for(i = 0; i < nelem(a); i++)
		check(a[i] != NvNil, "field allocation");
	before = root[0] = root[1] = nvtuple(&h, a, nelem(a));
	check(before != NvNil, "tuple allocation");
	r.word = root;
	r.nword = nelem(root);
	r.next = nil;
	old = h.cur;
	words = h.words;
	source = old->word;
	top = old->top;
	memmove(saved, source, top*sizeof(NvTerm));
	failgrow = fail;
	failretry = retry;
	rc = nvheapcollect(&h, &r, 0, 64);
	check(trial == nil && calls == (fail ? 5 : 3), "wrong growth path");
	if(retry != 0){
		check(rc == NvTermerror && !h.exhausted, "wrong allocation failure");
		check(h.cur == old && h.words == words && h.adopted == f && nvtuplelen(f->root) == 0,
			"lost ownership on rollback");
		check(root[0] == before && root[1] == before &&
			old->word == source && old->top == top && memcmp(saved, source, top*sizeof(NvTerm)) == 0, "rollback changed source");
		failgrow = failretry = calls = 0;
		rc = nvheapcollect(&h, &r, 0, 64);
	}
	/* Adoption charges one extra root word that compaction releases. */
	check(rc == 0 && h.cur->cap == 256 && h.words == words-1 && h.adopted == nil, "growth commit");
	check(root[0] == root[1] && root[0] == (uintptr)h.cur->word, "root aliases");
	for(i = 0; i < nelem(a); i++){
		a[i] = nvtupleelem(root[0], i);
		if(i != 4)
			check(moved(&h, a[i]), "stale tuple field");
	}
	cell = a[1];
	tail = NvBoxptr(cell)[2];
	check(nvtuplelen(a[0]) == 0 && NvBoxptr(cell)[1] == a[0], "list and tuple sharing");
	check(moved(&h, tail) && NvHdrlen(NvBoxptr(tail)[0]) == 0, "stale list tail");
	check(nvbinlen(a[2]) == sizeof bits && memcmp(nvbinbytes(a[2]), &bits, sizeof bits) == 0 &&
		nvrefincarnation(a[3]) == bits && nvrefcounter(a[3]) == bits, "opaque bits moved");
	check(a[4] == ext && a[5] != ext && nvtuplelen(a[5]) == 0, "external and adopted terms");
	nvheapfree(&other);
	nvheapfree(&h);
}

/* Root order fixes the trial layout. Opaque runs end at a pair, at a
 * list cell and at the live boundary. Their bytes resemble trial pointers. */
static void
batches(void)
{
	NvHeap h;
	NvRoot r;
	NvTerm a[9], bits[4], *p;
	int i;

	start(&h);
	trial = malloc(128*sizeof(NvTerm));
	check(trial != nil, "batch trial");
	for(i = 0; i < nelem(bits); i++)
		bits[i] = (uintptr)trial + i*sizeof(NvTerm);
	a[0] = nvbin(&h, bits, 9);
	a[1] = nvref(&h, bits[0], bits[2]);
	a[2] = nvbin(&h, bits, sizeof bits);
	a[3] = nvtuple(&h, a, 2);
	a[4] = nvbin(&h, bits, 17);
	a[6] = nvlist(&h, NvNil, NvNil);
	a[5] = nvlist(&h, a[3], a[6]);
	a[7] = nvbin(&h, bits, sizeof bits);
	a[8] = nvbin(&h, bits, 8);
	for(i = 0; i < nelem(a); i++)
		check(a[i] != NvNil, "batch allocation");
	r.word = a;
	r.nword = nelem(a);
	r.next = nil;
	check(nvheapcollect(&h, &r, 0, 64) == 0 && trial == nil &&
		calls == 3 && h.cur->cap == 256, "batch relocation");
	for(i = 0; i < nelem(a); i++)
		check(moved(&h, a[i]), "batch root outside destination");
	check(nvtupleelem(a[3], 0) == a[0] && nvtupleelem(a[3], 1) == a[1], "batch pair");
	p = NvBoxptr(a[5]);
	check(p[0] == NvHdr(Blist, 2) && p[1] == a[3] && p[2] == a[6], "batch list");
	check(nvrefincarnation(a[1]) == bits[0] && nvrefcounter(a[1]) == bits[2], "batch ref");
	check(nvbinlen(a[0]) == 9 && nvbinlen(a[2]) == sizeof bits && nvbinlen(a[4]) == 17 &&
		nvbinlen(a[7]) == sizeof bits && nvbinlen(a[8]) == 8, "batch lengths");
	for(i = 0; i < nelem(a); i++)
		if(i != 1 && i != 3 && i != 5 && i != 6)
			check(memcmp(nvbinbytes(a[i]), bits, nvbinlen(a[i])) == 0, "batch bytes");
	nvheapfree(&h);
	print("ok - batch relocation preserves opaque runs and adjusts pair and list fields\n");
}

void
main(void)
{
	boundary();
	batches();
	growth(0, 0);
	growth(1, 0);
	growth(1, 1);
	growth(1, 2);
	print("ok - managed relocation, opaque data, failed growth, rollback and retry\n");
	exits(nil);
}
