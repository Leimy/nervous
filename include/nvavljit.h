void *nvjitshare(int);
int nvjitworker(NvExec*);
void nvavlstart(NvModule*, int);
void nvavlstop(int);
int nvavlowns(NvModule*, NvFunc*);
uvlong nvavlwalk(NvExec*, NvFunc*, NvTerm*, uvlong);
/* One byte per function. Frozen before rfork in the shared loop JIT.
 * A bit permits a probe. Only the slow path can authorize execution. */
enum {
	JitTryLoop = 1, JitTryEntry = 2, JitTryCall = 4,
	JitTryPost = 8, JitLiveCall = 16, JitPairTail = 32,
	JitRebuild = 64, JitTuple = 128,
	JitAfterReturn = JitTryPost | JitPairTail | JitRebuild,
};
typedef struct NvJitProbes NvJitProbes;
struct NvJitProbes {
	NvModule *image;
	uchar *flags;
};
extern NvJitProbes nvjitprobes;

int nvexecupdate(NvExec*, NvInsn*, NvTerm*, uvlong*, NvTerm*);
void nvloopstart(NvModule*, int);
void nvloopstop(int);
/* A negative resume PC returns r[1] to a real caller. */
NvInsn *nvlooptail(NvExec*, NvFunc*, NvTerm, uvlong);
NvInsn *nvloopentry(NvExec*, NvFunc*, int);
uvlong nvrebuildenter(NvExec*, uvlong);
uvlong nvloopconstruct(NvExec*, NvFunc*, uvlong, NvTerm*);
uvlong nvloopafter(NvExec*, NvFunc*, NvTerm*, int, int, uvlong, int*);
uvlong nvlooprun(NvExec*, NvFunc*, NvInsn*, NvTerm*, uvlong, int*, int);

/* A compiled call can stop inside an inlined child. Each suspended
 * caller has one statically known continuation and live register map. */
enum { JitDepth = 3, JitRegs = 16 };
typedef struct NvJitFrame NvJitFrame;
typedef struct NvJitCall NvJitCall;
struct NvJitFrame {
	int fn, arity, pc, dst;
	uint live;
};
struct NvJitCall {
	NvTerm r[JitDepth][JitRegs];
	NvJitFrame *map;
};
uvlong nvloopcall(NvExec*, NvInsn*, NvTerm*, uvlong, NvJitCall*);
int nvloopready(NvExec*, NvFunc*, NvInsn*);
uvlong nvlooppair(NvExec*, NvFunc*, NvInsn**, NvTerm*, uvlong);
