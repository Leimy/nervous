/* There is no port capability in the M42 launcher. */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include "../../include/nvbc.h"
#include "../../include/nvvm.h"
#include "../../include/nvexec.h"
#include "../../include/nvproc.h"
#include "../../include/nvsched.h"

int nvportargs(NvPort *p, NvTerm path, NvTerm args) { return -1; }
void nvportcancel(NvPort *p) { if(p) sysfatal("unexpected port cancel"); }
void nvportjoin(NvPort *p) { if(p) sysfatal("unexpected port join"); }
int nvportlaunch(NvPort *p, int fd, int events, long *sem) { return -1; }
int nvportreadframe(int fd, uchar *buf) { return -1; }
int nvportpacket(int fd, uchar *buf, int n) { return -1; }
