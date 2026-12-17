extern void m37clk(uvlong*);
extern uvlong mt[14], mc[14], ma[14];
extern int phase;
#ifdef SPARSE
#define SAMPLE(i) ((i)==2 || ((mc[i]+phase)&7)==0)
#else
#define SAMPLE(i) 1
#endif
#define MSTART(i) do{ if(SAMPLE(i)) m37clk(&ma[i]); }while(0)
#define MEND(i) do{ if(SAMPLE(i)){uvlong b; m37clk(&b); mt[i]+=b-ma[i];} mc[i]++; }while(0)
