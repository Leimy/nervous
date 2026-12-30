/* Private four-scheduler ARM64 driver. No new lock or wake protocol. */
#include <tos.h>

typedef struct Window Window;
struct Window {
	uvlong begin, end, cpu, kernel;
	uvlong ready, noticed, expired;
	uchar pad[72];
};
static Window windows[4];
static uvlong spinlimit, spinfreq;
static int spinus;

static void
setupwindow(void)
{
	char *arg;

	arg = getenv("windowus");
	if(!arg || (strcmp(arg,"0") && strcmp(arg,"25") && strcmp(arg,"100") && strcmp(arg,"500")))
		sysfatal("invalid window");
	spinus = atoi(arg);
	free(arg);
	spinfreq = _tos->cyclefreq;
	if(!spinfreq)
		sysfatal("no cycle clock");
	spinlimit = (spinfreq * spinus)/1000000;
}

/* uptime reads /dev/bintime. The kernel refreshes this scheduler's
 * Tos on return. Both clocks use CNTVCT on this port. */
static void
beginwindow(NvSched *sc)
{
	Window *w;

	w = windows + sc->index;
	if(uptime() < 0)
		sysfatal("start clock: %r");
	cycles(&w->begin);
	w->cpu = _tos->pcycles;
	w->kernel = _tos->kcycles;
	if(_tos->cyclefreq != spinfreq)
		sysfatal("cycle frequency mismatch");
}

static void
endwindow(NvSched *sc)
{
	Window *w;

	w = windows + sc->index;
	if(uptime() < 0)
		sysfatal("finish clock: %r");
	cycles(&w->end);
	w->cpu = _tos->pcycles - w->cpu;
	w->kernel = _tos->kcycles - w->kernel;
}

/* Called after idle publication, outside all locks, before the normal
 * acquire. Read only. The blocking acquire still owns the credit even
 * when a post races the last poll. Never inspect a foreign queue. */
static void
pollwindow(NvSched *sc)
{
	Window *w;
	uvlong begin, now;

	w = windows + sc->index;
	if(agetl((Along*)sc->sem)>0){
		w->ready++;
		return;
	}
	cycles(&begin);
	do{
		if(agetl((Along*)sc->sem)>0){
			w->noticed++;
			return;
		}
		cycles(&now);
	}while(now-begin < spinlimit);
	w->expired++;
}

static void
reportwindows(NvScheduler *s)
{
	Window *w;
	NvSched *sc;
	int i;

	for(i=0; i<s->nsched; i++){
		sc = s->sched[i];
		w = windows+i;
		if(w->end <= w->begin || w->end == ~(uvlong)0 || w->kernel > w->cpu ||
		   (spinus && w->ready+w->noticed+w->expired != sc->sleeps))
			sysfatal("window accounting %d",i);
		print("window %d %d %llud %llud %llud %llud %llud %llud %llud %llud %llud %llud\n",
			i,spinus,spinfreq,w->begin,w->end,w->cpu,w->kernel,
			sc->sleeps,w->ready,w->noticed,w->expired,sc->stealstaken);
	}
}
