void nvavlstart(NvModule*, int);
void nvavlstop(int);
uvlong nvavlwalk(NvExec*, NvFunc*, NvTerm*, uvlong);
void nvloopstart(NvModule*, int);
void nvloopstop(int);
uvlong nvlooprun(NvExec*, NvFunc*, NvInsn*, NvTerm*, uvlong, int*);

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
