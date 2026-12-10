#include <u.h>
#include <libc.h>

/* A pread on a persistent, uncached 9P fid. Ignore neither late issues
 * nor missed reads. All event and sample times come from the same client. */
static uvlong hz;

static vlong
us(void)
{
	uvlong t;
	t = fastticks(nil);
	return t/hz*1000000 + t%hz*1000000/hz;
}

void
main(int argc, char **argv)
{
	char val[10];
	vlong base, due, start, end, left;
	int i, fd, n;
	fastticks(&hz);
	if(hz == 0) sysfatal("no clock");
	if(argc == 1){print("%lld\n", us()); exits(nil);}
	if(argc != 2) sysfatal("usage: observe [mounted-value-file]");
	fd = open(argv[1], OREAD);
	if(fd < 0) sysfatal("open %s: %r", argv[1]);
	base = us();
	for(i=0; i<3000; i++){
		due = base + (vlong)i*20000;
		while((left=due-us()) >= 1000) sleep(left/1000);
		while(us()<due);
		start = us();
		alarm(2000);
		n = pread(fd, val, sizeof val, 0);
		alarm(0);
		end = us();
		if(n != 2 || memcmp(val, "0\n", 2)!=0) sysfatal("read %d: %r",i);
		print("%d %lld %lld %lld\n", i, due, start, end);
		if((i%10)==0 && access("reader-stop", AEXIST)==0) exits(nil);
	}
	sysfatal("trial timed out");
}
