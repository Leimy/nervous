#include <u.h>
#include <libc.h>
#include <fcall.h>

/* Check synchronous Twrites in order, forwarding all but the final Rwrite.
 * -a also forwards the final Rwrite. -c takes literal command lines. */
static void
usage(void)
{
    sysfatal("usage: countercut [-a] backend operation-id | countercut [-a] -c backend command ...");
}

void
main(int argc, char **argv)
{
    static uchar frame[128*1024];
    char *command, *label;
    int server, size, tag, count, writing, ack, literal, next;

    ack = 0;
    literal = 0;
    next = 1;
    ARGBEGIN {
    case 'a':
        ack = 1;
        break;
    case 'c':
        literal = 1;
        break;
    default:
        usage();
    } ARGEND
    if(argc < 2 || (!literal && argc != 2))
        usage();
    label = literal ? "command" : "id";
    if(!literal){
        command = smprint("op %s add 1", argv[1]);
        if(command == nil)
            sysfatal("allocation: %r");
    }
    count = 0;
    server = open(argv[0], ORDWR);
    if(server < 0)
        sysfatal("open backend: %r");
    for(;;){
        size = read9pmsg(0, frame, sizeof frame);
        if(size <= 0 && next == argc)
            exits(nil);
        if(size < 7)
            sysfatal("client closed before expected write: %r");
        tag = GBIT16(frame+5);
        writing = frame[4] == Twrite;
        if(writing){
            if(next == argc)
                sysfatal("unexpected extra Twrite");
            if(literal)
                command = argv[next];
            count = strlen(command) + 1;
            if(size != 23+count || GBIT64(frame+11) != 0 || GBIT32(frame+19) != count ||
               memcmp(frame+23,command,count-1) != 0 || frame[size-1] != '\n')
                sysfatal("expected Twrite for %s", command);
        }
        if(write(server,frame,size) != size)
            sysfatal("forward request: %r");
        size = read9pmsg(server,frame,sizeof frame);
        if(size < 7 || GBIT16(frame+5) != tag)
            sysfatal("missing or mismatched reply");
        if(writing){
            if(size != 11 || frame[4] != Rwrite || GBIT32(frame+7) != count)
                sysfatal("expected complete Rwrite");
            if(!ack && next == argc-1){
                fprint(2,"withheld Rwrite %s=%s tag=%d count=%d\n",label,argv[next],tag,count);
                exits(nil);
            }
        }
        if(write(0,frame,size) != size)
            sysfatal("forward reply: %r");
        if(writing){
            fprint(2,"forwarded Rwrite %s=%s tag=%d count=%d\n",label,argv[next],tag,count);
            next++;
        }
    }
}
