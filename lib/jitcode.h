/* Private leaf instruction set. Register 0 holds the snapshot on entry
 * and the result on return. Load/store offsets count 64-bit words,
 * byte loads count bytes. Branch targets are instruction indices.
 * Only comparisons, tag tests and checked arithmetic supply flags. */
enum {
	Jload, Jstore, Jbyte, Jmove, Jinvert, Jret,
	Jliteral, Jpart, Jmask, Jtest, Jcmp, Jcmpi, Jfits32,
	Jadd, Jsub, Jaddi, Jsubi, Jmul, Jmadd, Juntag, Jshift, Jhigh,
	Jbranch, Jjump, Jselectlt, Jcallleaf, Jand,
	/* Invert a branch by toggling bit 0. */
	Eq = 0, Ne = 1, Hs = 2, Lo = 3, Vs = 6,
	Ge = 10, Lt = 11, Gt = 12, Le = 13,
	Maxops = 1024,
	JitLoop, JitAvl,
	Maxlooptries = 512,
	Maxavlsites = 8,
};
typedef struct JitOp JitOp;
struct JitOp {
	int op, a, b, d;
};

void *nvjitpin(void); /* pre-fork reference, nil on unsupported backends */
void nvjitsync(void); /* local instruction synchronization on the caller */
int nvjitcanlink(void);
ulong nvjitroom(void); /* aligned bytes still available to loops */
void *nvjitgenerate(JitOp*, int, int kind);
void nvjitfree(void*);
