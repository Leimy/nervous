#include <stdint.h>
#include <stdio.h>
#include <time.h>
extern uint64_t countwork(uint64_t n);
int main(void) {
    for(int i=0; i<4; i++) if(countwork(14000000) != 28000000) return 1;
    uint64_t start = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    uint64_t sum = countwork(14000000);
    uint64_t elapsed = clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - start;
    if (sum != 28000000) return 1;
    printf("%llu %llu\n", (unsigned long long)elapsed, (unsigned long long)sum);
    return 0;
}
