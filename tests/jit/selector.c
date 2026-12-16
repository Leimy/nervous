/* Compile the private selector into the grant oracle, without exporting a
 * runtime mutation API. This replaces loopjit.o only for that test. */
#include "../../lib/loopjit.c"
#include "nvproc.h"
#include "nvsched.h"

extern void compare(NvExec*, NvExec*, int);

static void
policy(void)
{
	NvExec a, b;
	int i;

	memset(&a, 0, sizeof a);
	memset(&b, 0, sizeof b);
	if(NvLoopSlots != 5 || findhint(&a, 0, 0) || a.loopcache)
		sysfatal("unexpected history on resume");
	failhint = 1;
	for(i = 1; i <= 16; i++)
		if(selectloop(&a, 0) || a.loopcache)
			sysfatal("allocation failure");
	failhint = 0;
	if(a.loopretry != 15 || a.loopshift != 4)
		sysfatal("retry limit");
	for(i = 0; i < 15; i++)
		if(selectloop(&a, 0))
			sysfatal("early allocation retry");
	for(i = 0; i < NvLoopSlots; i++)
		if(!selectloop(&a, i))
			sysfatal("initial direct choice");
	if(a.loopshift || !selectloop(&b, 0) || a.loopcache == b.loopcache)
		sysfatal("cache isolation");
	observe(&a, 0, 0, 249, 0);
	observe(&a, 0, 0, 1000, 1);
	if(!selectloop(&a, 0))
		sysfatal("short grant or immediate exit suppressed direct");
	observe(&a, 0, 1, 1, 0);
	if(a.loopcache[0].useful != 1 || !selectloop(&a, 0))
		sysfatal("lost late commit");
	observe(&a, 0, 0, 250, 0);
	if(selectloop(&a, 0) || !preferred(&b, 0))
		sysfatal("miss at threshold or shared history");
	for(i = 1; i < Hot; i++)
		if(selectloop(&a, 0))
			sysfatal("short cooldown");
	if(!selectloop(&a, 0))
		sysfatal("no retry after cooldown");
	observe(&a, 0, 0, 1000, 0);
	if(selectloop(&a, 0))
		sysfatal("ignored full miss");
	for(i = 1; i <= NvLoopSlots; i++)
		if(!selectloop(&a, i))
			sysfatal("preference leaked across slots");
	observe(&a, 0, 1, 1000, 0);
	if(findhint(&a, 0, 0) || !selectloop(&a, 0) || a.loopcache[0].delay)
		sysfatal("revived evicted slot");
	nvexecfree(&a);
	nvexecfree(&b);
	if(a.loopcache || b.loopcache)
		sysfatal("cache retained after teardown");
}

/* Two executors share the report function but give it different amounts
 * of work. Stop the interpreter at each actual JIT yield, then move roots. */
void
selectorgrants(NvModule *m, NvTerm arg, int arm)
{
	static NvSched sc;
	NvExec ref[2], jit[2], *a, *b;
	char err[128], *job;
	int i, pass, turns, done, state, caches, moved;
	uvlong start, used;

	policy();
	caches = moved = 0;
	for(pass = 0; pass < 3; pass++){
		failhint = pass == 2;
		for(i = 0; i < 2; i++){
			job = i ? "large" : "small";
			if(nvexecinit(&ref[i],m,job,arg,0,nil,0,err,sizeof err)<0 ||
			   nvexecinit(&jit[i],m,job,arg,0,nil,0,err,sizeof err)<0)
				sysfatal("init: %s", err);
			ref[i].traceon = 1;
			jit[i].countedloops = 1;
		}
		done = 0;
		for(turns = 0; done < 2; turns++){
			if(turns > 10000)
				sysfatal("stalled selector");
			i = turns%2;
			a = &ref[i];
			b = &jit[i];
			if(b->state == NvDone)
				continue;
			start = b->reductions;
			b->sched = &sc;
			state = nvexecruninline(b, 1000);
			b->sched = nil;
			used = b->reductions-start;
			if(!used || used > 1001 || (used > 1000 && b->loopresume) ||
			   (state != NvYield && state != NvDone))
				sysfatal("bad grant %llud", used);
			if(nvexecruninline(a, used > 1000 ? 1000 : used) != state)
				sysfatal("selector event");
			compare(a, b, 1000);
			if(state == NvDone){
				if(b->loopresume || nvtermequal(a->result->root,b->result->root) != 1)
					sysfatal("selector answer");
				done++;
			}else{
				if(nvexeccollect(a,0)<0 || nvexeccollect(b,0)<0)
					sysfatal("selector GC");
				compare(a, b, 1000);
				if(b->loopcache)
					moved++;
			}
		}
		if(jit[0].loopcache && jit[0].loopcache == jit[1].loopcache)
			sysfatal("shared cache");
		for(i = 0; i < 2; i++){
			if(jit[i].loopcache){
				if(!arm || failhint)
					sysfatal("unexpected selector history");
				caches++;
			}
			nvexecfree(&ref[i]);
			nvexecfree(&jit[i]);
		}
	}
	failhint = 0;
	if(arm && !childresume && (caches < 2 || !moved))
		sysfatal("adaptive path not exercised");
	print("ok - selector thresholds, eviction, allocation retry, %d actor caches, %d moving GCs with history\n",
		caches, moved);
}
