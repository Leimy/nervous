# Only copies in the temporary build directory are changed.
FILENAME ~ /bench.c$/ {
	if(FNR==12) print "void watch(NvModule*,int); void report(NvModule*,int);"
	if(FNR==62) print "    watch(m,index);"
	if(FNR==74) print "    report(m,index);"
	print
	next
}
FILENAME ~ /loopjit.c$/ {
	if(FNR==2363)print "#ifdef WRITES\n\tif(!standalone){\n\tliteral(c,16,(uintptr)(&pm));\n\tliteral(c,17,Fill);\n\temit(c,Jstore,17,16,0);\n#ifdef EMPTY\n\tliteral(c,17,Up);\n\temit(c,Jstore,17,16,0);\n#endif\n\t}\n#endif"
	if(FNR==2368)print "#ifdef WRITES\n\tif(!standalone){\n#ifndef EMPTY\n\tliteral(c,17,Up);\n\temit(c,Jstore,17,16,0);\n#endif\n\t}\n#endif"
	if(FNR==2869)print "\tMARK(Down);"
	if(FNR==2959)print "\tMARK(Up);"
	if(FNR==2983)print "#ifdef DETAIL\n\t\tMARK(NativeTuple);\n#endif"
	print
	if(FNR==9)print "#include \"profile.h\""
	if(FNR==2983)print "#ifdef DETAIL\n\t\tMARK(Up);\n#endif"
	if(FNR==2929)print "#ifdef CENSUS\n\t\ttouched++;\n#endif"
	if(FNR==2992)print "#ifdef CENSUS\n\t\t\tobserved[a->target]++; routed++;\n#endif"
	if(FNR==3011)print "#ifdef CENSUS\n\t\tif(a==&s->leaf)leaves++;hitroot++;\n#endif"
	next
}
FILENAME ~ /exec.c$/ {
	if(FNR==118)print "\tif(callerfp!=NvNoframe){FROM(funcidx,e->stack[callerfp+NvFramefunc]); CALL(funcidx,e->stack[callerfp+NvFramefunc]);}"
	if(FNR==620)print "\tFROM(fn,e->stack[e->fp+NvFramefunc]); CALL(fn,e->stack[e->fp+NvFramefunc]);\n#ifdef CENSUS\n\ttransferred++;\n#endif"
	if(FNR==656 || FNR==661)print "\tCALL(fn,e->stack[e->fp+NvFramefunc]);"
	if(FNR==1048)print "\tMARK(OtherLoop);"
	if(FNR==1111)print "\t\tOP(in);"
	if(FNR==1550)print "\t\t\tMARK(RawList);"
	if(FNR==1585)print "\t\t\tTUP(insn->c); MARK(insn->c==6?(func==e->module->func+inode?Raw6:RawMisc6):RawOther);\n#ifdef EMPTY\n\t\t\tMARK(insn);\n#endif"
	if(FNR==1725)print "\t\t\tFROM(targetidx,e->stack[e->fp+NvFramefunc]); CALL(targetidx,e->stack[e->fp+NvFramefunc]);"
	if(FNR==2161)sub("nvexecrun","measuredrun")
	if(FNR==2239)sub("nvexeccollect","measuredgc")
	print
	if(FNR==6)print "#include \"profile.h\""
	if(FNR==1099)print "\tPOINT(in);"
	if(FNR==1509)print "\t\tOP(insn);"
	if(FNR==1551)print "\t\t\tMARK(insn);"
	if(FNR==1585)print "#ifndef EMPTY\n\t\t\tMARK(insn);\n#endif"
	if(FNR==1789)print "\t\t\tPOINT(func->insn+curpc(e));"
	if(FNR==1327 || FNR==1691 || FNR==1744 || FNR==2190)print "\t\t\t\tPOINT(curfunc(e)->insn+curpc(e));"
	if(FNR==1731)print "\t\t\tPOINT(target->insn);"
	next
}
