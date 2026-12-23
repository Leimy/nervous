#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../../include/nervous.h"
#include "../../include/nvbc.h"
#include "../../include/nvcompile.h"
#include "modules.h"

/* All units use one explicit source directory. Lookup and name rewriting
 * finish before any function list is transferred to the root program. */
typedef struct Unit Unit;
struct Unit {
	char *name;
	Program *program;
	int loading;
	Unit *next;
};

static Unit*
lookup(Unit *units, char *name)
{
	for(; units!=nil; units=units->next)
		if(strcmp(units->name,name)==0)
			return units;
	return nil;
}

static void
dependencies(Unit **units, Program *pr, char *dir, int depth)
{
	Import *im;
	Unit *u;
	Parser *p;
	char *path, *src;
	long n;

	for(im=pr->imports; im!=nil; im=im->next){
		u = lookup(*units,im->name);
		if(u!=nil){
			if(u->loading) sysfatal("import cycle through %s",im->name);
			continue;
		}
		if(depth>=32) sysfatal("import nesting exceeds 32 at %s",im->name);
		u = mallocz(sizeof *u,1);
		p = malloc(sizeof *p);
		path = smprint("%s/%s.nv",dir,im->name);
		if(u==nil || p==nil || path==nil) sysfatal("out of memory");
		u->name = strdup(im->name);
		if(u->name==nil) sysfatal("out of memory");
		u->next = *units;
		*units = u;
		src = nvreadsource(path,&n);
		u->program = parseprogram(p,path,src,n);
		if(u->program==nil) sysfatal("%s",p->err);
		free(src);
		free(p);
		free(path);
		u->loading = 1;
		dependencies(units,u->program,dir,depth+1);
		u->loading = 0;
	}
}

static void
qualify(char **name, char *prefix)
{
	char *s;

	s = smprint("%s.%s",prefix,*name);
	if(s==nil) sysfatal("out of memory");
	free(*name);
	*name = s;
}

static void walk(Expr*, Unit*, Unit*);

static void
clauses(Clause *c, Unit *u, Unit *units)
{
	Exprs *x;

	for(; c!=nil; c=c->next){
		for(x=c->patterns; x!=nil; x=x->next)
			walk(x->expr,u,units);
		walk(c->guard,u,units);
		walk(c->body,u,units);
	}
}

static void
walk(Expr *e, Unit *u, Unit *units)
{
	Exprs *x;
	Import *im;
	Unit *target;
	Fn *f;
	char *dot;

	if(e==nil) return;
	if((e->kind==Efun && e->text!=nil) || e->kind==Ecall || e->kind==Espawn || e->kind==Espawnmonitor){
		dot = strchr(e->text,'.');
		if(dot!=nil){
			*dot = 0;
			for(im=u->program->imports; im!=nil; im=im->next)
				if(strcmp(im->name,e->text)==0) break;
			if(im==nil) sysfatal("%s:%d: missing import %s",u->name,e->span.line,e->text);
			target = lookup(units->next,im->name);
			*dot = '.';
			/* A REPL prompt sees the frozen, already qualified unit. */
			if(target == nil){
				for(f=u->program->fns; f!=nil; f=f->next)
					if(strcmp(f->name,e->text)==0 && f->exported) break;
			}else{
				for(f=target->program->fns; f!=nil; f=f->next)
					if(strcmp(f->name,dot+1)==0 && f->exported) break;
			}
			if(f==nil) sysfatal("%s:%d: %s is not exported",u->name,e->span.line,e->text);
		}else if(u!=units && !nvreserved(e->text))
			qualify(&e->text,u->name);
	}
	walk(e->left,u,units);
	walk(e->right,u,units);
	for(x=e->list; x!=nil; x=x->next)
		walk(x->expr,u,units);
	clauses(e->clauses,u,units);
}

void
nvlinkprompt(Program *pr, Fn *prompt, char *file)
{
	Unit root;

	memset(&root, 0, sizeof root);
	root.program = pr;
	root.name = file;
	clauses(prompt->clauses, &root, &root);
}

void
nvlinksource(Program *pr, char *file, char *libdir)
{
	Unit root, *units, *u, *next;
	Fn *f;
	char *dir, *slash;

	dir = strdup(file);
	if(dir==nil) sysfatal("out of memory");
	slash = strrchr(dir,'/');
	if(slash!=nil) *slash = 0;
	if(libdir==nil) libdir = slash==nil ? "." : *dir ? dir : "/";
	units = nil;
	dependencies(&units,pr,libdir,0);
	root.program = pr;
	root.name = file;
	root.next = units;
	for(u=&root; u!=nil; u=u->next)
		for(f=u->program->fns; f!=nil; f=f->next){
			if(u!=&root && nvreserved(f->name)) sysfatal("reserved intrinsic %s",f->name);
			clauses(f->clauses,u,&root);
		}
	for(u=units; u!=nil; u=next){
		for(f=u->program->fns; f!=nil; f=f->next)
			qualify(&f->name,u->name);
		fnappend(&pr->fns,u->program->fns);
		u->program->fns = nil;
		next = u->next;
		programfree(u->program);
		free(u->name);
		free(u);
	}
	free(dir);
}
