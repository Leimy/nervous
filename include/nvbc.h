typedef struct NvConst NvConst;
typedef struct NvInsn NvInsn;
typedef struct NvFunc NvFunc;
typedef struct NvModule NvModule;

enum {
	NvMaxreg = 256,
	NvMaxitem = 65535,
};

/* Exponent 0x7ff identifies infinities and NaNs in binary64. */
#define NvFloatFinite(bits) ((((uvlong)(bits) >> 52) & 0x7ff) != 0x7ff)

enum {
	Kint,
	Katom,
	Kfunc,
	Kfloat, /* ival holds the binary64 bits */
};

struct NvConst {
	int kind;
	vlong ival;
	char *text;
	/*
	 * D062: for a Katom constant, the interned atom term for text, filled
	 * in once before execution (nvexecinit) instead of interning on
	 * every loadk/testatom dispatch. 0 (NvNil) until interned. Declared
	 * as uvlong rather than NvTerm because nvbc.h does not include
	 * nvvm.h; they are the same type.
	 */
	union {
		uvlong atom;
		/* Kfunc caches the first matching index, or -1 for bad_function. */
		struct {
			int resolved;
			int index;
		} call;
	};
};

enum {
	Oloadk,
	Omove,
	Otuple,
	Ojump,
	Ocall,
	Otailcall,
	Oreturn,
	Otestatom,
	Otestint,
	Otesteq,
	Otestarity,
	Ogetelem,
	Oadd,
	Osub,
	Omul,
	Odiv,
	Orem,
	Olt,
	Ole,
	Ogt,
	Oge,
	Ofail,
	Onop,
	Oself,
	Omakeref,
	Osend,
	Ospawn,
	Orecvbegin,
	Orecvnext,
	Orecvtake,
	Orecvwait,
	Oexit,
	Orecvdeadline,
	Orecvwaitdeadline,
	Oprint,
	Oeprint,
	Oguard,
	Oguardend,
	Oistype,
	/* D076-D079: binary construction and matching. Construction appends
	 * (each opcode reads the running binary in src, reads the segment, and
	 * allocates a fresh self-contained Bbin holding both). Matching walks
	 * the subject binary (e->binsubj) at e->binpos; a fail-target is a
	 * mismatch (select the next clause), never a fault -- allocation
	 * failures fault the process instead. */
	Obinalloc,		/* a=dst: dst = the empty binary */
	Obinappint,		/* a=dst b=src c=value-reg d=(width<<2)|flags */
	Obinappbin,		/* a=dst b=src c=bin-reg d=size-reg */
	Obinappend,		/* a=dst b=src c=bin-reg: append all of bin's bytes */
	Obintestbinary,	/* a=src b=fail-target: set subject/pos or mismatch */
	Obinintget,		/* a=dst b=fail-target c=(width<<2)|flags */
	Obinbinget,		/* a=dst b=size-reg c=fail-target */
	Obinremget,		/* a=dst: extract remaining bytes (always succeeds) */
	Obinend,		/* a=fail-target: require complete consumption */
	Omonitor,	/* a=destination ref, b=target pid */
	Ospawnmonitor,	/* dst, function constant, argument register */
	Odemonitor,	/* destination, ref register */
	Orecur,	/* jump to a register entry, retaining r1..rb */
	Otestfloat,
	Ofloatbits,
	Obitsfloat,
	Otestlt, Otestle, Otestgt, Otestge, /* a,b: numeric operands; c: false target */
	Obinjoin, /* a=dst b=chain of binary pairs terminated by end */
	Ocallregs, /* dst, function constant, first argument register, count */
	Obinskip, /* a=size register, b=mismatch target; advance without extracting */
	Olistnil, Ocons, Otestlist, Olistget,
	Oeqpair, /* replace a with a == {atom constant b, small integer constant c} */
	Obinbyteat, /* a=dst b=binary c=byte offset d=mismatch target */
	/* Guard comparisons branch on false or a comparison fault. */
	Oguardlt, Oguardle, Oguardgt, Oguardge, Oguardeq, Oguardne,
	Otermcmp, /* a=dst b,c=terms in collection order */
	Oclosure, /* dst, function constant, first capture register, count */
	Oapply, /* dst, function register, first argument register, count */
	Otailapply, /* function register, first argument register, count */
	Oarmdeadline, Ocleardeadline, /* a=destination, b=duration or private token */
	Ohput, Ohget, Ohremove, Ohslot, /* dst, first, arity (3 for put, 2 otherwise) */
	Nopcode,
};

/* Operands have opcode-specific meanings documented in docs/bytecode.md. */
struct NvInsn {
	int op;
	int a;
	int b;
	int c;
	int d;
};

enum {
	LoopAccumulate,
	LoopDivisorSearch,
	LoopSquareSearch,
	LoopNative,
};

typedef struct NvLoop NvLoop;
struct NvLoop {
	int pc, cost, keep, index, limit, step, acc, divisor;
	int kind, criterion;
};

struct NvFunc {
	char *name;
	int nreg;
	int ninsn;
	NvInsn *insn;
	NvLoop loop; /* derived from verified instructions, never serialized */
	int applypc; /* optional verified register entry, zero for tuple only */
	int accessarity; /* verified atom/tuple accessor, zero otherwise */
};

struct NvModule {
	int nconst;
	NvConst *konst;
	int nfunc;
	NvFunc *func;
	uint generation; /* REPL load generation, zero for a standalone image */
};

int nvfuncindex(NvModule *, char *);
char *nvopname(int);
void nvmodulefree(NvModule *);
int nvverify(NvModule *, char *, int);
void nvdisasm(Biobuf *, NvModule *);
NvModule *nvread(Biobuf *, char *, char *, int);
