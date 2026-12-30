/* Use the guest kernel headers for its /proc/pid/proc field offsets. */
#include <u.h>
#include "/sys/src/9/port/lib.h"
#include "/sys/src/9/vz64/mem.h"
#include "/sys/src/9/vz64/dat.h"

int procsize = sizeof(Proc);
int offaff = (uintptr)&((Proc*)0)->affinity;
int offpid = (uintptr)&((Proc*)0)->pid;
int offstate = (uintptr)&((Proc*)0)->state;
int offwired = (uintptr)&((Proc*)0)->wired;
int runstate = Running;
int rdystate = Ready;
