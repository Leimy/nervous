#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../../include/nvbc.h"
#include "../../include/nvvm.h"
#include "../../include/nvexec.h"
#include "../../include/nvproc.h"
#include "../../include/nvsched.h"

/* One inherited pipe, one request, one scheduler. The helper has a private
 * address space and descriptor group. Only the embedding touches VM terms. */
enum { Data, Eof, Badfd, Readcap = 4 };

typedef struct Reply Reply;
struct Reply {
	int n;
	uchar bytes[Readcap];
};

static void
check(int ok, char *what)
{
	if(!ok)
		sysfatal("message read: %s", what);
}

static int
reader(int input[2], int result[2], int mode, int count)
{
	int pid;
	Reply reply;

	pid = rfork(RFPROC|RFFDG);
	check(pid >= 0, "fork helper");
	if(pid == 0){
		close(input[1]);
		close(result[0]);
		if(mode == Badfd)
			close(input[0]);
		memset(&reply, 0, sizeof reply);
		if(write(result[1], "R", 1) != 1)
			_exits("handshake");
		reply.n = read(input[0], reply.bytes, count);
		if(write(result[1], &reply, sizeof reply) != sizeof reply)
			_exits("completion");
		_exits(nil);
	}
	close(input[0]);
	close(result[1]);
	return pid;
}

/* A host-serviced PID is parked between steps. Pop its real mailbox on a
 * wake before handing the runnable queue back to the VM interpreter. */
static void
park(NvRuntime *r, NvTerm pid)
{
	char err[128];

	check(nvprocdispatch(r,pid,err,sizeof err)==0, "dispatch endpoint");
	check(nvprocwait(r,pid,err,sizeof err)==0, "park endpoint");
	check(nvprocoffcpu(r,pid)==0, "release endpoint");
}

static int
drain(NvScheduler *s)
{
	int i, state;
	char err[128];

	for(i=0; i<256; i++){
		state = nvschedstep(s,err,sizeof err);
		check(state != NvSchedError,err);
		if(state != NvSchedProgress)
			return state;
	}
	sysfatal("message read: runnable fixture failed to settle");
	return NvSchedError;
}

static void
run(NvModule *m, int mode)
{
	static uchar sample[] = {0, 0xff, 65};
	NvScheduler s;
	NvLimits limits;
	NvHeap heap;
	NvTerm dev, client, arg, req, ref, from, count, fields[2], value, msg, got;
	NvFrag *request;
	Waitmsg *w;
	Reply reply;
	char err[128], ready;
	int input[2], result[2], pid, i, rc;

	memset(&limits,0,sizeof limits);
	limits.maxprocess = 3;
	limits.maxmailbox = 128;
	limits.maxmessage = 64;
	limits.maxframe = 64;
	limits.maxtermdepth = NvMaxtermdepth;
	limits.maxduration = NvMaxduration;
	limits.maxatom = 65536;
	limits.gcstress = 1;
	check(nvschedinit(&s,m,&limits,1,1,err,sizeof err)==0,err);
	nvheapinit(&heap,0);
	check(nvprocspawn(&s.runtime,&dev,err,sizeof err)==0,err);
	park(&s.runtime,dev);
	arg = nvtuple(&heap,&dev,1);
	check(nvschedspawnroot(&s,"main",arg,&client,err,sizeof err)==0,err);
	request = nil;
	for(i=0; i<128 && request==nil; i++){
		check(nvschedstep(&s,err,sizeof err)==NvSchedProgress,"client did not submit read");
		rc = nvprocpop(&s.runtime,dev,&request,err,sizeof err);
		check(rc>=0,err);
	}
	check(request!=nil,"missing request");
	park(&s.runtime,dev);
	req = request->root;
	check(nvtermkind(req)==Vtuple && nvtuplelen(req)==4 && nvtupleelem(req,0)==nvatomlookup("read"),"request shape");
	from = nvtupleelem(req,1);
	ref = nvtupleelem(req,2);
	count = nvtupleelem(req,3);
	check(from==client && nvtermkind(ref)==Vref && nvtermkind(count)==Vint &&
		nvtermint(count)==Readcap,"request address, ref or byte count");

	check(pipe(input)==0 && pipe(result)==0,"pipe setup");
	pid = reader(input,result,mode,nvtermint(count));
	check(read(result[0],&ready,1)==1 && ready=='R',"helper readiness");
	/* No input or EOF is available until the unrelated actor has run.
	 * Idle here means the embedding still owes a completion. */
	check(drain(&s)==NvSchedIdle && s.completed==1 && s.rootstate==NvRootRunning &&
		nvprocat(&s.runtime,nvpidslot(client))->state==Prwaiting,"peer progress before completion");
	if(mode==Data)
		check(write(input[1],sample,sizeof sample)==sizeof sample,"supply pipe bytes");
	close(input[1]);
	check(readn(result[0],&reply,sizeof reply)==sizeof reply,"helper completion");
	close(result[0]);
	w = wait();
	check(w!=nil && w->pid==pid && w->msg[0]==0,"helper join");
	free(w);
	if(mode==Data){
		check(reply.n==sizeof sample,"short read length");
		fields[0] = nvatom("ok");
		fields[1] = nvbin(&heap,reply.bytes,reply.n);
		value = nvtuple(&heap,fields,2);
	}else if(mode==Eof){
		check(reply.n==0,"EOF read");
		value = nvatom("eof");
	}else{
		check(reply.n<0,"failed read");
		fields[0] = nvatom("error");
		fields[1] = nvatom("io_error");
		value = nvtuple(&heap,fields,2);
	}
	fields[0] = ref;
	fields[1] = value;
	msg = nvtuple(&heap,fields,2);
	check(nvprocsend(&s.runtime,from,msg,err,sizeof err)==1,err);
	nvfragfree(request);
	nvheapfree(&heap);
	check(nvprocexit(&s.runtime,dev)==1,"endpoint retirement");
	check(drain(&s)==NvSchedDone && s.rootstate==NvRootDone && s.faulted==0,"client completion");
	got = s.rootvalue->root;
	if(mode==Data){
		check(nvtermkind(got)==Vtuple && nvtuplelen(got)==2 && nvtupleelem(got,0)==nvatomlookup("ok"),"data completion");
		got = nvtupleelem(got,1);
		check(nvtermkind(got)==Vbin && nvbinlen(got)==sizeof sample &&
			memcmp(nvbinbytes(got),sample,sizeof sample)==0,"binary after completion storage release");
	}else if(mode==Eof)
		check(got==nvatomlookup("eof"),"client EOF");
	else
		check(nvtermkind(got)==Vtuple && nvtuplelen(got)==2 &&
			nvtupleelem(got,0)==nvatomlookup("error") &&
			nvtupleelem(got,1)==nvatomlookup("io_error"),"client error");
	nvschedfree(&s);
	print("ok - message read %s, peer progressed, helper joined\n",
		mode==Data ? "binary" : mode==Eof ? "EOF" : "error");
}

/* Refusing a read must leave its bytes in the host pipe. */
static void
nativebudget(NvModule *m)
{
	NvScheduler s;
	NvLimits limits;
	NvHeap h;
	NvTerm dev, client, args;
	char err[128], c;
	int p[2];

	memset(&limits,0,sizeof limits);
	limits.maxprocess = 3;
	limits.maxmailbox = 1;
	limits.maxmessage = 64;
	limits.maxframe = 64;
	limits.maxtermdepth = NvMaxtermdepth;
	limits.maxduration = NvMaxduration;
	limits.maxatom = 65536;
	limits.gcstress = 1;
	check(nvschedinit(&s,m,&limits,2,1,err,sizeof err)==0,err);
	check(pipe(p)==0 && write(p[1],"x",1)==1,"budget pipe");
	close(p[1]);
	check(nvschedinput(&s,p[0],&dev,err,sizeof err)==0,err);
	nvheapinit(&h,0);
	args = nvtuple(&h,&dev,1);
	check(nvschedspawnroot(&s,"main",args,&client,err,sizeof err)==0,err);
	nvheapfree(&h);
	check(nvmachinerun(&s,err,sizeof err)==NvSchedDone,err);
	check(s.rootstate==NvRootFault && s.rootfaultreason==nvatomlookup("mailbox_full"),"reply reservation fault");
	nvschedfree(&s);
	check(read(p[0],&c,1)==1 && c=='x',"rejected read consumed input");
	close(p[0]);
	print("ok - native reply capacity refused before consuming stdin\n");
}

void
main(int argc, char **argv)
{
	Biobuf *in;
	NvModule *m;
	char err[256];

	if(argc!=2)
		sysfatal("usage: readtest read.nvb");
	in = Bopen(argv[1],OREAD);
	check(in!=nil,"open bytecode");
	m = nvread(in,argv[1],err,sizeof err);
	Bterm(in);
	check(m!=nil,err);
	run(m,Data);
	run(m,Eof);
	run(m,Badfd);
	nativebudget(m);
	nvmodulefree(m);
	exits(nil);
}
