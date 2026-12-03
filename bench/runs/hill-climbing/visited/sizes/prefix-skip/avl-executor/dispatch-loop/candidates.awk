# Stock C variants keep all checks. Only the shape of the skip handler changes.
BEGIN{inside=0}
$0=="static int"{saved=$0; pending=1; next}
pending && /^run\(NvExec/ && variant=="outline" {
    print "static int"
    print "skipsegment(NvExec *e, NvInsn *in)"
    print "{"
    print "\tNvTerm subject;"
    print "\tvlong size;"
    print "\tif(binsubject(e, &subject) < 0) return -1;"
    print "\tsize = matchsize(curregs(e)[in->a], nvbinlen(subject)-e->binpos);"
    print "\tif(size < 0) setpc(e, in->b);"
    print "\telse { e->binpos += (uvlong)size; setpc(e, curpc(e)+1); }"
    print "\treturn 0;"
    print "}\n"
}
pending{print saved; pending=0}
/^\t\tcase Obinskip:/{inside=1; hits++}
inside && /^\t\tcase Obinbinget:/{inside=0}
inside {
    if(variant=="tail") block=block $0 "\n"
    else if($0 ~ /case Obinskip:/) {
        print
        print "\t\t\tif(skipsegment(e, insn) < 0) return fault(e,\"bad_binary\");"
        print "\t\t\tbreak;"
    }
    next
}
variant=="tail" && block!="" && /^\t\tdefault:/{printf "%s",block;block=""}
{print}
END{if(hits!=1 || block!="")exit 1}
