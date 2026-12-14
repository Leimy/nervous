/* Single scheduler, inline GC, profiling builds only. */
extern void m37clk(uvlong*);
extern uvlong mt[14], mc[14], ma[14];
#define MSTART(i) m37clk(&ma[i])
#define MEND(i) do { uvlong b37; m37clk(&b37); mt[i]+=b37-ma[i]; mc[i]++; } while(0)
