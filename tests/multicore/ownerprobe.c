/* Test-only. Identify a service by its private log plus launcher/watcher
 * topology. Record live PIDs before fault injection, including helpers
 * that no longer have the service log open. */
#include <u.h>
#include <libc.h>

static int
field(int pid, char *file, char *buf, int n)
{
	char path[64];
	int fd, len;
	snprint(path,sizeof path,"#p/%d/%s",pid,file);
	fd=open(path,OREAD);
	if(fd<0) return -1;
	len=readn(fd,buf,n-1);
	close(fd);
	if(len<0) return -1;
	buf[len]=0;
	return len;
}

static int
number(int pid,char *key)
{
	char b[64];
	return field(pid,key,b,sizeof b)>0 ? atoi(b) : -1;
}

static int
role(int pid,char *who,int vm)
{
	char b[512], expected[100];
	snprint(expected,sizeof expected,"[service %s %d]",who,vm);
	return field(pid,"args",b,sizeof b)>0 && strstr(b,expected)!=nil;
}

static int
listing(Dir **ds)
{
	int fd, n;
	fd=open("#p",OREAD);
	if(fd<0) sysfatal("open proc: %r");
	n=dirreadall(fd,ds);
	close(fd);
	if(n<0) sysfatal("read proc: %r");
	return n;
}

static int
snapshot(char *log,int min)
{
	static char fds[16384];
	int vm, launcher, watcher, count, n, p, i;
	char *name;
	Dir *ds;

	n=listing(&ds);
	vm=launcher=watcher=count=0;
	name=smprint(" %s\n",log);
	for(i=0;i<n;i++){
		p=atoi(ds[i].name);
		if(p<=0 || number(p,"noteid")!=p) continue;
		if(field(p,"fd",fds,sizeof fds)<=0 || strstr(fds,name)==nil) continue;
		launcher=number(p,"ppid");
		if(role(launcher,"launcher",p)){vm=p;break;}
	}
	free(name);
	if(vm){
		for(i=0;i<n;i++){
			p=atoi(ds[i].name);
			if(p<=0) continue;
			if(role(p,"watcher",vm)) watcher=p;
			if(p!=vm && number(p,"noteid")==vm) count++;
		}
	}
	if(!watcher || count<min){free(ds);return 0;}
	print("%d %d %d",vm,launcher,watcher);
	for(i=0;i<n;i++){
		p=atoi(ds[i].name);
		if(p>0 && p!=vm && number(p,"noteid")==vm) print(" %d",p);
	}
	print("\n");free(ds);return 1;
}

static int
gone(int argc,char **argv)
{
	Dir *ds;
	int i,j,n,p,live;

	live=0;n=listing(&ds);
	for(i=0;i<n;i++){
		p=atoi(ds[i].name);
		if(p<=0) continue;
		if(number(p,"noteid")==atoi(argv[0])) live=1;
		for(j=0;j<argc;j++) if(p==atoi(argv[j])) live=1;
	}
	free(ds);return !live;
}

void
main(int argc,char **argv)
{
	char path[64];
	int i, vm, target, fd;
	if(argc==4 && strcmp(argv[1],"snapshot")==0){
		for(i=0;i<100;i++){if(snapshot(argv[2],atoi(argv[3])))exits(nil);sleep(20);}
		sysfatal("cannot witness service %s",argv[2]);
	}
	if(argc<5) sysfatal("usage: ownerprobe snapshot absolute-log min-helpers | gone|killvm|killlauncher vm launcher watcher [helpers...]");
	vm=atoi(argv[2]);
	if(strcmp(argv[1],"gone")==0){
		for(i=0;i<200;i++){if(gone(argc-2,argv+2))exits(nil);sleep(20);}
		sysfatal("surviving service process, VM group %d",vm);
	}
	target=vm;
	if(strcmp(argv[1],"killlauncher")==0) target=atoi(argv[3]);
	else if(strcmp(argv[1],"killvm")!=0) sysfatal("unknown mode");
	snprint(path,sizeof path,"#p/%d/ctl",target);
	fd=open(path,OWRITE);
	if(fd<0 || vm!=number(vm,"noteid") || number(vm,"ppid")!=atoi(argv[3]) ||
	   !role(atoi(argv[3]),"launcher",vm) || !role(atoi(argv[4]),"watcher",vm))
		sysfatal("target identity changed");
	if(write(fd,"kill",4)!=4) sysfatal("kill service member: %r");
	close(fd);exits(nil);
}
