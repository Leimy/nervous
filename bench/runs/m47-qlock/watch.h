/* Private four-scheduler driver only. Lock IDs: gate 0, shards 1..4. */
typedef struct Record Record;
struct Record {
	int lane, pid, action, held;
	void *tag;
	uvlong claims, waits, posts, interrupted, gates;
	uchar pad[64];
};
static Record rec[4];
/* Take and drop both update the owner. Keep independent shards apart.
 * capture.acid reads the first word of each 128-byte entry. */
typedef struct LockOwner LockOwner;
struct LockOwner {
	Along lane;
	uchar pad[128-sizeof(Along)];
};
static LockOwner holds[5];
static QLock *object[5];
static void **localrec;

static void
bad(Record *r, char *why, int k)
{
	fprint(2, "ownership error %s lane %d pid %d lock %d held %d action %d tag %p\n",
		why, r->lane, r->pid, k, r->held, r->action, r->tag);
	sysfatal("invalid lock handoff");
}

static void*
meet(void *tag, void *val)
{
	Record *r;
	void *result;

	r = *localrec;
	if(r == nil || !r->action)
		return rendezvous(tag,val);
	r->tag = tag;
	result = rendezvous(tag,val);
	if(result == (void*)~0)
		r->interrupted++;
	else if(r->action > 0){
		if(val!=(void*)1 || result!=(void*)0x12345)
			bad(r,"wrong grant",r->action-1);
		r->waits++;
	}else{
		if(val!=(void*)0x12345 || result!=(void*)1)
			bad(r,"wrong waiter",-r->action-1);
		r->posts++;
	}
	r->tag = nil;
	return result;
}

static void
take(QLock *q, int k, int global)
{
	Record *r;

	if(localrec==nil || (r=*localrec)==nil){
		qlock(q);
		return;
	}
	if(k<0 || k>4 || object[k]!=q || r->action || r->held!=(global ? (1<<k)-1 : 0))
		bad(r,"acquisition order",k);
	r->action = k+1;
	qlock(q);
	if(!acasl(&holds[k].lane,0,r->lane+1))
		bad(r,"overlapping owners",k);
	r->held |= 1<<k;
	r->action = 0;
	r->claims++;
	if(!k)
		r->gates++;
}

static void
drop(QLock *q, int k, int global)
{
	Record *r;

	if(localrec==nil || (r=*localrec)==nil){
		qunlock(q);
		return;
	}
	if(k<0 || k>4 || object[k]!=q || r->action || r->held!=(global ? (2<<k)-1 : 1<<k))
		bad(r,"release order",k);
	r->action = -(k+1);
	if(!acasl(&holds[k].lane,r->lane+1,0))
		bad(r,"release by non-owner",k);
	r->held &= ~(1<<k);
	qunlock(q);
	r->action = 0;
}

static void
watch(NvScheduler *s)
{
	int i;
	if(s->nsched!=4 || !s->sharded || !s->locking || localrec!=nil)
		sysfatal("use once with 4 schedulers");
	if(sizeof(LockOwner)!=128 || sizeof(Record)!=128)
		sysfatal("watchdog layout");
	object[0]=&s->lock;
	for(i=0; i<4; i++)
		object[i+1]=&s->sched[i]->lock;
	localrec=privalloc();
	if(!localrec)
		sysfatal("no private slot");
	*localrec=nil;
	_qlockinit(meet);
}

static void
joinwatch(NvSched *sc)
{
	Record *r;
	r = rec+sc->index;
	*localrec = r;
	r->lane=sc->index;
	r->pid=getpid();
}

static void
reportwatch(void)
{
	int i;
	Record *r;
	uvlong got, sent;

	_qlockinit(rendezvous);
	*localrec=nil;
	got=sent=0;
	for(i=0; i<5; i++)
		if(agetl(&holds[i].lane) || object[i]->locked || object[i]->head || object[i]->tail)
			sysfatal("nonempty lock %d",i);
	for(i=0; i<4; i++){
		r = rec+i;
		if(!r->pid || r->action || r->held || r->tag)
			bad(r,"unfinished",-1);
		got+=r->waits;
		sent+=r->posts;
		print("audit %d %llud %llud %llud %llud %llud\n",i,r->claims,r->gates,r->waits,r->posts,r->interrupted);
	}
	if(got!=sent)
		sysfatal("unbalanced rendezvous counts");
}
