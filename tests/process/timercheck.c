/* Exercise the production timer protocol with a real helper process. */
#include "../../lib/sched.c"

static void
check(int ok, char *why)
{
	if(!ok)
		sysfatal("timercheck: %s", why);
}

static void
sleeping(NvSched *sc, int pausems)
{
	uvlong limit;

	limit = clockns() + 2000000000ULL;
	while(!agetl(&sc->timersleeping)){
		check(clockns() < limit, "timer helper never armed its sleep");
		sleep(pausems);
	}
}

void
main(void)
{
	NvSched *sc;
	uvlong due, start;
	int i, pid;
	char proc[64];

	sc = mallocz(sizeof *sc, 1);
	check(sc != nil, "allocation");
	sc->sem = mallocz(sizeof(long), 1);
	check(sc->sem != nil, "semaphore allocation");
	for(i = 0; i < 20; i++){
		check(starttimer(sc) == 0, "service startup");
		pid = sc->timerpid;
		settimer(sc, clockns() + 60000000000ULL);
		sleeping(sc, 1);
		due = clockns() + 3000000;
		settimer(sc, due);
		check(tsemacquire(sc->sem, 2000) == 1, "earlier replacement lost");
		check(clockns() >= due, "early wake");
		check(semacquire(sc->sem, 0) == 0, "duplicate expiry");

		/* Yield until armed. A timed sleep by the observer can span
		 * the entire 20 ms cancellation window on a busy VM. */
		settimer(sc, clockns() + 20000000);
		sleeping(sc, 0);
		settimer(sc, 0);
		sleep(35);
		check(semacquire(sc->sem, 0) == 0, "canceled timer posted a credit");

		settimer(sc, clockns());
		start = clockns();
		while(agetl((Along*)sc->sem) == 0){
			check(clockns()-start < 2000000000ULL, "expiry before park lost");
			sleep(1);
		}
		check(semacquire(sc->sem, 1) == 1, "missing pre-park credit");
		settimer(sc, clockns() + 60000000000ULL);
		sleeping(sc, 1);
		start = clockns();
		jointimer(sc);
		check(clockns()-start < 2000000000ULL, "join waited for old timer");
		snprint(proc, sizeof proc, "/proc/%d", pid);
		while(access(proc, AEXIST) == 0){
			check(clockns()-start < 2000000000ULL, "timer helper survived join");
			sleep(1);
		}
	}
	print("ok - 20 timer lifecycles: earlier rearm, cancellation, expiry before park, prompt join and PID retirement\n");
	exits(nil);
}
