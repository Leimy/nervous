#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../../include/nervous.h"
#include "../../include/nvbc.h"
#include "../../include/nvvm.h"
#include "../../include/nvexec.h"
#include "../../include/nvproc.h"
#include "../../include/nvsched.h"
#include "../../include/nvcompile.h"
#include "modules.h"
#include "repl.h"

typedef struct Image Image;
struct Image {
	NvModule *module;
	Image *next;
};

typedef struct {
	char *name;
	NvFrag *value;
} Binding;

typedef struct {
	char *path, *libdir;
	Program *unit;
	uint generation, serial;
	Binding bindings[NvMaxreg];
	int nbind;
	NvScheduler vm;
	NvTerm pid;
	NvLimits limits;
	uvlong worklimit;
	Biobuf out, err;
	Image *images;
} Shell;

static char*
copystr(char *s)
{
	char *p = strdup(s);
	if(p == nil) sysfatal("out of memory");
	return p;
}

static Program*
parse(char *name, char *src)
{
	Parser p;
	Program *pr;

	pr = parseprogram(&p, name, src, strlen(src));
	if(pr == nil) sysfatal("%s", p.err);
	return pr;
}

static NvModule*
compile(Shell *s, char *expression)
{
	Program *pr;
	Fn **slot;
	NvModule *m;
	Fmt f;
	char *src, err[256];
	int i;

	fmtstrinit(&f);
	fmtprint(&f, "fn prompt(");
	for(i=0; i<s->nbind; i++)
		fmtprint(&f, "%s%s", i ? "," : "", s->bindings[i].name);
	fmtprint(&f, ") {\n%s\n}\n", expression);
	src = fmtstrflush(&f);
	if(src == nil) sysfatal("out of memory");
	pr = parse("<prompt>", src);
	free(src);
	if(pr->fns == nil || pr->fns->next != nil || pr->fns->clauses->next != nil)
		sysfatal("expected a prompt expression");
	/* The internal entry cannot collide with any source-level identifier. */
	free(pr->fns->name);
	pr->fns->name = copystr("$prompt");
	/* Keep the loaded definitions and prior lambda sites at stable
	 * indices. Earlier prompts are compiled, never evaluated again. */
	nvlinkprompt(s->unit, pr->fns, s->path);
	for(slot=&s->unit->fns; *slot!=nil; slot=&(*slot)->next)
		;
	*slot = pr->fns;
	m = nvcompile(s->unit, err, sizeof err);
	if(m == nil || nvverify(m, err, sizeof err)<0)
		sysfatal("%s", err);
	m->generation = s->generation;
	if(strcmp(m->func[m->nfunc-1].name, "$prompt") != 0){
		/* Only a prompt that defined anonymous code needs a slot.
		 * A failed command rolls back with the rest of the session. */
		free(pr->fns->name);
		pr->fns->name = smprint("$saved%ud", s->serial++);
		if(pr->fns->name == nil) sysfatal("out of memory");
		pr->fns = nil;
	}else
		*slot = nil;
	programfree(pr);
	return m;
}

/* Preserve each code image while any actor is executing it. Function and
 * constant indices in a suspended frame always refer to that same image. */
static void
sweepimages(Shell *s)
{
	Image **link, *image;
	NvExec *e;
	ulong i;

	for(link=&s->images; (image=*link)!=nil; ){
		for(i=0; i<s->vm.runtime.nslot; i++){
			e = nvprocat(&s->vm.runtime,i)->exec;
			if(e != nil && e->module == image->module) break;
		}
		if(i == s->vm.runtime.nslot && image->module != s->vm.module){
			*link = image->next;
			nvmodulefree(image->module);
			free(image);
		}else
			link = &image->next;
	}
}

static NvFrag*
evaluate(Shell *s, NvModule *m)
{
	NvHeap heap;
	NvTerm values[NvMaxreg], args;
	NvExec *e;
	NvProcess *p;
	NvFrag *result;
	NvIO io;
	Image *image;
	char err[256];
	int i, state;

	image = malloc(sizeof *image);
	if(image == nil) sysfatal("out of memory");
	image->module = m;
	image->next = s->images;
	s->images = image;
	if(s->pid == NvNil){
		if(nvschedinit(&s->vm,m,&s->limits,1,1000,err,sizeof err)<0 ||
		   nvprocspawn(&s->vm.runtime,&s->pid,err,sizeof err)<0)
			sysfatal("%s",err);
		nvschedsetworklimit(&s->vm,s->worklimit);
		io.out = &s->out;
		io.err = &s->err;
		nvschedsetio(&s->vm,&io);
	}
	s->vm.module = m;
	p = nvprocat(&s->vm.runtime,nvpidslot(s->pid));
	for(i=0; i<s->nbind; i++)
		values[i] = s->bindings[i].value->root;
	nvheapinit(&heap,0);
	args = nvtuple(&heap,values,s->nbind);
	e = mallocz(sizeof *e,1);
	if(e == nil || args == NvNil) sysfatal("out of memory");
	if(nvexecinit(e,m,"$prompt",args,s->limits.maxheap,nil,0,err,sizeof err)<0)
		sysfatal("%s",err);
	nvheapfree(&heap);
	e->countedloops = 1;
	nvexecsethost(e,&s->vm.host);
	nvexecsetworklimit(e,s->worklimit);
	e->gcstress = s->limits.gcstress;
	p->exec = e;
	if(p->state == Prrunning && nvprocyield(&s->vm.runtime,s->pid,err,sizeof err)<0)
		sysfatal("%s",err);
	for(;;){
		state = nvschedstepkeep(&s->vm,s->pid,err,sizeof err);
		if(!nvprocalive(&s->vm.runtime,s->pid))
			sysfatal("prompt exited or faulted: %s",s->vm.lastfault);
		if(state == NvSchedError) sysfatal("%s",err);
		if(state == NvSchedIdle) sysfatal("receive blocked: no runnable actor");
		if(e->state == NvDone) break;
	}
	result = e->result;
	e->result = nil;
	p->exec = nil;
	nvexecfree(e);
	free(e);
	sweepimages(s);
	return result;
}

static char*
binding(char **line)
{
	Lexer l;
	Token a, b;
	char *name = nil;

	lexinit(&l,"<prompt>",*line,strlen(*line));
	a = lexnext(&l);
	if(a.kind == Tident){
		b = lexnext(&l);
		if(b.kind == Tassign){
			name = copystr(a.text);
			*line += l.p;
		}
		tokenfree(&b);
	}
	tokenfree(&a);
	return name;
}

static void
command(Shell *s, char *line)
{
	NvModule *m;
	NvFrag *value;
	char *name, *source;
	long n;
	int i;

	if(strncmp(line,":load ",6)==0){
		line += 6;
		while(*line==' ' || *line=='\t') line++;
		if(!*line) sysfatal("usage: :load file.nv");
		free(s->path);
		programfree(s->unit);
		s->path = copystr(line);
		source = nvreadsource(s->path,&n);
		if(strlen(source)!=n) sysfatal("NUL in module source");
		s->unit = parse(s->path, source);
		free(source);
		nvlinksource(s->unit, s->path, s->libdir);
		if(++s->generation == 0) sysfatal("load limit exceeded");
		s->serial = 0;
		m = compile(s,"'ok");
		nvmodulefree(m);
		print("loaded %s\n",s->path);
		return;
	}
	if(*line==':') sysfatal("commands: :load file.nv, :quit");
	name = binding(&line);
	value = evaluate(s,compile(s,line));
	if(name != nil){
		for(i=0; i<s->nbind; i++)
			if(strcmp(s->bindings[i].name,name)==0) break;
		if(i == s->nbind){
			if(i >= nelem(s->bindings)) sysfatal("too many bindings");
			s->bindings[i].name = name;
			s->nbind++;
		}else{
			free(name);
			nvfragfree(s->bindings[i].value);
		}
		s->bindings[i].value = value;
	}
	if(nvtermprint(&s->out,value->root)<0) sysfatal("cannot print result");
	Bputc(&s->out,'\n');
	Bflush(&s->out);
	if(name == nil) nvfragfree(value);
}

/* Between lines, run ready actors and service due timers. With no runnable
 * actors or timers the command pipe itself is the sleep/wakeup mechanism. */
static void
awaitline(Shell *s, int fd)
{
	NvRunq *q;
	Dir *d;
	uvlong due, now;
	char err[128];
	int timer;

	if(s->pid == NvNil) return;
	q = s->vm.sched[0]->runq;
	for(;;){
		timer = nvprocnextdeadline(&s->vm.runtime,0,&due);
		if(!q->nrunnable && !timer) return;
		d = dirfstat(fd);
		if(d == nil) sysfatal("prompt pipe: %r");
		if(d->length){ free(d); return; }
		free(d);
		now = s->vm.clock.now(s->vm.clock.aux);
		if(q->nrunnable || (timer && due<=now)){
			if(nvschedstep(&s->vm,err,sizeof err)==NvSchedError)
				sysfatal("%s",err);
		}else
			sleep(10);
	}
}

static void
session(Shell *s, int fd)
{
	ulong length;
	int commit[2], pid;
	char ack, *line;

	for(;;){
		awaitline(s,fd);
		if(readn(fd,&length,sizeof length)!=sizeof length || length==0) break;
		line = malloc(length+1);
		if(line==nil || readn(fd,line,length)!=length) sysfatal("prompt input");
		line[length]=0;
		/* Ordinary rfork copies the VM heap. Keep the last committed VM
		 * until the candidate parses, executes and binds successfully.
		 * No native device or off-process collector runs in this session. */
		if(pipe(commit)<0) sysfatal("checkpoint: %r");
		pid = rfork(RFPROC|RFFDG|RFNOWAIT);
		if(pid<0) sysfatal("checkpoint fork: %r");
		if(pid==0){
			close(commit[0]);
			command(s,line);
			if(write(commit[1],"C",1)!=1) sysfatal("commit: %r");
			close(commit[1]);
		}else{
			close(commit[1]);
			if(read(commit[0],&ack,1)==1) _exits(nil);
			close(commit[0]);
		}
		free(line);
		if(write(fd,"R",1)!=1) break;
	}
	if(write(fd,"Q",1)!=1) _exits("prompt closed");
	_exits(nil);
}

void
nvrepl(char *dir, uvlong heaplimit, uvlong worklimit, int stress)
{
	Shell *s;
	Biobuf in;
	int fd[2], pid, interactive;
	char *line, *p, path[256], ack;
	ulong n;

	if(pipe(fd)<0) sysfatal("session pipe: %r");
	pid = rfork(RFPROC|RFFDG|RFNOWAIT);
	if(pid<0) sysfatal("session fork: %r");
	if(pid==0){
		close(fd[0]);
		s = mallocz(sizeof *s,1);
		if(s==nil) sysfatal("out of memory");
		s->path = copystr("<prompt>");
		s->libdir = dir;
		s->unit = mallocz(sizeof *s->unit, 1);
		if(s->unit == nil) sysfatal("out of memory");
		s->limits.maxprocess = 65536;
		s->limits.maxmailbox = 2*1024*1024;
		s->limits.maxmessage = 128*1024;
		s->limits.maxheap = heaplimit;
		s->limits.maxframe = 1024;
		s->limits.maxtermdepth = NvMaxtermdepth;
		s->limits.maxduration = NvMaxduration;
		s->limits.maxatom = 65536;
		s->limits.gcstress = stress;
		s->worklimit = worklimit;
		Binit(&s->out,1,OWRITE);
		Binit(&s->err,2,OWRITE);
		session(s,fd[1]);
	}
	close(fd[1]);
	interactive = fd2path(0,path,sizeof path)==0 && strcmp(strrchr(path,'/') ? strrchr(path,'/')+1 : path,"cons")==0;
	Binit(&in,0,OREAD);
	for(;;){
		if(interactive) fprint(2,"nv> ");
		line = Brdstr(&in,'\n',1);
		if(line==nil) break;
		p = line+strlen(line);
		while(p>line && strchr(" \t\r",p[-1])) *--p=0;
		p = line;
		while(*p==' ' || *p=='\t') p++;
		n = strlen(p);
		if(strcmp(p,":quit")==0){ free(line); break; }
		if(n && strncmp(p,"//",2)!=0){
			if(write(fd[0],&n,sizeof n)!=sizeof n || write(fd[0],p,n)!=n ||
			   read(fd[0],&ack,1)!=1 || ack!='R') sysfatal("session lost");
		}
		free(line);
	}
	n = 0;
	if(write(fd[0],&n,sizeof n)!=sizeof n || read(fd[0],&ack,1)!=1 || ack!='Q')
		sysfatal("session shutdown");
	close(fd[0]);
	exits(nil);
}
