"""Apply after the sender patch and idle-bursts/markers.py in a scratch tree."""
from pathlib import Path
import argparse

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("tree", type=Path)
parser.add_argument("--counts", action="store_true", help="diagnostic build only")
args = parser.parse_args()
path = args.tree / "lib/sched.c"
source = path.read_text()

def replace(old, new):
    global source
    assert source.count(old) == 1, old
    source = source.replace(old, new)

replace("static vlong\nclockns(void)", """enum { Base, Stamp, Check, Gate, Sender };
static char *policies[] = {"base", "stamp", "check", "gate", "sender"};
static int policy;

static vlong
clockns(void)""")
replace("if(m == nil || quantum == 0){", """{
        char *v;
        int i;

        v = getenv("nvwakesteal");
        for(i = 0; i < nelem(policies); i++)
            if(v != nil && strcmp(v, policies[i]) == 0)
                break;
        if(i == nelem(policies)) sysfatal("select a benchmark policy");
        policy = i;
        free(v);
    }
    if(m == nil || quantum == 0){""")
replace("waiting = dest != sc", "waiting = policy >= Check && dest != sc")
replace("aswapv(&sc->idleat, clockns());", "if(policy >= Stamp) aswapv(&sc->idleat, clockns());")
replace("aswapv(&sc->idleat, 0);", "if(policy >= Stamp) aswapv(&sc->idleat, 0);")
replace("if(clockns()-since < 5000000)\n\t\treturn;","""if(clockns()-since < 5000000)
        return;
    if(policy == Check)
        return;""")
replace("nvprocsteal(&s->runtime, slot, sc->index) == 0){", """policy == Sender && nvprocsteal(&s->runtime, slot, sc->index) == 0){""")
report = 'fprint(2, "policy %s\\n", policies[policy]);\n\t'
if args.counts:
    replace("static int policy;", """static int policy;
static struct { uvlong timed, old, gate, matched, moved, pad[11]; } assist[4];""")
    replace("if(clockns()-since < 5000000)", "assist[sc->index].timed++;\n    if(clockns()-since < 5000000)")
    replace("if(policy == Check)", "assist[sc->index].old++;\n    if(policy == Check)")
    replace("lockrt(s, sc);\n\tslot = nvpidslot(pid);", "assist[sc->index].gate++;\n    lockrt(s, sc);\n\tslot = nvpidslot(pid);")
    replace("policy == Sender && nvprocsteal", "(assist[sc->index].matched++, policy == Sender) && nvprocsteal")
    replace("dest->stealsgiven++;", "assist[sc->index].moved++;\n        dest->stealsgiven++;")
    report += """for(i=0; i<4; i++)
        fprint(2, "assist %d %llud %llud %llud %llud %llud\\n", i,
            assist[i].timed, assist[i].old, assist[i].gate, assist[i].matched, assist[i].moved);
    """
replace("for(i=0; i<4; i++)\n\t\tfor(j=0;", report+"for(i=0; i<4; i++)\n\t\tfor(j=0;")
path.write_text(source)
