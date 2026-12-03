/#include ".*nvexec.h"/ {print; print "#include \"profile.h\""; header++; next}
/prepare has checked the target, frame limit and stack charge/ {
	print; print "\t\t\tif(rate) hillenter(e, func, insn);"; call++; next
}
/^\t\t\te->nframe--;$/ {
	print; print "\t\t\tif(active && owner==e && parentfp==callerfp) hillleave();"; leave++; next
}
/^nvexeccollect\(/ {gc=1}
gc && /^\tint rc;$/ {
	print; print "\tuvlong from, to;\n\tcycles(&from);"; begin++; next
}
gc && /^\treturn rc;$/ {
	print "\tcycles(&to);\n\tif(e->heap.managed){gcticks += to-from; collections++;}"; end++; gc=0
}
{print}
END {if(header!=1 || call!=1 || leave!=1 || begin!=1 || end!=1)exit 1}
