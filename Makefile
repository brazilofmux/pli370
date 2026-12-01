# pli370 -- a PL/I compiler for MVS 3.8j.
#
#   make              out/pli, the compiler: PL/I in, IFOX00 assembler out
#   make runtime      the run time's objects for linking on the host with
#                     cc370 (mvslovers' cc370 and libc370)
#   make test         the host checks: runtime/plirt.c is what port.py
#                     makes of ref/slow32/libpli.c
#   make s370-test    every program in tests/ run on MVS (TK5 up), held to
#                     its oracle's answer (tests/run370.sh)
#   make mvs          the compiler itself as an MVS load module and its
#                     XMIT, out/mvs/PLI370.xmit (cc370 again); and
#                     out/pli-guest, the host compiler with the guest's
#                     table sizes, which it must match (tools/mvscc.py)
#
# One translation unit: src/pli.c includes the front end, fort370's
# back end from backend/, and the headers between them from s370/.
# C99, no dependencies.

CC      ?= cc
CFLAGS  ?= -O1 -w
SRC     := src/pli.c $(wildcard src/*.h src/*.c backend/*.h s370/*.h)

all: out/pli

out/pli: $(SRC)
	@mkdir -p out
	$(CC) $(CFLAGS) -DPLI_TARGET_S370 -I s370 -I backend -o $@ src/pli.c -lm

runtime/plirt.c: runtime/port.py ref/slow32/libpli.c
	python3 -I runtime/port.py ref/slow32/libpli.c $@

runtime: out/rt/plirt.o out/rt/f77dtoa.o out/rt/f77math.o out/rt/f77xsum.o out/rt/plishim.o out/rt/plispie.o out/rt/plisqrt.o

out/rt/plirt.o: runtime/plirt.c runtime/f77dtoa.h runtime/f77m.h backend/s370_hfp.h src/pli_pic.h
	@mkdir -p out/rt
	cc370 -O1 -I runtime -I backend -c -o $@ runtime/plirt.c

out/rt/f77dtoa.o: runtime/f77dtoa.c runtime/f77dtoa.h
	@mkdir -p out/rt
	cc370 -O1 -c -o $@ runtime/f77dtoa.c

out/rt/f77math.o: runtime/f77math.c runtime/f77m.h runtime/f77msum.h
	@mkdir -p out/rt
	cc370 -O1 -c -o $@ runtime/f77math.c

out/rt/plisqrt.o: runtime/plisqrt.asm
	@mkdir -p out/rt
	as370 -o $@ runtime/plisqrt.asm >/dev/null

out/rt/plispie.o: runtime/plispie.asm
	@mkdir -p out/rt
	as370 -o $@ runtime/plispie.asm >/dev/null

out/rt/plishim.o: runtime/plishim.asm
	@mkdir -p out/rt
	as370 -o $@ runtime/plishim.asm >/dev/null

out/rt/f77xsum.o: runtime/f77xsum.asm
	@mkdir -p out/rt
	as370 -o $@ runtime/f77xsum.asm >/dev/null

test: out/pli
	@python3 -I runtime/port.py ref/slow32/libpli.c out/plirt.c.check && \
	  cmp runtime/plirt.c out/plirt.c.check && echo "port: runtime/plirt.c is port.py's"
	@bash tests/refuse.sh

# The compiler on MVS: the same C by cc370, at -Os -- at -O1 its
# assembler passes as370's 131,071 statements, and the symbols defined
# past them are lost.  No millicode: libc370 has the 64-bit routines,
# and fort370's copy of cobc370's chose its word order by MVS370 or
# __BYTE_ORDER__, neither of which cc370 defines, so on the guest its
# @@NEGDI2 and @@MULDI3 swapped the halves (found here, -1 negated to
# 2**32; the cause found by fort370, its 53bc08a).
mvs: out/mvs/PLI370.xmit out/mvs/PLIRT.upd out/pli-guest

# the run time as a library for IEWL on MVS (jcl/PLICLG.jcl): object
# decks for IEBUPDTE, proven to link every test main program
out/mvs/PLIRT.upd: out/pli runtime tools/mkrtlib.py
	@mkdir -p out/mvs
	python3 -I tools/mkrtlib.py $@

out/mvs/PLI370.xmit: $(SRC)
	@mkdir -p out/mvs
	cc370 -Os -w -DPLI_TARGET_S370 -I s370 -I backend -S -o out/mvs/pli.s src/pli.c
	as370 -o out/mvs/pli.o out/mvs/pli.s > out/mvs/pli.lst
	cd out/mvs && cc370 -o PLI370 pli.o -Wl,--sparse-text -flinker-output=xmit

out/pli-guest: $(SRC)
	@mkdir -p out
	$(CC) $(CFLAGS) -DPLI_TARGET_S370 -DF77_ROOM=1 -I s370 -I backend -o $@ src/pli.c -lm

s370-test: out/pli runtime
	@sh tests/run370.sh

.PHONY: all runtime test s370-test mvs
