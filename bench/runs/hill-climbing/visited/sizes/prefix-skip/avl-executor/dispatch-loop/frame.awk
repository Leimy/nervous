# Fetch this iteration's hot frame fields from one fresh pointer.
$0=="run(NvExec *e, uvlong quantum)"{hot=1}
hot && /^\tNvTerm \*regs, \*r;$/ {print "\tNvTerm *frame, *regs, *r;"; decl++;next}
hot && /^\twhile\(used < quantum\)/{at=1}
at && /^\t\tfunc = curfunc\(e\);$/{
    print "\t\t/* A call may grow the stack. Reload the active frame every iteration. */"
    print "\t\tframe = e->stack + e->fp;"
    print "\t\tfunc = &e->module->func[(int)frame[NvFramefunc]];"
    print "\t\tregs = frame + NvFramehdr;"
    print "\t\tpc = (ulong)frame[NvFramepc];"
    getline; if($0!="\t\tregs = curregs(e);")exit 1
    getline; if($0!="\t\tpc = curpc(e);")exit 1
    replaced++;at=0;next
}
{print}
END{if(decl!=1 || replaced!=1)exit 1}
