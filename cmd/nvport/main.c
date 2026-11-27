// Launch a Nervous VM with stdin and stdout connected to an external driver.
// The driver and VM inherit stderr. Each has a private fd and note group.
#include <u.h>
#include <libc.h>

static int driver, vm, stopping, expired;
static int
notes(void*, char *msg)
{
	if(strcmp(msg,"interrupt")==0 || strcmp(msg,"interrupt\n")==0){
		stopping = 1;
		if(vm>0) postnote(PNGROUP,vm,"interrupt");
		if(driver>0) postnote(PNGROUP,driver,"kill");
		return 1;
	}
	if(strcmp(msg,"alarm")==0){
		expired = 1;
		if(driver>0) postnote(PNGROUP,driver,"kill");
		return 1;
	}
	return 0;
}

static int
launch(char **av, int input, int output, int *p, int *q)
{
	int pid;

	pid = rfork(RFPROC|RFFDG|RFNOTEG);
	if(pid==0){
		notify(nil);
		if(dup(input,0)<0 || dup(output,1)<0) sysfatal("dup: %r");
		close(p[0]); close(p[1]); close(q[0]); close(q[1]);
		exec(av[0],av);
		sysfatal("exec %s: %r",av[0]);
	}
	return pid;
}

void
main(int argc, char **argv)
{
	char status[ERRMAX], why[ERRMAX];
	Waitmsg *w;
	int p[2], q[2], split, fd;

	for(split=1; split<argc && strcmp(argv[split],"--")!=0; split++)
		;
	if(split<2 || split+1>=argc)
		sysfatal("usage: nvport driver [args ...] -- nervous [args ...]");
	argv[split] = nil;
	/* Keep the pipe descriptors distinct from the dup targets even when
	 * the invoking shell has closed a standard descriptor. */
	do {
		fd = open("/dev/null",ORDWR);
		if(fd<0) sysfatal("standard descriptors: %r");
	} while(fd<3);
	close(fd);
	if(pipe(p)<0 || pipe(q)<0) sysfatal("pipe: %r");
	atnotify(notes,1);
	driver = launch(argv+1,p[0],q[1],p,q);
	if(driver<0) sysfatal("driver fork: %r");
	vm = launch(argv+split+1,q[0],p[1],p,q);
	if(vm<0){
		postnote(PNGROUP,driver,"kill");
		sysfatal("VM fork: %r");
	}
	close(p[0]); close(p[1]); close(q[0]); close(q[1]);
	status[0] = 0;
	if(stopping){
		postnote(PNGROUP,vm,"interrupt");
		postnote(PNGROUP,driver,"kill");
	}
	while(vm || driver){
		w = wait();
		if(w==nil){
			rerrstr(why,sizeof why);
			if(strcmp(why,"interrupted")==0) continue;
			sysfatal("wait: %s",why);
		}
		if(w->pid==vm){
			vm = 0;
			if(driver) alarm(2000);
		}else if(w->pid==driver){
			driver = 0;
			alarm(0);
		}
		if(w->msg[0] && status[0]==0)
			snprint(status,sizeof status,"%s",w->msg);
		free(w);
	}
	if(stopping) sysfatal("interrupted");
	if(expired) sysfatal("driver did not exit after VM shutdown");
	if(status[0]) sysfatal("%s",status);
	exits(nil);
}
