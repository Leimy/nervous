/* Used only by the single-scheduler, inline-GC diagnostic executable. */
enum { Read = 1, LocateGet, SearchGet, Neighbors, Queue, SeenGet, SeenPut, Nkind };
static char *labels[Nkind] = {
	"other", "read", "locateget", "searchget", "neighbors", "queue", "seenget", "seenput"
};
static uchar solver[256], target[256];
static struct {
	ulong calls, samples, rng, pick;
	uvlong ticks;
} bucket[Nkind];
static int rate, active;
static NvExec *owner;
static ulong parentfp, collections;
static uvlong starttick, startgc, gcticks;

void
hillsetup(NvModule *m)
{
	int i, seed;
	char *s;

	if(m->nfunc > nelem(target))
		sysfatal("module too large for fixed profile table");
	s = getenv("hillrate");
	rate = s ? atoi(s) : 1;
	free(s);
	if(rate != 0 && rate != 1 && rate != 16)
		sysfatal("invalid sample rate");
	s = getenv("hillseed");
	seed = s ? atoi(s) : 1;
	free(s);
	for(i=1; i<Nkind; i++)
		bucket[i].rng = (seed + i) * 2654435761UL;
	for(i=0; i<m->nfunc; i++){
		s = m->func[i].name;
		solver[i] = strcmp(s,"locate")==0 ? 2 :
			strcmp(s,"main")==0 || strcmp(s,"explore")==0 || strcmp(s,"search")==0;
		if(strcmp(s,"fifo.push")==0 || strcmp(s,"fifo.pop")==0 || strcmp(s,"fifo.new")==0)
			target[i] = Queue;
		else if(strcmp(s,"bytegrid.read")==0) target[i] = Read;
		else if(strcmp(s,"bytegrid.get")==0) target[i] = SearchGet;
		else if(strcmp(s,"bytegrid.neighbors")==0) target[i] = Neighbors;
		else if(strcmp(s,"intmap.get")==0) target[i] = SeenGet;
		else if(strcmp(s,"intmap.put")==0) target[i] = SeenPut;
	}
}

static void
hillenter(NvExec *e, NvFunc *func, NvInsn *call)
{
	int caller, k;
	ulong n;

	caller = solver[func-e->module->func];
	if(!caller) return;
	k = target[e->module->konst[call->b].call.index];
	if(!k) return;
	if(k==SearchGet && caller==2) k = LocateGet;
	n = bucket[k].calls++;
	/* Uniformly choose one slot per 16-call block; always time the single read. */
	if(rate==16 && k!=Read){
		if((n&15)==0){
			bucket[k].rng = bucket[k].rng*1664525UL + 1013904223UL;
			bucket[k].pick = bucket[k].rng >> 28;
		}
		if((n&15)!=bucket[k].pick) return;
	}
	if(active) sysfatal("overlapping solver calls");
	bucket[k].samples++;
	active = k;
	owner = e;
	parentfp = e->fp;
	startgc = gcticks;
	cycles(&starttick);
}

static void
hillleave(void)
{
	uvlong end;
	cycles(&end);
	bucket[active].ticks += end-starttick-(gcticks-startgc);
	active = 0;
}

void
hillreport(void)
{
	int i;
	if(active) sysfatal("unclosed solver call");
	fprint(2,"collector %lud %llud\n",collections,gcticks);
	for(i=1; i<Nkind; i++)
		fprint(2,"bucket %s %lud %lud %llud\n",labels[i],bucket[i].calls,
			bucket[i].samples,bucket[i].ticks);
}
