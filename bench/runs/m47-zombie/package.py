"""python3 package.py /path/to/guest/source-copy   (write harness.tar.gz here)"""
from pathlib import Path
import io, sys, tarfile
base = Path(__file__).resolve().parent
tree = Path(sys.argv[1])/"bench"/"runs"
q = tree/"m47-qlock"
def replace(s, a, b):
    assert s.count(a)==1, a
    return s.replace(a,b)
def put(name,s):
    b = s.encode()
    f = tarfile.TarInfo(name)
    f.size = len(b)
    out.addfile(f,io.BytesIO(b))

with tarfile.open("harness.tar.gz","w:gz",format=tarfile.USTAR_FORMAT) as out:
    for name in ("probe.h","build.rc","run.rc"):
        put(name,(base/name).read_text())
    for name in ("guard-check.rc","capture.acid"):
        put(name,(q/name).read_text())
    put("snapshot.rc",replace((q/"snapshot.rc").read_text(),"for(p in $*){","for(p in $*)if(! ~ $p 0){"))
    s=(q/"guard.c").read_text()
    s=replace(s,'strcmp(argv[3],"4")!=0','(strcmp(argv[3],"1") && strcmp(argv[3],"2") && strcmp(argv[3],"4"))')
    s=replace(s,'entry 4 waves','entry schedulers waves')
    s=replace(s,'return uptime()/1000000;', '''uvlong t, hz;
    t=fastticks(&hz);
    if(!hz || t==~(uvlong)0) sysfatal("watchdog clock");
    return t/hz*1000+(t%hz)*1000/hz;''')
    put("guard.c",s)
    s=(q/"watch.h").read_text()
    s=replace(s,'if(s->nsched!=4 || !s->sharded || !s->locking || localrec!=nil)',
              'active=s->nsched;\n\tif(active<1 || active>4 || !s->sharded || (active>1 && !s->locking) || localrec!=nil)')
    s=s.replace('i<4;','i<active;').replace('i<5;','i<=active;').replace('use once with 4 schedulers','bad watchdog setup')
    put("watch.h","static int active;\n"+s)
    s=(tree/"m47-spin/window.h").read_text()
    assert s.count('uptime()')==2
    put("window.h",s.replace('uptime()', 'nsec()'))
    s=(q/"build.rc").read_text().split("awk '")[1].split("' lib/sched.c")[0]
    put("audit.awk",s)
    s=(q/"guard-build.rc").read_text().split("awk '")[1].split("' $o/watched.c")[0]
    put("guard.awk",s)
    s=(tree/"m47-cpu/build.rc").read_text().split("awk '")[2].split("' $o/guarded.c")[0]
    s=s[:s.index('print "#include')]+r'''print "#include \"watch.h\""
    print "#include \"probe.h\""
    '''+s[s.index('a++'):]
    for a,b in [('setupwindow(); prepareprobe();','prepare(s);'),('beginprobe','beginlane'),('endprobe','endlane'),
                ('checkpoint(sc->index);','if(tfd>=0 && !(++lane[sc->index].turns%128))drain();'),
                ('reportwindows(s); dumpprobe();','finishprobe(s);'),
                ('postcredit(from,','post('),('postcredit(sc->index,','post('),
                ('postcredit(*localrec ? ((Record*)*localrec)->lane : -1,','post(')]:
        s=replace(s,a,b)
    put("cpu.awk",s)
