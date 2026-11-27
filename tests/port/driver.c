#include <u.h>
#include <libc.h>

static void
record(char *marker)
{
	int fd;
	fd = open("accepted",OWRITE);
	if(fd<0 || seek(fd,0,2)<0 || write(fd,marker,1)!=1) sysfatal("journal");
	close(fd);
}

void
main(int argc, char **argv)
{
	uchar header[2], bytes[4094];
	int n, k, i, fd;
	if(argc==2 && strcmp(argv[1],"last_event")==0){
		if(write(3,"\0\4last",6)!=6) sysfatal("last event");
		exits(nil);
	}
	if(argc==2 && strcmp(argv[1],"sideband")==0){
		if(write(3,"\0\5ready",7)!=7) sysfatal("ready");
	}
	if(argc==2 && strcmp(argv[1],"events")==0){
		/* Two unsolicited frames, including an empty one, before reading stdin. */
		if(write(3,"\0",1)!=1 || write(3,"\5ready\0\0",8)!=8) sysfatal("event");
	}
	if(argc==2 && strcmp(argv[1],"broken_event")==0){
		if(write(3,"\0\3x",3)!=3) sysfatal("event");
		exits(nil);
	}
	if(argc==2 && strcmp(argv[1],"frames")==0){
		fd = create("driver.pid",OWRITE,0600);
		if(fd<0 || fprint(fd,"%d",getpid())<0) sysfatal("driver pid: %r");
		close(fd);
	}
	if(argc==1) exits(nil);
	if(argc==3 && strcmp(argv[1],"exit")==0) exits(argv[2]);
	if(argc!=2 && !(argc==3 && strcmp(argv[1],"last")==0)) sysfatal("driver mode required");
	while((k=readn(0,header,2))==2){
		n = header[0]*256 + header[1];
		if(n>sizeof bytes || readn(0,bytes,n)!=n) sysfatal("invalid request");
		if(strcmp(argv[1],"stall")==0 || strcmp(argv[1],"hold")==0 ||
		   (strcmp(argv[1],"journal")==0 && n==5 && memcmp(bytes,"block",5)==0)){
			if(strcmp(argv[1],"journal")==0) record("b");
			fd = create("driver.pid",OWRITE,0600);
			if(fd<0 || fprint(fd,"%d",getpid())<0) sysfatal("readiness: %r");
			close(fd);
			if(strcmp(argv[1],"hold")!=0) for(;;) sleep(10000);
		}
		if(strcmp(argv[1],"sideband")==0){
			if(n==5 && memcmp(bytes,"crash",5)==0) exits("lost_request");
			if(n==4 && memcmp(bytes,"wait",4)==0){
				if(write(3,"\0\4seen",6)!=6) sysfatal("seen");
				while(access("release",AEXIST)<0) sleep(10);
			}
		}
		if(strcmp(argv[1],"journal")==0 && n==5 && memcmp(bytes,"crash",5)==0){
			record("x");
			exits("accepted_before_crash");
		}
		if(strcmp(argv[1],"frames")==0){
			if(n==4094) record("m");
			else if(n==1) record((char*)bytes);
			else sysfatal("unexpected driver request length %d",n);
		}
		for(i=0; i<n; i++) bytes[i] ^= 255;
		if(strcmp(argv[1],"fail")==0) exits("driver_failed");
		if(write(1,header,1)!=1) sysfatal("header: %r");
		if(strcmp(argv[1],"truncate")==0) exits(nil);
		if(write(1,header+1,1)!=1 || (n && write(1,bytes,n)!=n)) sysfatal("reply: %r");
		if(strcmp(argv[1],"last")==0) exits(argv[2]);
		if(strcmp(argv[1],"hold")==0) for(;;) sleep(10000);
	}
	exits(k==0 ? nil : "truncated request");
}
