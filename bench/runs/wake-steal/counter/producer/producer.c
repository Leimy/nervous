/* Included in a scratch lib/sched.c after clockns(). One scheduler, one
 * producer clock handle. The helper owns only the start/end fields until
 * it publishes dev->ready. All disk output is deferred until join. */
#include <trace.h>
static struct {
    vlong at, kind, arg;
} pev[32768];
static struct {
    vlong request, begin, end, delivered, wall;
} preadlog[4096];
static Traceevent pke[131072], pfetch[16384];
static vlong pcal[2][3];
static int pn, pr, pk, pactive, pclosed, procfd, ctl, spid, hpid;
static NvDevice *clockdev;
static ulong producer;

static void
pevent(int kind, vlong arg)
{
    if(pn == nelem(pev)) sysfatal("producer event overflow");
    pev[pn].at=clockns(); pev[pn].kind=kind; pev[pn++].arg=arg;
}

void
producerready(ulong slot)
{
    if(pactive && slot==producer) pevent(2,0);
}

static void
drainkernel(void)
{
    int i,n;
    n=read(procfd,pfetch,sizeof pfetch);
    if(n<0 || n==sizeof pfetch || n%sizeof(Traceevent)) sysfatal("producer kernel buffer: %d %r",n);
    for(i=0;i<n/sizeof(Traceevent);i++)
        if(pfetch[i].pid==spid || pfetch[i].pid==hpid){
            if(pk==nelem(pke)) sysfatal("producer kernel capture overflow");
            pke[pk++]=pfetch[i];
        }
}

static void
syncclock(int k)
{
    int i,n,found;
    drainkernel();
    n=pk;
    pcal[k][0]=clockns();
    if(write(ctl,"event",5)!=5) sysfatal("producer kernel event: %r");
    pcal[k][2]=clockns();
    drainkernel();
    found=0;
    for(i=n;i<pk;i++)
        if(pke[i].pid==spid && pke[i].etype==SUser){
            pcal[k][1]=pke[i].time;
            found++;
        }
    if(found!=1) sysfatal("producer calibration: %d events",found);
}

static void
beginproducer(void)
{
    char path[64];
    spid=getpid(); hpid=clockdev->helperpid;
    procfd=open("/proc/trace",OREAD);
    snprint(path,sizeof path,"/proc/%d/ctl",spid);
    ctl=open(path,OWRITE);
    if(procfd<0 || ctl<0 || write(ctl,"trace 1",7)!=7 ||
       write(clockdev->ctl,"trace 1",7)!=7) sysfatal("producer trace start: %r");
    syncclock(0);
    pactive=1;
    pevent(1,0);
}

static void
endproducer(void)
{
    syncclock(1);
    if(write(clockdev->ctl,"trace 0",7)!=7 || write(ctl,"trace 0",7)!=7)
        sysfatal("producer trace stop: %r");
    close(ctl); close(procfd);
    pactive=0;
    pclosed=1;
}

static void
psave(char *name, void *buf, long bytes)
{
    int fd,n;
    uchar *p=buf;
    fd=create(name,OWRITE,0666);
    if(fd<0) sysfatal("producer trace create %s: %r",name);
    while(bytes>0){
        n=write(fd,p,bytes>32768?32768:bytes);
        if(n<=0) sysfatal("producer trace write %s: %r",name);
        p+=n; bytes-=n;
    }
    close(fd);
}

void
saveproducer(void)
{
    vlong meta[3];
    if(!pclosed) return;
    meta[0]=spid; meta[1]=hpid; meta[2]=producer;
    psave("actor.bin",pev,pn*sizeof pev[0]);
    psave("clock.bin",preadlog,pr*sizeof preadlog[0]);
    psave("kernel.bin",pke,pk*sizeof pke[0]);
    psave("cal.bin",pcal,sizeof pcal);
    psave("pids.bin",meta,sizeof meta);
}
