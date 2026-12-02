#include <u.h>
#include <libc.h>
#include <fcall.h>

/* A speaks raw 9P so we control exactly when its second half is sent.
 * B uses the kernel mount client on a separate TCP connection. */
static uchar msg[2048];

static int
connectto(char *address)
{
	int fd;

	fd = dial(address, nil, nil, nil);
	if(fd < 0)
		sysfatal("dial %s: %r", address);
	return fd;
}

static void
response(int fd, Fcall *t, Fcall *r)
{
	int n;

	n = read9pmsg(fd, msg, sizeof msg);
	if(n <= 0 || convM2S(msg, n, r) != n)
		sysfatal("reading response to %d: %r", t->type);
	if(r->type == Rerror)
		sysfatal("9P error: %s", r->ename);
	if(r->type != t->type+1 || r->tag != t->tag)
		sysfatal("wrong reply type %d tag %ud", r->type, r->tag);
}

static void
rpc(int fd, Fcall *t, Fcall *r)
{
	int n;

	n = convS2M(t, msg, sizeof msg);
	if(n == 0 || write(fd, msg, n) != n)
		sysfatal("writing request %d: %r", t->type);
	response(fd, t, r);
}

static int
negotiate(char *address)
{
	Fcall t, r;
	int fd;

	fd = connectto(address);
	memset(&t, 0, sizeof t);
	t.type = Tversion;
	t.tag = NOTAG;
	t.msize = sizeof msg;
	t.version = VERSION9P;
	rpc(fd, &t, &r);
	if(strcmp(r.version, VERSION9P) != 0 || r.msize != sizeof msg)
		sysfatal("unexpected version");
	return fd;
}

static void
value(char *dir, char *want)
{
	char buf[32], path[64];
	int fd, n;

	snprint(path, sizeof path, "%s/value", dir);
	fd = open(path, OREAD);
	if(fd < 0)
		sysfatal("open value: %r");
	n = read(fd, buf, sizeof buf);
	if(n != strlen(want) || memcmp(buf, want, n) != 0)
		sysfatal("expected counter value %s", want);
	close(fd);
}

static int
preparewrite(int fd, Fcall *t, uchar *frame, int size)
{
	Fcall r;
	int n;

	memset(t, 0, sizeof *t);
	t->type = Tattach;
	t->tag = 1;
	t->fid = 1;
	t->afid = NOFID;
	t->uname = getuser();
	t->aname = "";
	rpc(fd, t, &r);
	t->type = Twalk;
	t->tag++;
	t->newfid = 2;
	t->nwname = 1;
	t->wname[0] = "ctl";
	rpc(fd, t, &r);
	if(r.nwqid != 1)
		sysfatal("walk ctl");
	t->type = Topen;
	t->tag++;
	t->fid = 2;
	t->mode = OWRITE;
	rpc(fd, t, &r);
	t->type = Twrite;
	t->tag++;
	t->offset = 0;
	t->data = "add 10\n";
	t->count = strlen(t->data);
	n = convS2M(t, frame, size);
	if(n < 8)
		sysfatal("encode Twrite");
	return n;
}

static void
increment(char *dir)
{
	char path[64];
	int ctl;

	snprint(path, sizeof path, "%s/ctl", dir);
	ctl = open(path, OWRITE);
	if(ctl < 0 || write(ctl, "add 1\n", 6) != 6)
		sysfatal("write ctl: %r");
	close(ctl);
}

static void
isolation(char *address)
{
	Fcall t, r;
	uchar frame[128];
	int a, b, c, n, half, i;

	a = negotiate(address);
	n = preparewrite(a, &t, frame, sizeof frame);
	half = n/2;
	if(half < 4 || write(a, frame, half) != half)
		sysfatal("first half: %r");

	b = connectto(address);
	if(mount(b, -1, "mnt", MREPL, "") < 0)
		sysfatal("mount B while A is stalled: %r");
	/* mount consumes the connected fd on success. */
	value("mnt", "0\n");
	increment("mnt");
	value("mnt", "1\n");
	print("B mounted, read 0, wrote add 1 and read 1 while A held %d/%d bytes of Twrite\n", half, n);

	if(write(a, frame+half, n-half) != n-half)
		sysfatal("second half: %r");
	response(a, &t, &r);
	if(r.count != t.count)
		sysfatal("short Rwrite");
	value("mnt", "11\n");
	/* A bad length ends only A. Cycle more sessions than the slot limit
	 * while B remains mounted, including EOF partway through a header. */
	if(write(a, "\1\0\0\0", 4) != 4 || read(a, frame, 1) > 0)
		sysfatal("malformed frame did not close A");
	close(a);
	for(i=0; i<6; i++){
		c = negotiate(address);
		if(write(c, "\7\0", 2) != 2)
			sysfatal("partial header: %r");
		close(c);
	}
	value("mnt", "11\n");
	if(unmount(nil, "mnt") < 0)
		sysfatal("unmount B: %r");
	print("B read 11 after A finished add 10, and stayed mounted across A's disconnect and six replacement sessions\n");
}

static long
elapsed(uvlong start, uvlong hz)
{
	uvlong now;

	now = fastticks(nil);
	if(now == ~(uvlong)0 || now < start)
		sysfatal("frame clock: %r");
	return (now-start)*1000/hz;
}

/* The runner creates bound in a fresh directory for this local listener. */
static void
localaddress(char *address, int size)
{
	char bound[128];
	int b, n;

	b = open("bound", OREAD);
	if(b < 0)
		sysfatal("open bound: %r");
	n = read(b, bound, sizeof bound-1);
	close(b);
	if(n <= 0 || n >= sizeof bound-1)
		sysfatal("bound address: %r");
	while(n > 0 && (bound[n-1] == '\n' || bound[n-1] == '\r'))
		n--;
	bound[n] = 0;
	snprint(address, size, "tcp!%s", bound);
}

static void
deadline(char *address)
{
	Fcall t;
	Waitmsg *w;
	uvlong hz, start;
	uchar frame[128], ch;
	int fd[4], i, n, half, b, child;
	long mounted, closed;

	for(i=0; i<nelem(fd); i++){
		fd[i] = negotiate(address);
		n = preparewrite(fd[i], &t, frame, sizeof frame);
	}
	half = n/2;
	start = fastticks(&hz);
	if(hz == 0 || start == ~(uvlong)0)
		sysfatal("start frame clock: %r");
	for(i=0; i<nelem(fd); i++)
		if(write(fd[i], frame, 2) != 2)
			sysfatal("partial header %d: %r", i);

	/* Cross the header/body boundary late. All four stop at exactly
	 * half a Twrite. The parent keeps every client descriptor open. */
	child = fork();
	if(child < 0)
		sysfatal("fork: %r");
	if(child == 0){
		sleep(1250);
		for(i=0; i<nelem(fd); i++)
			if(write(fd[i], frame+2, half-2) != half-2)
				sysfatal("partial Twrite %d: %r", i);
		exits(nil);
	}
	b = connectto(address);
	if(mount(b, -1, "mnt", MREPL, "") < 0)
		sysfatal("mount fifth client: %r");
	mounted = elapsed(start, hz);
	for(i=0; i<nelem(fd); i++){
		if(read(fd[i], &ch, 1) > 0)
			sysfatal("reply to partial Twrite %d", i);
		close(fd[i]);
	}
	closed = elapsed(start, hz);
	w = wait();
	if(w == nil || w->pid != child || w->msg[0] != 0)
		sysfatal("failed to deliver the four half frames");
	free(w);
	/* Default 2000 ms. A timer reset on progress would expire at
	 * 3250 ms or later. Allow time for mount and socket teardown. */
	if(mounted < 1850 || closed >= 3100)
		sysfatal("expected whole-frame expiry: mount %ld ms, last close %ld ms", mounted, closed);
	value("mnt", "0\n");
	increment("mnt");
	value("mnt", "1\n");
	sleep(2250);
	value("mnt", "1\n");
	if(unmount(nil, "mnt") < 0)
		sysfatal("unmount fifth client: %r");
	print("four clients stalled at %d/%d bytes; fifth mounted at %ld ms, four sockets closed by %ld ms; counter 0 -> 1, still readable after idle\n", half, n, mounted, closed);
}

static void
mountat(char *address, char *dir)
{
	if(mount(connectto(address), -1, dir, MREPL, "") < 0)
		sysfatal("mount %s: %r", dir);
}

static char *holders[] = {"one", "two", "three", "four"};

static void
holdmounts(char *address)
{
	int fd, i;

	for(i=0; i<nelem(holders); i++){
		fd = create(holders[i], OREAD, DMDIR|0700);
		if(fd < 0)
			sysfatal("mkdir %s: %r", holders[i]);
		close(fd);
		mountat(address, holders[i]);
		value(holders[i], "0\n");
	}
}

static void
admission(char *address)
{
	char why[ERRMAX];
	uvlong start, hz;
	int fd, i;
	long ms;

	holdmounts(address);
	start = fastticks(&hz);
	if(hz == 0 || start == ~(uvlong)0)
		sysfatal("start admission clock: %r");
	fd = connectto(address);
	if(mount(fd, -1, "mnt", MREPL, "") >= 0)
		sysfatal("fifth mount bypassed four idle sessions");
	rerrstr(why, sizeof why);
	ms = elapsed(start, hz);
	close(fd);
	if(ms < 2800 || ms > 4200)
		sysfatal("admission refusal at %ld ms: %s", ms, why);

	increment(holders[0]);
	for(i=0; i<nelem(holders); i++)
		value(holders[i], "1\n");
	if(unmount(nil, holders[3]) < 0)
		sysfatal("release slot: %r");
	mountat(address, "mnt");
	increment("mnt");
	for(i=0; i<3; i++)
		value(holders[i], "2\n");
	value("mnt", "2\n");
	print("fifth mount refused at %ld ms (%s); all four idle mounts read 1; after one unmount the retry wrote 2\n", ms, why);
}

/* Dial the fifth first to fix its place in the accept order. Its child
 * performs the real kernel mount while the parent probes overload. */
static void
overflow(char *address)
{
	int fifth, fd, child, i;
	Waitmsg *w;
	uvlong start, hz;
	long refused[2], released;
	char why[2][ERRMAX];

	holdmounts(address);
	fd = create("extra", OREAD, DMDIR|0700);
	if(fd < 0)
		sysfatal("mkdir extra: %r");
	close(fd);
	start = fastticks(&hz);
	if(hz == 0 || start == ~(uvlong)0)
		sysfatal("overflow clock: %r");
	fifth = connectto(address);
	child = fork();
	if(child < 0)
		sysfatal("fork fifth mount: %r");
	if(child == 0){
		if(mount(fifth, -1, "mnt", MREPL, "") < 0)
			sysfatal("fifth mount: %r");
		exits(nil);
	}
	close(fifth);
	for(i=0; i<nelem(refused); i++){
		fd = connectto(address);
		if(mount(fd, -1, "extra", MREPL, "") >= 0)
			sysfatal("overflow client %d mounted", i+6);
		rerrstr(why[i], sizeof why[i]);
		close(fd);
		refused[i] = elapsed(start, hz);
		if((strstr(why[i], "EOF") == nil && strstr(why[i], "hungup") == nil) || refused[i] > 1000)
			sysfatal("overflow client %d: %s at %ld ms", i+6, why[i], refused[i]);
	}
	if(access("mnt/value", AEXIST) == 0)
		sysfatal("fifth mounted before a slot was released");
	for(i=0; i<nelem(holders); i++)
		value(holders[i], "0\n");
	released = elapsed(start, hz);
	if(unmount(nil, holders[3]) < 0)
		sysfatal("release fourth mount: %r");
	w = wait();
	if(w == nil || w->pid != child || w->msg[0] != 0)
		sysfatal("queued fifth mount failed: %s", w == nil ? "no status" : w->msg);
	free(w);
	released = elapsed(start, hz) - released;
	if(released > 1000)
		sysfatal("fifth mount took %ld ms after release", released);
	value("mnt", "0\n");
	increment("mnt");
	for(i=0; i<3; i++)
		value(holders[i], "1\n");
	print("sixth and seventh mounts refused by %ld/%ld ms (%s; %s); fifth mounted %ld ms after release and updated the shared counter\n", refused[0], refused[1], why[0], why[1], released);
}

/* Use the same stock commands as the rc example. aux/dial execs mount
 * with the connected socket on fd 0. Both share the outer alarm. */
static void
timedmount(char *address, char *dir, char *seconds)
{
	execl("/bin/alarm", "alarm", seconds, "/bin/aux/dial", address,
		"/bin/mount", "-n", "/fd/0", dir, nil);
	sysfatal("exec alarm: %r");
}

static void
backlog(char *address)
{
	char *extra[] = {"five", "six", "seven"};
	int pid[nelem(extra)], go[2], ready[2];
	int i, j, fd, expired;
	char ch, path[64], seconds[24], *reason;
	uvlong start, hz;
	long ms;
	Waitmsg *w;

	holdmounts(address);
	if(pipe(go) < 0 || pipe(ready) < 0)
		sysfatal("barrier pipes: %r");
	for(i=0; i<nelem(extra); i++){
		fd = create(extra[i], OREAD, DMDIR|0700);
		if(fd < 0)
			sysfatal("mkdir %s: %r", extra[i]);
		close(fd);
		pid[i] = fork();
		if(pid[i] < 0)
			sysfatal("fork: %r");
		if(pid[i] == 0){
			close(ready[0]);
			close(go[1]);
			if(write(ready[1], "r", 1) != 1 || read(go[0], &ch, 1) != 1)
				sysfatal("start barrier: %r");
			close(ready[1]);
			close(go[0]);
			timedmount(address, extra[i], "1.5");
		}
	}
	close(ready[1]);
	close(go[0]);
	for(i=0; i<nelem(extra); i++)
		if(read(ready[0], &ch, 1) != 1)
			sysfatal("wait for clients: %r");
	close(ready[0]);
	start = fastticks(&hz);
	if(hz == 0 || start == ~(uvlong)0)
		sysfatal("backlog clock: %r");
	for(i=0; i<nelem(extra); i++)
		if(write(go[1], "g", 1) != 1)
			sysfatal("release clients: %r");
	close(go[1]);
	expired = 0;
	for(i=0; i<nelem(extra); i++){
		w = wait();
		if(w == nil)
			sysfatal("wait for mount: %r");
		ms = elapsed(start, hz);
		for(j=0; j<nelem(pid) && pid[j] != w->pid; j++)
			;
		if(j == nelem(pid))
			sysfatal("unexpected mount child %d", w->pid);
		print("concurrent mount %s returned at %ld ms: %s\n", extra[j], ms, w->msg);
		reason = strrchr(w->msg, ' ');
		reason = reason == nil ? w->msg : reason + 1;
		if(strcmp(reason, "alarm") == 0 && ms >= 1350 && ms <= 2400)
			expired++;
		else if(strcmp(reason, "mount") != 0 || ms > 1000)
			sysfatal("unexpected overflow outcome for %s", extra[j]);
		free(w);
	}
	if(expired != 1)
		sysfatal("expected one waiting client, got %d", expired);
	increment(holders[0]);
	for(i=0; i<nelem(holders); i++)
		value(holders[i], "1\n");
	if(unmount(nil, holders[3]) < 0)
		sysfatal("release idle mount: %r");

	/* unmount can return before the listener sees the holder's down.
	 * Retry a transport refusal on a fresh socket within one outer budget. */
	start = fastticks(&hz);
	if(start == ~(uvlong)0 || hz == 0)
		sysfatal("retry clock: %r");
	for(;;){
		ms = 1500 - elapsed(start, hz);
		if(ms <= 0)
			sysfatal("no slot for retry within 1500 ms");
		snprint(seconds, sizeof seconds, "%ld.%.3ld", ms/1000, ms%1000);
		i = fork();
		if(i < 0)
			sysfatal("fork retry: %r");
		if(i == 0)
			timedmount(address, "mnt", seconds);
		w = wait();
		if(w == nil || w->pid != i)
			sysfatal("no retry status");
		if(w->msg[0] == 0){
			free(w);
			break;
		}
		reason = strrchr(w->msg, ' ');
		if(reason == nil || strcmp(reason+1, "mount") != 0)
			sysfatal("retry mount: %s", w->msg);
		free(w);
		sleep(20);
	}
	increment("mnt");
	value("mnt", "2\n");
	for(i=0; i<3; i++)
		value(holders[i], "2\n");
	for(i=0; i<nelem(extra); i++){
		snprint(path, sizeof path, "%s/value", extra[i]);
		if(access(path, AEXIST) == 0)
			sysfatal("timed-out mount appeared at %s", extra[i]);
	}
	print("four idle mounts read 1; fresh bounded retry wrote 2; all abandoned mount points stayed empty\n");
}

void
main(int argc, char **argv)
{
	char address[160];

	if(argc != 2)
		sysfatal("usage: ninepsessions tcp!host!port | deadline | admission | backlog | overflow");
	alarm(20000);
	if(rfork(RFNAMEG) < 0)
		sysfatal("private namespace: %r");
	if(strcmp(argv[1], "deadline") == 0 || strcmp(argv[1], "admission") == 0 ||
	   strcmp(argv[1], "backlog") == 0 || strcmp(argv[1], "overflow") == 0){
		localaddress(address, sizeof address);
		if(strcmp(argv[1], "deadline") == 0)
			deadline(address);
		else if(strcmp(argv[1], "overflow") == 0)
			overflow(address);
		else if(strcmp(argv[1], "backlog") == 0)
			backlog(address);
		else
			admission(address);
	}else
		isolation(argv[1]);
	exits(nil);
}
