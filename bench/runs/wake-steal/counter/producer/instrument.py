"""Instrument a scratch client tree. Build it separately from the server."""
from pathlib import Path
import sys
root=Path(sys.argv[1])
def edit(path, changes):
    p=root/path
    s=p.read_text()
    for a,b in changes:
        assert s.count(a)==1,a
        s=s.replace(a,b)
    p.write_text(s)
edit('lib/sched.c',[
    ('/*\n * Sharding, first slice.',Path(__file__).with_name('producer.c').read_text()+'\n/*\n * Sharding, first slice.'),
    ('dev->transferred = read(fd,dev->bytes,dev->count);','''if(pactive && dev==clockdev) preadlog[pr-1].begin=clockns();
                dev->transferred = read(fd,dev->bytes,dev->count);
                if(pactive && dev==clockdev) preadlog[pr-1].end=clockns();'''),
    ('semrelease(&dev->requestsem,1);\n\treturn 0;', '''if(op==IoOpen && nvpidslot(client)==s->rootslot && strcmp((char*)dev->bytes,"/dev/bintime")==0){
        clockdev=dev; producer=s->rootslot;
    }
    if(op==IoRead && dev==clockdev && !pclosed){
        if(!pactive) beginproducer();
        if(pr==nelem(preadlog)) sysfatal("producer read overflow");
        if((pr%16)==0) drainkernel();
        preadlog[pr++].request=clockns();
    }
    semrelease(&dev->requestsem,1);
    return 0;'''),
    ('nvprocdeliver(&s->runtime,from,dev->client,dev->reply);','''if(pactive && dev==clockdev && dev->op==IoRead){
        int j;
        uvlong wall=0;
        if(error!=NvNil || dev->transferred!=8) sysfatal("producer clock read");
        for(j=0;j<8;j++) wall=(wall<<8)|dev->bytes[j];
        preadlog[pr-1].wall=wall;
        preadlog[pr-1].delivered=clockns();
    }
    nvprocdeliver(&s->runtime,from,dev->client,dev->reply);'''),
    ('sc = e->sched;\n\t/* Any held shard', '''sc = e->sched;
    if(pactive && sc->currentslot==producer){
        if(nvtermkind(value)==Vtuple && nvtuplelen(value)==4 && nvtermkind(nvtupleelem(value,0))==Vint)
            pevent(6,nvtermint(nvtupleelem(value,0)));
        if(value==nvatomlookup("finish")) endproducer();
    }
    /* Any held shard'''),
    ('rc = nvprocrecvwait(&s->runtime, pid, err, nerr);','''rc = nvprocrecvwait(&s->runtime, pid, err, nerr);
    if(pactive && nvpidslot(pid)==producer && nvprocat(&s->runtime,producer)->state==Prwaiting) pevent(3,0);'''),
    ('rc = nvprocrecvwaitdeadline(&s->runtime, pid, now, err, nerr);','''rc = nvprocrecvwaitdeadline(&s->runtime, pid, now, err, nerr);
    if(pactive && nvpidslot(pid)==producer && nvprocat(&s->runtime,producer)->state==Prwaiting)
        pevent(4,nvprocat(&s->runtime,producer)->deadline);'''),
    ('state = nvexecrun(e, s->quantum);','''if(pactive && slot==producer) pevent(1,0);
    state = nvexecrun(e, s->quantum);''')])
edit('lib/process.c',[('static void\nrunenq(', 'extern void producerready(ulong);\n\nstatic void\nrunenq('),
                      ('q->enqueues++;','q->enqueues++;\n    producerready(slot);')])
edit('cmd/nervous/main.c',[
    ('static NvScheduler *machine;','extern void saveproducer(void);\nstatic NvScheduler *machine;'),
    ('machine = nil;', 'machine = nil;\n    saveproducer();')])
