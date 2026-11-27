#include <u.h>
#include <libc.h>
#include <fcall.h>
#include <thread.h>
#include <9p.h>

enum { Drain, Close, Del, Broken };

static void
one(char *bin, char *flag, char *file, char *nproc, int mode)
{
	Dir d, *st;
	Waitmsg *w;
	char text[256], *want;
	uchar payload[] = {0,255,65}, got[3], command;
	int p[2], r, wr, signal[2], report[2], pid, n, total, i;

	if(pipe(p)<0 || pipe(signal)<0 || pipe(report)<0)
		sysfatal("pipe setup: %r");
	r = p[0];
	wr = p[1];
	if(mode!=Broken){
		if(write(wr,"P",1)!=1) sysfatal("prefill: %r");
		nulldir(&d);
		d.length = 1;
		if(dirfwstat(r,&d)<0) sysfatal("pipe limit: %r");
	}
	pid = rfork(RFPROC|RFFDG|RFNOTEG);
	if(pid<0) sysfatal("fork: %r");
	if(pid==0){
		dup(signal[0],0); dup(wr,1); dup(report[1],2);
		close(r); close(wr); close(signal[0]); close(signal[1]); close(report[0]); close(report[1]);
		if(mode==Broken){
			char go;
			if(read(0,&go,1)!=1) sysfatal("start: %r");
			execl(bin,"nervous","-O","-p",nproc,flag,file,"writeonly",nil);
		}else
			execl(bin,"nervous","-O","-I","-p",nproc,flag,file,"gated","37",nil);
		sysfatal("exec: %r");
	}
	close(wr); close(signal[0]); close(report[1]);
	if(mode==Broken)
		close(r);
	else{
		/* Seeing the payload queued beyond the blocked prefix proves the
		 * write reached kernel flow control. Leave every byte queued. */
		n = -1;
		for(i=0; i<10000; i++){
			st = dirfstat(r);
			if(st==nil) sysfatal("stat sink: %r");
			n = st->length;
			free(st);
			if(n==1+sizeof payload) break;
			sleep(1);
		}
		if(n!=1+sizeof payload) sysfatal("write never reached full pipe, queued %d",n);
	}
	command = mode==Close;
	if(write(signal[1],&command,1)!=1) sysfatal("release peer: %r");
	close(signal[1]);
	if(mode!=Broken){
		if(readn(report[0],text,10)!=10 || memcmp(text,"'progress\n",10)!=0)
			sysfatal("peer failed to progress while output blocked");
	}
	switch(mode){
	case Drain:
		if(read(r,text,1)!=1 || text[0]!='P') sysfatal("prefill mismatch");
		if(readn(r,got,sizeof got)!=sizeof got || memcmp(got,payload,sizeof got)!=0)
			sysfatal("wrong output bytes");
		want = "${37, ${'ok, 3}}\n";
		break;
	case Close: want = "${37, ${'error, 'closed}}\n"; break;
	case Del:
		if(postnote(PNGROUP,pid,"interrupt")<0) sysfatal("DEL: %r");
		want = "scheduler: interrupted\n";
		break;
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
	if(mode!=Broken) close(r);
	print("ok - stdout %s N=%s %s\n",flag,nproc,mode==Drain ? "peer progress, bytes and count" : mode==Close ? "close while full" : mode==Del ? "DEL while full" : "closed pipe error");
}

/* A private 9P sink accepts the first two bytes of a three-byte write.
 * An implicit retry or a fabricated full count must fail the probe. */
static int nwrites;

static void
shortwrite(Req *r)
{
	static uchar payload[] = {0,255,65};

	if(++nwrites!=1 || r->ifcall.count!=sizeof payload ||
	   memcmp(r->ifcall.data,payload,sizeof payload)!=0){
		respond(r,"unexpected write");
		return;
	}
	r->ofcall.count = 2;
	respond(r,nil);
}

static void
shortcase(char *bin, char *file)
{
	Srv srvinfo;
	File *sink;
	Waitmsg *w;
	int p[2], report[2], server, child, fd, n;
	char msg[32];

	if(rfork(RFNAMEG)<0 || pipe(p)<0) sysfatal("private 9P pipe: %r");
	server = rfork(RFPROC|RFFDG|RFNOTEG);
	if(server<0) sysfatal("9P fork: %r");
	if(server==0){
		close(p[0]);
		memset(&srvinfo,0,sizeof srvinfo);
		srvinfo.infd = srvinfo.outfd = p[1];
		srvinfo.write = shortwrite;
		srvinfo.tree = alloctree(nil,nil,0555,nil);
		sink = createfile(srvinfo.tree->root,"sink",nil,0222,nil);
		if(sink==nil) sysfatal("create sink: %r");
		closefile(sink);
		srv(&srvinfo);
		exits(nwrites==1 ? nil : "write count");
	}
	close(p[1]);
	if(mount(p[0],-1,"/mnt/temp",MREPL,"")<0) sysfatal("mount short sink: %r");
	fd = open("/mnt/temp/sink",OWRITE);
	if(fd<0 || pipe(report)<0) sysfatal("short sink: %r");
	child = rfork(RFPROC|RFFDG);
	if(child<0) sysfatal("short writer fork: %r");
	if(child==0){
		dup(fd,1); dup(report[1],2);
		close(fd); close(report[0]); close(report[1]);
		execl(bin,"nervous","-O","-r",file,"writeonly",nil);
		sysfatal("exec: %r");
	}
	close(fd); close(report[1]);
	n = readn(report[0],msg,sizeof msg-1);
	close(report[0]);
	if(n<0) sysfatal("short result: %r");
	msg[n] = 0;
	w = wait();
	if(w==nil || w->pid!=child || w->msg[0]!=0 || strcmp(msg,"${'ok, 2}\n")!=0)
		sysfatal("short write result [%s]",msg);
	free(w);
	if(unmount(nil,"/mnt/temp")<0) sysfatal("unmount short sink: %r");
	w = wait();
	if(w==nil || w->pid!=server || w->msg[0]!=0) sysfatal("short sink status");
	free(w);
	print("ok - short host write reported two of three bytes, one request\n");
}

void
main(int argc, char **argv)
{
	char *ns[] = {"1","2","4"};
	int i;
	if(argc!=4) sysfatal("usage: outputprobe nervous source bytecode");
	alarm(60000);
	for(i=0; i<nelem(ns); i++){
		one(argv[1],"-r",argv[2],ns[i],Drain);
		one(argv[1],"-X",argv[3],ns[i],Drain);
		one(argv[1],"-r",argv[2],ns[i],Close);
		one(argv[1],"-r",argv[2],ns[i],Del);
		one(argv[1],"-r",argv[2],ns[i],Broken);
	}
	shortcase(argv[1],argv[2]);
	exits(nil);
}
