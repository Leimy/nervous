#include <u.h>
#include <libc.h>
/* Compiled separately so the timer caller cannot fold repeated invocations. */
int
realcount(int limit)
{
	vlong n, d;
	int count;
	count = 0;
	for(n=2;n<=limit;n++){
		for(d=2;d*d<=n;d++)
			if(n%d == 0) break;
		if(d*d>n) count++;
	}
	return count;
}
int
oraclecount(int limit, int *stop)
{
	vlong n, d, last;
	int count;
	count = 0;
	for(n=2;n<=limit;n++){
		last = stop[n];
		for(d=2;d*d<=n;d++)
			if(d==last) break;
		if(d*d>n) count++;
	}
	return count;
}
