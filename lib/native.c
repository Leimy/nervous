#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../include/nvbc.h"
#include "../include/nvvm.h"
#include "../include/nvexec.h"
#include "../include/nvproc.h"
#include "../include/nvsched.h"
#include "../include/nvnative.h"

/* Bind only after verification. Compare serialized fields; atom IDs,
 * resolved calls and loop descriptors are filled separately at run time. */
static DerivedImage*
matchimage(NvModule *m)
{
	DerivedImage *p;
	DerivedFunc *s;
	NvConst *k;
	NvFunc *f;
	int i, j;

	for(i = 0; i < nvnnativeimages; i++){
		p = &nvnativeimages[i];
		if(p->nconst != m->nconst || p->nfunc != m->nfunc)
			continue;
		for(j = 0; j < m->nconst; j++){
			k = &m->konst[j];
			if(k->kind != p->pool[j].kind)
				break;
			if(k->kind == Kint || k->kind == Kfloat){
				if((uvlong)k->ival != p->pool[j].value)
					break;
			}else if(k->text == nil || strcmp(k->text, p->pool[j].text) != 0)
				break;
		}
		if(j != m->nconst)
			continue;
		for(j = 0; j < m->nfunc; j++){
			s = &p->functions[j];
			f = &m->func[j];
			if(f->nreg != s->nreg || f->ninsn != s->ninsn || strcmp(f->name, s->name) != 0 ||
			   memcmp(f->insn, s->insn, f->ninsn * sizeof(NvInsn)) != 0)
				break;
		}
		if(j == m->nfunc)
			return p;
	}
	return nil;
}

DerivedFunc*
nvnativeimage(NvModule *m)
{
	DerivedImage *image;

	image = matchimage(m);
	return image == nil ? nil : image->functions;
}

/* Called while the CLI still owns the freshly loaded module exclusively. */
int
nvnativeprepare(NvModule *m, char *err, int nerr)
{
	DerivedImage *image;
	DerivedFunc *src, *dst;
	NvFunc *f;
	NvInsn *code;
	int i;

	image = matchimage(m);
	if(image == nil || image->replacement == 0)
		return 0;
	src = image->functions;
	dst = nvnativeimages[image->replacement-1].functions;
	for(i=0; i<m->nfunc; i++){
		if(src[i].insn == dst[i].insn && src[i].nreg == dst[i].nreg)
			continue;
		f = &m->func[i];
		code = malloc(dst[i].ninsn * sizeof *code);
		if(code == nil){ snprint(err,nerr,"out_of_memory"); return -1; }
		memmove(code, dst[i].insn, dst[i].ninsn * sizeof *code);
		free(f->insn);
		f->insn = code;
		f->ninsn = dst[i].ninsn;
		f->nreg = dst[i].nreg;
	}
	return nvverify(m, err, nerr);
}

/* The leaf allocates nothing and commits only complete recur iterations.
 * A side exit leaves the next iteration at the same bytecode header. */
uvlong
nvnativerun(NvExec *e, NvFunc *f, NvTerm *regs, uvlong budget, uvlong *nextcost)
{
	DerivedEntry *entry;
	NvSched *sc;
	uvlong visits, iterations, used;

	*nextcost = 0;
	if(e->traceon || e->gcstress || e->gcpending || e->gcretry || e->guardfail >= 0 ||
	   e->heap.maxwords != 0 || e->work.max != 0 || e->work.count >= NvWorkunit)
		return 0;
	entry = &nvnativeentries[f->loop.criterion];
	if((uvlong)e->sp + entry->stack > e->nstack || (uvlong)e->nframe + entry->depth > e->maxframe)
		return 0;
	visits = e->work.count;
	iterations = 0;
	used = entry->execute(e->module, regs+1, budget, &visits, &iterations, nextcost);
	if(used != 0){
		regs[0] = NvNil;
		memset(regs + entry->arity + 1, 0, (f->nreg - entry->arity - 1) * sizeof(NvTerm));
		e->work.count = visits;
		sc = e->sched;
		if(sc != nil){
			sc->nativebatches++;
			sc->nativeiterations += iterations;
		}
	}
	return used;
}
