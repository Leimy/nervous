#include <u.h>
#include <libc.h>

void
main(void)
{
	static long sem;
	uvlong a, hz;
	int i;

	a = fastticks(&hz);
	if(hz == 0 || a == ~(uvlong)0)
		sysfatal("fastticks: %r");
	for(i = 0; i < 100; i++)
		if(tsemacquire(&sem, 1) != 0)
			sysfatal("unexpected acquire result: %r");
	print("100 empty 1 ms waits: %llud ms\n", (fastticks(nil)-a)*1000/hz);
	exits(nil);
}
