# pli370

A PL/I compiler for MVS 3.8j, intended to run on MVS 3.8j itself and
emit S/370 assembler for the system's own IFOX00 and IEWL, as
[cobc370](https://github.com/brazilofmux/cobc370),
[fort370](https://github.com/brazilofmux/fort370) and
[pasc370](https://github.com/brazilofmux/pasc370) do for COBOL, FORTRAN
and Pascal.  The language is ANSI X3.74-1987, PL/I's General-Purpose
Subset (Subset G), first; the name says PL/I, not G, so it stays right
if the language grows.

The front end is pli, the PL/I compiler of the SLOW-32 tree (`pli/`;
`PROVENANCE.md`): a Ragel scanner, a recursive descent parser to a
tree, and one attribute walk over the tree to the HIR, the SSA
optimizer's intermediate form.  The S/370 back end comes from
fort370's, which runs that optimizer for FORTRAN H's machine; what
PL/I adds to it -- recursion and AUTOMATIC storage in every block,
packed decimal, conditions -- is the work here.

## The bar

IBM PL/I (F), on the same system: its output for the same programs,
and its CPU seconds, as fort370 is held to FORTRAN H.

## Where it stands

2026-12-01.  Seeded: the front end copied at its first milestone
(the P1 programs in `tests/p1` run on SLOW-32, held there to PL/I (F)
and Iron Spring PL/I), the plan (`docs/PLAN.md`), and the SLOW-32
run-time and scripts as the reference (`ref/slow32`).

**S0, hello on MVS, is done.**  The front end builds on fort370's back
end (`backend/`, `s370/`); `hello.pli` compiles to IFOX00 assembler,
is assembled by as370, linked by cc370 with the first run time
(`runtime/plirt.c`, generated from the SLOW-32 one by
`runtime/port.py`: SYSPRINT as PL/I (F)'s printer file, RECFM=VBA with
ASA control), and runs on TK5 printing `hello.plif`'s bytes -- the
printer file's own bytes are PL/I (F)'s too.  Of the 14 programs in
`tests/p1`, 10 run on MVS to the oracle's answer (`tests/run370.sh`):
6 byte for byte PL/I (F)'s, 4 G's where PL/I (F) parts from G
(ORACLE-NOTES).  The other four are S1's: recursion (`fact`, static
frames), run-time-sized temporaries (`calls`), STATIC INITIAL's byte
order (`init`, `docs/FRONTEND-NOTES.md`), and `[` `]`, which as370
encodes as CP037 has them and TK5's printer does not (`chars`,
`init`).

    make                  # out/pli: PL/I in, IFOX00 assembler out
    make runtime          # out/rt/plirt.o, by cc370
    make test             # host checks
    tests/run370.sh [NAME ...]   # run on MVS (TK5 up), against the oracles
    python3 -I tools/run370.py prog.pli   # one program on MVS
