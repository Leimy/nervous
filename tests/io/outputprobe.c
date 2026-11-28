#include <u.h>
#include <libc.h>
#include <fcall.h>
#include <thread.h>
#include <9p.h>

enum { Drain, Close, Del, Broken, Short };

/* These belong to the private server process. srv dispatches serially. */
static int testmode, arrived, nwrites, completed;
static Req *pending;
static uchar payload[] = {0, 255, 65};

static void
sinkwrite(Req *r)
{
	if(strcmp(r->fid->file->name, "release")==0){
		if(testmode!=Drain || pending==nil || r->ifcall.count!=1)
			sysfatal("unexpected drain");
		pending->ofcall.count = sizeof payload;
		respond(pending, nil);
		pending = nil;
		completed++;
		r->ofcall.count = 1;
		respond(r, nil);
		return;
	}
	if(++nwrites!=1 || r->ifcall.count!=sizeof payload ||
	   memcmp(r->ifcall.data,payload,sizeof payload)!=0)
		sysfatal("unexpected stdout request");
	if(testmode==Short){
		r->ofcall.count = 2;
		respond(r, nil);
		completed++;
		return;
	}
	/* The write cannot return until release or flush answers this request. */
	pending = r;
	if(write(arrived,"W",1)!=1) sysfatal("arrival: %r");
}

static void
sinkflush(Req *r)
{
	if(pending!=nil && r->oldreq==pending){
		if(testmode!=Close && testmode!=Del) sysfatal("unexpected stdout flush");
		respond(pending, "interrupted");
		pending = nil;
		completed++;
	}
	respond(r, nil);
}

static int
startsink(int mode, int *event)
{
	int p[2], notifyfd[2], pid;
	Srv s;
	File *f;

	if(pipe(p)<0 || pipe(notifyfd)<0) sysfatal("sink pipes: %r");
	pid = rfork(RFPROC|RFFDG|RFNOTEG);
	if(pid<0) sysfatal("sink fork: %r");
	if(pid==0){
		close(p[0]); close(notifyfd[0]);
		testmode = mode;
		arrived = notifyfd[1];
		memset(&s,0,sizeof s);
		s.infd = s.outfd = p[1];
		s.write = sinkwrite;
		s.flush = sinkflush;
		s.tree = alloctree(nil,nil,0555,nil);
		f = createfile(s.tree->root,"sink",nil,0222,nil);
		if(f==nil) sysfatal("create sink: %r");
		closefile(f);
		f = createfile(s.tree->root,"release",nil,0222,nil);
		if(f==nil) sysfatal("create release: %r");
		closefile(f);
		srv(&s);
		exits(nwrites==1 && completed==1 && pending==nil ? nil : "incomplete stdout request");
	}
	close(p[1]); close(notifyfd[1]);
	*event = notifyfd[0];
	if(mount(p[0],-1,"/mnt/temp",MREPL,"")<0) sysfatal("mount sink: %r");
	return pid;
}

static void
one(char *bin, char *flag, char *file, char *nproc, int mode)
{
	Waitmsg *w;
	char text[256], *want, seen;
	uchar command;
	int p[2], wr, signal[2], report[2], pid, n, total, server, event, release;

	server = event = -1;
	if(mode==Broken){
		if(pipe(p)<0) sysfatal("broken pipe: %r");
		close(p[0]);
		wr = p[1];
	}else{
		server = startsink(mode, &event);
		wr = open("/mnt/temp/sink",OWRITE);
	}
	if(wr<0 || pipe(signal)<0 || pipe(report)<0) sysfatal("stdio setup: %r");
	pid = rfork(RFPROC|RFFDG|RFNOTEG);
	if(pid<0) sysfatal("fork: %r");
	if(pid==0){
		dup(signal[0],0); dup(wr,1); dup(report[1],2);
		close(wr); close(signal[0]); close(signal[1]); close(report[0]); close(report[1]);
		if(event>=0) close(event);
		if(mode==Broken || mode==Short)
			execl(bin,"nervous","-O","-p",nproc,flag,file,"writeonly",nil);
		else
			execl(bin,"nervous","-O","-I","-p",nproc,flag,file,"gated","37",nil);
		sysfatal("exec: %r");
	}
	close(wr); close(signal[0]); close(report[1]);
	if(mode!=Broken && mode!=Short){
		if(read(event,&seen,1)!=1 || seen!='W') sysfatal("write never reached sink");
		command = mode==Close;
		if(write(signal[1],&command,1)!=1) sysfatal("release peer: %r");
		if(readn(report[0],text,10)!=10 || memcmp(text,"'progress\n",10)!=0)
			sysfatal("peer failed to progress while output blocked");
	}
	close(signal[1]);
	switch(mode){
	case Drain:
		release = open("/mnt/temp/release",OWRITE);
		if(release<0 || write(release,"D",1)!=1) sysfatal("drain: %r");
		close(release);
		want = "${37, ${'ok, 3}}\n";
		break;
	case Close: want = "${37, ${'error, 'closed}}\n"; break;
	case Del:
		if(postnote(PNGROUP,pid,"interrupt")<0) sysfatal("DEL: %r");
		want = "scheduler: interrupted\n";
		break;
	case Short: want = "${'ok, 2}\n"; break;
	default: want = "${'error, 'io_error}\n"; break;
	}
	total = 0;
	while(total<sizeof text-1 && (n=read(report[0],text+total,sizeof text-1-total))>0)
		total += n;
	text[total] = 0;
	w = wait();
	if(w==nil || w->pid!=pid || (mode==Del ? strstr(w->msg,"run")==nil : w->msg[0]!=0) || strcmp(text,want)!=0)
		sysfatal("N=%s mode=%d result [%s] expected [%s], status %s",nproc,mode,text,want,w ? w->msg : "missing");
	free(w);
	close(report[0]);
	if(server>=0){
		close(event);
		if(unmount(nil,"/mnt/temp")<0) sysfatal("unmount sink: %r");
		w = wait();
		if(w==nil || w->pid!=server || w->msg[0]!=0) sysfatal("stdout sink status");
		free(w);
	}
	print("ok - stdout %s N=%s %s\n",flag,nproc,
		mode==Drain ? "peer progress, bytes and count" : mode==Close ? "close during write" :
		mode==Del ? "DEL during write" : mode==Short ? "short count without retry" : "closed pipe error");
}

void
main(int argc, char **argv)
{
	char *ns[] = {"1","2","4"};
	int i;
	if(argc!=4) sysfatal("usage: outputprobe nervous source bytecode");
	if(rfork(RFNAMEG)<0) sysfatal("private namespace: %r");
	alarm(60000);
	for(i=0; i<nelem(ns); i++){
		one(argv[1],"-r",argv[2],ns[i],Drain);
		one(argv[1],"-X",argv[3],ns[i],Drain);
		one(argv[1],"-r",argv[2],ns[i],Close);
		one(argv[1],"-r",argv[2],ns[i],Del);
		one(argv[1],"-r",argv[2],ns[i],Broken);
	}
	one(argv[1],"-r",argv[2],ns[0],Short);
	exits(nil);
}
