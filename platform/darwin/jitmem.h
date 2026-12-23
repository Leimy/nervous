/* Included only by the ARM64 emitter. One private mapping for all sites
 * in the module. The sole scheduler publishes between generated calls. */
#if !defined(__APPLE__) || !defined(__arm64__) || defined(__arm64e__)
#error "The Darwin JIT requires the Apple arm64 ABI"
#endif
#include <sys/mman.h>
#include <pthread.h>
#include <libkern/OSCacheControl.h>

static void*
darwinjitalloc(ulong size)
{
	void *p;

	if(!pthread_jit_write_protect_supported_np())
		return nil;
	p = mmap(nil, size, PROT_READ|PROT_WRITE|PROT_EXEC,
		MAP_ANON|MAP_PRIVATE|MAP_JIT, -1, 0);
	return p == MAP_FAILED ? nil : p;
}

static void
darwinjitpublish(void *text, void *words, ulong size)
{
	/* Keep the write window free of callbacks, exits and generated calls. */
	pthread_jit_write_protect_np(0);
	memmove(text, words, size);
	pthread_jit_write_protect_np(1);
	sys_icache_invalidate(text, size);
}

static int
darwinjitfree(void *text, ulong size)
{
	return munmap(text, size);
}
