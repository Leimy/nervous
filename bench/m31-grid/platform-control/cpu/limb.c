#include <u.h>
#include <libc.h>
uvlong countwork(uvlong n);
void
main(void)
{
    vlong start, elapsed;
    uvlong sum;
    int i;
    for(i=0; i<4; i++)
        if(countwork(14000000) != 28000000) sysfatal("warmup");
    start = nsec();
    sum = countwork(14000000);
    elapsed = nsec() - start;
    if(sum != 28000000)
        sysfatal("wrong sum %llud", sum);
    print("%lld %llud\n", elapsed, sum);
    exits(nil);
}
