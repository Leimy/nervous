#include <u.h>
#include <libc.h>

typedef struct Member Member;
struct Member { int pid, parent; };
static Member members[128];

static int
number(int pid, char *key)
{
	char path[80], buf[64];
	int fd,n;
	snprint(path,sizeof path,"/proc/%d/%s",pid,key);
	fd=open(path,OREAD);
	if(fd<0) return -1;
	n=read(fd,buf,sizeof buf-1);
	close(fd);
	if(n<=0) return -1;
	buf[n]=0;
	return atoi(buf);
}

static int
snapshot(int root)
{
	Dir *ds;
	int fd,n,i,p,parent,k;
	fd=open("/proc",OREAD);
	if(fd<0) sysfatal("proc: %r");
	n=dirreadall(fd,&ds);
	close(fd);
	if(n<0) sysfatal("read proc: %r");
	k=0;
	for(i=0;i<n;i++){
		p=atoi(ds[i].name);
		if(p<=0 || number(p,"noteid")!=root) continue;
		parent=number(p,"ppid");
		if(parent<0) continue;
		if(k==nelem(members)) sysfatal("unexpected process count");
		members[k].pid=p;
		members[k++].parent=parent;
	}
	free(ds);
	return k;
}

void
main(void)
{
	char path[80];
	int root,fd,n,i,j,collector,sender,concurrent,tries;
	Waitmsg *w;
	root=rfork(RFPROC|RFFDG|RFNOTEG);
	if(root<0) sysfatal("fork: %r");
	if(root==0){
		fd=create("program.log",OWRITE,0660);
		if(fd<0) sysfatal("log: %r");
		dup(fd,1); dup(fd,2); close(fd);
		execl("./nervous","nervous","-s","-p","4","-o","4096","-r","del.nv","main",nil);
		sysfatal("exec: %r");
	}
	if(number(root,"noteid")!=root || number(getpid(),"noteid")==root) sysfatal("missing private note group");
	snprint(path,sizeof path,"/proc/%d/notepg",root);
	fd=open(path,OWRITE);
	if(fd<0) sysfatal("%s: %r",path);
	collector=sender=concurrent=0;
	for(tries=0;tries<30000;tries++){
		n=snapshot(root);
		if(n>=5){
			/* Scheduler 0 forks all three peers before it dispatches
			 * the sole initial root. Every later group PID is a GC child. */
			for(i=0;i<n;i++){
				int older=0;
				for(j=0;j<n;j++) if(members[j].pid<members[i].pid) older++;
				if(older>=4 && number(members[i].pid,"noteid")==root){
					collector=members[i].pid;
					sender=members[i].parent;
					break;
				}
			}
			if(collector) {concurrent=1; break;}
		}
	}
	if(write(fd,"interrupt",9)!=9) sysfatal("DEL: %r");
	close(fd);
	print("interrupt to %s, group %d, %d observed members\n",path,root,n);
	for(i=0;i<n;i++) print("before pid %d parent %d\n",members[i].pid,members[i].parent);
	print("collector %d observed under scheduler %d immediately before interrupt\n",collector,sender);
	for(i=0;i<500 && number(root,"noteid")==root;i++) sleep(10);
	if(number(root,"noteid")==root) sysfatal("root remains after interrupt");
	w=wait();
	if(w==nil || w->pid!=root) sysfatal("missing root wait status");
	print("root wait status: %s\n",w->msg);
	for(i=0;i<2;i++){
		if(i) sleep(1000);
		n=snapshot(root);
		print("after scan %d: %d group members\n",i+1,n);
		for(j=0;j<n;j++) print("survivor %d parent %d\n",members[j].pid,members[j].parent);
		if(n) sysfatal("surviving process");
	}
	if(!concurrent || strstr(w->msg,"run")==nil) sysfatal("invalid interruption evidence");
	exits(nil);
}

