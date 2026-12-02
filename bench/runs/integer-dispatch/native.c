#include <u.h>
#include <libc.h>

vlong kernel(vlong);

void
main(int argc, char **argv)
{
	vlong n, start, elapsed, answer;

	if(argc != 2 || (n = atoll(argv[1])) != 700000)
		sysfatal("usage: %s 700000", argv[0]);
	start = nsec();
	answer = kernel(n);
	elapsed = nsec()-start;
	if(answer != 1400000 || elapsed <= 0)
		sysfatal("bad result or clock");
	print("%lld %lld\n", answer, elapsed);
	exits(nil);
}
