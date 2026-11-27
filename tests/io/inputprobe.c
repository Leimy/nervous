#include <u.h>
#include <libc.h>

/* At N=1 every helper is a direct child of the CLI. Wait for the kernel
 * to identify the blocked open before sending DEL. */
static int
opening(int root)
{
	Dir *ds;
	char path[64], buf[256], *fields[12];
	int fd, i, n, k, pid, found;

	fd = open("/proc",OREAD);
	if(fd<0) sysfatal("open proc: %r");
	n = dirreadall(fd,&ds);
	close(fd);
	found = -1;
	for(i=0; i<n && found<0; i++){
		pid = atoi(ds[i].name);
		if(pid<=root) continue;
		snprint(path,sizeof path,"/proc/%d/ppid",pid);
		if((fd=open(path,OREAD))<0) continue;
		k = read(fd,buf,sizeof buf-1);
		close(fd);
		if(k<=0) continue;
		buf[k] = 0;
		if(atoi(buf)!=root) continue;
		snprint(path,sizeof path,"/proc/%d/status",pid);
		if((fd=open(path,OREAD))<0) continue;
		k = read(fd,buf,sizeof buf-1);
		close(fd);
		if(k<=0) continue;
		buf[k] = 0;
		if(tokenize(buf,fields,nelem(fields))>=3 && cistrcmp(fields[2],"open")==0)
			found = pid;
	}
	free(ds);
	return found;
}

static void
one(char *bin, char *flag, char *file, char *entry, char *nproc)
{
	int in[2], out[2], pid, n, k, interrupted, supplies, accepting, helper, tries;
	char path[64];
	uchar bytes[] = {0,255,65};
	char marker[9], buf[512], *want;
	Waitmsg *w;

	accepting = strcmp(entry,"blockedaccept")==0;
	helper = -1;
	if(pipe(in)<0 || pipe(out)<0)
		sysfatal("pipe: %r");
	pid = rfork(RFPROC|RFFDG|RFNOTEG);
	if(pid<0)
		sysfatal("fork: %r");
	if(pid==0){
		dup(in[0],0);
		dup(out[1],1);
		dup(out[1],2);
		close(in[0]); close(in[1]); close(out[0]); close(out[1]);
		execl(bin,"nervous",accepting ? "-D" : "-I","-p",nproc,flag,file,entry,nil);
		sysfatal("exec: %r");
	}
	close(in[0]); close(out[1]);
	interrupted = accepting || strcmp(entry,"blocked")==0;
	supplies = strcmp(entry,"late")==0 || strcmp(entry,"late_timeout")==0 || strcmp(entry,"contention")==0;
	if(supplies || interrupted){
		n = readn(out[0],marker,9);
		if(n!=9 || memcmp(marker,"'pending\n",9)!=0)
			sysfatal("%s missing pending marker: %.*s",entry,n,marker);
	}
	if(supplies){
		if(write(in[1],bytes,sizeof bytes)!=sizeof bytes)
			sysfatal("supply bytes: %r");
		close(in[1]);
		want = strcmp(entry,"late")!=0 ? "${'ok, <<0, 255, 65>>}\n" : "${${'ok, <<0, 255, 65>>}, 'eof}\n";
	}else if(interrupted){
		if(accepting && strcmp(nproc,"1")==0){
			for(tries=0; tries<1000 && (helper=opening(pid))<0; tries++)
				sleep(1);
		}
		if(postnote(PNGROUP,pid,"interrupt")<0)
			sysfatal("DEL: %r");
		want = "interrupted";
	}else if(strcmp(entry,"abandon")==0)
		want = "'ok\n";
	else
		want = "${'error, 'closed}\n";
	k = 0;
	while(k<sizeof buf-1 && (n=read(out[0],buf+k,sizeof buf-1-k))>0)
		k += n;
	buf[k] = 0;
	close(out[0]);
	w = wait();
	if(w==nil || w->pid!=pid || (interrupted ? strstr(w->msg,"run")==nil || strstr(buf,want)==nil : w->msg[0]!=0 || strcmp(buf,want)!=0))
		sysfatal("%s N=%s output [%s] status [%s]",entry,nproc,buf,w ? w->msg : "no wait");
	free(w);
	if(accepting && strcmp(nproc,"1")==0){
		snprint(path,sizeof path,"/proc/%d",helper);
		if(helper<0 || access(path,AEXIST)==0)
			sysfatal("missing blocked-open or join evidence, helper %d",helper);
		print("ok - DEL joined blocked accept helper %d\n",helper);
	}
	if(!supplies)
		close(in[1]);
	print("ok - device %s %s N=%s\n",entry,flag,nproc);
}

void
main(int argc, char **argv)
{
	char *counts[] = {"1","2","4"};
	int i;
	if(argc==3){
		alarm(60000);
		for(i=0; i<nelem(counts); i++)
			one(argv[1],"-r",argv[2],"blockedaccept",counts[i]);
		exits(nil);
	}
	if(argc!=4) sysfatal("usage: inputprobe nervous source bytecode");
	alarm(60000);
	for(i=0; i<nelem(counts); i++){
		one(argv[1],"-r",argv[2],"late",counts[i]);
		one(argv[1],"-X",argv[3],"late",counts[i]);
		one(argv[1],"-r",argv[2],"closing",counts[i]);
		one(argv[1],"-r",argv[2],"late_timeout",counts[i]);
		one(argv[1],"-r",argv[2],"contention",counts[i]);
		one(argv[1],"-r",argv[2],"abandon",counts[i]);
		one(argv[1],"-r",argv[2],"blocked",counts[i]);
	}
	exits(nil);
}
