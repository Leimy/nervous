/^static char \*version/ {
	print "#ifdef HILLPROBE\nextern void hillsetup(NvModule*);\nextern void hillreport(void);\n#endif"
}
/^\tstate = nvmachinerun\(sched, err, sizeof err\);$/ {
	print "\t{\n\t\tvlong a,b;\n\t\tuvlong c,d;"
	print "#ifdef HILLPROBE\n\t\thillsetup(m);\n#endif"
	print "\t\ta=nsec(); cycles(&c);"; print
	print "\t\tcycles(&d); b=nsec();"
	print "\t\tfprint(2,\"elapsed %lld %llud\\n\",b-a,d-c);"
	print "#ifdef HILLPROBE\n\t\thillreport();\n#endif\n\t}"; changed++; next
}
{print}
END {if(changed!=1)exit 1}
