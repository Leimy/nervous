#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../../include/nervous.h"
#include "../../include/nvbc.h"
#include "../../include/nvvm.h"
#include "../../include/nvcompile.h"
#include "../../include/nvexec.h"
#ifdef NVAVLJIT
#include "../../include/nvavljit.h"
#endif
#include "../../include/nvproc.h"
#include "../../include/nvsched.h"

#ifdef NVNATIVE
#include "../../include/nvnative.h"
#endif

#include "modules.h"
#include "repl.h"

extern int nvguardstart(void);

static char *version = "nervous frontend 4";

/*
 * D085: an interrupt note (DEL in the window, or a `kill`/`echo interrupt`
 * on the note file) stops the machine instead of killing the main proc
 * while its forked scheduler procs keep running.  The handler touches
 * only what nvmachineinterrupt is written to touch from a note handler:
 * the stop word and each scheduler's idle semaphore -- no lock, no
 * allocation, no I/O.  Any other note is left to the default action.
 * `machine` is set just before nvmachinerun and cleared after it, so a
 * note outside that window is also default-handled.
 */
static NvScheduler *machine;

static int
interrupt(void *ureg, char *note)
{
	USED(ureg);
	if(machine == nil || strcmp(note, "interrupt") != 0)
		return 0;
	nvmachineinterrupt(machine);
	return 1;
}

static void
usage(void)
{
	fprint(2, "usage: nervous [-sGIODPJ] [-U fd] [-L directory] [-H heapwords] [-o words] [-w visits] [-p schedulers] [-i | -a file | -A v2file | -b bytecode | -c source | -f file | -F v2file | -r source entry [args...] | -x bytecode entry [args...] | -t bytecode entry [args...] | -X bytecode entry [args...]]\n");
	exits("usage");
}

/*
 * -s: scheduler statistics on stderr after a -r run, whatever its outcome.
 * Wall time is measured from just before scheduler creation to the report;
 * the heap figure is the break's growth over the same interval, which is a
 * high-water mark because Plan 9 malloc never lowers the break. Bytes per
 * peak live process is a rough per-process footprint under this load, not
 * an exact accounting (D066 gives exact word accounting per process, but
 * this line still reports host bytes across the whole run, not per-process
 * heap words); it includes mailbox traffic in flight at the peak.
 */
/*
 * D088: the machine-wide totals in the same lines -s has always printed,
 * then one `sched N:` row per scheduler proc. At N=1 the totals are
 * exactly the one scheduler's figures, so the totals lines are unchanged
 * in content and bench/benchcmp keeps parsing them (it ignores the rows).
 * "last" live heap in the totals is scheduler 0's; each row has its own.
 */
static void
printsched(NvSched *sc)
{
	fprint(2, "stats: sched %d: dispatches %llud, reductions %llud, enqueues %llud own, %llud remote, "
		"steals %llud taken, %llud given, wakes %llud sent, %llud received, sleeps %llud (%llud ns), "
		"deadline fires %llud, lock %llud acquisitions (%llud ns waited), "
		"GC %llud collections, %llud failed, live heap %llud words last\n",
		sc->index, sc->dispatches, sc->reductions, sc->runq->enqueues, sc->remoteenq,
		sc->stealstaken, sc->stealsgiven, sc->wakessent, sc->wakesrecv, sc->sleeps, sc->sleepns,
		sc->timerwakes, sc->lockacq, sc->lockwaitns,
		sc->collections, sc->gcfailed, sc->lastlivewords);
	fprint(2, "stats: locks %d: %llud local, %llud global acquisitions; %llud local, %llud global ns waited\n",
		sc->index, sc->localacq, sc->globalacq, sc->localwaitns, sc->globalwaitns);
}

static void
printstats(NvScheduler *s, vlong start, uintptr brk0)
{
	NvSched *sc;
	vlong ns;
	uintptr heap;
	uvlong hops, dispatches, reductions, timerwakes, collections, gcfailed, maxlive;
	int i;
#ifdef NVNATIVE
	uvlong nativebatches, nativeiterations;

	nativebatches = nativeiterations = 0;
#endif
	ns = nsec() - start;
	heap = (uintptr)sbrk(0) - brk0;
	hops = s->runtime.nsent;
	dispatches = reductions = timerwakes = collections = gcfailed = maxlive = 0;
	for(i = 0; i < s->nsched; i++){
		sc = s->sched[i];
#ifdef NVNATIVE
		nativebatches += sc->nativebatches;
		nativeiterations += sc->nativeiterations;
#endif
		dispatches += sc->dispatches;
		reductions += sc->reductions;
		timerwakes += sc->timerwakes;
		collections += sc->collections;
		gcfailed += sc->gcfailed;
		if(sc->maxlivewords > maxlive)
			maxlive = sc->maxlivewords;
	}
	fprint(2, "stats: wall %lld.%03llds\n", ns/1000000000LL, (ns%1000000000LL)/1000000LL);
	fprint(2, "stats: processes %llud spawned, %lud peak live, %llud completed, %llud faulted, %llud exited\n",
		s->runtime.nspawned, s->runtime.maxlive, s->completed, s->faulted, s->exited);
	fprint(2, "stats: dispatches %llud, reductions %llud (%llud per dispatch), timer wakes %llud\n",
		dispatches, reductions, dispatches ? reductions/dispatches : 0, timerwakes);
#ifdef NVNATIVE
	fprint(2, "stats: native loops %llud batches, %llud iterations\n", nativebatches, nativeiterations);
#endif
	fprint(2, "stats: messages %llud sent, %llud dropped to dead pids", hops, s->runtime.ndropped);
	if(hops != 0 && ns > 0)
		fprint(2, ", %llud ns per message", (uvlong)ns/hops);
	fprint(2, "\n");
	fprint(2, "stats: host allocation %llud bytes high-water", (uvlong)heap);
	if(s->runtime.maxlive != 0)
		fprint(2, ", %llud per peak live process", (uvlong)heap/s->runtime.maxlive);
	fprint(2, "\n");
	fprint(2, "stats: GC %llud collections, %llud failed; per-process live heap %llud words last, %llud words largest collected\n",
		collections, gcfailed, s->sched[0]->lastlivewords, maxlive);
	fprint(2, "stats: atoms %lud interned\n", nvatomcount());
	for(i = 0; i < s->nsched; i++)
		printsched(s->sched[i]);
}

char *
nvreadsource(char *name, long *np)
{
	int fd;
	Dir *d;
	char *s;
	long n, m;

	fd = open(name, OREAD);
	if(fd < 0)
		sysfatal("open %s: %r", name);
	d = dirfstat(fd);
	if(d == nil)
		sysfatal("stat %s: %r", name);
	n = d->length;
	free(d);
	s = malloc(n+1);
	if(s == nil)
		sysfatal("out of memory");
	m = readn(fd, s, n);
	close(fd);
	if(m != n)
		sysfatal("read %s: %r", name);
	s[n] = 0;
	*np = n;
	return s;
}

/*
 * Strict decimal parsing with overflow detection over the full signed
 * 64-bit range, including the minimum. This reimplements what the old
 * NvValue-era nvvalueint did as string parsing; nvint (nvvm.h) now owns
 * deciding whether the parsed value fits a small term or must be boxed.
 */
static int
parseint(char *s, vlong *out)
{
	uvlong n, lim;
	int neg;
	uchar c;

	neg = *s == '-';
	if(neg)
		s++;
	if(*s == 0 || *s == '+')
		return -1;
	lim = neg ? (1ULL<<63) : (1ULL<<63)-1;
	n = 0;
	while((c = *s++) != 0){
		if(c < '0' || c > '9' || n > (lim-(c-'0'))/10)
			return -1;
		n = n*10 + c-'0';
	}
	if(neg && n == (1ULL<<63))
		*out = (vlong)(1ULL<<63);
	else
		*out = neg ? -(vlong)n : (vlong)n;
	return 0;
}

/* Reuse the source lexer so CLI and source agree on decimal/exponent syntax. */
static int
parsefloatarg(char *s, vlong *bits)
{
	Lexer l;
	Token t;
	int neg, ok;

	neg = *s=='-';
	if(neg) s++;
	lexinit(&l,"argument",s,strlen(s));
	t = lexnext(&l);
	ok = t.kind==Tfloat && strcmp(s,t.text)==0;
	if(ok)
		*bits = neg ? t.ival ^ (1ULL<<63) : t.ival;
	tokenfree(&t);
	return ok;
}

/*
 * Builds the CLI argument tuple in the host-owned heap h: each argv item
 * is a quoted atom, decimal integer, or finite float. The tuple and its boxed
 * elements, live in h; the caller frees h once the callee has copied the
 * tuple out (nvexecinit / spawn), or at exit.
 */
static int
makeargs(NvHeap *h, int argc, char **argv, int adddevice, NvTerm *args, char *err, int nerr)
{
	NvTerm *av;
	vlong v;
	int i;

	av = nil;
	if(argc != 0 || adddevice){
		av = mallocz((argc+adddevice)*sizeof *av, 1);
		if(av == nil){
			snprint(err, nerr, "out of memory");
			return -1;
		}
	}
	for(i = 0; i < argc; i++){
		if(argv[i][0] == '\'' && argv[i][1] != 0){
			av[i] = nvatom(argv[i]+1);
			if(av[i] == NvNil){
				snprint(err, nerr, "out of memory");
				free(av);
				return -1;
			}
		}else if(parseint(argv[i], &v) == 0){
			av[i] = nvint(h, v);
			if(av[i] == NvNil){
				snprint(err, nerr, "out of memory");
				free(av);
				return -1;
			}
		}else if(parsefloatarg(argv[i],&v)){
			av[i] = nvfloatbits(h,v);
			if(av[i] == NvNil){
				snprint(err,nerr,"out of memory");
				free(av);
				return -1;
			}
		}else{
			snprint(err, nerr, "bad argument %s: expected integer, float or atom", argv[i]);
			free(av);
			return -1;
		}
	}
	if(adddevice){
		memmove(av+adddevice,av,argc*sizeof *av);
		memset(av,0,adddevice*sizeof *av); /* filled with the native PID before copying into the root */
		argc += adddevice;
	}
	*args = nvtuple(h, av, argc);
	free(av);
	if(*args == NvNil){
		snprint(err, nerr, "out of memory");
		return -1;
	}
	return 0;
}

/* Prints a root/execute result fragment's root term, or "<none>" if there is none. */
static void
printroot(Biobuf *b, NvFrag *f)
{
	if(f == nil)
		Bprint(b, "<none>");
	else
		nvtermprint(b, f->root);
}

/*
 * Runs an already-verified module under the full process scheduler,
 * exactly as -r does once nvcompile has produced a module: argv[0] is
 * the entry function, argv[1:] its argument tuple, matching -r's own
 * convention. Shared by -r (module built from source by nvcompile) and
 * -X (module loaded from a saved bytecode file by nvread/nvverify), so
 * a bytecode artifact produced by -c and executed by -X gets the same
 * host callback table, IO streams and statistics as -r, unlike -x/-t
 * (lib/vm.c's nvexecutelimits), which install no host at all and so
 * cannot run any program that spawns, sends, receives or does I/O.
 * Always exits(); takes ownership of m (frees it on every path) and
 * never returns.
 */
static void
runscheduled(NvModule *m, int argc, char **argv, uvlong heaplimit, int gcstress, uvlong gcoffload, uvlong worklimit, int nsched, int stats, int input, int output, int files, int ports, int peerfd)
{
	Biobuf *bout, *berr;
	NvHeap h;
	NvTerm args, rootpid, device;
	NvLimits limits;
	NvScheduler *sched;
	NvIO io;
	char err[256], *entry;
	int rc, state;
	vlong start;
	uintptr brk0;

	start = 0;
	brk0 = 0;
	entry = argv[0];
	/*
	 * D087/M10-T01: the machine and its output streams are malloc'd, not
	 * stack locals -- with -p N the scheduler procs share this proc's
	 * data and heap but not its stack (D074), and every one of them
	 * reads the runtime and writes through these Biobufs. Binit, not
	 * Bfdopen: Bterm closes a Bfdopen'd stream's fd, which silently ate
	 * every fprint(2, ...) diagnostic below on the first -p landing.
	 */
	sched = mallocz(sizeof *sched, 1);
	bout = malloc(sizeof *bout);
	berr = malloc(sizeof *berr);
	if(sched == nil || bout == nil || berr == nil)
		sysfatal("out of memory");
	Binit(bout, 1, OWRITE);
	nvheapinit(&h, 0);
	if(makeargs(&h,argc-1,argv+1,input+output+files+ports+(peerfd>=0),&args,err,sizeof err)<0){
		nvheapfree(&h);
		Bterm(bout);
		fprint(2,"%s\n",err);
		nvmodulefree(m);
		exits("argument");
	}
	/* See D066/D074 commentary in main() for these constants. */
	limits.maxprocess = 65536;
	limits.maxmailbox = 2*1024*1024;
	limits.maxmessage = 128*1024;
	limits.maxheap = heaplimit;
	limits.gcstress = gcstress;
	limits.maxframe = 1024;
	limits.maxtermdepth = NvMaxtermdepth;
	limits.maxduration = NvMaxduration;
	limits.maxatom = 65536;
	limits.gcoffload = gcoffload;
	if(stats){
		start = nsec();
		brk0 = (uintptr)sbrk(0);
	}
	if(nvschedinit(sched, m, &limits, 1, 1000, err, sizeof err) < 0 ||
	   nvschedsetnsched(sched, nsched, err, sizeof err) < 0){
		nvheapfree(&h);
		Bterm(bout);
		fprint(2, "%s\n", err);
		nvmodulefree(m);
		exits("run");
	}
	{
		char *disable = getenv("nervous_disableloops");
		sched->disableloops = disable != nil && strcmp(disable,"1") == 0;
		free(disable);
	}
	Binit(berr, 2, OWRITE);
	io.out = bout;
	io.err = berr;
	nvschedsetio(sched, &io);
	/* D080: -w visits; 0 (default) is no ceiling. Must precede the root spawn. */
	nvschedsetworklimit(sched, worklimit);
	device = NvNil;
	rc = input ? nvschedinput(sched,0,&device,err,sizeof err) : 0;
	if(rc == 0 && input)
		nvtupleelems(args)[0] = device;
	if(rc==0 && output){
		rc = nvschedoutput(sched,1,&device,err,sizeof err);
		if(rc==0)
			nvtupleelems(args)[input] = device;
	}
	if(rc==0 && files){
		rc = nvschedfiles(sched,&device,err,sizeof err);
		if(rc==0)
			nvtupleelems(args)[input+output] = device;
	}
	if(rc==0 && ports){
		rc = nvschedports(sched,&device,err,sizeof err);
		if(rc==0) nvtupleelems(args)[input+output+files] = device;
	}
	if(peerfd >= 0){
		if(rc == 0){
			rc = nvschedduplex(sched,peerfd,&device,err,sizeof err);
			if(rc == 0)
				nvtupleelems(args)[input+output+files+ports] = device;
		}
		close(peerfd);
	}
	if(rc == 0)
		rc = nvschedspawnroot(sched, entry, args, &rootpid, err, sizeof err);
	nvheapfree(&h);
	if(rc < 0){
		Bterm(bout);
		Bterm(berr);
		fprint(2, "%s\n", err);
		nvschedfree(sched);
		nvmodulefree(m);
		exits("run");
	}
	/* D087: N=1 runs the same loop on this proc alone; -p N forks the rest. */
#ifdef NVAVLJIT
	nvavlstart(m, nsched);
	nvloopstart(m, nsched);
#endif
	nvmachineprepare(sched);
	machine = sched;
	atnotify(interrupt, 1);
	state = nvmachinerun(sched, err, sizeof err);
	atnotify(interrupt, 0);
	machine = nil;
#ifdef NVAVLJIT
	nvloopstop(stats);
	nvavlstop(stats);
#endif
	if(stats){
		Bflush(bout);
		Bflush(berr);
		printstats(sched, start, brk0);
	}
	if(state == NvSchedError || sched->rootstate == NvRootFault || sched->rootstate == NvRootExit){
		Bterm(bout);
		Bterm(berr);
		if(state == NvSchedError)
			fprint(2, "scheduler: %s\n", err);
		else if(sched->rootstate == NvRootFault)
			fprint(2, "fault %s\n", sched->rootfault);
		else{
			fprint(2, "exit ");
			Binit(bout, 2, OWRITE);	/* bout was flushed by Bterm above; reuse it on fd 2 */
			printroot(bout, sched->rootvalue);
			Bputc(bout, '\n');
			Bterm(bout);
		}
		if(state == NvSchedIdle)
			fprint(2, "deadlock: %lud live process(es) orphaned by the root, none runnable\n", sched->runtime.nlive);
		nvschedfree(sched);
		nvmodulefree(m);
		exits("run");
	}
	if(state == NvSchedIdle){
		Bterm(bout);
		Bterm(berr);
		fprint(2, "deadlock: %lud live process(es), none runnable\n", sched->runtime.nlive);
		nvschedfree(sched);
		nvmodulefree(m);
		exits("deadlock");
	}
	printroot((output || peerfd >= 0) ? berr : bout, sched->rootvalue);
	Bputc((output || peerfd >= 0) ? berr : bout, '\n');
	Bterm(bout);
	Bterm(berr);
	nvschedfree(sched);
	free(sched);
	nvmodulefree(m);
	exits(nil);
}

void
main(int argc, char **argv)
{
	char *file, *src, *stressenv, *offloadenv, *parg;
	char *libdir = nil, *gridkeep = nil;
	int mode, gcstress, guarded = 0;
	vlong heaplimit, gcoffload, worklimit, nsched;
	long n;
	Parser p;
	Program *pr;
	Biobuf bout, bin;
	NvModule *m;
	NvHeap h;
	NvTerm args;
	NvFrag *result;
	char err[256], *entry;
	int fd, rc, stats, input, output, files, ports, peerfd;
	vlong fdnum;
	char fdpath[32];

	file = nil;
	mode = 0;
	stats = 0;
	peerfd = -1;
	input = output = files = ports = 0;
	heaplimit = 0;
	gcstress = 0;
	gcoffload = 0;
	worklimit = 0;
	nsched = 1;
	/* rc may export an unset/restored variable as an empty /env file. */
	stressenv = getenv("nervous_gcstress");
	if(stressenv != nil){
		if(strcmp(stressenv, "1") == 0)
			gcstress = 1;
		else if(stressenv[0] != 0 && strcmp(stressenv, "0") != 0){
			fprint(2, "nervous: invalid nervous_gcstress (expected empty, 0 or 1)\n");
			free(stressenv);
			exits("environment");
		}
		free(stressenv);
	}
	/*
	 * D074/M08-T04d: $nervous_gcoffload sets the default off-process
	 * collection threshold (same word units and 0-means-never polarity
	 * as NvLimits.gcoffload) the same way $nervous_gcstress sets the
	 * gcstress default -- so test runners that already `rfork e` to
	 * preserve nervous_gcstress (T04e) inherit this one too, letting a
	 * whole rc script force off-process stress without touching every
	 * individual invocation.
	 */
	offloadenv = getenv("nervous_gcoffload");
	if(offloadenv != nil){
		if(offloadenv[0] != 0 && (parseint(offloadenv, &gcoffload) < 0 || gcoffload < 0)){
			fprint(2, "nervous: invalid nervous_gcoffload (expected empty or a non-negative decimal word count)\n");
			free(offloadenv);
			exits("environment");
		}
		free(offloadenv);
	}
	ARGBEGIN{
	case 'i': mode = 'i'; break;
	case 'K': gridkeep = EARGF(usage()); break;
	case 'L': libdir = EARGF(usage()); break;
	case 's': stats = 1; break;
	case 'J': guarded = 1; break;
	case 'G': gcstress = 1; break;
	case 'P': ports = 1; break;
	case 'D': files = 1; break;
	case 'O': output = 1; break;
	case 'I': input = 1; break;
	case 'U':
		parg = EARGF(usage());
		if(peerfd >= 0 || *parg < '0' || *parg > '9' || parseint(parg,&fdnum) < 0 || fdnum != (int)fdnum)
			usage();
		/* Check the inherited channel's open mode before loading the program
		 * or allocating any scheduler descriptors that could reuse its number. */
		snprint(fdpath,sizeof fdpath,"#d/%lld",fdnum);
		peerfd = open(fdpath,ORDWR);
		if(peerfd < 0)
			sysfatal("-U %s: expected an open read/write fd: %r",parg);
		break;
	case 'H':
		if(parseint(EARGF(usage()), &heaplimit) < 0 || heaplimit < 0)
			usage();
		break;
	case 'o':
		if(parseint(EARGF(usage()), &gcoffload) < 0 || gcoffload < 0)
			usage();
		break;
	case 'w':
		/* D080: node visits one traversal may make under -r/-X; 0 = none. */
		if(parseint(EARGF(usage()), &worklimit) < 0 || worklimit < 0)
			usage();
		break;
	case 'p':
		/* D087: scheduler procs; parsed and validated here, N>1 enabled by M10-T01. */
		parg = EARGF(usage());
		if(parseint(parg, &nsched) < 0 || nsched < 1 || nsched > NvMaxsched){
			fprint(2, "nervous: bad -p %s: expected an integer 1..%d\n", parg, NvMaxsched);
			exits("usage");
		}
		break;
	case 'a': mode = 'a'; file = EARGF(usage()); break;
	case 'A': mode = 'A'; file = EARGF(usage()); break;
	case 'b': mode = 'b'; file = EARGF(usage()); break;
	case 'c': mode = 'c'; file = EARGF(usage()); break;
	case 'f': mode = 'f'; file = EARGF(usage()); break;
	case 'F': mode = 'F'; file = EARGF(usage()); break;
	case 'r': mode = 'r'; file = EARGF(usage()); break;
	case 'x': mode = 'x'; file = EARGF(usage()); break;
	case 't': mode = 't'; file = EARGF(usage()); break;
	case 'X': mode = 'X'; file = EARGF(usage()); break;
	default: usage();
	}ARGEND
	if(guarded){
		if(mode!='r' && mode!='X') usage();
		nvownerwitness = nvguardstart();
	}
	if(gridkeep != nil && mode != 'c') usage();
	if(mode=='i'){
		if(file!=nil || argc!=0 || nsched!=1 || input || output || files || ports || peerfd >= 0 || stats || gcoffload!=0)
			usage();
		nvrepl(libdir, heaplimit, worklimit, gcstress);
	}
	if(libdir!=nil && mode!='r' && mode!='c') usage();
	if((input || output || files || ports || peerfd >= 0) && mode != 'r' && mode != 'X') usage();
	if(file == nil){
		if(argc != 0) usage();
		print("%s\n", version);
		exits(nil);
	}
	if(mode != 'x' && mode != 't' && mode != 'r' && mode != 'X' && argc != 0) usage();
	if(mode == 'r' && argc < 1) usage();
	if(mode == 'b' || mode == 'x' || mode == 't' || mode == 'X'){
		if((mode == 'x' || mode == 't' || mode == 'X') && argc < 1)
			usage();
		fd = open(file, OREAD);
		if(fd < 0)
			sysfatal("open %s: %r", file);
		Binit(&bin, fd, OREAD);
		m = nvread(&bin, file, err, sizeof err);
		Bterm(&bin);
		close(fd);
		if(m == nil){
			fprint(2, "%s\n", err);
			exits("bytecode");
		}
		if(nvverify(m, err, sizeof err) < 0){
			fprint(2, "%s\n", err);
			nvmodulefree(m);
			exits("verify");
		}
#ifdef NVNATIVE
		if(nvnativeprepare(m, err, sizeof err) < 0) sysfatal("%s", err);
#endif
		if(mode == 'X')
			runscheduled(m, argc, argv, heaplimit, gcstress, gcoffload, worklimit, (int)nsched, stats, input, output, files, ports, peerfd);
		Binit(&bout, 1, OWRITE);
		if(mode == 'b'){
			nvdisasm(&bout, m);
			Bterm(&bout);
			nvmodulefree(m);
			exits(nil);
		}
		entry = argv[0];
		argc--;
		argv++;
		nvheapinit(&h, 0);
		if(makeargs(&h, argc, argv, 0, &args, err, sizeof err) < 0){
			nvheapfree(&h);
			Bterm(&bout);
			fprint(2, "%s\n", err);
			nvmodulefree(m);
			exits("argument");
		}
		rc = nvexecutelimits(&bout, m, entry, args, mode == 't', 1000000, heaplimit, gcstress, &result, err, sizeof err);
		nvheapfree(&h);
		if(rc < 0){
			Bterm(&bout);
			fprint(2, "fault %s\n", err);
			nvmodulefree(m);
			exits("fault");
		}
		if(mode == 't')
			Bprint(&bout, "value ");
		printroot(&bout, result);
		Bputc(&bout, '\n');
		Bterm(&bout);
		nvfragfree(result);
		nvmodulefree(m);
		exits(nil);
	}
	src = nvreadsource(file, &n);
	if(mode == 'A' || mode == 'F')
		pr = parseprogramcompat(&p, file, src, n);
	else
		pr = parseprogram(&p, file, src, n);
	free(src);
	if(pr == nil){
		fprint(2, "%s\n", p.err);
		exits("parse");
	}
	Binit(&bout, 1, OWRITE);
	if(mode == 'c' || mode == 'r'){
		nvlinksource(pr,file,libdir);
		m = nvcompilegrid(pr, gridkeep, err, sizeof err);
		if(m == nil){
			Bterm(&bout);
			fprint(2, "%s\n", err);
			programfree(pr);
			exits("compile");
		}
#ifdef NVNATIVE
		if(nvnativeprepare(m, err, sizeof err) < 0) sysfatal("%s", err);
#endif
		if(mode == 'c'){
			nvdisasm(&bout, m);
			nvmodulefree(m);
		}else{
			/*
			 * runscheduled always exits(); the AST is fully consumed by
			 * nvcompile already, so free it before handing m off, since
			 * control never returns here to reach the shared tail below.
			 */
			programfree(pr);
			runscheduled(m, argc, argv, heaplimit, gcstress, gcoffload, worklimit, (int)nsched, stats, input, output, files, ports, peerfd);
		}
	}else if(mode == 'a' || mode == 'A')
		programprint(&bout, pr);
	else
		formatprogram(&bout, pr);
	Bterm(&bout);
	programfree(pr);
	exits(nil);
}
