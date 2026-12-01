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
run-time and scripts as the reference (`ref/slow32`).  No S/370 code
yet.
