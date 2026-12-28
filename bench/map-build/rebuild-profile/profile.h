/* One actor, one scheduler. Markers name immutable bytecode or a phase.
 * The sampler never dereferences a running actor's registers or heap. */
enum {
	Outside=1, GC, Down, Up, NativeTuple, OtherLoop, Raw6, RawOther,
	RawList, RawMisc6, Fill, Finish, Nlog=250000,
};
extern volatile uintptr pm, origin;
extern int inode, il, ir;
extern uvlong observed[1024], alloct[32], heightfrom[1024], sizefrom[1024];
extern uvlong hitroot, childnodes, routed, leaves, transferred, newwords, touched;
extern int ih, isize;
#ifdef SAMPLE
#define MARK(p) pm=(uintptr)(p)
#define FROM(f,p) if((f)==inode)origin=(p)==il || (p)==ir
#else
#define MARK(p)
#define FROM(f,p)
#endif
#ifdef CENSUS
#define CALL(f,p) { observed[f]++; if((f)==inode && ((p)==il || (p)==ir))childnodes++; if((f)==ih)heightfrom[p]++; if((f)==isize)sizefrom[p]++; }
#define TUP(n) if((n)<32)alloct[n]++
#else
#define CALL(f,p)
#define TUP(n)
#endif
#ifdef LIGHT
#define OP(p)
#define POINT(p) MARK(p)
#else
#define OP(p) MARK(p)
#define POINT(p)
#endif
