#include <u.h>
#include <libc.h>
#include <bio.h>
#include "nvbc.h"
void
main(void)
{
 Biobuf in;
 char err[256];
 NvModule *m;
 int i, eligible;
 Binit(&in,0,OREAD);
 m=nvread(&in,"prime.nvb",err,sizeof err);
 if(m==nil || nvverify(m,err,sizeof err)<0) sysfatal("%s",err);
 eligible=0;
 for(i=0;i<m->nfunc;i++)
   if(m->func[i].loop.cost){
     print("accepted %s\n",m->func[i].name);
     eligible++;
   }
 print("%d eligible of %d functions\n",eligible,m->nfunc);
 exits(nil);
}
