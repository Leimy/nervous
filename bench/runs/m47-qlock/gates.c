/* Four processes, no VM. One gate, four shards, no lock upgrades.
 * Use acasl to catch overlapping ownership after qlock returns.
 * Rendezvous tags are private to this process family. */
#include <u.h>
#include <libc.h>

enum { Workers = 4, Locks = Workers+1 };
typedef struct Lane Lane;
struct Lane {
	Along stage;
	Along turns;
	int pid, busy;
	uchar pad[112];
};
QLock locks[Locks];
Along owner[Locks], failed, begin;
Lane lane[Workers];

static void
enter(int i, int j)
{
	aswapl(&lane[i].stage, 10+j);
	if(agetl(&owner[j]))
		lane[i].busy++;
	qlock(locks+j);
	if(!acasl(&owner[j], 0, i+1)){
		aswapl(&failed, 1);
		fprint(2, "overlap lock=%d entering=%d existing=%ld\n", j, i+1, agetl(&owner[j]));
		exits("overlap");
	}
	aswapl(&lane[i].stage, 20+j);
}

static void
leave(int i, int j)
{
	aswapl(&lane[i].stage, 30+j);
	if(!acasl(&owner[j], i+1, 0)){
		aswapl(&failed, 1);
		fprint(2, "mismatch lock=%d leaving=%d existing=%ld\n", j, i+1, agetl(&owner[j]));
		exits("mismatch");
	}
	qunlock(locks+j);
	aswapl(&lane[i].stage, 0);
}

static void
worker(int i, int n, int mixed, int wire)
{
	int k, j, fd;
	char file[64];

	lane[i].pid = getpid();
	if(wire){
		snprint(file, sizeof file, "/proc/%d/ctl", lane[i].pid);
		fd = open(file, OWRITE);
		if(fd < 0 || fprint(fd, "wired %d", i+1) < 0){
			aswapl(&failed,1);
			sysfatal("wire: %r");
		}
		close(fd);
	}
	while(!agetl(&begin))
		sleep(0);
	for(k=0; k<n; k++){
		if(mixed && (i==0 ? k%64 : k%4)){
			enter(i, i+1);
			leave(i, i+1);
		}else{
			for(j=0; j<Locks; j++)
				enter(i, j);
			for(j=Locks; --j>=0;)
				leave(i, j);
		}
		aswapl(&lane[i].turns, k+1);
	}
	exits(nil);
}

void
main(int argc, char **argv)
{
	int i, j, n, mixed, p[Workers], still, ended, busy, wire;
	long total, previous;
	Waitmsg *m;

	if(argc!=4 || (n=atoi(argv[1]))<1)
		sysfatal("usage: gates rounds mixed wire");
	mixed = atoi(argv[2]);
	wire = atoi(argv[3]);
	if(rfork(RFREND)<0)
		sysfatal("rfork: %r");
	for(i=0; i<Workers; i++){
		p[i]=rfork(RFPROC|RFMEM|RFFDG);
		if(p[i]<0)
			sysfatal("fork: %r");
		if(p[i]==0)
			worker(i,n,mixed,wire);
	}
	aswapl(&begin,1);
	previous = -1;
	still = 0;
	for(;;){
		sleep(100);
		total=0;
		for(i=0; i<Workers; i++)
			total += agetl(&lane[i].turns);
		if(total==Workers*n)
			break;
		still = total==previous ? still+1 : 0;
		previous=total;
		if(still==30 || agetl(&failed)){
			fprint(2, "no progress or ownership error, completed %ld\n", total);
			for(i=0;i<Workers;i++)
				fprint(2,"lane%d pid %d stage %ld turns %ld\n",i+1,p[i],agetl(&lane[i].stage),agetl(&lane[i].turns));
			for(j=0;j<Locks;j++)
				fprint(2,"lock%d owner %ld locked %d head %p tail %p\n",j,agetl(&owner[j]),locks[j].locked,locks[j].head,locks[j].tail);
			/* Keep only our own children alive for a bounded capture. */
			sleep(90000);
			for(i=0;i<Workers;i++)
				if(agetl(&lane[i].turns)!=n)
					postnote(PNPROC,p[i],"kill");
			exits("no progress");
		}
	}
	ended=0;
	while((m=wait())!=nil){
		if(m->msg[0])
			sysfatal("child: %s",m->msg);
		free(m);
		ended++;
	}
	if(ended!=Workers)
		sysfatal("joined %d",ended);
	busy=0;
	for(i=0; i<Workers; i++)
		busy+=lane[i].busy;
	print("mixed %d wire %d lanes %d rounds %d turns %ld busy %d\n",mixed,wire,ended,n,total,busy);
	exits(nil);
}
