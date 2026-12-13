/* Restart one local command after failure. nvguardstart gives this process
 * its own note group and an independent watcher for abrupt launcher death. */
#include <u.h>
#include <libc.h>

extern int nvguardstart(void);
static int pg = -1;
static volatile int stopping;

static int
notes(void*, char *s)
{
	if(strcmp(s,"interrupt")==0){
		stopping=1;
		if(pg>=0){
			write(pg,"interrupt",9);
			alarm(2000);
		}
		return 1;
	}
	if(stopping && strcmp(s,"alarm")==0){
		if(pg>=0) write(pg,"kill",4);
		return 1;
	}
	return 0;
}

static void
usage(void)
{
	fprint(2,"usage: nvrestart [-n restarts] [-w seconds] command [arg ...]\n");
	exits("usage");
}

static int
number(char *s, int min, int max)
{
	char *end;
	long v;

	if(*s<'0' || *s>'9') usage();
	v=strtol(s,&end,10);
	if(*end || v<min || v>max) usage();
	return v;
}

void
main(int argc, char **argv)
{
	int n, sec, head, used, child, witness;
	uvlong *times, now, hz, span, gen;
	char path[64], num[32], reason[ERRMAX];
	Waitmsg *w;

	n=3; sec=60;
	ARGBEGIN {
	case 'n': n=number(EARGF(usage()),0,1024); break;
	case 'w': sec=number(EARGF(usage()),1,86400); break;
	default: usage();
	} ARGEND
	if(argc<1) usage();
	times=mallocz((n+1)*sizeof *times,1);
	if(times==nil) sysfatal("budget: %r");
	if(fastticks(&hz)==~(uvlong)0 || hz==0 || hz>~(uvlong)0/sec)
		sysfatal("no monotonic clock");
	span=hz*sec;
	witness=nvguardstart();
	snprint(path,sizeof path,"#p/%d/notepg",getpid());
	pg=open(path,OWRITE|OCEXEC);
	if(pg<0 || !atnotify(notes,1)) sysfatal("supervisor setup: %r");
	head=used=0;
	for(gen=1; !stopping; gen++){
		snprint(num,sizeof num,"%llud",gen);
		fprint(2,"nvrestart: starting generation %s\n",num);
		child=rfork(RFPROC|RFFDG|RFENVG);
		if(child==0){
			atnotify(notes,0);
			close(pg);
			close(witness);
			if(putenv("nv_generation",num)<0) sysfatal("generation: %r");
			exec(argv[0],argv);
			if(argv[0][0]!='/' && argv[0][0]!='.'){
				char *cmd=smprint("/bin/%s",argv[0]);
				if(cmd!=nil) exec(cmd,argv);
			}
			sysfatal("exec %s: %r",argv[0]);
		}
		if(child<0) rerrstr(reason,sizeof reason);
		else{
			/* A stop may have arrived between the loop test and rfork. */
			if(stopping){write(pg,"interrupt",9); alarm(2000);}
			for(;;){
				w=wait();
				if(w!=nil) break;
				rerrstr(reason,sizeof reason);
				if(strcmp(reason,"interrupted")!=0) sysfatal("wait: %s",reason);
			}
			if(w->pid!=child) sysfatal("unexpected child %d",w->pid);
			strecpy(reason,reason+sizeof reason,w->msg);
			free(w);
		}
		/* The kernel excludes the writer from group note delivery.
		 * Retire leftover siblings of the waited-for command before retry. */
		write(pg,"kill",4);
		if(stopping) break;
		if(reason[0]==0){
			fprint(2,"nvrestart: generation %s completed\n",num);
			exits(nil);
		}
		fprint(2,"nvrestart: generation %s failed: %s\n",num,reason);
		now=fastticks(nil);
		if(now==~(uvlong)0) sysfatal("clock: %r");
		while(used && now>=times[head] && now-times[head]>=span){head=(head+1)%(n+1); used--;}
		if(used==n){
			fprint(2,"nvrestart: restart budget exhausted (%d in %d seconds)\n",n,sec);
			exits("restart budget exhausted");
		}
		sleep(100);
		if(stopping) break;
		times[(head+used)%(n+1)]=now;
		used++;
	}
	alarm(0);
	fprint(2,"nvrestart: operator stop\n");
	exits(nil);
}
