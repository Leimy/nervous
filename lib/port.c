// Native lifecycle of an actor-opened external port. Only scheduler code
// reads VM terms or publishes mailbox fragments.
#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../include/nvbc.h"
#include "../include/nvvm.h"
#include "../include/nvexec.h"
#include "../include/nvproc.h"
#include "../include/nvsched.h"

int nvownerwitness = -1;

int
nvportargs(NvPort *p, NvTerm path, NvTerm args)
{
	NvTerm t;
	uvlong len;
	int i, used, argc;

	if(nvtermkind(path)!=Vbin || nvbinlen(path)==0 || nvtermkind(args)!=Vtuple)
		return -1;
	argc = nvtuplelen(args)+1;
	if(argc>NvPortargs) return -1;
	used = 0;
	for(i=0; i<argc; i++){
		t = i==0 ? path : nvtupleelem(args,i-1);
		if(nvtermkind(t)!=Vbin) return -1;
		len = nvbinlen(t);
		if(len>=sizeof(p->args)-used || memchr(nvbinbytes(t),0,len)!=nil)
			return -1;
		memmove(p->args+used,nvbinbytes(t),len);
		used += len;
		p->args[used++] = 0;
	}
	p->argc = argc;
	return 0;
}

static void
killdriver(int pid)
{
	char path[64], err[ERRMAX];
	int fd;

	if(pid<=0) return;
	snprint(path,sizeof path,"/proc/%d/ctl",pid);
	while((fd=open(path,OWRITE))<0){
		rerrstr(err,sizeof err);
		if(strcmp(err,"interrupted")!=0) return;
	}
	while(write(fd,"kill",4)<0){
		rerrstr(err,sizeof err);
		if(strcmp(err,"interrupted")!=0) break;
	}
	close(fd);
}

void
nvportcancel(NvPort *p)
{
	if(p==nil || p->joinfd<0) return;
	aswapl(&p->cancel,1);
	killdriver(agetl(&p->child));
}

/* The supervisor and driver have private fd groups. Do not pass runtime
 * descriptors, other port pipes, or join witnesses on to an executable. */
static int
prunefds(int keep1, int keep2, int keep3)
{
	Dir *dirs;
	char *end;
	int list, n, i, fd;
	list = open("/fd",OREAD);
	if(list<0) return -1;
	n = dirreadall(list,&dirs);
	close(list);
	if(n<0) return -1;
	for(i=0; i<n; i++){
		fd = strtol(dirs[i].name,&end,10);
		if(*end==0 && fd!=2 && fd!=keep1 && fd!=keep2 && fd!=keep3 && fd!=nvownerwitness)
			close(fd);
	}
	free(dirs);
	return 0;
}

static void
supervise(NvPort *p, int stream, int eventfd, int witness, long *wake)
{
	char *av[NvPortargs+1], *s, buf[512], *fields[5], why[ERRMAX];
	int i, pid, n;

	if(prunefds(stream,witness,eventfd)<0){
		strecpy(p->status,p->status+sizeof p->status,"port descriptor setup failed");
		goto done;
	}
	for(s=p->args,i=0; i<p->argc; i++){
		av[i] = s;
		s += strlen(s)+1;
	}
	av[i] = nil;
	pid = rfork(RFPROC|RFFDG|NvHelpernote);
	if(pid==0){
		notify(nil);
		close(witness);
		/* The native driver stays in the group. No private VM fd crosses exec. */
		if(nvownerwitness >= 0) close(nvownerwitness);
		if(dup(stream,0)<0 || dup(stream,1)<0) _exits("port dup");
		if(stream>1) close(stream);
		if(eventfd>=0){
			if(eventfd!=3 && dup(eventfd,3)<0) _exits("port event dup");
			if(eventfd!=3) close(eventfd);
		}
		exec(av[0],av);
		rerrstr(why,sizeof why);
		snprint(buf,sizeof buf,"exec: %s",why);
		_exits(buf);
	}
	close(stream);
	if(eventfd>=0) close(eventfd);
	if(pid<0)
		strecpy(p->status,p->status+sizeof p->status,"port fork failed");
	else{
		aswapl(&p->child,pid);
		if(agetl(&p->cancel)) killdriver(pid);
		for(;;){
			n = await(buf,sizeof buf-1);
			if(n>=0) break;
			rerrstr(why,sizeof why);
			if(strcmp(why,"interrupted")!=0) break;
		}
		aswapl(&p->child,0);
		if(n>=0) buf[n]=0;
		if(n<0 || tokenize(buf,fields,nelem(fields))!=5 || atoi(fields[0])!=pid)
			strecpy(p->status,p->status+sizeof p->status,"port wait failed");
		else
			strecpy(p->status,p->status+sizeof p->status,fields[4]);
	}
done:
	aswapl(&p->exited,1);
	semrelease(wake,1);
	_exits(nil);
}

int
nvportlaunch(NvPort *p, int stream, int eventfd, long *wake)
{
	int join[2], pid;

	if(pipe(join)<0) return -1;
	aswapl(&p->cancel,0);
	aswapl(&p->exited,0);
	pid = rfork(RFPROC|RFMEM|RFFDG|NvHelpernote|RFNOWAIT);
	if(pid==0){
		notify(nil);
		close(join[0]);
		supervise(p,stream,eventfd,join[1],wake);
	}
	close(join[1]);
	if(pid<0){
		close(join[0]);
		return -1;
	}
	p->joinfd = join[0];
	return 0;
}

void
nvportjoin(NvPort *p)
{
	char c, err[ERRMAX];

	if(p==nil || p->joinfd<0) return;
	while(read(p->joinfd,&c,1)<0){
		rerrstr(err,sizeof err);
		if(strcmp(err,"interrupted")!=0) sysfatal("port join: %s",err);
	}
	close(p->joinfd);
	p->joinfd = -1;
	aswapl(&p->exited,0);
}

// One packet stays outstanding across the write and the entire reply read.
// This lets scheduler zero drain a final reply even if wait wins the race.
int
nvportpacket(int fd, uchar *buf, int n)
{
	int written, k;

	memmove(buf+2,buf,n);
	buf[0] = n>>8;
	buf[1] = n;
	for(written=0; written<n+2; written+=k){
		k = write(fd,buf+written,n+2-written);
		if(k<=0) return -1;
	}
	k = nvportreadframe(fd,buf);
	return k==NvPortEof ? NvPortTruncated : k;
}

int
nvportreadframe(int fd, uchar *buf)
{
	uchar header[2];
	int k, n;

	k = readn(fd,header,2);
	if(k==0) return NvPortEof;
	if(k<0) return -1;
	if(k!=2) return NvPortTruncated;
	n = header[0]*256 + header[1];
	if(n>NvIomax-2) return NvPortOversize;
	k = readn(fd,buf,n);
	if(k<0) return -1;
	if(k!=n) return NvPortTruncated;
	return n;
}
