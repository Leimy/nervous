"""Add a scratch-only switch and a successful-transfer count after sender.patch."""
from pathlib import Path
import sys
root = Path(sys.argv[1])

def edit(path, changes):
    path = root / path
    text = path.read_text()
    for old, new in changes:
        assert text.count(old) == 1, old
        text = text.replace(old, new)
    path.write_text(text)

edit("lib/sched.c", [
    ("static vlong\nclockns(void)", "static int assiston;\n\nstatic vlong\nclockns(void)"),
    ("if(m == nil || quantum == 0){", """{
        char *policy = getenv("nvwakesteal");
        if(policy == nil || (strcmp(policy,"sender") && strcmp(policy,"base")))
            sysfatal("missing benchmark policy");
        assiston = strcmp(policy,"sender") == 0;
        free(policy);
    }
    if(m == nil || quantum == 0){"""),
    ("waiting = dest != sc", "waiting = assiston && dest != sc"),
    ("aswapv(&sc->idleat, clockns());", "if(assiston) aswapv(&sc->idleat, clockns());"),
    ("aswapv(&sc->idleat, 0);", "if(assiston) aswapv(&sc->idleat, 0);"),
    ("dest->stealsgiven++;", "sc->assistmoves++;\n        dest->stealsgiven++;"),
    ("static int\nhostsend(", """void
reportassist(NvScheduler *s)
{
    int i;
    uvlong moves = 0;
    for(i = 0; i < s->nsched; i++)
        moves += s->sched[i]->assistmoves;
    fprint(2, "assist %s %d %llud\\n", assiston ? "sender" : "base", s->nsched, moves);
}

static int
hostsend("""),
])
edit("include/nvsched.h", [("Avlong idleat;", "uvlong assistmoves;\n\tAvlong idleat;")])
edit("cmd/nervous/main.c", [("static void\nprintstats", "extern void reportassist(NvScheduler *);\n\nstatic void\nprintstats"),
                          ("ns = nsec() - start;", "ns = nsec() - start;\n\treportassist(s);")])
