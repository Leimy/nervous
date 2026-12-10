/* Service ownership on 9front. The launcher alone owns one end of lease.
 * The VM is the leader of a new note group. Its watcher is outside both
 * groups. No VM child can inherit the launcher's endpoint. */
#include <u.h>
#include <libc.h>

static int notefd = -1;
static int pending;

static int
forward(void*, char *s)
{
	if(strcmp(s, "interrupt") != 0) return 0;
	pending = 1;
	if(notefd >= 0) write(notefd, "interrupt", 9);
	return 1;
}

static int
interrupted(void)
{
	char e[ERRMAX];
	rerrstr(e, sizeof e);
	return strcmp(e, "interrupted") == 0;
}

static int
getbyte(int fd, char *b)
{
	int n;
	do n = read(fd, b, 1); while(n < 0 && interrupted());
	return n;
}

/* Neither the launcher nor the watcher may keep a service pipe, journal
 * lock, mount or listener open. Each already has a private fd table. */
static int
keep(int a, int b, int c, int d)
{
	Dir *ds;
	char *end;
	int i, n, fd, list;

	list = open("#d", OREAD);
	if(list < 0) return -1;
	n = dirreadall(list, &ds);
	close(list);
	if(n < 0) return -1;
	for(i=0; i<n; i++){
		fd = strtol(ds[i].name, &end, 10);
		if(*end == 0 && fd != a && fd != b && fd != c && fd != d) close(fd);
	}
	free(ds);
	return 0;
}

static int
member(int pid, int group)
{
	char path[64], buf[32];
	int fd, n;

	snprint(path, sizeof path, "#p/%d/noteid", pid);
	fd = open(path, OREAD);
	if(fd < 0) return 0;
	n = read(fd, buf, sizeof buf-1);
	close(fd);
	if(n <= 0) return 0;
	buf[n] = 0;
	return atoi(buf) == group;
}

/* The note wakes group members promptly. A driver may catch it, and a
 * child forked during delivery starts with an empty note queue. Confirm
 * teardown using kernel control channels pinned to the enumerated PIDs.
 * Never select by process name, inherited fd or the invoking shell's group. */
static int
sweep(int group)
{
	Dir *ds;
	char path[64];
	int list, i, n, pid, ctl, seen;

	list = open("#p", OREAD);
	if(list < 0) return -1;
	n = dirreadall(list, &ds);
	close(list);
	if(n < 0) return -1;
	seen = 0;
	for(i=0; i<n; i++){
		pid = atoi(ds[i].name);
		if(pid <= 0 || !member(pid,group)) continue;
		seen++;
		snprint(path,sizeof path,"#p/%d/ctl",pid);
		ctl = open(path,OWRITE);
		if(ctl >= 0){
			if(member(pid,group)) write(ctl,"kill",4);
			close(ctl);
		}
	}
	free(ds);
	return seen;
}

static int
tick(void*, char *msg)
{
	return strcmp(msg,"alarm")==0;
}

static void
watch(int owner, int lease, int pg, int ready, int witness)
{
	char c;
	int ack, n, ctl;
	char path[64];

	/* Fail before the VM starts if this identity cannot control its group. */
	procsetname("service watcher %d", owner);
	snprint(path,sizeof path,"#p/%d/ctl",owner);
	ctl = open(path,OWRITE);
	if(ctl < 0 || !member(owner,owner)) _exits("service guard permissions");
	close(ctl);

	if(atnotify(tick,1)==0 || keep(lease, pg, ready, witness) < 0 || write(ready,"r",1) != 1)
		_exits("guard setup");
	close(ready);
	/* Command after wait(), or EOF when the launcher is killed. */
	ack = getbyte(lease, &c)==1;
	write(pg, "kill", 4);
	/* Every VM-side process capable of spawning runtime helpers inherits
	 * the witness. Processes in a partially completed rfork can elude a
	 * /proc census. EOF closes that birth race. The port supervisor holds
	 * its copy across the driver's fork, but the driver closes it before
	 * exec. A final sweep also covers those external group members. */
	for(;;){
		if(sweep(owner)!=0){ sleep(10); continue; }
		alarm(50);
		n = read(witness,&c,1);
		alarm(0);
		if(n==0) break;
	}
	while(sweep(owner)!=0) sleep(10);
	if(ack) write(lease,"d",1);
	_exits(nil);
}

/* Keep private lifetime fds out of stdin, stdout and stderr even when
 * the invoking rc has closed one or more of them. */
static int
highfd(int fd)
{
	int next;
	if(fd < 0 || fd > 2) return fd;
	next = highfd(dup(fd,-1));
	close(fd);
	return next;
}

int
nvguardstart(void)
{
	Waitmsg *w;
	int lease[2], ready[2], members[2], root, child, pg;
	char path[64], c;

	if(pipe(lease)<0 || atnotify(forward,1)==0) sysfatal("service guard setup: %r");
	root = rfork(RFPROC|RFFDG|RFNOTEG);
	if(root<0) sysfatal("service guard fork: %r");
	if(root==0){
		close(lease[0]);
		atnotify(forward,0);
		root = getpid();
		snprint(path,sizeof path,"#p/%d/notepg",root);
		pg = open(path,OWRITE);
		if(pg<0 || pipe(ready)<0 || pipe(members)<0 || (members[1]=highfd(members[1]))<0) sysfatal("service guard group: %r");
		child = rfork(RFPROC|RFFDG|RFNOTEG|RFNOWAIT);
		if(child<0) sysfatal("service guard watcher: %r");
		if(child==0){
			close(ready[0]);
			close(members[1]);
			watch(root,lease[1],pg,ready[1],members[0]);
		}
		close(members[0]);
		close(pg);
		close(lease[1]);
		close(ready[1]);
		if(getbyte(ready[0],&c)!=1 || c!='r') sysfatal("service guard not ready");
		close(ready[0]);
		return members[1];
	}
	procsetname("service launcher %d",root);
	close(lease[1]);
	snprint(path,sizeof path,"#p/%d/note",root);
	notefd = open(path,OWRITE);
	if(pending && notefd>=0) write(notefd,"interrupt",9);
	if(keep(lease[0], notefd, -1, -1)<0) sysfatal("service guard descriptors: %r");
	do w=wait(); while(w==nil && interrupted());
	/* An exit before watcher setup cannot have produced VM helpers. */
	if(w==nil || w->pid!=root) _exits("service guard wait");
	if(write(lease[0],"x",1)!=1 || getbyte(lease[0],&c)!=1 || c!='d')
		_exits("service guard incomplete");
	_exits(w->msg);
}
