/* Clang -include, Darwin saved-bytecode runner only. */
#include <u.h>
#include <time.h>
#include <sys/stat.h>
#include <errno.h>
#include <libc.h>

/* patbc.c supplies its own allocation failure hooks. */
#undef malloc
#undef realloc
#undef strdup

typedef long Along;
typedef vlong Avlong;
#define agetl(p) __atomic_load_n(p, __ATOMIC_SEQ_CST)
#define agetv agetl
#define aswapl(p, v) __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST)
#define aswapv aswapl
#define acasl(p, a, b) __sync_bool_compare_and_swap(p, a, b)
#define acasv acasl
#define aincv(p, n) __atomic_add_fetch(p, n, __ATOMIC_SEQ_CST)

static inline uvlong
fastticks(uvlong *hz)
{
	*hz = 1000000000ULL;
	return clock_gettime_nsec_np(CLOCK_MONOTONIC);
}

/* Darwin starts with FP traps masked. exec.c checks the result bits. */
#define FPOVFL 0
#define getfcr() 0

/* No shared-memory forks on this backend. nvschedstep runs on the
 * calling thread, with inline GC and no helper semaphore waits. */
#undef rfork
#define rfork(flags) (-1)
#define semrelease(p, n) sysfatal("unexpected helper wake")
#define semacquire(p, block) (sysfatal("unexpected helper wait"), -1)
#define tsemacquire(p, ms) (sysfatal("unexpected timed wait"), -1)
