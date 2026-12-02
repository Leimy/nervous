#include <u.h>
#include <libc.h>

/* Time the whole group, including fork, bytecode load and child exit. */
void
main(int argc, char **argv)
{
	char path[64], arg[16];
	int i, n, fd, pid, failed;
	vlong start;
	Waitmsg *w;

	n = argc == 2 ? atoi(argv[1]) : 0;
	if(n!=1 && n!=2 && n!=4) sysfatal("expected 1, 2 or 4 machines");
	snprint(arg,sizeof arg,"%d",8/n);
	start = nsec();
	for(i=0; i<n; i++){
		pid = fork();
		if(pid < 0) sysfatal("fork: %r");
		if(pid != 0) continue;
		snprint(path,sizeof path,"split.%d.out",i);
		fd = create(path,OWRITE,0600);
		if(fd<0 || dup(fd,1)<0) sysfatal("output: %r");
		close(fd);
		execl("src/nervous","nervous","-p","1","-X","split.nvb","isolated",arg,nil);
		sysfatal("exec: %r");
	}
	failed = 0;
	for(i=0; i<n; i++){
		w = wait();
		if(w == nil || w->msg[0]) failed = 1;
		free(w);
	}
	if(failed) sysfatal("child failed");
	print("%lld\n",nsec()-start);
	exits(nil);
}
