/* Interface between the offline loop compiler and the opt-in executor.
 * Include nvbc.h and nvvm.h first. Generated tables are read-only. */
#define NV_NATIVE_ABI 3

/* A budget exit also reports the exact cost of the first uncommitted iteration. */
typedef uvlong DerivedFn(NvModule*, NvTerm*, uvlong, uvlong*, uvlong*, uvlong*);
typedef struct DerivedEntry DerivedEntry;
typedef struct DerivedConst DerivedConst;
typedef struct DerivedFunc DerivedFunc;
typedef struct DerivedImage DerivedImage;

struct DerivedEntry {
	int arity, stack, depth;
	DerivedFn *execute;
};

struct DerivedConst {
	int kind;
	uvlong value;
	char *text;
};

struct DerivedFunc {
	char *name;
	int nreg, ninsn, index, entry;
	NvInsn *insn;
};

struct DerivedImage {
	int nconst, nfunc;
	DerivedConst *pool;
	DerivedFunc *functions;
	int replacement; /* one-based candidate index, zero for no rewrite */
};

extern DerivedImage nvnativeimages[];
extern int nvnnativeimages;
extern DerivedEntry nvnativeentries[];

struct NvExec;
int nvnativeprepare(NvModule*, char*, int);
DerivedFunc *nvnativeimage(NvModule*);
uvlong nvnativerun(struct NvExec*, NvFunc*, NvTerm*, uvlong, uvlong*);
