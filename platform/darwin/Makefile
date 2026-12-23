# From the project root on macOS, make -f platform/darwin/Makefile
PLAN9 ?= /usr/local/plan9
OUT ?= build/darwin
CC = clang
CFLAGS = -O2 -g
PORT = platform/darwin
CORE = alloc bcread bytecode exec gc patbc pattern process sched value verify vm
SRC = $(addprefix lib/,$(addsuffix .c,$(CORE))) $(PORT)/main.c $(PORT)/ports.c
P9 = $(PLAN9)/lib/libbio.a $(PLAN9)/lib/lib9.a
FLAGS = -std=gnu11 -DPLAN9PORT -DNVDARWIN -I$(PLAN9)/include -include $(PORT)/compat.h

$(OUT)/nv-darwin: $(SRC) $(wildcard include/*.h) $(PORT)/compat.h $(PORT)/Makefile $(P9)
	mkdir -p $(OUT)
	$(CC) $(FLAGS) $(CFLAGS) $(SRC) $(P9) -o $@

.PHONY: check
check: $(OUT)/nv-darwin
	sh tests/darwin/check.sh $(OUT)/nv-darwin "$(CASES)"

JITSRC = lib/jitarm64.c lib/loopjit.c lib/avljit.c
$(OUT)/nv-darwin-jit: $(SRC) $(JITSRC) $(wildcard include/*.h lib/*.h $(PORT)/*.h) $(PORT)/Makefile $(P9)
	mkdir -p $(OUT)
	$(CC) $(FLAGS) $(CFLAGS) -DNVAVLJIT $(SRC) $(JITSRC) $(P9) -o $@

.PHONY: jit jit-check
jit: $(OUT)/nv-darwin-jit
jit-check: check jit
	nervous_loopjit=1 nervous_avljit=1 sh tests/darwin/check.sh $(OUT)/nv-darwin-jit "$(CASES)"
	sh tests/darwin/jit.sh $(OUT)/nv-darwin $(OUT)/nv-darwin-jit "$(CASES)"
