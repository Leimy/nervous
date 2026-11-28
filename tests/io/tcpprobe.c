#include <u.h>
#include <libc.h>

/* An external TCP client also observes the VM's whole descendant tree.
 * Private note groups on port and I/O workers require a ppid walk. */
typedef struct Member Member;
struct Member {
	int pid, parent, owned;
};

static int
readtext(char *path, char *buf, int size)
{
	int fd, n;
	fd = open(path, OREAD);
	if(fd<0) return -1;
	n = read(fd, buf, size-1);
	close(fd);
	if(n>=0) buf[n] = 0;
	return n;
}

static int
procnum(int pid, char *file)
{
	char path[80], value[32];
	snprint(path,sizeof path,"/proc/%d/%s",pid,file);
	return readtext(path,value,sizeof value)>0 ? atoi(value) : -1;
}

static int
snapshot(int root, Member **out)
{
	Dir *dirs;
	Member *all;
	int fd, n, i, j, more;
	fd = open("/proc",OREAD);
	if(fd<0) sysfatal("open proc: %r");
	n = dirreadall(fd,&dirs);
	close(fd);
	if(n<0) sysfatal("read proc: %r");
	all = mallocz(n*sizeof *all,1);
	if(all==nil) sysfatal("out of memory");
	for(i=0; i<n; i++){
		all[i].pid = atoi(dirs[i].name);
		if(all[i].pid>0){
			all[i].parent = procnum(all[i].pid,"ppid");
			all[i].owned = all[i].pid==root;
		}
	}
	free(dirs);
	do{
		more = 0;
		for(i=0; i<n; i++){
			if(all[i].owned || all[i].parent<=0) continue;
			for(j=0; j<n; j++)
				if(all[j].owned && all[j].pid==all[i].parent){
					all[i].owned = 1;
					more++;
					break;
				}
		}
	}while(more);
	*out = all;
	return n;
}

static void
stop(int vm, int driver, int schedulers)
{
	Member *all;
	int i, n, found, members, private, group;
	char path[80];
	group = procnum(vm,"noteid");
	n = snapshot(vm,&all);
	found = members = private = 0;
	for(i=0; i<n; i++){
		if(!all[i].owned) continue;
		members++;
		if(all[i].pid==driver) found = 1;
		if(procnum(all[i].pid,"noteid")!=group) private++;
	}
	if(!found || members-private<schedulers || private<4 || group<=0 || group==procnum(getpid(),"noteid"))
		sysfatal("incomplete process snapshot: root %d driver %d found %d members %d private %d group %d probe group %d",vm,driver,found,members,private,group,procnum(getpid(),"noteid"));
	if(postnote(PNGROUP,vm,"interrupt")<0) sysfatal("DEL: %r");
	for(i=0; i<n; i++){
		if(!all[i].owned) continue;
		snprint(path,sizeof path,"/proc/%d",all[i].pid);
		while(access(path,AEXIST)==0) sleep(10);
	}
	print("DEL during accepted request: driver %d and all %d observed VM processes gone (%d outside scheduler note group)\n",driver,members,private);
	free(all);
}

static int
connectto(char *addr)
{
	int fd;
	fd = dial(addr,nil,nil,nil);
	if(fd<0) sysfatal("dial %s: %r",addr);
	return fd;
}

static void
expect(int fd, int status, uchar *want, int n)
{
	uchar header[3], buf[4094];
	if(readn(fd,header,3)!=3 || header[0]!=status || header[1]*256+header[2]!=n)
		sysfatal("unexpected reply header (wanted status %d, length %d)",status,n);
	if(n && (readn(fd,buf,n)!=n || memcmp(buf,want,n)!=0))
		sysfatal("wrong response body");
}

static void
request(int fd, char *s)
{
	uchar header[2];
	int n = strlen(s);
	header[0] = n>>8;
	header[1] = n;
	if(write(fd,header,2)!=2 || (n && write(fd,s,n)!=n)) sysfatal("send: %r");
}

static void
deadline(int vm, int a, int b, char *address)
{
	char buf[64], path[80];
	uchar want = 255;
	int pid, c;

	request(a,"block");
	do{
		pid = readtext("driver.pid",buf,sizeof buf)>0 ? atoi(buf) : 0;
		if(pid<=0) sleep(5);
	}while(pid<=0);
	snprint(path,sizeof path,"/proc/%d",pid);
	if(access(path,AEXIST)<0) sysfatal("driver exited before client B submitted");
	if(write(b,"\0\1\0",3)!=3) sysfatal("submit B: %r");
	expect(a,1,nil,0);
	expect(b,0,&want,1);
	request(a,""); expect(a,0,nil,0);
	c = connectto(address);
	request(c,""); expect(c,0,nil,0);
	close(c);
	if(readtext("accepted",buf,sizeof buf)!=1 || buf[0]!='b') sysfatal("timed request replayed or missing");
	while(access(path,AEXIST)==0) sleep(5);
	print("stalled driver %d gone; A got one error, B recovered, C connected, journal b\n",pid);
	if(postnote(PNGROUP,vm,"interrupt")<0) sysfatal("DEL: %r");
}

/* With four admitted clients there must be one native data-file worker per
 * connection. Save those identities before the fifth client can be admitted. */
static int
dataworkers(int vm, int *pids)
{
	static char buf[8192];
	char path[80], *line[128];
	Member *all;
	int i, j, n, count, lines, fd, size;
	n = snapshot(vm,&all);
	count = 0;
	for(i=0; i<n; i++){
		if(!all[i].owned) continue;
		snprint(path,sizeof path,"/proc/%d/fd",all[i].pid);
		fd = open(path,OREAD);
		if(fd<0) continue;
		size = readn(fd,buf,sizeof buf-1);
		close(fd);
		if(size<=0) continue;
		buf[size] = 0;
		lines = getfields(buf,line,nelem(line),1,"\n");
		for(j=0; j<lines; j++){
			if(strstr(line[j],"/tcp/")==nil || strstr(line[j],"/data")==nil) continue;
			if(count<4) pids[count] = all[i].pid;
			count++;
			break;
		}
	}
	free(all);
	return count;
}

static int
alive(int pid)
{
	char path[80];
	snprint(path,sizeof path,"/proc/%d",pid);
	return access(path,AEXIST)==0;
}

static void
exchange(int fd, char *s)
{
	uchar want = (uchar)~s[0];
	request(fd,s);
	expect(fd,0,&want,1);
}

/* Older kernels expose fast ticks and frequency but lack the uptime field. */
typedef struct {
	uvlong start, hz;
} Frameclock;

static vlong
elapsedms(Frameclock *clock)
{
	uvlong now, ticks;

	now = fastticks(nil);
	if(now == ~(uvlong)0 || now < clock->start)
		sysfatal("invalid frame clock reading: %r");
	ticks = now - clock->start;
	if(ticks > ~(uvlong)0 / 1000)
		sysfatal("frame clock interval overflow");
	return ticks * 1000 / clock->hz;
}

static void
atms(Frameclock *clock, int ms)
{
	vlong left;

	while((left = ms - elapsedms(clock)) > 0)
		sleep(left);
}

static void
frames(int vm, char *address)
{
	int fd[5], workers[4], i, count, driver;
	char buf[64];
	uchar big[4096];
	Frameclock clock;
	vlong observed;

	for(i=0; i<4; i++)
		fd[i] = connectto(address);
	for(i=0; i<4; i++){
		char s[2] = {0,0};
		s[0] = 'a'+i;
		exchange(fd[i],s);
	}
	clock.start = fastticks(&clock.hz);
	if(clock.start == ~(uvlong)0 || clock.hz == 0)
		sysfatal("cannot start frame clock: %r");
	count = dataworkers(vm,workers);
	if(count!=4) sysfatal("expected four data workers, found %d",count);
	if(readtext("driver.pid",buf,sizeof buf)<=0 || (driver=atoi(buf))<=0)
		sysfatal("missing driver pid");

	/* A stays mid-header, B crosses from header to body late, C trickles
	 * payload. D continues to exchange full frames on its original socket. */
	if(write(fd[0],"\0",1)!=1 || write(fd[1],"\0",1)!=1 ||
	   write(fd[2],"\0\20x",3)!=3) sysfatal("incomplete frames: %r");
	fd[4] = connectto(address);
	request(fd[4],"q");
	atms(&clock,600);
	exchange(fd[3],"h");
	if(readtext("accepted",buf,sizeof buf)!=5 || strcmp(buf,"abcdh")!=0)
		sysfatal("fifth connection bypassed capacity or incomplete frame dispatched: %s",buf);
	atms(&clock,1250);
	if(write(fd[1],"\20x",2)!=2 || write(fd[2],"y",1)!=1) sysfatal("late header/body: %r");
	exchange(fd[3],"h");
	atms(&clock,1700);
	if(write(fd[2],"z",1)!=1) sysfatal("late trickle: %r");
	exchange(fd[3],"h");

	/* A sliding deadline on B or C would keep its original helper past
	 * 3.25 seconds. Check at 2.6 seconds, with scheduling margin. */
	atms(&clock,2600);
	count = 0;
	for(i=0; i<4; i++) count += alive(workers[i]);
	observed = elapsedms(&clock);
	if(count!=1 || observed<2600 || observed>=3250)
		sysfatal("whole-frame expiry: %d original workers live at %lld ms",count,observed);
	for(i=0; i<3; i++){
		if(read(fd[i],buf,1)>0) sysfatal("unexpected response to partial frame %d",i);
		close(fd[i]);
	}
	{
		uchar want = (uchar)~'q';
		expect(fd[4],0,&want,1);
	}
	exchange(fd[3],"k");
	exchange(fd[4],"v");
	if(readtext("accepted",buf,sizeof buf)!=10 || strcmp(buf,"abcdhhhqkv")!=0)
		sysfatal("wrong driver journal [%s]",buf);
	if(!alive(driver) || readtext("driver.pid",buf,sizeof buf)<=0 || atoi(buf)!=driver)
		sysfatal("driver changed during socket expiry");
	memset(big,0,sizeof big);
	big[0] = 15;
	big[1] = 254;
	if(write(fd[3],big,sizeof big)!=sizeof big) sysfatal("max timed frame: %r");
	memset(big,255,4094);
	expect(fd[3],0,big,4094);
	if(readtext("accepted",buf,sizeof buf)!=11 || strcmp(buf,"abcdhhhqkvm")!=0)
		sysfatal("maximum frame missing from journal");
	close(fd[3]); close(fd[4]);
	print("three stalled sockets closed, three original data workers gone at %lld ms, active and fifth clients served; driver %d journal abcdhhhqkvm\n",observed,driver);
	if(postnote(PNGROUP,vm,"interrupt")<0) sysfatal("DEL: %r");
}

void
main(int argc, char **argv)
{
	char buf[160], address[180], *p;
	uchar zero = 255, big[4096];
	int a,b,c,d,n,driver;
	if(argc!=3 && (argc!=4 || (strcmp(argv[3],"timed")!=0 && strcmp(argv[3],"frames")!=0))) sysfatal("usage: tcpprobe vm-pid schedulers [timed|frames]");
	alarm(30000);
	do{
		n = readtext("bound",buf,sizeof buf);
		if(n<=0) sleep(10);
	}while(n<=0);
	if((p=strpbrk(buf,"\r\n \t"))!=nil) *p=0;
	snprint(address,sizeof address,"tcp!%s",buf);
	if(argc==4 && strcmp(argv[3],"frames")==0){
		frames(atoi(argv[1]),address);
		exits(nil);
	}
	a = connectto(address);
	b = connectto(address);
	/* Both connections must have completed application traffic before A fails. */
	request(a,""); expect(a,0,nil,0);
	if(write(b,"\0",1)!=1) sysfatal("split header");
	request(a,""); expect(a,0,nil,0);
	if(write(b,"\1\0",2)!=2) sysfatal("finish split header");
	expect(b,0,&zero,1);
	if(argc==4){
		deadline(atoi(argv[1]),a,b,address);
		close(a); close(b);
		exits(nil);
	}
	request(a,"crash"); expect(a,1,nil,0);
	request(b,""); expect(b,0,nil,0);
	c = connectto(address);
	request(c,""); expect(c,0,nil,0);
	request(a,""); expect(a,0,nil,0); /* detects a duplicate error as well */
	if(readtext("accepted",buf,sizeof buf)!=1 || buf[0]!='x')
		sysfatal("expected one journal entry");
	memset(big,0,sizeof big);
	big[0]=15; big[1]=254;
	if(write(c,big,sizeof big)!=sizeof big) sysfatal("max frame: %r");
	memset(big,255,4094);
	expect(c,0,big,4094);
	d = connectto(address);
	if(write(d,"\377\377",2)!=2 || read(d,buf,1)>0)
		sysfatal("oversized frame was accepted");
	close(d);
	d = connectto(address);
	if(write(d,"\0\3x",3)!=3) sysfatal("partial request");
	close(d);
	d = connectto(address);
	request(d,""); expect(d,0,nil,0);
	close(d);
	print("A got one error and one journal entry; B stayed connected; C joined original listener; maximum frame passed\n");
	request(c,"block");
	do{
		driver = readtext("driver.pid",buf,sizeof buf)>0 ? atoi(buf) : 0;
		if(driver<=0) sleep(10);
	}while(driver<=0);
	stop(atoi(argv[1]),driver,atoi(argv[2]));
	close(a); close(b); close(c);
	exits(nil);
}
