/* Single scheduler, inline collection, saved bytecode only. */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../../include/nvbc.h"
#include "../../include/nvvm.h"
#include "../../include/nvexec.h"
#include "../../include/nvproc.h"
#include "../../include/nvsched.h"
#ifdef NVAVLJIT
#include "../../include/nvavljit.h"
#endif

static void
usage(void)
{
	fprint(2, "usage: nv-darwin [-I] [-p 1] [-s] [-G] [-n runs] -X file entry [int ...]\n");
	exits("usage");
}

static vlong
number(char *s)
{
	char *end;
	vlong v;

	errno = 0;
	v = strtoll(s, &end, 10);
	if(end == s || *end || errno)
		sysfatal("invalid integer: %s", s);
	return v;
}

static void
run(NvModule *m, int argc, char **argv, int input, int stats, int stress, int index)
{
	NvLimits lim = {
		.maxprocess = 65536, .maxmailbox = 2*1024*1024,
		.maxmessage = 128*1024, .maxframe = 1024,
		.maxtermdepth = NvMaxtermdepth, .maxduration = NvMaxduration,
		.maxatom = 65536, .gcstress = stress,
	};
	NvScheduler s;
	NvSched *sc;
	NvHeap h;
	NvTerm args, *v, root;
	NvIO io;
	Biobuf out, diag;
	uvlong start, elapsed;
	char err[256];
	int i, rc, n;

	if(nvschedinit(&s, m, &lim, 1, 1000, err, sizeof err) < 0)
		sysfatal("%s", err);
#ifdef NVAVLJIT
	/* Verify before admitting sites. Only the module and code survive -n. */
	if(index == 0){
		nvavlstart(m, 1);
		nvloopstart(m, 1);
	}
#endif
	Binit(&out, 1, OWRITE);
	Binit(&diag, 2, OWRITE);
	io.out = &out;
	io.err = &diag;
	nvschedsetio(&s, &io);
	nvheapinit(&h, 0);
	n = argc-1+input;
	v = mallocz((n+1)*sizeof *v, 1);
	if(!v)
		sysfatal("out of memory");
	if(input && nvschedinput(&s, 0, v, err, sizeof err) < 0)
		sysfatal("stdin: %s", err);
	for(i=1; i<argc; i++){
		v[i-1+input] = nvint(&h, number(argv[i]));
		if(v[i-1+input] == NvNil)
			sysfatal("cannot allocate argument");
	}
	args = nvtuple(&h, v, n);
	free(v);
	if(args == NvNil)
		sysfatal("cannot allocate argument tuple");
	start = clock_gettime_nsec_np(CLOCK_MONOTONIC);
	if(nvschedspawnroot(&s, argv[0], args, &root, err, sizeof err) < 0)
		sysfatal("%s", err);
	nvheapfree(&h);
	do
		rc = nvschedstep(&s, err, sizeof err);
	while(rc == NvSchedProgress);
	elapsed = clock_gettime_nsec_np(CLOCK_MONOTONIC)-start;
	Bflush(&diag);
	Bflush(&out);
	if(rc == NvSchedError)
		sysfatal("scheduler: %s", err);
	if(s.rootstate == NvRootFault)
		sysfatal("fault %s", s.rootfault);
	if(s.rootstate == NvRootExit){
		Bprint(&diag, "exit ");
		if(s.rootvalue)
			nvtermprint(&diag, s.rootvalue->root);
		Bputc(&diag, '\n');
		Bflush(&diag);
		exits("exit");
	}
	if(rc != NvSchedDone || s.rootstate != NvRootDone || s.rootvalue == nil)
		sysfatal("deadlock or missing root result");
	nvtermprint(&out, s.rootvalue->root);
	Bputc(&out, '\n');
	Bterm(&out);
	Bterm(&diag);
	sc = s.sched[0];
	if(stats)
		fprint(2, "trial %d ns %llud reductions %llud dispatches %llud sent %llud gc %llud\n",
			index, elapsed, sc->reductions, sc->dispatches, s.runtime.nsent,
			sc->collections);
	nvschedfree(&s);
}

void
main(int argc, char **argv)
{
	Biobuf *b;
	NvModule *m;
	struct stat st;
	char *file, err[256];
	int input, stats, stress, i;
	vlong count;

	input = stats = stress = 0;
	count = 1;
	file = nil;
	ARGBEGIN {
	case 'I': input = 1; break;
	case 'G': stress = 1; break;
	case 's': stats = 1; break;
	case 'n': count = number(EARGF(usage())); break;
	case 'p': if(number(EARGF(usage())) != 1) usage(); break;
	case 'X': file = EARGF(usage()); break;
	default: usage();
	} ARGEND
	if(file == nil || argc == 0 || count <= 0 || count > 1000000)
		usage();
	if(NvMaxgeneration != 0xffffffffULL || nvpidgeneration(nvpid(NvMaxslot, NvMaxgeneration)) != NvMaxgeneration)
		sysfatal("invalid PID layout");
	if(input && (fstat(0, &st)<0 || !S_ISREG(st.st_mode)))
		sysfatal("-I requires a regular file on stdin");
	b = Bopen(file, OREAD);
	if(b == nil)
		sysfatal("open %s: %r", file);
	m = nvread(b, file, err, sizeof err);
	Bterm(b);
	if(m == nil)
		sysfatal("%s", err);
	for(i=0; i<count; i++){
		if(input && i && seek(0, 0, 0) < 0)
			sysfatal("rewind: %r");
		run(m, argc, argv, input, stats, stress, i);
	}
#ifdef NVAVLJIT
	nvloopstop(stats);
	nvavlstop(stats);
#endif
	nvmodulefree(m);
	exits(nil);
}
