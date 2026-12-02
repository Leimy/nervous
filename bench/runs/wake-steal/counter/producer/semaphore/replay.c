/* Control for a 1 ms wait. Both arms call sleep(1) and take the same
 * clock readings. Select the accounting rule alone with argv[1]. */
#include <u.h>
#include <libc.h>
#include <bio.h>

typedef struct Sample Sample;
struct Sample {
	uvlong total, longest, first;
	int ticks, charged, zero, steps, skipped;
};

static int tickfd;
static uvlong hz;

static int
coarse(void)
{
	char b[13];
	if(pread(tickfd,b,12,24)!=12) sysfatal("read cputime: %r");
	b[12]=0;
	return atoi(b);
}

static uvlong
now(void)
{
	uvlong t=fastticks(nil);
	if(t==~(uvlong)0) sysfatal("fastticks: %r");
	return t;
}

void
main(int argc,char **argv)
{
	Sample *rows,*s;
	int n,i,elapsed,first,prev,a,b;
	uvlong start,lo,hi,span;
	Biobuf out;
	if(argc!=3 || (strcmp(argv[1],"tick") && strcmp(argv[1],"elapsed")))
		sysfatal("usage: replay tick|elapsed count");
	n=atoi(argv[2]);
	if(n<1 || n>10000) sysfatal("count");
	elapsed=strcmp(argv[1],"elapsed")==0;
	rows=mallocz(n*sizeof *rows,1);
	tickfd=open("/dev/cputime",OREAD);
	if(tickfd<0 || rows==nil || fastticks(&hz)==~(uvlong)0 || hz==0) sysfatal("setup: %r");
	for(i=0;i<n;i++){
		s=&rows[i];
		first=prev=coarse();
		start=now();
		for(;;){
			a=coarse();
			lo=now();
			if(sleep(1)!=0) sysfatal("sleep: %r");
			hi=now();
			b=coarse();
			if(a<prev || b<a) sysfatal("backward coarse clock");
			s->skipped+=a-prev;
			s->charged+=b-a;
			s->zero+=a==b;
			s->steps++;
			span=(hi-lo)*1000000000ULL/hz;
			if(s->steps==1) s->first=span;
			if(span>s->longest) s->longest=span;
			if(elapsed ? hi-start>=hz/1000 : b>a)
				break;
			prev=b;
		}
		s->ticks=b-first;
		s->total=(hi-start)*1000000000ULL/hz;
		if(s->ticks!=s->charged+s->skipped) sysfatal("accounting");
	}
	Binit(&out,1,OWRITE);
	Bprint(&out,"id mode elapsed_ns steps zero_steps observed_ms charged_ms outside_ms first_sleep_ns max_sleep_ns\n");
	for(i=0;i<n;i++){
		s=&rows[i];
		Bprint(&out,"%d %s %llud %d %d %d %d %d %llud %llud\n",i,argv[1],
			s->total,s->steps,s->zero,s->ticks,s->charged,s->skipped,s->first,s->longest);
	}
	Bterm(&out);
	exits(nil);
}
