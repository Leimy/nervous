#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../include/nvbc.h"
#include "../include/nvvm.h"
#include "../include/nvexec.h"
#include "../include/nvproc.h"
#include "../include/nvsched.h"

/* Both bintime layouts expose the tick counter and its frequency.
 * Older kernels lack the fourth field read by libc uptime(). */
static vlong
clockns(void)
{
	uvlong ticks, hz, rem, fraction;

	ticks = fastticks(&hz);
	if(hz == 0 || ticks == ~(uvlong)0)
		sysfatal("cannot read scheduler clock: %r");
	rem = ticks % hz;
	if(rem <= ~(uvlong)0 / 1000000000ULL)
		fraction = rem * 1000000000ULL / hz;
	else
		fraction = (uvlong)((double)rem / (double)hz * 1000000000.0);
	return (ticks/hz) * 1000000000ULL + fraction;
}

/*
 * Sharding, first slice. A local operation takes ONLY its owner's QLock.
 * Structural operations take the machine gate followed by ALL
 * shards, ascending, and release in reverse. Never upgrade a held shard:
 * release it before requesting the machine gate. No lock across execution,
 * collection, rfork, blocking semaphore waits or I/O.
 *
 * Directory growth/reuse, owner changes and machine-wide fields are written
 * only behind the all-shard gate. Thus ANY held shard stabilizes the chunk
 * directory, nslot/nlive and ownership; it does NOT authorize reading another
 * owner's mutable state/exec. Table walks must test owner BEFORE those reads.
 * An on-CPU process cannot migrate/reap, so its exec survives callback gaps.
 * A remote send releases its discovery shard before locking the destination.
 */
static void
lockrt(NvScheduler *s, NvSched *sc)
{
	uvlong start;
	int i;

	if(!s->locking)
		return;
	start = sc != nil && sc->profile ? clockns() : 0;
	qlock(&s->lock);
	if(s->sharded)
		for(i = 0; i < s->nsched; i++)
			qlock(&s->sched[i]->lock);
	if(sc != nil){
		sc->lockacq++;
		sc->globalacq++;
		if(sc->profile){
			start = clockns()-start;
			sc->lockwaitns += start;
			sc->globalwaitns += start;
		}
	}
}

static void
unlockrt(NvScheduler *s)
{
	int i;

	if(!s->locking)
		return;
	if(s->sharded)
		for(i = s->nsched-1; i >= 0; i--)
			qunlock(&s->sched[i]->lock);
	qunlock(&s->lock);
}

static void
lockshard(NvSched *sc, NvSched *dest)
{
	uvlong start;

	start = sc->profile ? clockns() : 0;
	qlock(&dest->lock);
	sc->lockacq++;
	sc->localacq++;
	if(sc->profile){
		start = clockns()-start;
		sc->lockwaitns += start;
		sc->localwaitns += start;
	}
}

static void
locklocal(NvScheduler *s, NvSched *sc)
{
	if(!s->locking)
		return;
	if(!s->sharded){
		lockrt(s, sc);
		return;
	}
	lockshard(sc, sc);
}

static void
unlocklocal(NvScheduler *s, NvSched *sc)
{
	if(!s->locking)
		return;
	if(s->sharded)
		qunlock(&sc->lock);
	else
		unlockrt(s);
}

/* D065/D087: e->sched is valid only during this exec's quantum. */
static int
currentpid(NvExec *e, NvTerm *pid, char *err, int nerr)
{
	NvSched *sc;

	sc = e->sched;
	if(sc == nil || !sc->currentvalid){ snprint(err,nerr,"bad_process_context"); return -1; }
	*pid = nvpid(sc->currentslot, sc->currentgeneration);
	return 0;
}

/* The destination shard serializes a wake with its idle commit. Clears
 * on different shards may race, so claim only the destination's bit. */
static int
clearidle(NvScheduler *s, int owner)
{
	uvlong bit, mask;

	bit = 1ULL<<owner;
	for(;;){
		mask = agetv(&s->idlemask);
		if((mask & bit) == 0)
			return 0;
		if(acasv(&s->idlemask, mask, mask & ~bit))
			return 1;
	}
}

static void
wakehook(void *aux, int from, int owner)
{
	NvScheduler *s;

	s = aux;
	if(from == owner)
		return;
	if(from >= 0)
		s->sched[from]->remoteenq++;
	if(clearidle(s, owner)){
		semrelease(s->sched[owner]->sem, 1);
		if(from >= 0)
			s->sched[from]->wakessent++;
	}
}

static int
hostself(NvExec *e, NvTerm *value, char *err, int nerr)
{
	return currentpid(e, value, err, nerr);
}

static int
hostref(NvExec *e, NvTerm *value, char *err, int nerr)
{
	NvScheduler *s;
	int rc;

	s = e->host->aux;
	lockrt(s, e->sched);
	rc = nvprocref(&s->runtime, &e->heap, value, err, nerr);
	unlockrt(s);
	return rc;
}

/* D109: only the current actor can arm or clear its execution limit.
 * The token counter is stable across copying GC and scheduler migration. */
static int
hostarmdeadline(NvExec *e, NvTerm duration, NvTerm *key, char *err, int nerr)
{
	NvScheduler *s;
	NvProcess *p;
	NvTerm pid;
	uvlong now;
	vlong ns;
	int rc;

	s = e->host->aux;
	if(currentpid(e, &pid, err, nerr) < 0)
		return -1;
	if(nvtermkind(duration) != Vint || (ns = nvtermint(duration)) <= 0 ||
	   ns > s->runtime.limits.maxduration){
		snprint(err, nerr, "bad_timeout");
		return -1;
	}
	lockrt(s, e->sched);
	p = nvprocat(&s->runtime, nvpidslot(pid));
	now = s->clock.now(s->clock.aux);
	rc = -1;
	if(p->cutoff != 0)
		snprint(err, nerr, "bad_state");
	else if(now + (uvlong)ns < now)
		snprint(err, nerr, "bad_timeout");
	else if(nvprocref(&s->runtime, &e->heap, key, err, nerr) == 0){
		p->cutoff = now + ns;
		p->cutoffkey = nvrefcounter(*key);
		rc = 0;
	}
	unlockrt(s);
	return rc;
}

static int
hostcleardeadline(NvExec *e, NvTerm key, char *err, int nerr)
{
	NvScheduler *s;
	NvProcess *p;
	NvTerm pid;
	int rc;

	s = e->host->aux;
	if(currentpid(e, &pid, err, nerr) < 0)
		return -1;
	if(nvtermkind(key) != Vref){
		snprint(err, nerr, "bad_argument");
		return -1;
	}
	locklocal(s, e->sched);
	p = nvprocat(&s->runtime, nvpidslot(pid));
	rc = 0;
	if(p->cutoff != 0 && s->clock.now(s->clock.aux) >= p->cutoff){
		snprint(err, nerr, "deadline_exceeded");
		rc = -1;
	}else if(p->cutoff != 0 && nvrefincarnation(key) == s->runtime.incarnation &&
	         nvrefcounter(key) == p->cutoffkey){
		p->cutoff = p->cutoffkey = 0;
		rc = 1;
	}
	unlocklocal(s, e->sched);
	return rc;
}

static int
hostmonitor(NvExec *e, NvTerm target, NvTerm *ref, char *err, int nerr)
{
	NvScheduler *s;
	NvTerm watcher;
	int rc;

	if(currentpid(e, &watcher, err, nerr) < 0)
		return -1;
	s = e->host->aux;
	lockrt(s, e->sched);
	rc = nvprocmonitor(&s->runtime, watcher, target, &e->heap, ref, err, nerr);
	unlockrt(s);
	return rc;
}

static int
hostdemonitor(NvExec *e, NvTerm ref, char *err, int nerr)
{
	NvScheduler *s;
	NvTerm watcher;
	int rc;

	if(currentpid(e, &watcher, err, nerr) < 0)
		return -1;
	s = e->host->aux;
	lockrt(s, e->sched);
	rc = nvprocdemonitor(&s->runtime, watcher, ref, err, nerr);
	unlockrt(s);
	return rc;
}

enum { DevInput, DevOutput, DevFiles, DevHandle, DevDuplex, DevPorts, DevPort, DevEvent };
enum { IoRead, IoWrite, IoOpen, IoClose, IoCreate, IoPacket, IoEvent, IoRewind };

#ifndef NVDARWIN
/* A write to a closed Plan 9 pipe also posts this note to the writer.
 * Let the syscall return its error so the scheduler can publish it. */
static void
writenote(void*, char *msg)
{
	static char why[] = "sys: write on closed pipe";
	int n = sizeof why-1;

	noted(strncmp(msg,why,n)==0 && (msg[n]==0 || msg[n]==' ') ? NCONT : NDFLT);
}

/* The helper issues one host syscall, writes its private result slot and
 * signals scheduler zero. It never holds a VM lock or allocates. Only the
 * helper has the join pipe's write end; EOF acknowledges fd-group teardown. */
static int
starthelper(NvScheduler *s, NvDevice *dev, int exclude, int exclude2, char *err, int nerr)
{
	int p[2], pid, fd;
	char path[64], c, why[ERRMAX];

	fd = dev->fd;
	if(pipe(p)<0)
		goto bad;
	pid = rfork(RFPROC|RFMEM|RFFDG|NvHelpernote|RFNOWAIT);
	if(pid == 0){
		close(p[0]);
		if(exclude>=0) close(exclude);
		if(exclude2>=0) close(exclude2);
		notify(writenote);
		for(;;){
			while(semacquire(&dev->requestsem,1)<0)
				;
			switch(dev->op){
			case IoEvent:
				dev->transferred = nvportreadframe(fd,dev->bytes);
				break;
			case IoPacket:
				dev->transferred = nvportpacket(fd,dev->bytes,dev->count);
				break;
			case IoOpen:
				fd = open((char*)dev->bytes,dev->mode);
				dev->transferred = fd;
				break;
			case IoCreate:
				fd = create((char*)dev->bytes,ORDWR,0666);
				dev->transferred = fd;
				break;
			case IoClose:
				dev->transferred = close(fd);
				fd = -1;
				break;
			case IoRewind:
				dev->transferred = seek(fd,0,0) < 0 ? -1 : 0;
				break;
			case IoWrite:
				dev->transferred = write(fd,dev->bytes,dev->count);
				break;
			case IoRead:
				dev->transferred = read(fd,dev->bytes,dev->count);
				break;
			}
			aswapl(&dev->ready,1);
			semrelease(s->sched[0]->sem,1);
		}
	}
	close(p[1]);
	if(pid < 0){
		close(p[0]);
		goto bad;
	}
	snprint(path,sizeof path,"/proc/%d/ctl",pid);
	dev->ctl = open(path,OWRITE|OCEXEC);
	if(dev->ctl < 0){
		postnote(PNPROC,pid,"kill");
		while(read(p[0],&c,1)<0){
			rerrstr(why,sizeof why);
			if(strcmp(why,"interrupted")!=0) break;
		}
		close(p[0]);
		goto bad;
	}
	dev->joinfd = p[0];
	dev->helperpid = pid;
	return 0;
bad:
	snprint(err,nerr,"io_error");
	return -1;
}

#else
static int
starthelper(NvScheduler *s, NvDevice *dev, int exclude, int exclude2, char *err, int nerr)
{
	if(dev->kind == DevInput && dev->op == IoRead)
		return 0;
	snprint(err, nerr, "unsupported device");
	return -1;
}
#endif

static void
stophelper(NvDevice *dev)
{
	char err[ERRMAX];

	if(dev->ctl >= 0){
		while(write(dev->ctl,"kill",4)<0){
			rerrstr(err,sizeof err);
			if(strcmp(err,"interrupted")!=0)
				break;
		}
		close(dev->ctl);
		dev->ctl = -1;
	}
}

static void
joinhelper(NvDevice *dev)
{
	char c, err[ERRMAX];

	if(dev->joinfd >= 0){
		while(read(dev->joinfd,&c,1)<0){
			rerrstr(err,sizeof err);
			if(strcmp(err,"interrupted")!=0)
				break;
		}
		close(dev->joinfd);
		dev->joinfd = -1;
	}
}

static int
parkdevice(NvScheduler *s, NvDevice *dev, char *err, int nerr)
{
	if(nvprocspawn(&s->runtime,&dev->pid,err,nerr)<0)
		return -1;
	if(nvprocdispatch(&s->runtime,dev->pid,err,nerr)<0 ||
	   nvprocwait(&s->runtime,dev->pid,err,nerr)<0 || nvprocoffcpu(&s->runtime,dev->pid)!=0){
		nvprocexit(&s->runtime,dev->pid);
		dev->pid = NvNil;
		return -1;
	}
	return 0;
}

/* Called while quiescent, before root spawn. The bare process slot is
 * always parked: hostsend handles protocol messages under the machine gate. */
static int
adddevice(NvScheduler *s, int kind, int fd, NvTerm *pid, char *err, int nerr)
{
	NvDevice *dev;
	char *tags[] = {"read","ok","error","eof","close","closed","io_busy","write","open","create","rdwr","not_owner","rewind"};
	char *porttags[] = {"open_port","open_events","next_event","port_event","port_exit","packet","too_large","truncated"};
	int i;

	if(s->ndevice == nelem(s->devices) || s->rootvalid || s->runtime.nlive != s->nlivedevice){
		snprint(err,nerr,"device must be configured before spawn");
		return -1;
	}
	for(i=0; i<s->ndevice; i++)
		if(s->devices[i]->kind==kind){
			snprint(err,nerr,"device already configured");
			return -1;
		}
	for(i=0; i<nelem(tags); i++)
		if(nvatom(tags[i])==NvNil){
			snprint(err,nerr,"system_limit");
			return -1;
		}
	if(kind==DevPorts){
		for(i=0; i<nelem(porttags); i++)
			if(nvatom(porttags[i])==NvNil){
				snprint(err,nerr,"system_limit");
				return -1;
			}
	}
	dev = mallocz(sizeof *dev,1);
	if(dev==nil){
		snprint(err,nerr,"out_of_memory");
		return -1;
	}
	if(parkdevice(s,dev,err,nerr)<0){
		free(dev);
		return -1;
	}
	dev->fd = (kind==DevFiles || kind==DevPorts) ? -1 : dup(fd,-1);
	if(kind!=DevFiles && kind!=DevPorts && dev->fd<0){
		nvprocexit(&s->runtime,dev->pid);
		free(dev);
		snprint(err,nerr,"io_error");
		return -1;
	}
	dev->ctl = dev->joinfd = -1;
	dev->kind = kind;
	s->devices[s->ndevice++] = dev;
	s->nlivedevice++;
	*pid = dev->pid;
	return 0;
}

int
nvschedinput(NvScheduler *s, int fd, NvTerm *pid, char *err, int nerr)
{
	return adddevice(s,DevInput,fd,pid,err,nerr);
}

int
nvschedoutput(NvScheduler *s, int fd, NvTerm *pid, char *err, int nerr)
{
	return adddevice(s,DevOutput,fd,pid,err,nerr);
}

int
nvschedduplex(NvScheduler *s, int fd, NvTerm *pid, char *err, int nerr)
{
	return adddevice(s,DevDuplex,fd,pid,err,nerr);
}

/* Allocate stable slots before schedulers start. A parked handle PID is
 * created only when open is submitted and is retired before slot reuse. */
static int
devicepool(NvScheduler *s, int service, int kind, int count, NvTerm *pid, char *err, int nerr)
{
	NvDevice *slots[nelem(s->devices)];
	int i;

	for(i=0; i<count; i++){
		slots[i] = mallocz(sizeof *slots[i],1);
		if(slots[i]==nil){
			snprint(err,nerr,"out_of_memory");
			goto fail;
		}
		if(kind==DevPort && i<NvPortmax){
			slots[i]->port = mallocz(sizeof(NvPort),1);
			if(slots[i]->port==nil){
				free(slots[i]);
				snprint(err,nerr,"out_of_memory");
				goto fail;
			}
			slots[i]->port->joinfd = -1;
		}
		slots[i]->kind = kind==DevPort && i>=NvPortmax ? DevEvent : kind;
		slots[i]->fd = slots[i]->ctl = slots[i]->joinfd = -1;
	}
	if(adddevice(s,service,-1,pid,err,nerr)<0)
		goto fail;
	for(i=0; i<count; i++)
		s->devices[s->ndevice++] = slots[i];
	return 0;
fail:
	while(i>0){
		i--;
		free(slots[i]->port);
		free(slots[i]);
	}
	return -1;
}

int
nvschedfiles(NvScheduler *s, NvTerm *pid, char *err, int nerr)
{
	return devicepool(s,DevFiles,DevHandle,NvFilemax,pid,err,nerr);
}

int
nvschedports(NvScheduler *s, NvTerm *pid, char *err, int nerr)
{
	return devicepool(s,DevPorts,DevPort,2*NvPortmax,pid,err,nerr);
}

static void
retiredevice(NvScheduler *s, NvDevice *dev)
{
	nvprocexit(&s->runtime,dev->pid);
	dev->pid = dev->owner = NvNil;
	s->nlivedevice--;
}

/* Finalize the prepaid fragment in place, before any receiver can see it.
 * nword continues to charge the allocated capacity, even for EOF. */
static void
devicereply(NvScheduler *s, NvDevice *dev, int from, NvTerm error)
{
	NvTerm *outer, *inner, *box;

	outer = nvtupleelems(dev->reply->root);
	if(dev->op==IoEvent) outer++; /* port_event, ref, result */
	inner = nvtupleelems(outer[1]);
	if(error!=NvNil){
		inner[0] = nvatomlookup("error");
		inner[1] = error;
	}else if(dev->op==IoOpen || dev->op==IoCreate)
		inner[1] = dev->pid;
	else if(dev->op==IoClose || dev->op==IoRewind)
		outer[1] = nvatomlookup("ok");
	else if(dev->op==IoWrite)
		inner[1] = nvint(nil,dev->transferred);
	else if((dev->op==IoRead && dev->transferred==0) || (dev->op==IoEvent && dev->transferred==NvPortEof))
		outer[1] = nvatomlookup("eof");
	else{
		box = NvBoxptr(inner[1]);
		box[0] = NvHdr(Bbin,nvbinwords(dev->transferred)-1);
		box[1] = dev->transferred;
		memmove(box+2,dev->bytes,dev->transferred);
	}
	nvprocdeliver(&s->runtime,from,dev->client,dev->reply);
	dev->reply = nil;
	dev->client = NvNil;
}

static void
closedevice(NvScheduler *s, NvDevice *dev, int from)
{
	stophelper(dev);
	if(dev->reply != nil)
		devicereply(s,dev,from,nvatomlookup("closed"));
	retiredevice(s,dev);
	aswapl(&dev->ready,0);
}

/* A cancelled helper can still be inside a syscall. Its slot remains
 * unavailable until the private fd group and shared-memory writer are gone. */
static NvDevice*
newhandle(NvScheduler *s, int kind, char *err, int nerr)
{
	NvDevice *dev;
	char path[64];
	int i;

	for(i=0; i<s->ndevice; i++){
		dev = s->devices[i];
		if(dev->kind!=kind || dev->pid!=NvNil || (dev->port!=nil && dev->port->joinfd>=0))
			continue;
		if(dev->ctl<0 && dev->joinfd>=0){
			snprint(path,sizeof path,"/proc/%d",dev->helperpid);
			if(access(path,AEXIST)==0)
				continue;
			joinhelper(dev);
			aswapl(&dev->ready,0);
			dev->requestsem = 0;
		}
		if(parkdevice(s,dev,err,nerr)<0)
			return nil;
		s->nlivedevice++;
		return dev;
	}
	snprint(err,nerr,"system_limit");
	return nil;
}

/* Keep the far end for exec. The helper must own only the near end
 * of this pipe and neither end of the other port channel. */
static int
portchannel(NvScheduler *s, NvDevice *dev, int other, char *err, int nerr)
{
	int ends[2], rc;
	if(pipe(ends)<0){
		snprint(err,nerr,"io_error");
		return -1;
	}
	dev->fd = ends[0];
	rc = starthelper(s,dev,ends[1],other,err,nerr);
	close(ends[0]);
	dev->fd = -1;
	if(rc<0){
		close(ends[1]);
		return -1;
	}
	return ends[1];
}

/* Both messages are prepaid before either child can run. The unique Ref
 * ties an immediate exit to this open even before a proxy PID exists. */
static int
openport(NvScheduler *s, int from, NvTerm owner, NvTerm *v, char *err, int nerr)
{
	static uchar zeros[ERRMAX];
	NvHeap h;
	NvDevice *dev;
	NvPort *p;
	NvFrag *accepted;
	NvTerm reply[3], pair[4], event[4];
	NvDevice *events;
	int stream, eventfd;

	dev = newhandle(s,DevPort,err,nerr);
	if(dev==nil) return -1;
	p = dev->port;
	accepted = nil;
	events = nil;
	stream = eventfd = -1;
	if(nvportargs(p,v[3],v[4])<0){
		snprint(err,nerr,"bad_argument");
		goto fail;
	}
	nvheapinit(&h,0);
	event[0] = NvHdr(Btuple,3);
	event[1] = nvatomlookup("port_exit");
	event[2] = v[2];
	event[3] = nvbin(&h,zeros,sizeof zeros);
	if(event[3]==NvNil){
		snprint(err,nerr,"out_of_memory");
		nvheapfree(&h);
		goto fail;
	}
	if(nvprocreserve(&s->runtime,owner,(NvTerm)(uintptr)event,&p->notice,err,nerr)<0){
		nvheapfree(&h);
		goto fail;
	}
	nvheapfree(&h);
	reply[0] = NvHdr(Btuple,2);
	pair[0] = NvHdr(Btuple,2);
	if(v[0]==nvatomlookup("open_events")){
		events = newhandle(s,DevEvent,err,nerr);
		if(events==nil) goto fail;
		pair[0] = NvHdr(Btuple,3);
		pair[3] = events->pid;
	}
	pair[1] = nvatomlookup("ok");
	pair[2] = dev->pid;
	reply[1] = v[2];
	reply[2] = (NvTerm)(uintptr)pair;
	if(nvprocreserve(&s->runtime,owner,(NvTerm)(uintptr)reply,&accepted,err,nerr)<0)
		goto fail;
	stream = portchannel(s,dev,-1,err,nerr);
	if(stream<0) goto fail;
	if(events!=nil){
		eventfd = portchannel(s,events,stream,err,nerr);
		if(eventfd<0) goto fail;
		events->owner = owner;
	}
	if(nvportlaunch(p,stream,eventfd,s->sched[0]->sem)<0){
		snprint(err,nerr,"io_error");
		goto fail;
	}
	close(stream);
	if(eventfd>=0) close(eventfd);
	dev->owner = p->owner = owner;
	nvprocdeliver(&s->runtime,from,owner,accepted);
	return 0;
fail:
	if(stream>=0) close(stream);
	if(eventfd>=0) close(eventfd);
	stophelper(dev);
	if(events!=nil) closedevice(s,events,from);
	nvprocrelease(&s->runtime,owner,accepted);
	nvprocrelease(&s->runtime,owner,p->notice);
	p->notice = nil;
	retiredevice(s,dev);
	return -1;
}

static void
portexit(NvScheduler *s, NvDevice *dev)
{
	NvPort *p = dev->port;
	NvTerm *box;
	int n;

	nvportjoin(p);
	if(p->notice!=nil){
		n = strlen(p->status);
		box = NvBoxptr(nvtupleelem(p->notice->root,2));
		box[0] = NvHdr(Bbin,nvbinwords(n)-1);
		box[1] = n;
		memmove(box+2,p->status,n);
		nvprocdeliver(&s->runtime,0,p->owner,p->notice);
		p->notice = nil;
	}
	p->owner = NvNil;
	if(dev->pid!=NvNil && dev->reply==nil)
		closedevice(s,dev,0);
}

static void
abandonport(NvScheduler *s, NvPort *p)
{
	if(p==nil) return;
	nvportcancel(p);
	nvprocrelease(&s->runtime,p->owner,p->notice);
	p->notice = nil;
	p->owner = NvNil;
}

static int
devicerequest(NvScheduler *s, NvDevice *dev, NvExec *e, NvTerm msg, char *err, int nerr)
{
	static uchar zeros[NvIomax];
	NvTerm *v, client, outer[4], inner[3], result;
	NvHeap h;
	vlong count;
	int rc, op, mode, len, from;

	from = ((NvSched*)e->sched)->index;
	if(currentpid(e,&client,err,nerr)<0)
		return -1;
	if(msg==nvatomlookup("close")){
		if((dev->kind==DevHandle || dev->kind==DevEvent) && dev->owner!=client)
			goto foreign;
		closedevice(s,dev,from);
		return 0;
	}
	if(nvtermkind(msg)!=Vtuple || (len=nvtuplelen(msg))<3)
		goto invalid;
	v = nvtupleelems(msg);
	if(v[1]!=client || nvtermkind(v[2])!=Vref)
		goto invalid;
	count = 0;
	mode = OREAD;
	if(dev->kind==DevPorts){
		if(len!=5 || (v[0]!=nvatomlookup("open_port") && v[0]!=nvatomlookup("open_events"))) goto invalid;
		return openport(s,from,client,v,err,nerr);
	}
	if(dev->kind==DevFiles){
		if(len!=5 || v[0]!=nvatomlookup("open") || nvtermkind(v[3])!=Vbin)
			goto invalid;
		count = nvbinlen(v[3]);
		if(count<1 || count>=NvIomax || memchr(nvbinbytes(v[3]),0,count)!=nil)
			goto invalid;
		op = IoOpen;
		if(v[4]==nvatomlookup("create")) op = IoCreate;
		else if(v[4]==nvatomlookup("write")) mode = OWRITE;
		else if(v[4]==nvatomlookup("rdwr")) mode = ORDWR;
		else if(v[4]!=nvatomlookup("read")) goto invalid;
		dev = newhandle(s,DevHandle,err,nerr);
		if(dev==nil)
			return -1;
	}else if(dev->kind==DevEvent){
		if(client!=dev->owner) goto foreign;
		if(len!=3 || v[0]!=nvatomlookup("next_event")) goto invalid;
		op = IoEvent;
	}else if(dev->kind==DevPort){
		if(len!=4 || v[0]!=nvatomlookup("packet") || nvtermkind(v[3])!=Vbin)
			goto invalid;
		count = nvbinlen(v[3]);
		if(count>NvIomax-2) goto invalid;
		op = IoPacket;
	}else if(len==3 && v[0]==nvatomlookup("rewind") && dev->kind==DevHandle){
		if(dev->owner!=client) goto foreign;
		op = IoRewind;
	}else if(len==3 && v[0]==nvatomlookup("close") && (dev->kind==DevHandle || dev->kind==DevDuplex)){
		if(dev->kind==DevHandle && dev->owner!=client) goto foreign;
		op = IoClose;
	}else if(len==4 && v[0]==nvatomlookup("write") && dev->kind!=DevInput && nvtermkind(v[3])==Vbin){
		op = IoWrite;
		count = nvbinlen(v[3]);
	}else if(len==4 && v[0]==nvatomlookup("read") && dev->kind!=DevOutput && nvtermkind(v[3])==Vint){
		op = IoRead;
		count = nvtermint(v[3]);
	}else
		goto invalid;
	if(op!=IoClose && op!=IoRewind && op!=IoPacket && op!=IoEvent && (count<1 || count>NvIomax))
		goto invalid;
	if(dev->reply!=nil){
		snprint(err,nerr,"io_busy");
		return -1;
	}
	dev->op = op;
	if(dev->ctl<0 && starthelper(s,dev,-1,-1,err,nerr)<0)
		goto fail;
	nvheapinit(&h,0);
	result = (op==IoPacket || op==IoEvent) ? nvbin(&h,zeros,NvIomax-2) :
		op==IoRead ? nvbin(&h,zeros,count) : nvint(nil,0);
	rc = -1;
	if(result==NvNil)
		snprint(err,nerr,"out_of_memory");
	else{
		inner[0] = outer[0] = NvHdr(Btuple,2);
		inner[1] = nvatomlookup("ok");
		inner[2] = result;
		outer[1] = v[2];
		outer[2] = (NvTerm)(uintptr)inner;
		if(op==IoEvent){
			outer[0] = NvHdr(Btuple,3);
			outer[3] = outer[2];
			outer[2] = v[2];
			outer[1] = nvatomlookup("port_event");
		}
		rc = nvprocreserve(&s->runtime,client,(NvTerm)(uintptr)outer,&dev->reply,err,nerr);
	}
	nvheapfree(&h);
	if(rc<0)
		goto fail;
	dev->client = client;
	if(op==IoOpen || op==IoCreate)
		dev->owner = client;
	dev->count = count;
	dev->mode = mode;
	if(op==IoOpen || op==IoCreate || op==IoWrite || op==IoPacket)
		memmove(dev->bytes,nvbinbytes(v[3]),count);
	if(op==IoOpen || op==IoCreate)
		dev->bytes[count] = 0;
#ifdef NVDARWIN
	/* M42 accepts regular files only. Publish on the next step through
	 * the normal reserved-reply path. No asynchronous I/O on this port. */
	dev->transferred = read(dev->fd,dev->bytes,dev->count);
	aswapl(&dev->ready,1);
#else
	semrelease(&dev->requestsem,1);
#endif
	return 0;
fail:
	if(op==IoOpen || op==IoCreate)
		retiredevice(s,dev);
	return -1;
foreign:
	snprint(err,nerr,"not_owner");
	return -1;
invalid:
	snprint(err,nerr,"bad_argument");
	return -1;
}

static int
hostsend(NvExec *e, NvTerm pid, NvTerm value, char *err, int nerr)
{
	NvScheduler *s;
	NvSched *sc, *dest;
	NvProcess *p;
	ulong slot;
	int i, rc, owner;

	s = e->host->aux;
	sc = e->sched;
	/* Any held shard stabilizes the slot directory and ownership.
	 * Only inspect the exec after checking owner. Native devices have
	 * parked slots without execs. Recheck slow cases under all shards. */
	if(s->nsched > 1 && s->locking && s->sharded && sc != nil && nvtermkind(pid) == Vpid){
		slot = nvpidslot(pid);
		dest = sc;
		locklocal(s, sc);
		if(slot < s->runtime.nslot){
			p = nvprocat(&s->runtime, slot);
			owner = p->owner;
			if(owner != sc->index && owner >= 0 && owner < s->nsched){
				unlocklocal(s, sc);
				dest = s->sched[owner];
				lockshard(sc, dest);
				/* Slots never shrink. Re-fetch after possible migration,
				 * directory growth or reuse during the unlocked gap. */
				p = nvprocat(&s->runtime, slot);
			}
			if(p->owner == dest->index && p->generation == nvpidgeneration(pid) && p->exec != nil){
				rc = nvprocsendfrom(&s->runtime, sc->index, pid, value, err, nerr);
				unlocklocal(s, dest);
				return rc < 0 ? -1 : 0;
			}
		}
		unlocklocal(s, dest);
	}
	lockrt(s, sc);
	for(i=0; i<s->ndevice; i++)
		if(s->devices[i]->pid==pid && pid!=NvNil)
			break;
	if(i<s->ndevice)
		rc = devicerequest(s,s->devices[i],e,value,err,nerr);
	else
		rc = nvprocsendfrom(&s->runtime, sc == nil ? -1 : sc->index, pid, value, err, nerr);
	unlockrt(s);
	return rc < 0 ? -1 : 0;
}

static int spawntimed(NvScheduler *, NvSched *, NvModule *, char *, NvTerm, NvTerm *, NvWork *, char *, int);

static int
hostspawn(NvExec *e, char *entry, NvTerm arg, NvTerm *pid, char *err, int nerr)
{
	NvScheduler *s;
	int rc;

	s = e->host->aux;
	if(e->sched == nil){ snprint(err,nerr,"bad_process_context"); return -1; }
	/* Slot allocation, directory growth and exec publication are structural. */
	lockrt(s, e->sched);
	rc = spawntimed(s, e->sched, e->module, entry, arg, pid, &e->work, err, nerr);
	unlockrt(s);
	return rc;
}

/* D093: a thief needs the same gate and shards to acquire the child.
 * Allocate the parent's result before publishing either child or monitor. */
static int
hostspawnmonitor(NvExec *e, char *entry, NvTerm arg, NvTerm *out, char *err, int nerr)
{
	NvScheduler *s;
	NvTerm watcher, pair, initial[2], *fields;
	int rc;

	if(currentpid(e, &watcher, err, nerr) < 0)
		return -1;
	initial[0] = initial[1] = NvNil;
	pair = nvtuple(&e->heap, initial, 2);
	if(pair == NvNil){
		snprint(err,nerr,nvheapexhausted(&e->heap) ? "system_limit" : "out_of_memory");
		return -1;
	}
	fields = nvtupleelems(pair);
	s = e->host->aux;
	lockrt(s, e->sched);
	rc = spawntimed(s, e->sched, e->module, entry, arg, &fields[0], &e->work, err, nerr);
	if(rc == 0){
		rc = nvprocmonitor(&s->runtime, watcher, fields[0], &e->heap, &fields[1], err, nerr);
		if(rc < 0)
			nvprocexit(&s->runtime, fields[0]);
	}
	unlockrt(s);
	if(rc == 0)
		*out = pair;
	return rc;
}

/* Receive callbacks mutate only the on-CPU process owned by this scheduler.
 * Remote send holds every shard, so scan/append/wait retain D081's handshake.
 * The owner cannot change while oncpu, including the Prwaiting yield window. */
static int
hostrecvbegin(NvExec *e, NvTerm *value, char *err, int nerr)
{
	NvScheduler *s;
	NvTerm pid;
	int rc;

	s = e->host->aux;
	if(currentpid(e, &pid, err, nerr) < 0)
		return -1;
	locklocal(s, e->sched);
	rc = nvprocrecvbegin(&s->runtime, pid, value, err, nerr);
	unlocklocal(s, e->sched);
	return rc;
}

static int
hostrecvnext(NvExec *e, NvTerm *value, char *err, int nerr)
{
	NvScheduler *s;
	NvTerm pid;
	int rc;

	s = e->host->aux;
	if(currentpid(e, &pid, err, nerr) < 0)
		return -1;
	locklocal(s, e->sched);
	rc = nvprocrecvnext(&s->runtime, pid, value, err, nerr);
	unlocklocal(s, e->sched);
	return rc;
}

static int
hostrecvneed(NvExec *e, uvlong *words, char *err, int nerr)
{
	NvScheduler *s;
	NvTerm pid;
	int rc;

	s = e->host->aux;
	if(currentpid(e, &pid, err, nerr) < 0)
		return -1;
	locklocal(s, e->sched);
	rc = nvprocrecvneed(&s->runtime, pid, words, err, nerr);
	unlocklocal(s, e->sched);
	return rc;
}

static int
hostrecvtake(NvExec *e, NvFrag **taken, char *err, int nerr)
{
	NvScheduler *s;
	NvTerm pid;
	int rc;

	s = e->host->aux;
	if(currentpid(e, &pid, err, nerr) < 0)
		return -1;
	locklocal(s, e->sched);
	rc = nvprocrecvtake(&s->runtime, pid, taken, err, nerr);
	unlocklocal(s, e->sched);
	return rc;
}

static int
hostrecvwait(NvExec *e, char *err, int nerr)
{
	NvScheduler *s;
	NvTerm pid;
	int rc;

	s = e->host->aux;
	if(currentpid(e, &pid, err, nerr) < 0)
		return -1;
	locklocal(s, e->sched);
	rc = nvprocrecvwait(&s->runtime, pid, err, nerr);
	unlocklocal(s, e->sched);
	return rc;
}

static int
hostrecvdeadline(NvExec *e, NvTerm duration, char *err, int nerr)
{
	NvScheduler *s;
	NvTerm pid;
	uvlong now;
	int rc;

	s = e->host->aux;
	if(currentpid(e, &pid, err, nerr) < 0)
		return -1;
	now = s->clock.now(s->clock.aux);
	locklocal(s, e->sched);
	rc = nvprocarmdeadline(&s->runtime, pid, duration, now, err, nerr);
	unlocklocal(s, e->sched);
	return rc;
}

static int
hostrecvwaitdeadline(NvExec *e, char *err, int nerr)
{
	NvScheduler *s;
	NvTerm pid;
	uvlong now;
	int rc;

	s = e->host->aux;
	if(currentpid(e, &pid, err, nerr) < 0)
		return -1;
	now = s->clock.now(s->clock.aux);
	locklocal(s, e->sched);
	rc = nvprocrecvwaitdeadline(&s->runtime, pid, now, err, nerr);
	unlocklocal(s, e->sched);
	return rc;
}

/* D086: print + newline + flush is one line. No runtime lock with iolock.
 * Flush before returning a term-depth fault; I/O failure takes priority. */
static int
printline(NvScheduler *s, Biobuf *b, NvExec *e, NvTerm value, char *err, int nerr)
{
	int rc, flushed;

	if(b == nil){ snprint(err,nerr,"bad_process_context"); return -1; }
	qlock(&s->iolock);
	rc = nvtermprintw(b, value, &e->work);
	Bputc(b, '\n');
	flushed = Bflush(b);
	qunlock(&s->iolock);
	if(flushed < 0){ snprint(err,nerr,"io_error"); return -1; }
	if(rc == NvTermlimit){ snprint(err,nerr,"system_limit"); return -1; }
	return 0;
}

static int
hostprint(NvExec *e, NvTerm value, char *err, int nerr)
{
	NvScheduler *s;

	s = e->host->aux;
	return printline(s, s->io.out, e, value, err, nerr);
}

static int
hosteprint(NvExec *e, NvTerm value, char *err, int nerr)
{
	NvScheduler *s;

	s = e->host->aux;
	return printline(s, s->io.err, e, value, err, nerr);
}

void
nvschedsetio(NvScheduler *s, NvIO *io)
{
	if(io == nil){
		s->io.out = nil;
		s->io.err = nil;
	}else
		s->io = *io;
}

static uvlong
prodnow(void *aux)
{
	USED(aux);
	return clockns();
}

static void
prodwait(void *aux, uvlong deadline)
{
	uvlong now;
	vlong ms;

	USED(aux);
	now = clockns();
	if(deadline <= now)
		return;
	ms = (deadline-now+999999)/1000000;
	if(ms < 1)
		ms = 1;
	sleep(ms);
}

void
nvschedsetclock(NvScheduler *s, NvClock *clock)
{
	if(clock == nil){
		s->clock.aux = nil;
		s->clock.now = prodnow;
		s->clock.wait = prodwait;
	}else
		s->clock = *clock;
}

/* D074/D087: all shared semaphore words and shards are malloc'd. RFMEM
 * does not share an ordinary caller stack. A failed allocation publishes none. */
static NvSched *
schedalloc(NvScheduler *s, int i)
{
	NvSched *sc;

	sc = mallocz(sizeof *sc, 1);
	if(sc == nil)
		return nil;
	sc->gcsem = mallocz(sizeof(long), 1);
	sc->gchold = mallocz(sizeof(long), 1);
	sc->sem = mallocz(sizeof(long), 1);
	if(sc->gcsem == nil || sc->gchold == nil || sc->sem == nil){
		free(sc->gcsem);
		free(sc->gchold);
		free(sc->sem);
		free(sc);
		return nil;
	}
	sc->index = i;
	sc->runq = s->runtime.runq[i];
	s->sched[i] = sc;
	return sc;
}

int
nvschedsetnsched(NvScheduler *s, int n, char *err, int nerr)
{
	int i;

	if(n < 1 || n > NvMaxsched){
		snprint(err, nerr, "bad scheduler count");
		return -1;
	}
	if(s->rootvalid || s->runtime.nlive != 0){
		snprint(err, nerr, "scheduler count fixed once a process exists");
		return -1;
	}
	if(n <= s->nsched)
		return 0;
	if(nvruntimesetnrunq(&s->runtime, n, err, nerr) < 0)
		return -1;
	for(i = s->nsched; i < n; i++){
		if(schedalloc(s, i) == nil){
			snprint(err, nerr, "out of memory");
			return -1;
		}
		s->nsched = i+1;
	}
	s->locking = 1;
	return 0;
}

void
nvschedsetlocking(NvScheduler *s, int on)
{
	if(s->nsched > 1)
		on = 1;
	s->locking = on != 0;
}

int
nvschedinit(NvScheduler *s, NvModule *m, NvLimits *limits, uvlong incarnation, uvlong quantum, char *err, int nerr)
{
	NvSched *sc;

	memset(s, 0, sizeof *s);
	s->sharded = 1;
	if(m == nil || quantum == 0){
		snprint(err, nerr, "bad scheduler configuration");
		return -1;
	}
	if(nvverify(m, err, nerr) < 0)
		return -1;
	/* D090: immutable atom table on every interpreter path. */
	if(nvexecinternmodule(m) < 0){
		snprint(err, nerr, "out of memory");
		return -1;
	}
	if(nvruntimeinit(&s->runtime, limits, incarnation, err, nerr) < 0)
		return -1;
	s->sched = mallocz(NvMaxsched*sizeof *s->sched, 1);
	if(s->sched == nil){
		nvruntimefree(&s->runtime);
		snprint(err, nerr, "out of memory");
		return -1;
	}
	sc = schedalloc(s, 0);
	s->finished = mallocz(sizeof(long), 1);
	if(sc == nil || s->finished == nil){
		if(sc != nil){
			free(sc->gcsem);
			free(sc->gchold);
			free(sc->sem);
			free(sc);
		}
		free(s->finished);
		free(s->sched);
		s->sched = nil;
		nvruntimefree(&s->runtime);
		snprint(err, nerr, "out of memory");
		return -1;
	}
	s->nsched = 1;
	s->runtime.wakehook = wakehook;
	s->runtime.wakeaux = s;
	s->module = m;
	s->quantum = quantum;
	s->host.aux = s;
	s->host.self = hostself;
	s->host.makeref = hostref;
	s->host.send = hostsend;
	s->host.monitor = hostmonitor;
	s->host.armdeadline = hostarmdeadline;
	s->host.cleardeadline = hostcleardeadline;
	s->host.demonitor = hostdemonitor;
	s->host.spawnmonitor = hostspawnmonitor;
	s->host.spawn = hostspawn;
	s->host.recvbegin = hostrecvbegin;
	s->host.recvnext = hostrecvnext;
	s->host.recvneed = hostrecvneed;
	s->host.recvtake = hostrecvtake;
	s->host.recvwait = hostrecvwait;
	s->host.recvdeadline = hostrecvdeadline;
	s->host.recvwaitdeadline = hostrecvwaitdeadline;
	s->host.print = hostprint;
	s->host.eprint = hosteprint;
	nvschedsetclock(s, nil);
	return 0;
}

static uvlong
fragmentbytes(NvFrag *f)
{
	return f == nil ? 0 : sizeof *f + (uvlong)f->nword*sizeof(NvTerm);
}

/* Explicit quiescent snapshot only. A collector may still be rewriting its
 * heap: the synchronized owner check, not an unlocked flag, excludes it. */
void
nvschedmemory(NvScheduler *s, NvMemstats *m)
{
	NvProcess *p;
	NvExec *e;
	NvChunk *c;
	NvMonitor *watch;
	NvFrag *f;
	ulong i;
	int collecting;

	memset(m, 0, sizeof *m);
	for(i=0; i<s->ndevice; i++){
		uvlong bytes = sizeof(NvDevice) + fragmentbytes(s->devices[i]->reply);
		if(s->devices[i]->port!=nil)
			bytes += sizeof(NvPort) + fragmentbytes(s->devices[i]->port->notice);
		if(s->devices[i]->kind==DevPort || s->devices[i]->kind==DevEvent || s->devices[i]->kind==DevPorts)
			m->portbytes += bytes;
		else if(s->devices[i]->kind>=DevFiles)
			m->filebytes += bytes;
		else if(s->devices[i]->kind==DevOutput)
			m->outputbytes += bytes;
		else
			m->inputbytes += bytes;
	}
	for(watch = s->runtime.monitors; watch != nil; watch = watch->next)
		m->monitorbytes += sizeof *watch + fragmentbytes(watch->notice);
	m->tablebytes = (uvlong)s->runtime.nchunk*NvProcchunk*sizeof(NvProcess);
	for(i = 0; i < s->runtime.nrunq; i++)
		m->timerbytes += (uvlong)s->runtime.runq[i]->captimer*sizeof(NvDeadline);
	for(i = 0; i < s->runtime.nslot; i++){
		p = nvprocat(&s->runtime, i);
		for(f = p->head; f != nil; f = f->next){
			m->nmailbox++;
			m->mailboxbytes += fragmentbytes(f);
		}
		e = p->exec;
		if(e == nil)
			continue;
		lock(&e->heap.lock);
		collecting = e->heap.owner == NvHeapCollecting;
		unlock(&e->heap.lock);
		if(collecting){
			m->ncollecting++;
			continue;
		}
		m->nexec++;
		m->execbytes += sizeof *e;
		if(e->loopcache)
			m->execbytes += NvLoopSlots*sizeof *e->loopcache;
		m->stackbytes += (uvlong)e->nstack*sizeof(NvTerm);
		m->stackused += (uvlong)e->sp*sizeof(NvTerm);
		c = e->heap.cur;
		if(c != nil){
			m->heapbytes += sizeof *c + (uvlong)c->cap*sizeof(NvTerm);
			m->heapused += (uvlong)c->top*sizeof(NvTerm);
		}
		for(c = e->heap.full; c != nil; c = c->next){
			m->heapbytes += sizeof *c + (uvlong)c->cap*sizeof(NvTerm);
			m->heapused += (uvlong)c->top*sizeof(NvTerm);
		}
		for(f = e->heap.adopted; f != nil; f = f->next){
			m->nadopted++;
			m->adoptedbytes += fragmentbytes(f);
		}
		m->reportbytes += fragmentbytes(e->result) + fragmentbytes(e->exitreason);
	}
	m->reportbytes += fragmentbytes(s->rootvalue) + fragmentbytes(s->lastexit);
	m->totalbytes = m->tablebytes + m->timerbytes + m->execbytes + m->heapbytes + m->stackbytes +
		m->adoptedbytes + m->mailboxbytes + m->monitorbytes + m->inputbytes + m->outputbytes + m->filebytes + m->portbytes + m->reportbytes;
}

static void gcfoldall(NvScheduler *, NvSched *);
static int gcwait(NvSched *, ulong);

enum {
	NvGcdrainwaitms = 20,
	NvGcdrainmax = 500,
};

/* Semaphore credits are NOT a completion count (R3-F06). Fold synchronized
 * heap completion first, then consume every child's final credit before free.
 * The 10s bound detects lost collectors; it is not a work budget. */
static int
gcdrain(NvScheduler *s, NvSched *sc, char *err, int nerr)
{
	uvlong tries;

	tries = 0;
	locklocal(s, sc);
	gcfoldall(s, sc);
	unlocklocal(s, sc);
	while(sc->gcoutstanding > 0 && tries < NvGcdrainmax){
		gcwait(sc, NvGcdrainwaitms);
		locklocal(s, sc);
		gcfoldall(s, sc);
		unlocklocal(s, sc);
		tries++;
	}
	if(sc->gcoutstanding > 0){
		snprint(err, nerr, "%llud collector(s) never completed", sc->gcoutstanding);
		return -1;
	}
	while(sc->gccredits < sc->gclaunched && tries < NvGcdrainmax){
		if(gcwait(sc, NvGcdrainwaitms) <= 0)
			tries++;
	}
	if(sc->gccredits < sc->gclaunched){
		snprint(err, nerr, "%llud collector(s) never signalled", sc->gclaunched-sc->gccredits);
		return -1;
	}
	return 0;
}

/* Send every cancellation before waiting on any driver or I/O helper. */
static void
stopdevices(NvScheduler *s, int retire)
{
	NvDevice *dev;
	int i;

	for(i=0; i<s->ndevice; i++){
		dev = s->devices[i];
		abandonport(s,dev->port);
		if(retire && dev->pid!=NvNil)
			closedevice(s,dev,-1);
		else
			stophelper(dev);
	}
	for(i=0; i<s->ndevice; i++){
		dev = s->devices[i];
		nvportjoin(dev->port);
		joinhelper(dev);
	}
}

void
nvschedfree(NvScheduler *s)
{
	NvSched *sc;
	char err[128];
	int i;

	if(s == nil)
		return;
	for(i = 0; i < s->nsched; i++)
		if(gcdrain(s, s->sched[i], err, sizeof err) < 0)
			sysfatal("nervous: nvschedfree: sched %d: %s", i, err);
	stopdevices(s,0);
	for(i=0; i<s->ndevice; i++){
		NvDevice *dev = s->devices[i];
		free(dev->port);
		if(dev->fd>=0) close(dev->fd);
		if(dev->reply != nil)
			nvfragfree(dev->reply);
		free(dev);
	}
	nvruntimefree(&s->runtime);
	if(s->lastexit != nil)
		nvfragfree(s->lastexit);
	if(s->rootvalue != nil)
		nvfragfree(s->rootvalue);
	for(i = 0; i < s->nsched; i++){
		sc = s->sched[i];
		free(sc->gcsem);
		free(sc->gchold);
		free(sc->sem);
		free(sc);
	}
	free(s->sched);
	free(s->finished);
	memset(s, 0, sizeof *s);
}

void
nvschedgchold(NvScheduler *s, int hold)
{
	NvSched *sc;
	int i;

	if(s == nil || s->sched == nil)
		return;
	for(i = 0; i < s->nsched; i++){
		sc = s->sched[i];
		if(sc != nil && sc->gchold != nil)
			*sc->gchold = hold != 0;
	}
}

/* Spawn and failure rollback are behind the all-shard gate. D080 charges
 * argument traversal to the spawning exec, host spawns remain uncounted. */
static int
spawn(NvScheduler *s, NvSched *sc, NvModule *module, char *entry, NvTerm arg, NvTerm *pid, NvWork *w, char *err, int nerr)
{
	NvExec *e;

	if(err != nil && nerr > 0)
		err[0] = 0;
	if(nvprocspawnon(&s->runtime, sc->index, pid, err, nerr) < 0)
		return -1;
	e = mallocz(sizeof *e, 1);
	if(e == nil){
		snprint(err, nerr, "system_limit");
		nvprocexit(&s->runtime, *pid);
		return -1;
	}
	if(nvexecinitw(e, module, entry, arg, s->runtime.limits.maxheap, nil, 0, w, err, nerr) < 0 ||
	   nvexecsetframelimit(e, s->runtime.limits.maxframe) < 0){
		if(err[0] == 0)
			snprint(err, nerr, "bad process limits");
		nvexecfree(e);
		free(e);
		nvprocexit(&s->runtime, *pid);
		return -1;
	}
	e->countedloops = !s->disableloops;
	nvexecsethost(e, &s->host);
	nvexecsetworklimit(e, s->maxtermwork);
	e->gcstress = s->runtime.limits.gcstress;
	nvprocat(&s->runtime, nvpidslot(*pid))->exec = e;
	return 0;
}

static int
spawntimed(NvScheduler *s, NvSched *sc, NvModule *module, char *entry, NvTerm arg, NvTerm *pid, NvWork *w, char *err, int nerr)
{
	uvlong start;
	int rc;

	start = sc->profile ? clockns() : 0;
	rc = spawn(s, sc, module, entry, arg, pid, w, err, nerr);
	if(sc->profile)
		sc->spawnns += clockns()-start;
	return rc;
}

int
nvschedspawn(NvScheduler *s, char *entry, NvTerm arg, NvTerm *pid, char *err, int nerr)
{
	int rc;

	lockrt(s, nil);
	rc = spawntimed(s, s->sched[0], s->module, entry, arg, pid, nil, err, nerr);
	unlockrt(s);
	return rc;
}

void
nvschedsetworklimit(NvScheduler *s, uvlong max)
{
	/* Unlike IO/clock configuration, this API also permits an update for
	 * future spawns. Serialize it with spawn's all-shard read. */
	lockrt(s, nil);
	s->maxtermwork = max;
	unlockrt(s);
}

int
nvschedspawnroot(NvScheduler *s, char *entry, NvTerm arg, NvTerm *pid, char *err, int nerr)
{
	if(s->rootvalid){
		snprint(err, nerr, "scheduler root already set");
		return -1;
	}
	if(nvschedspawn(s, entry, arg, pid, err, nerr) < 0)
		return -1;
	s->rootslot = nvpidslot(*pid);
	s->rootgeneration = nvpidgeneration(*pid);
	s->rootvalid = 1;
	s->rootstate = NvRootRunning;
	return 0;
}

static void
gcsample(NvSched *sc, NvExec *e, int ok)
{
	if(!ok){
		sc->gcfailed++;
		return;
	}
	sc->collections++;
	sc->lastlivewords = e->livewords;
	if(e->livewords > sc->maxlivewords)
		sc->maxlivewords = e->livewords;
}

static int
shouldoffload(NvScheduler *s, NvExec *e)
{
	uvlong limit;

	limit = s->runtime.limits.gcoffload;
	return limit != 0 && e->heap.words >= limit;
}

enum {
	NvGcholdpollms = 5,
};

/* notify changes only this kernel proc's callback. atnotify would edit
 * libc's shared callback table and affect the caller and live siblings.
 * Once retired, DEL must neither dereference the machine nor kill the
 * child before it can release the credit its owner is waiting for. */
static void
retirednote(void *ureg, char *msg)
{
	USED(ureg);
	noted(strcmp(msg, "interrupt") == 0 ? NCONT : NDFLT);
}

#ifdef NVSTOPTEST
extern void nvstoptestretired(void);
#endif

static void
childfinished(long *credit)
{
	if(notify(retirednote) < 0)
		sysfatal("nervous: cannot retire child note handler: %r");
	semrelease(credit, 1);
#ifdef NVSTOPTEST
	nvstoptestretired();
#endif
	_exits(nil);
}

/* D074: child gets only exec and shared signalling words, no runtime access.
 * Idle collection is a real nvexeccollect, not no-op nvexecgc (R3-F05).
 * Publication uses heap.lock; semrelease is its final shared-memory touch. */
static void
collectorchild(NvExec *e, int demand, long *gcsem, long *gchold, long *wake)
{
	int rc;

	if(demand){
		nvexecgc(e);
		e->gcresult = e->gcretry;
	}else{
		rc = nvexeccollect(e, 0);
		e->gcresult = rc == 0 ? 1 : rc == NvTermlimit ? 2 : 3;
	}
	if(gchold != nil)
		while(*gchold != 0)
			sleep(NvGcholdpollms);
	lock(&e->heap.lock);
	e->heap.owner = NvHeapIdle;
	unlock(&e->heap.lock);
	/* Publish first, ring the scheduler, then retire with the final credit. */
	if(agetl((Along*)wake) == 0)
		semrelease(wake, 1);
	childfinished(gcsem);
}

static int
gcwait(NvSched *sc, ulong ms)
{
	int rc;

	rc = tsemacquire(sc->gcsem, ms);
	if(rc > 0)
		sc->gccredits++;
	return rc;
}

static void
doinline(NvSched *sc, NvExec *e, int demand)
{
	int ok;

	if(demand){
		nvexecgc(e);
		ok = e->gcretry == 1;
	}else
		ok = nvexeccollect(e, 0) == 0;
	if(ok)
		sc->gcoutputwords += e->livewords;
	gcsample(sc, e, ok);
}

/* Enter/return with ONLY the local shard held. Mark collecting before
 * releasing it: all-shard steal then refuses this exec. An inline collector
 * writes owner only here; an off-process child publishes with heap.lock.
 * The two kinds cannot overlap; offlaunched stays set until synchronized fold.
 * Collector counters are published behind the local shard for idle detection. */
static void
collect(NvScheduler *s, NvSched *sc, NvExec *e, int demand, int allowoffload)
{
	uvlong start;
	int pid;

	sc->gcinputwords += e->heap.words;
	if(demand)
		sc->gcdemand++;
	else
		sc->gcidle++;
	lock(&e->heap.lock);
	e->heap.owner = NvHeapCollecting;
	unlock(&e->heap.lock);
	if(allowoffload && shouldoffload(s, e)){
		e->offlaunched = 1;
		sc->gcoutstanding++;
		unlocklocal(s, sc);
		pid = rfork(RFPROC|RFMEM|RFNOWAIT);
		if(pid == 0)
			collectorchild(e, demand, sc->gcsem, sc->gchold, sc->sem);
		locklocal(s, sc);
		if(pid > 0){
			sc->gclaunched++;
			return;
		}
		sc->gcofffallback++;
		sc->gcoutstanding--;
		e->offlaunched = 0;
	}
	unlocklocal(s, sc);
	start = sc->profile ? clockns() : 0;
	doinline(sc, e, demand);
	if(sc->profile)
		sc->gcns += clockns()-start;
	locklocal(s, sc);
	lock(&e->heap.lock);
	e->heap.owner = NvHeapIdle;
	unlock(&e->heap.lock);
}

/* D074: this is the authoritative synchronized witness of child completion.
 * Never re-read owner unlocked to decide dispatch. heap.lock also orders every
 * collector write before the interpreter reads gcretry/livewords on arm64. */
static int
gcfold(NvSched *sc, NvExec *e)
{
	int idle, ok, retry;
	uvlong live;

	if(!e->offlaunched)
		return 1;
	retry = 0;
	live = 0;
	lock(&e->heap.lock);
	idle = e->heap.owner == NvHeapIdle;
	if(idle){
		retry = e->gcresult;
		live = e->livewords;
	}
	unlock(&e->heap.lock);
	if(!idle)
		return 0;
	e->offlaunched = 0;
	sc->gcoutstanding--;
	ok = retry == 1;
	if(!ok){
		sc->gcfailed++;
		return 1;
	}
	sc->gcoutputwords += live;
	sc->collections++;
	sc->lastlivewords = live;
	if(live > sc->maxlivewords)
		sc->maxlivewords = live;
	return 1;
}

/* Fold waiting execs too: they may never reach finddispatchable. Ownership
 * changes hold all shards, so owner is stable here. Test it BEFORE reading
 * exec/offlaunched: another shard may be dispatching/collecting concurrently. */
static void
gcfoldall(NvScheduler *s, NvSched *sc)
{
	NvRuntime *r;
	NvProcess *p;
	NvExec *e;
	ulong i;

	r = &s->runtime;
	for(i = 0; i < r->nslot; i++){
		p = nvprocat(r, i);
		if(p->owner != sc->index)
			continue;
		e = p->exec;
		if(e != nil && e->offlaunched)
			gcfold(sc, e);
	}
}

/* Bounded by queue length: an all-collecting queue is not busy-polled. */
static int
finddispatchable(NvScheduler *s, NvSched *sc, ulong *outslot)
{
	NvRuntime *r;
	NvProcess *p;
	NvExec *e;
	ulong slot, tries, bound;

	r = &s->runtime;
	bound = sc->runq->nrunnable;
	for(tries = 0; tries < bound; tries++){
		if(!nvprocrunhead(r, sc->index, &slot))
			return 0;
		p = nvprocat(r, slot);
		e = p->exec;
		if(e == nil){
			*outslot = slot;
			return 1;
		}
		if(!gcfold(sc, e)){
			nvprocrequeue(r, slot);
			continue;
		}
		*outslot = slot;
		return 1;
	}
	return 0;
}

enum {
	NvGcwaitmaxms = 60000,
	NvGcsweepcap = 8,
	NvGcwaitms = 20,
	NvStealmin = 2,
};

static ulong
deadlinems(NvScheduler *s, uvlong earliest)
{
	uvlong now, diff, ms;

	now = s->clock.now(s->clock.aux);
	if(earliest <= now)
		return 1;
	diff = earliest-now;
	ms = (diff+999999)/1000000;
	if(ms < 1)
		ms = 1;
	if(ms > NvGcwaitmaxms)
		ms = NvGcwaitmaxms;
	return (ulong)ms;
}

/* Owner shard held. The empty-heap path reads no clock. Expiry queues a
 * waiter, never selects its timeout branch: the interpreter still rescans
 * messages first. A collecting waiter may wake, but cannot execute yet. */
static int
firedeadlines(NvScheduler *s, NvSched *sc, char *err, int nerr)
{
	int n;

	if(sc->runq->ntimer == 0)
		return 0;
	if(s->clock.now == nil){
		snprint(err, nerr, "scheduler has an armed deadline but no clock installed");
		return -1;
	}
	n = nvprocfiredeadlines(&s->runtime, sc->index, s->clock.now(s->clock.aux));
	if(n < 0){
		snprint(err, nerr, "invalid indexed deadline");
		return -1;
	}
	sc->timerwakes += n;
	return n;
}

/* Enter with local shard; every return releases it. N=1 preserves clock.wait
 * and GC semaphore behavior. N>1 returns a sleep bound, never blocks here.
 * No foreign state/exec read in these walks; table/owner changes hold all shards. */
static int
idlestep(NvScheduler *s, NvSched *sc, int machine, char *err, int nerr)
{
	NvRuntime *r;
	NvProcess *p;
	NvExec *e;
	ulong i, sweeplaunched, ms;
	uvlong earliest;
	int multi, havedeadline, allow, fired;

	r = &s->runtime;
	multi = s->nsched > 1 || s->ndevice != 0;
	sc->wakeatvalid = 0;
	if(sc->gcidlestep != nil)
		sc->gcidlestep(s);
	for(i = 0; i < r->nslot; i++){
		p = nvprocat(r, i);
		if(p->owner == sc->index && p->state == Prrunning){
			unlocklocal(s, sc);
			snprint(err, nerr, "process left running outside scheduler dispatch");
			return NvSchedError;
		}
	}
	sweeplaunched = 0;
	for(i = 0; i < r->nslot; i++){
		p = nvprocat(r, i);
		if(p->owner != sc->index)
			continue;
		e = p->exec;
		if(p->state == Prwaiting && e != nil && !e->offlaunched &&
		   e->heap.cur != nil && e->heap.words > e->livewords && e->heap.words > e->heap.cur->cap/2){
			allow = sweeplaunched < NvGcsweepcap;
			if(allow && shouldoffload(s, e))
				sweeplaunched++;
			collect(s, sc, e, 0, allow);
		}
	}
	/* Collection may have taken time or dropped the shard for a remote
	 * send. Recheck the current heap, not an earlier cached sleep bound. */
	fired = firedeadlines(s, sc, err, nerr);
	if(fired < 0){
		unlocklocal(s, sc);
		return NvSchedError;
	}
	gcfoldall(s, sc);
	if(fired > 0 || (sc->gcoutstanding == 0 && sc->runq->nrunnable != 0)){
		unlocklocal(s, sc);
		return NvSchedProgress;
	}
	earliest = 0;
	havedeadline = nvprocnextdeadline(r, sc->index, &earliest);
	if(sc->gcoutstanding == 0 && !havedeadline){
		unlocklocal(s, sc);
		return NvSchedIdle;
	}
	if(sc->gcoutstanding != 0){
		/* Credits are sleep hints, not per-exec completion counts. */
		while(gcwait(sc, 0) > 0)
			;
		gcfoldall(s, sc);
		if(sc->gcoutstanding == 0){
			unlocklocal(s, sc);
			return NvSchedProgress;
		}
	}
	if(multi || (machine && (sc->gcoutstanding != 0 || s->clock.now == prodnow))){
		sc->wakeat = earliest;
		sc->wakeatvalid = havedeadline;
		unlocklocal(s, sc);
		return NvSchedIdle;
	}
	if(sc->gcoutstanding != 0){
		ms = havedeadline ? deadlinems(s, earliest) : NvGcwaitms;
		if(ms > NvGcwaitms)
			ms = NvGcwaitms;
		unlocklocal(s, sc);
		gcwait(sc, ms);
		return NvSchedProgress;
	}
	if(s->clock.wait == nil){
		unlocklocal(s, sc);
		snprint(err, nerr, "scheduler has an armed deadline but no clock installed");
		return NvSchedError;
	}
	unlocklocal(s, sc);
	s->clock.wait(s->clock.aux, earliest);
	locklocal(s, sc);
	/* A production wait may return early on a note. Read the clock;
	 * never manufacture expiry by assuming the requested time elapsed. */
	fired = firedeadlines(s, sc, err, nerr);
	unlocklocal(s, sc);
	return fired < 0 ? NvSchedError : NvSchedProgress;
}

/* All-shard gate held: wake one idle potential thief, once per sleep. */
static void
kickidle(NvScheduler *s, NvSched *sc)
{
	int i;

	for(i = 0; i < s->nsched; i++)
		if(clearidle(s, i)){
			semrelease(s->sched[i]->sem, 1);
			sc->wakessent++;
			return;
		}
}

/* Local dispatch/quantum-end/GC, structural reap behind all shards. No held
 * shard is upgraded: oncpu protects the kick gap; Prrunning protects reap gap. */
static int
step(NvScheduler *s, NvSched *sc, NvTerm keep, int machine, char *err, int nerr)
{
	NvRuntime *r;
	NvProcess *p;
	NvExec *e;
	NvTerm pid;
	ulong slot;
	uvlong before, start, cutoff;
	int state, isroot, woke, kick, i;
	NvDevice *dev;

	r = &s->runtime;
	for(i=0; sc->index==0 && i<s->ndevice; i++){
		dev = s->devices[i];
		if(dev->port!=nil && agetl(&dev->port->exited)){
			lockrt(s,sc);
			portexit(s,dev);
			unlockrt(s);
		}
		if(agetl(&dev->ready)){
			lockrt(s,sc);
			if(aswapl(&dev->ready,0) && dev->reply!=nil){
				NvTerm error = NvNil;
				if(dev->transferred<0 && !(dev->op==IoEvent && dev->transferred==NvPortEof)){
					char *why = "io_error";
					if((dev->op==IoPacket || dev->op==IoEvent) && dev->transferred==NvPortTruncated) why = "truncated";
					if((dev->op==IoPacket || dev->op==IoEvent) && dev->transferred==NvPortOversize) why = "too_large";
					error = nvatomlookup(why);
				}
				devicereply(s,dev,0,error);
				if(dev->op==IoEvent && dev->transferred<0)
					closedevice(s,dev,0);
				if(dev->op==IoPacket && (error!=NvNil || dev->port->joinfd<0))
					closedevice(s,dev,0);
				if(dev->op==IoClose || ((dev->op==IoOpen || dev->op==IoCreate) && dev->transferred<0))
					retiredevice(s,dev);
			}
			unlockrt(s);
		}
	}
	locklocal(s, sc);
	if(r->nlive == 0){
		unlocklocal(s, sc);
		return NvSchedDone;
	}
	if(r->nslot == 0){
		unlocklocal(s, sc);
		snprint(err, nerr, "scheduler has live processes but no slots");
		return NvSchedError;
	}
	/* D084: check before EVERY dispatch, not only when queues empty.
	 * This queues expired waiters within one owner scheduling boundary;
	 * FIFO, scans, collection and host scheduling still govern execution. */
	if(firedeadlines(s, sc, err, nerr) < 0){
		unlocklocal(s, sc);
		return NvSchedError;
	}
	if(!finddispatchable(s, sc, &slot))
		return idlestep(s, sc, machine, err, nerr);
	p = nvprocat(r, slot);
	if(p->exec == nil){
		unlocklocal(s, sc);
		snprint(err, nerr, "runnable process has no execution state");
		return NvSchedError;
	}
	e = p->exec;
	pid = nvpid(slot, p->generation);
	if(nvprocdispatch(r, pid, err, nerr) < 0){
		unlocklocal(s, sc);
		return NvSchedError;
	}
	sc->dispatches++;
	sc->currentslot = slot;
	sc->currentgeneration = p->generation;
	cutoff = p->cutoff;
	sc->currentvalid = 1;
	e->sched = sc;
	kick = sc->runq->nrunnable >= NvStealmin && agetv(&s->idlemask) != 0;
	unlocklocal(s, sc);
	if(kick){
		lockrt(s, sc);
		if(sc->runq->nrunnable >= NvStealmin)
			kickidle(s, sc);
		unlockrt(s);
	}
	before = e->reductions;
	start = sc->profile ? clockns() : 0;
	/* After GC has joined, before either native or bytecode dispatch.
	 * Expiry is terminal even when a quantum ended inside a guard. */
	if(cutoff != 0 && s->clock.now(s->clock.aux) >= cutoff){
		e->faultreason = nvatomlookup("deadline_exceeded");
		snprint(e->fault, sizeof e->fault, "deadline_exceeded");
		state = e->state = NvFault;
	}else
		state = nvexecrun(e, s->quantum);
	if(sc->profile)
		sc->execns += clockns()-start;
	sc->reductions += e->reductions - before;
	e->sched = nil;
	sc->currentvalid = 0;
	locklocal(s, sc);
	p = nvprocat(r, slot);
	woke = nvprocoffcpu(r, pid);
	if(woke < 0){
		unlocklocal(s, sc);
		snprint(err, nerr, "dispatched process vanished during its quantum");
		return NvSchedError;
	}
	if(state == NvCollect){
		if(p->state != Prrunning || nvprocyield(r, pid, err, nerr) < 0){
			unlocklocal(s, sc);
			return NvSchedError;
		}
		collect(s, sc, e, 1, 1);
		unlocklocal(s, sc);
		return NvSchedProgress;
	}
	if(state == NvYield){
		if(p->state == Prrunning){
			if(nvprocyield(r, pid, err, nerr) < 0){
				unlocklocal(s, sc);
				return NvSchedError;
			}
		}else if(p->state != Prwaiting && !(woke && p->state == Prrunnable)){
			unlocklocal(s, sc);
			snprint(err, nerr, "yielded process has bad lifecycle state");
			return NvSchedError;
		}
		unlocklocal(s, sc);
		return NvSchedProgress;
	}
	/* The single-step shell owns this slot across evaluations. Its caller
	 * takes the result and installs the next exec before requeueing it. */
	if(pid == keep && state == NvDone && p->state == Prrunning){
		unlocklocal(s, sc);
		return NvSchedProgress;
	}
	/* A terminal interpreter result must still be running, not queued.
	 * It cannot be stolen/reaped while we drop local protection for the gate. */
	if(p->state != Prrunning){
		unlocklocal(s, sc);
		snprint(err, nerr, "completed process has bad lifecycle state");
		return NvSchedError;
	}
	unlocklocal(s, sc);
	lockrt(s, sc);
	p = nvprocat(r, slot);
	isroot = s->rootvalid && slot == s->rootslot && p->generation == s->rootgeneration;
	if(state == NvDone){
		s->completed++;
		if(isroot){
			s->rootstate = NvRootDone;
			if(s->rootvalue != nil)
				nvfragfree(s->rootvalue);
			s->rootvalue = e->result;
			e->result = nil;
		}
	}else if(state == NvFault){
		s->faulted++;
		s->lastfaultreason = e->faultreason;
		snprint(s->lastfault, sizeof s->lastfault, "%s", e->fault);
		if(isroot){
			s->rootstate = NvRootFault;
			s->rootfaultreason = e->faultreason;
			snprint(s->rootfault, sizeof s->rootfault, "%s", e->fault);
		}
	}else if(state == NvExit){
		s->exited++;
		if(s->lastexit != nil)
			nvfragfree(s->lastexit);
		s->lastexit = e->exitreason;
		e->exitreason = nil;
		if(isroot){
			NvFrag *copy;

			s->rootstate = NvRootExit;
			if(s->rootvalue != nil)
				nvfragfree(s->rootvalue);
			s->rootvalue = nil;
			/* Once-per-root independent fragment, as in stage 1. */
			if(nvfragcopy(s->lastexit->root, ~0ULL, &copy) < 0){
				s->rootstate = NvRootFault;
				s->rootfaultreason = nvatomlookup("system_limit");
				snprint(s->rootfault, sizeof s->rootfault, "system_limit");
			}else
				s->rootvalue = copy;
		}
	}else{
		unlockrt(s);
		snprint(err, nerr, "bad execution state");
		return NvSchedError;
	}
	/* Retire the endpoint with its last program process. An abandoned
	 * in-flight read closes it before a reused slot can receive a reply. */
	for(i=0; i<s->ndevice; i++){
		dev = s->devices[i];
		if(dev->port!=nil && dev->port->owner==pid)
			abandonport(s,dev->port);
		if(dev->pid!=NvNil && (dev->client==pid || dev->owner==pid || r->nlive==s->nlivedevice+1))
			closedevice(s,dev,sc->index);
	}
	if(nvprocexitreason(r, pid, state, state == NvExit ? s->lastexit->root : e->faultreason) != 1){
		unlockrt(s);
		snprint(err, nerr, "failed to exit completed process");
		return NvSchedError;
	}
	unlockrt(s);
	return NvSchedProgress;
}

int
nvschedstep(NvScheduler *s, char *err, int nerr)
{
	return step(s, s->sched[0], NvNil, 0, err, nerr);
}

int
nvschedstepkeep(NvScheduler *s, NvTerm pid, char *err, int nerr)
{
	return step(s, s->sched[0], pid, 0, err, nerr);
}

#ifndef NVDARWIN
/* Dedicated R4 regression object only; production has no probe calls. */
#ifdef NVSTOPTEST
extern void nvstoptestpublish(int, int);
extern void nvstoptestcredits(NvSched *);
#else
#define nvstoptestpublish(why, after)
#define nvstoptestcredits(sc)
#endif

/* Ordinary publishers hold the machine gate; the interrupt handler cannot.
 * The CAS, not acquisition of the gate, determines the winning reason. */
static int
publishstop(NvScheduler *s, int why)
{
	nvstoptestpublish(why, 0);
	if(!acasl(&s->stopping, NvStopNone, why))
		return 0;
	nvstoptestpublish(why, 1);
	return 1;
}

static void
wakeall(NvScheduler *s)
{
	int i;

	for(i = 0; i < s->nsched; i++)
		semrelease(s->sched[i]->sem, 1);
}

static void
stopmachine(NvScheduler *s, int why, char *err)
{
	lockrt(s, nil);
	if(publishstop(s, why) && err != nil)
		snprint(s->stoperr, sizeof s->stoperr, "%s", err);
	wakeall(s);
	unlockrt(s);
}

void
nvmachineinterrupt(NvScheduler *s)
{
	/* Note context: the interrupted proc can already own the gate. */
	acasl(&s->stopping, NvStopNone, NvStopInterrupt);
	wakeall(s);
}

/* All shards held: owner transfer, both queues and GC exclusion atomic. */
static int
trysteal(NvScheduler *s, NvSched *sc)
{
	NvRuntime *r;
	NvRunq *q;
	ulong head;
	int i, victim;

	r = &s->runtime;
	victim = -1;
	for(i = 0; i < s->nsched; i++){
		if(i == sc->index)
			continue;
		q = r->runq[i];
		if(q->nrunnable >= NvStealmin && (victim < 0 || q->nrunnable > r->runq[victim]->nrunnable))
			victim = i;
	}
	if(victim < 0)
		return 0;
	if(!nvprocrunhead(r, victim, &head) || nvprocsteal(r, head, sc->index) < 0)
		return 0;
	sc->stealstaken++;
	s->sched[victim]->stealsgiven++;
	return 1;
}

/* Exact snapshot behind every shard: no publication or ownership in flight.
 * A scheduler executing/collecting/reaping is not marked idle. */
static int
machineidle(NvScheduler *s)
{
	NvSched *sc;
	int i;

	if((uvlong)agetv(&s->idlemask) != (~0ULL >> (64-s->nsched)))
		return 0;
	for(i=0; i<s->ndevice; i++)
		if(s->devices[i]->reply!=nil || (s->devices[i]->port!=nil && s->devices[i]->port->notice!=nil))
			return 0;
	for(i = 0; i < s->nsched; i++){
		sc = s->sched[i];
		if(sc->gcoutstanding != 0 || sc->runq->ntimer != 0 || sc->runq->nrunnable != 0)
			return 0;
	}
	return 1;
}

/* One reusable timer proc per scheduler that actually parks with a deadline.
 * Only the owner changes the request. The helper may clear it on expiry.
 * Zero disarms it; Timerquit requests final retirement. */
#define Timerquit (~0ULL)
static QLock timerinitlock;
static void **timerlabel;  /* one libc private slot, distinct contents per proc */

static void
timernote(void *ureg, char *msg)
{
	if(strcmp(msg, "nervous timer") != 0)
		noted(strcmp(msg, "interrupt") == 0 ? NCONT : NDFLT);
	if(*timerlabel != nil)
		notejmp(ureg, *timerlabel, 1);
	noted(NCONT);
}

/* Install the jump target before advertising sleep. A rearm before the
 * final comparison is seen in timerdue; a note after it skips the sleep,
 * including the interval before entering the syscall. No locks here. */
static void
timersleep(NvSched *sc, uvlong due, long ms)
{
	jmp_buf label;

	if(setjmp(label) == 0){
		*timerlabel = label;
		aswapl(&sc->timersleeping, 1);
		if(agetv(&sc->timerdue) == due)
			sleep(ms);
	}
	*timerlabel = nil;
	aswapl(&sc->timersleeping, 0);
}

static void
timerproc(NvSched *sc)
{
	uvlong due, now, ms;

	*timerlabel = nil;
	sc->timerfailed = notify(timernote) < 0;
	semrelease(&sc->timerready, 1);
	if(!sc->timerfailed)
		for(;;){
			due = agetv(&sc->timerdue);
			if(due == Timerquit)
				break;
			if(due == 0){
				semacquire(&sc->timerrequest, 1);
				continue;
			}
			now = clockns();
			if(now < due){
				ms = 1 + (due-now-1)/1000000;
				timersleep(sc, due, ms > 60000 ? 60000 : ms);
			}else if(acasv(&sc->timerdue, due, 0))
				semrelease(sc->sem, 1);
		}
	semrelease(&sc->timerdone, 1);
	_exits(nil);
}

static int
starttimer(NvSched *sc)
{
	int pid;

	qlock(&timerinitlock);
	if(timerlabel == nil)
		timerlabel = privalloc();
	qunlock(&timerinitlock);
	if(timerlabel == nil)
		return -1;
	pid = rfork(RFPROC|RFMEM|RFNOWAIT|NvHelpernote);
	if(pid == 0)
		timerproc(sc);
	sc->timerpid = pid;
	if(pid < 0)
		return -1;
	while(semacquire(&sc->timerready, 1) < 0)
		;
	return sc->timerfailed ? -1 : 0;
}

static void
settimer(NvSched *sc, uvlong due)
{
	uvlong old;

	old = aswapv(&sc->timerdue, due);
	if(old == due)
		return;
	if(agetl((Along*)&sc->timerrequest) == 0)
		semrelease(&sc->timerrequest, 1);
	if(due == Timerquit || (due != 0 && (old == 0 || due < old)))
		while(agetl(&sc->timersleeping) && postnote(PNPROC, sc->timerpid, "nervous timer") < 0)
			sleep(1);
}

static void
jointimer(NvSched *sc)
{
	if(sc->timerpid <= 0)
		return;
	settimer(sc, Timerquit);
	while(semacquire(&sc->timerdone, 1) < 0)
		;
	while(semacquire(&sc->timerrequest, 0) > 0)
		;
	aswapv(&sc->timerdue, 0);
	sc->timerpid = 0;
}

/* D085's recheck + set-idle + semaphore protocol remains one all-shard
 * transaction. No partially enqueued process or lost wake window is added. */
static void
idle(NvScheduler *s, NvSched *sc)
{
	uvlong start, bit, due;
	ulong slot;
	int rc, i;

	bit = 1ULL<<sc->index;
	lockrt(s, sc);
	if(agetl(&s->stopping) != NvStopNone || finddispatchable(s, sc, &slot) || trysteal(s, sc)){
		unlockrt(s);
		return;
	}
	/* Re-read behind the all-shard gate: a remote wake can remove a
	 * timer between idlestep and here. Termination uses the heap itself. */
	sc->wakeatvalid = nvprocnextdeadline(&s->runtime, sc->index, &sc->wakeat);
	nvstoptestcredits(sc);
	/* A collector can publish without the gate, including during the scan
	 * above. A pending credit requires a fresh dispatch/idle decision. */
	if(semacquire(sc->sem, 0) > 0){
		while(semacquire(sc->sem, 0) > 0)
			;
		unlockrt(s);
		return;
	}
	for(i=0; sc->index==0 && i<s->ndevice; i++){
		if(agetl(&s->devices[i]->ready) || (s->devices[i]->port!=nil && agetl(&s->devices[i]->port->exited))){
			unlockrt(s);
			return;
		}
	}
	/* DEL may have supplied a credit that the stale-credit drain consumed.
	 * After this check a new DEL leaves its credit for the actual wait. */
	if(agetl(&s->stopping) != NvStopNone){
		unlockrt(s);
		return;
	}
	aswapv(&s->idlemask, agetv(&s->idlemask) | bit);
	if(machineidle(s)){
		clearidle(s, sc->index);
		/* Commit the idle decision while the snapshot is still protected.
		 * Do not drop the gate then reacquire it to set stopping. */
		publishstop(s, NvStopIdle);
		wakeall(s);
		unlockrt(s);
		return;
	}
	due = 0;
	if(sc->wakeatvalid){
		due = sc->wakeat;
		if(s->clock.now != prodnow)
			due = clockns() + 1000000ULL * deadlinems(s, sc->wakeat);
	}
	sc->sleeps++;
	unlockrt(s);
	if(due && sc->timerpid <= 0 && starttimer(sc) < 0){
		stopmachine(s, NvStopError, "cannot start deadline timer");
		return;
	}
	if(sc->timerpid > 0)
		settimer(sc, due);
	if(sc->beforewait != nil)
		sc->beforewait(s, sc);
	start = clockns();
	rc = semacquire(sc->sem, 1);
	sc->sleepns += clockns()-start;
	lockrt(s, sc);
	clearidle(s, sc->index);
	if(rc > 0)
		sc->wakesrecv++;
	unlockrt(s);
}

static void
schedproc(NvScheduler *s, NvSched *sc)
{
	char err[256];
	int rc;

	while(agetl(&s->stopping) == NvStopNone){
		rc = step(s, sc, NvNil, 1, err, sizeof err);
		if(rc == NvSchedProgress)
			continue;
		if(rc == NvSchedDone){
			stopmachine(s, NvStopDone, nil);
			break;
		}
		if(rc == NvSchedError){
			stopmachine(s, NvStopError, err);
			break;
		}
		idle(s, sc);
	}
	jointimer(sc);
	if(gcdrain(s, sc, err, sizeof err) < 0){
		lockrt(s, sc);
		aswapl(&s->stopping, NvStopError);
		snprint(s->stoperr, sizeof s->stoperr, "sched %d: %s", sc->index, err);
		unlockrt(s);
	}
	if(sc->index != 0)
		childfinished(s->finished);
}

enum {
	NvFinishwaitms = 60000,
};

void
nvmachineprepare(NvScheduler *s)
{
	s->stoperr[0] = 0;
	aswapv(&s->idlemask, 0);
	aswapl(&s->stopping, NvStopNone);
	s->needsreset = 0;
}

int
nvmachinerun(NvScheduler *s, char *err, int nerr)
{
	int i, started, pid, rc;

	if(s->needsreset)
		nvmachineprepare(s);
	s->needsreset = 1;
	started = 0;
	for(i = 1; i < s->nsched; i++){
		pid = rfork(RFPROC|RFMEM|RFNOWAIT);
		if(pid < 0){
			stopmachine(s, NvStopError, "system_limit: cannot fork a scheduler proc");
			break;
		}
		if(pid == 0){
			schedproc(s, s->sched[i]);
			_exits(nil);
		}
		started++;
	}
	schedproc(s, s->sched[0]);
	for(i = 0; i < started; i++){
		while((rc = tsemacquire(s->finished, NvFinishwaitms)) < 0)
			;
		if(rc == 0)
			sysfatal("nervous: nvmachinerun: a scheduler proc never finished");
	}
	stopdevices(s,1);
	switch(agetl(&s->stopping)){
	case NvStopDone:
		return NvSchedDone;
	case NvStopIdle:
		return NvSchedIdle;
	case NvStopInterrupt:
		snprint(err, nerr, "interrupted");
		return NvSchedError;
	default:
		snprint(err, nerr, "%s", s->stoperr[0] ? s->stoperr : "scheduler stopped for no recorded reason");
		return NvSchedError;
	}
}
#endif /* !NVDARWIN */
