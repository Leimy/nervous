#include <u.h>
#include <libc.h>
int realcount(int);
int oraclecount(int,int*);
enum { Limit=250000, Reps=4 };
static int stop[Limit+1];
void
main(int argc,char **argv)
{
	int n,d,i,oracle,ans;
	vlong start,elapsed,tests,mods;
	if(argc!=2) sysfatal("expected real or oracle");
	oracle=strcmp(argv[1],"oracle")==0;
	/* Independent least-prime-factor sieve. Primes retain a zero. */
	for(d=2;d*d<=Limit;d++)
		if(stop[d]==0)
			for(n=d*d;n<=Limit;n+=d)
				if(stop[n]==0) stop[n]=d;
	tests=mods=0;
	for(n=2;n<=Limit;n++){
		for(d=2;;d++){
			tests++;
			if(d*d>n) break;
			mods++;
			if(d==stop[n]) break;
		}
	}
	if(tests!=9797528 || mods!=9775484) sysfatal("unexpected divisor sequence");
	start=nsec();
	ans=0;
	for(i=0;i<Reps;i++) ans+=oracle ? oraclecount(Limit,stop) : realcount(Limit);
	elapsed=nsec()-start;
	if(ans!=22044*Reps) sysfatal("wrong result");
	print("%lld\n",elapsed);
	exits(nil);
}
