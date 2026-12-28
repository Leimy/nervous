</$objtype/mkfile

BIN=$home/bin/$objtype

TARG=nervous
OFILES=\
	cmd/nervous/owner.$O\
	cmd/nervous/repl.$O\
	cmd/nervous/modules.$O\
	cmd/nervous/main.$O\
	lib/alloc.$O\
	lib/ast.$O\
	lib/bcread.$O\
	lib/bytecode.$O\
	lib/compile.$O\
	lib/exec.$O\
	lib/format.$O\
	lib/gc.$O\
	lib/lex.$O\
	lib/parse.$O\
	lib/patbc.$O\
	lib/patcompile.$O\
	lib/pattern.$O\
	lib/process.$O\
	lib/port.$O\
	lib/sched.$O\
	lib/value.$O\
	lib/verify.$O\
	lib/vm.$O\

HFILES=include/nervous.h include/nvalloc.h include/nvbc.h include/nvvm.h include/nvexec.h include/nvpat.h include/nvpatbc.h include/nvcompile.h include/nvproc.h include/nvsched.h

all:V: $TARG nvport nvrestart

jit:V: nervous
	rc tools/jit/build.rc

jit-check:V: jit
	rc tests/jit/run.rc

# Optional prelinked executable. Stock objects and the default target stay independent.
# rc tools/native/build.rc accepts either module paths or a generated C registry.
NATIVEPYTHON=python3
NATIVEOBJS=cmd/nervous/native-main.$O lib/native-exec.$O lib/native-verify.$O lib/native.$O
native:V: nervous $NATIVEOBJS
	rc tools/native/build.rc

native-check:V: nervous $NATIVEOBJS
	rc tools/native/build.rc check

cmd/nervous/native-main.$O: include/nvnative.h cmd/nervous/main.c cmd/nervous/modules.h cmd/nervous/repl.h $HFILES
	$CC $CFLAGS -DNVNATIVE -o $target cmd/nervous/main.c

lib/native-exec.$O: lib/exec.c lib/hashmap.h $HFILES include/nvnative.h
	$CC $CFLAGS -DNVNATIVE -o $target lib/exec.c

lib/native-verify.$O: lib/verify.c $HFILES include/nvnative.h
	$CC $CFLAGS -DNVNATIVE -o $target lib/verify.c

lib/native.$O: lib/native.c $HFILES include/nvnative.h
	$CC $CFLAGS -o $target lib/native.c

benchmarks:V: all perftest largelive latency benchcmp scale

scale: bench/scale.$O lib/alloc.$O lib/ast.$O lib/lex.$O lib/parse.$O lib/patcompile.$O lib/patbc.$O lib/compile.$O lib/verify.$O lib/pattern.$O lib/process.$O lib/sched.$O lib/port.$O lib/value.$O lib/vm.$O lib/exec.$O lib/bytecode.$O lib/gc.$O
	$LD $LDFLAGS -o bench/scale $prereq

bench/scale.$O: bench/scale.c $HFILES
	$CC $CFLAGS -o bench/scale.$O bench/scale.c

benchcmp: bench/benchcmp.$O
	$LD $LDFLAGS -o bench/benchcmp $prereq

bench/benchcmp.$O: bench/benchcmp.c
	$CC $CFLAGS -o bench/benchcmp.$O bench/benchcmp.c

perftest: bench/perftest.$O lib/alloc.$O lib/ast.$O lib/lex.$O lib/parse.$O lib/patcompile.$O lib/patbc.$O lib/compile.$O lib/verify.$O lib/pattern.$O lib/process.$O lib/sched.$O lib/port.$O lib/value.$O lib/vm.$O lib/exec.$O lib/bytecode.$O lib/gc.$O
	$LD $LDFLAGS -o bench/perftest $prereq

bench/perftest.$O: bench/perftest.c include/nervous.h include/nvbc.h include/nvvm.h include/nvexec.h include/nvproc.h include/nvsched.h include/nvcompile.h
	$CC $CFLAGS -o bench/perftest.$O bench/perftest.c

largelive: bench/largelive.$O lib/alloc.$O lib/ast.$O lib/lex.$O lib/parse.$O lib/patcompile.$O lib/patbc.$O lib/compile.$O lib/verify.$O lib/pattern.$O lib/process.$O lib/sched.$O lib/port.$O lib/value.$O lib/vm.$O lib/exec.$O lib/bytecode.$O lib/gc.$O
	$LD $LDFLAGS -o bench/largelive $prereq

bench/largelive.$O: bench/largelive.c include/nervous.h include/nvbc.h include/nvvm.h include/nvexec.h include/nvproc.h include/nvsched.h include/nvcompile.h
	$CC $CFLAGS -o bench/largelive.$O bench/largelive.c

latency: bench/latency.$O lib/alloc.$O lib/ast.$O lib/lex.$O lib/parse.$O lib/patcompile.$O lib/patbc.$O lib/compile.$O lib/verify.$O lib/pattern.$O lib/process.$O lib/sched.$O lib/port.$O lib/value.$O lib/vm.$O lib/exec.$O lib/bytecode.$O lib/gc.$O
	$LD $LDFLAGS -o bench/latency $prereq

bench/latency.$O: bench/latency.c include/nervous.h include/nvbc.h include/nvvm.h include/nvexec.h include/nvproc.h include/nvsched.h include/nvcompile.h
	$CC $CFLAGS -o bench/latency.$O bench/latency.c

tests:V: all tests/multicore/ownerprobe tests/process/timercheck tests/port/driver tests/io/countercut tests/io/ninepsessions tests/io/tcpprobe tests/io/outputprobe tests/io/inputprobe tests/io/readtest tests/multicore/stoptest tests/multicore/delprobe exitstormtest patterntest parsepatterntest patternbctest patterncompiletest processtest exectest schedtest iotest r2test memorytest growthtest automatictest offloadtest

automatictest: tests/memory/autotest.$O lib/alloc.$O lib/ast.$O lib/lex.$O lib/parse.$O lib/patcompile.$O lib/patbc.$O lib/compile.$O lib/verify.$O lib/pattern.$O lib/process.$O lib/sched.$O lib/port.$O lib/value.$O lib/vm.$O lib/exec.$O lib/bytecode.$O tests/memory/gc-fail.$O
	$LD $LDFLAGS -o tests/memory/autotest $prereq

growthtest: tests/memory/growthtest.$O tests/memory/gc-fail.$O lib/value.$O lib/bytecode.$O
	$LD $LDFLAGS -o tests/memory/growthtest $prereq

tests/memory/growthtest.$O: tests/memory/growthtest.c include/nvalloc.h include/nvbc.h include/nvvm.h
	$CC $CFLAGS -o $target tests/memory/growthtest.c

# Only the growth and automatic-memory fixtures inject collector failures.
tests/memory/gc-fail.$O: lib/gc.c include/nvbc.h include/nvvm.h
	$CC $CFLAGS '-Dmalloc=nvmalloc' '-Dmallocz=nvmallocz' -o $target lib/gc.c

tests/memory/autotest.$O: tests/memory/autotest.c include/nervous.h include/nvbc.h include/nvvm.h include/nvexec.h include/nvproc.h include/nvsched.h include/nvcompile.h
	$CC $CFLAGS -o tests/memory/autotest.$O tests/memory/autotest.c

offloadtest: tests/memory/offloadtest.$O lib/alloc.$O lib/ast.$O lib/lex.$O lib/parse.$O lib/patcompile.$O lib/patbc.$O lib/compile.$O lib/verify.$O lib/pattern.$O lib/process.$O lib/sched.$O lib/port.$O lib/value.$O lib/vm.$O lib/exec.$O lib/bytecode.$O lib/gc.$O
	$LD $LDFLAGS -o tests/memory/offloadtest $prereq

tests/memory/offloadtest.$O: tests/memory/offloadtest.c include/nervous.h include/nvbc.h include/nvvm.h include/nvexec.h include/nvproc.h include/nvsched.h include/nvcompile.h
	$CC $CFLAGS -o tests/memory/offloadtest.$O tests/memory/offloadtest.c

memorytest: tests/memory/gctest.$O lib/gc.$O lib/exec.$O lib/value.$O lib/bytecode.$O
	$LD $LDFLAGS -o tests/memory/gctest $prereq

tests/memory/gctest.$O: tests/memory/gctest.c include/nvbc.h include/nvvm.h include/nvexec.h
	$CC $CFLAGS -o tests/memory/gctest.$O tests/memory/gctest.c

lib/gc.$O: lib/gc.c include/nvbc.h include/nvvm.h
	$CC $CFLAGS -o lib/gc.$O lib/gc.c

patterntest: tests/pattern/ptest.$O lib/pattern.$O lib/value.$O lib/vm.$O lib/exec.$O lib/bytecode.$O lib/gc.$O
	$LD $LDFLAGS -o tests/pattern/ptest $prereq

parsepatterntest: tests/pattern/parsetest.$O lib/alloc.$O lib/ast.$O lib/lex.$O lib/parse.$O lib/patcompile.$O lib/pattern.$O lib/value.$O lib/vm.$O lib/exec.$O lib/bytecode.$O lib/gc.$O
	$LD $LDFLAGS -o tests/pattern/parsetest $prereq

patternbctest: tests/pattern/bctest.$O lib/alloc.$O lib/patbc.$O lib/verify.$O lib/bytecode.$O
	$LD $LDFLAGS -o tests/pattern/bctest tests/pattern/bctest.$O lib/alloc.$O lib/patbc.$O lib/verify.$O lib/bytecode.$O

# The process fixture injects failures in deadline growth and monitor registration.
tests/process/process-fail.$O: lib/process.c include/nvbc.h include/nvvm.h include/nvexec.h include/nvpat.h include/nvproc.h
	$CC $CFLAGS '-Drealloc=nvrealloc' '-Dmalloc=nvmalloc' -o $target lib/process.c

processtest: tests/process/ptest.$O lib/alloc.$O tests/process/process-fail.$O lib/pattern.$O tests/multicore/value-counted.$O lib/vm.$O lib/exec.$O lib/bytecode.$O lib/gc.$O
	$LD $LDFLAGS -o tests/process/ptest $prereq

exectest: tests/process/exectest.$O lib/verify.$O lib/exec.$O lib/value.$O lib/vm.$O lib/bytecode.$O lib/gc.$O
	$LD $LDFLAGS -o tests/process/exectest $prereq

tests/multicore/process-checked.$O: lib/process.c $HFILES include/nvpat.h
	$CC $CFLAGS -DNVCHECKQUEUE -o $target lib/process.c

tests/multicore/stoptest: tests/multicore/stoptest.$O tests/multicore/sched-stop.$O lib/port.$O lib/process.$O lib/pattern.$O lib/exec.$O lib/value.$O lib/vm.$O lib/verify.$O lib/bytecode.$O lib/gc.$O
	$LD $LDFLAGS -o $target $prereq

tests/multicore/stoptest.$O: tests/multicore/stoptest.c $HFILES
	$CC $CFLAGS -o $target tests/multicore/stoptest.c

tests/multicore/sched-stop.$O: lib/sched.c $HFILES
	$CC $CFLAGS -DNVSTOPTEST -o $target lib/sched.c

tests/process/timercheck: tests/process/timercheck.$O lib/port.$O lib/process.$O lib/pattern.$O lib/exec.$O lib/value.$O lib/vm.$O lib/verify.$O lib/bytecode.$O lib/gc.$O
	$LD $LDFLAGS -o $target $prereq

tests/process/timercheck.$O: tests/process/timercheck.c lib/sched.c $HFILES
	$CC $CFLAGS -Ilib -o $target tests/process/timercheck.c

schedtest: tests/process/schedtest.$O lib/sched.$O lib/port.$O tests/multicore/process-checked.$O lib/pattern.$O lib/exec.$O lib/value.$O lib/vm.$O lib/verify.$O lib/bytecode.$O lib/gc.$O
	$LD $LDFLAGS -o tests/process/schedtest $prereq

tests/io/readtest: tests/io/readtest.$O lib/bcread.$O lib/sched.$O lib/port.$O lib/process.$O lib/pattern.$O lib/exec.$O lib/value.$O lib/vm.$O lib/verify.$O lib/bytecode.$O lib/gc.$O
	$LD $LDFLAGS -o $target $prereq

tests/io/readtest.$O: tests/io/readtest.c $HFILES
	$CC $CFLAGS -o $target tests/io/readtest.c

iotest: tests/process/iotest.$O lib/sched.$O lib/port.$O lib/process.$O lib/pattern.$O lib/exec.$O lib/value.$O lib/vm.$O lib/verify.$O lib/bytecode.$O lib/gc.$O
	$LD $LDFLAGS -o tests/process/iotest $prereq

tests/io/countercut: tests/io/countercut.$O
	$LD $LDFLAGS -o $target $prereq

tests/io/countercut.$O: tests/io/countercut.c
	$CC $CFLAGS -o $target tests/io/countercut.c

tests/io/ninepsessions: tests/io/ninepsessions.$O
	$LD $LDFLAGS -o $target $prereq

tests/io/ninepsessions.$O: tests/io/ninepsessions.c
	$CC $CFLAGS -o $target tests/io/ninepsessions.c

tests/io/tcpprobe: tests/io/tcpprobe.$O
	$LD $LDFLAGS -o $target $prereq

tests/io/tcpprobe.$O: tests/io/tcpprobe.c
	$CC $CFLAGS -o $target $prereq

tests/io/inputprobe: tests/io/inputprobe.$O
	$LD $LDFLAGS -o $target $prereq

tests/io/inputprobe.$O: tests/io/inputprobe.c
	$CC $CFLAGS -o $target $prereq

tests/io/outputprobe: tests/io/outputprobe.$O
	$LD $LDFLAGS -o $target $prereq

tests/io/outputprobe.$O: tests/io/outputprobe.c
	$CC $CFLAGS -o $target $prereq

tests/multicore/delprobe: tests/multicore/delprobe.$O
	$LD $LDFLAGS -o $target $prereq

tests/multicore/delprobe.$O: tests/multicore/delprobe.c
	$CC $CFLAGS -o $target $prereq

exitstormtest: tests/multicore/exitstormtest.$O lib/alloc.$O lib/ast.$O lib/lex.$O lib/parse.$O lib/patcompile.$O lib/patbc.$O lib/compile.$O lib/verify.$O lib/pattern.$O tests/multicore/process-checked.$O lib/sched.$O lib/port.$O tests/multicore/value-counted.$O lib/vm.$O lib/exec.$O lib/bytecode.$O lib/gc.$O
	$LD $LDFLAGS -o tests/multicore/exitstormtest $prereq

tests/multicore/exitstormtest.$O: tests/multicore/exitstormtest.c $HFILES
	$CC $CFLAGS -o $target tests/multicore/exitstormtest.c

tests/multicore/value-counted.$O: lib/value.c include/nvbc.h include/nvvm.h
	$CC $CFLAGS -DNVFRAGACCOUNT -o $target lib/value.c

r2test: tests/process/r2test.$O lib/alloc.$O lib/ast.$O lib/lex.$O lib/parse.$O lib/patcompile.$O lib/patbc.$O lib/compile.$O lib/verify.$O lib/pattern.$O lib/process.$O lib/sched.$O lib/port.$O lib/value.$O lib/vm.$O lib/exec.$O lib/bytecode.$O lib/gc.$O
	$LD $LDFLAGS -o tests/process/r2test $prereq

patterncompiletest: tests/pattern/compiletest.$O lib/alloc.$O lib/ast.$O lib/lex.$O lib/parse.$O lib/patcompile.$O lib/patbc.$O lib/compile.$O lib/verify.$O lib/pattern.$O lib/value.$O lib/vm.$O lib/exec.$O lib/bytecode.$O lib/gc.$O
	$LD $LDFLAGS -o tests/pattern/compiletest $prereq

$TARG: $OFILES
	$LD $LDFLAGS -o $target $OFILES

tests/process/ptest.$O: tests/process/ptest.c include/nvalloc.h include/nvbc.h include/nvvm.h include/nvexec.h include/nvpat.h include/nvproc.h
	$CC $CFLAGS -o tests/process/ptest.$O tests/process/ptest.c

tests/process/exectest.$O: tests/process/exectest.c include/nvbc.h include/nvvm.h include/nvexec.h
	$CC $CFLAGS -o tests/process/exectest.$O tests/process/exectest.c

tests/process/schedtest.$O: tests/process/schedtest.c include/nvbc.h include/nvvm.h include/nvexec.h include/nvproc.h include/nvsched.h
	$CC $CFLAGS -o tests/process/schedtest.$O tests/process/schedtest.c

tests/process/iotest.$O: tests/process/iotest.c include/nvbc.h include/nvvm.h include/nvexec.h include/nvproc.h include/nvsched.h
	$CC $CFLAGS -o tests/process/iotest.$O tests/process/iotest.c

tests/process/r2test.$O: tests/process/r2test.c include/nervous.h include/nvbc.h include/nvvm.h include/nvcompile.h include/nvexec.h include/nvproc.h include/nvsched.h
	$CC $CFLAGS -o tests/process/r2test.$O tests/process/r2test.c

tests/pattern/ptest.$O: tests/pattern/ptest.c include/nvbc.h include/nvvm.h include/nvpat.h
	$CC $CFLAGS -o tests/pattern/ptest.$O tests/pattern/ptest.c

tests/pattern/parsetest.$O: tests/pattern/parsetest.c include/nervous.h include/nvbc.h include/nvvm.h include/nvpat.h
	$CC $CFLAGS -o tests/pattern/parsetest.$O tests/pattern/parsetest.c

tests/pattern/bctest.$O: tests/pattern/bctest.c include/nvbc.h include/nvvm.h include/nvpat.h include/nvpatbc.h
	$CC $CFLAGS -o tests/pattern/bctest.$O tests/pattern/bctest.c

tests/pattern/compiletest.$O: tests/pattern/compiletest.c include/nervous.h include/nvbc.h include/nvvm.h include/nvcompile.h
	$CC $CFLAGS -o tests/pattern/compiletest.$O tests/pattern/compiletest.c

cmd/nervous/owner.$O: cmd/nervous/owner.c
	$CC $CFLAGS -o $target $prereq

cmd/nervous/repl.$O: cmd/nervous/repl.c cmd/nervous/modules.h cmd/nervous/repl.h $HFILES
	$CC $CFLAGS -o $target cmd/nervous/repl.c

cmd/nervous/modules.$O: cmd/nervous/modules.c cmd/nervous/modules.h $HFILES
	$CC $CFLAGS -o $target cmd/nervous/modules.c

cmd/nervous/main.$O: cmd/nervous/main.c cmd/nervous/repl.h cmd/nervous/modules.h include/nervous.h include/nvbc.h include/nvvm.h include/nvexec.h include/nvcompile.h include/nvproc.h include/nvsched.h
	$CC $CFLAGS -o cmd/nervous/main.$O cmd/nervous/main.c

lib/alloc.$O: lib/alloc.c include/nvalloc.h
	$CC $CFLAGS -o lib/alloc.$O lib/alloc.c

lib/ast.$O: lib/ast.c include/nervous.h
	$CC $CFLAGS -o lib/ast.$O lib/ast.c

lib/bcread.$O: lib/bcread.c include/nvbc.h
	$CC $CFLAGS -o lib/bcread.$O lib/bcread.c

lib/bytecode.$O: lib/bytecode.c include/nvbc.h
	$CC $CFLAGS -o lib/bytecode.$O lib/bytecode.c

lib/compile.$O: lib/compile.c lib/gridopt.h lib/gridmatch.h lib/gridshape.h include/nervous.h include/nvbc.h include/nvvm.h include/nvpat.h include/nvpatbc.h include/nvcompile.h include/nvalloc.h
	$CC $CFLAGS -o lib/compile.$O lib/compile.c

lib/exec.$O: lib/exec.c lib/hashmap.h include/nvbc.h include/nvvm.h include/nvexec.h
	$CC $CFLAGS -o lib/exec.$O lib/exec.c

lib/format.$O: lib/format.c include/nervous.h
	$CC $CFLAGS -o lib/format.$O lib/format.c

lib/lex.$O: lib/lex.c include/nervous.h
	$CC $CFLAGS -o lib/lex.$O lib/lex.c

lib/parse.$O: lib/parse.c include/nervous.h
	$CC $CFLAGS -o lib/parse.$O lib/parse.c

lib/patbc.$O: lib/patbc.c include/nvbc.h include/nvvm.h include/nvpat.h include/nvpatbc.h include/nvalloc.h
	$CC $CFLAGS -o lib/patbc.$O lib/patbc.c

lib/patcompile.$O: lib/patcompile.c include/nervous.h include/nvbc.h include/nvvm.h include/nvpat.h include/nvalloc.h
	$CC $CFLAGS -o lib/patcompile.$O lib/patcompile.c

lib/pattern.$O: lib/pattern.c include/nvbc.h include/nvvm.h include/nvpat.h
	$CC $CFLAGS -o lib/pattern.$O lib/pattern.c

lib/process.$O: lib/process.c include/nvbc.h include/nvvm.h include/nvexec.h include/nvpat.h include/nvproc.h
	$CC $CFLAGS -o lib/process.$O lib/process.c

lib/port.$O: lib/port.c $HFILES
	$CC $CFLAGS -o $target lib/port.c

lib/sched.$O: lib/sched.c include/nvbc.h include/nvvm.h include/nvexec.h include/nvproc.h include/nvsched.h
	$CC $CFLAGS -o lib/sched.$O lib/sched.c

lib/value.$O: lib/value.c include/nvbc.h include/nvvm.h
	$CC $CFLAGS -o lib/value.$O lib/value.c

lib/verify.$O: lib/verify.c include/nvbc.h
	$CC $CFLAGS -o lib/verify.$O lib/verify.c

lib/vm.$O: lib/vm.c include/nvbc.h include/nvvm.h include/nvexec.h
	$CC $CFLAGS -o lib/vm.$O lib/vm.c

nvrestart: cmd/nervous/restart.$O cmd/nervous/owner.$O
	$LD $LDFLAGS -o $target $prereq

cmd/nervous/restart.$O: cmd/nervous/restart.c
	$CC $CFLAGS -o $target $prereq

nvport: cmd/nvport/main.$O
	$LD $LDFLAGS -o $target $prereq

cmd/nvport/main.$O: cmd/nvport/main.c
	$CC $CFLAGS -o $target $prereq

tests/port/driver: tests/port/driver.$O
	$LD $LDFLAGS -o $target $prereq

tests/port/driver.$O: tests/port/driver.c
	$CC $CFLAGS -o $target $prereq

clean:V:
	rm -f nervous-native nervous-jit nvrestart
	rm -f tests/*/*.[$OS]
	rm -f tests/multicore/ownerprobe tests/process/timercheck nvport cmd/nvport/main.$O tests/port/driver tests/io/countercut tests/io/ninepsessions tests/io/tcpprobe tests/io/outputprobe tests/io/inputprobe tests/io/readtest tests/multicore/stoptest tests/multicore/delprobe tests/multicore/exitstormtest cmd/nervous/*.[$OS] lib/*.[$OS] tests/pattern/ptest tests/pattern/parsetest tests/pattern/bctest tests/pattern/compiletest tests/process/ptest tests/process/exectest tests/process/schedtest tests/process/iotest tests/process/r2test tests/memory/gctest tests/memory/growthtest tests/memory/autotest tests/memory/offloadtest bench/perftest.$O bench/perftest bench/largelive.$O bench/largelive bench/latency.$O bench/latency bench/benchcmp.$O bench/benchcmp bench/scale.$O bench/scale $TARG

install:V: $TARG nvport nvrestart
	cp $TARG nvrestart $BIN/

tests/multicore/ownerprobe: tests/multicore/ownerprobe.$O
	$LD $LDFLAGS -o $target $prereq

tests/multicore/ownerprobe.$O: tests/multicore/ownerprobe.c
	$CC $CFLAGS -o $target $prereq
