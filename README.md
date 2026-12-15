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

**Alpha.**  pli370 is ready to try and is still changing: until its
development reaches an end point and use, not its own tests, is what
turns up the bugs, take it as alpha.  Reports of what breaks are the
most useful thing a user can send.

**Last released 2026-12-14** (`CHANGES.md`): the compiler and its run time
for MVS 3.8j, on tape and as XMITs, with PLICLG and PLICC, and a
language reference manual, whose PDF is in the zip.  Of PL/I (F)'s language only multitasking
(`CALL ... TASK`, PRIORITY) and the built-ins ONLOC and ONCOUNT are
refused: COMPLEX, CHECK, the sort interface, DISPLAY, EVENT on record
I/O, EXCLUSIVE files, dumps and checkpoints, and all of F's pictures
are taken.  Also: structures laid out as PL/I (F) lays them
out, F's built-ins and array expressions, built-ins of arrays and
structures assigned by shape; IBM's return
codes, PL/I (F)'s options from PARM, and F's listing on SYSPRINT, with
ATR, XREF and LIST; record files
on MVS's own data sets -- sequential, ISAM, BDAM as REGIONAL(1), and
VSAM, INDEXED files on VSAM as PL/I (F) had them; all of Subset G's
built-ins; and beyond Subset G, for the CBT tape's programs, most of
IBM's PL/I (F) and Optimizer language: the preprocessor, ENTRY
OPTIONS(ASSEMBLER) calls to assembler routines and system services,
PLIRETC, DEFAULT, GENERIC, implicit declaration, the checkout
conditions, PUT and GET DATA, CONTROLLED, IBM's FIXED BINARY, the ENTRY
statement, LIKE, BY NAME, EVENT and WAIT; every test program held to
PL/I (F) or the standard on MVS.  The
host compiler, for compiling on another machine, is built for Linux,
macOS and Windows by CI with each release.  The history below is how
it got there.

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
printer file's own bytes are PL/I (F)'s too.

**S1, the storage model, is built** (`docs/PLAN.md`): a PL/I stack
growing down, carved from the C stack at the start; a RECURSIVE
procedure's frame on it, an activation each; the run-time-sized
temporaries below its top; string constants in the system's code
page.

**The front end is pli's P2** (PL/I's data: decimal, FLOAT, BIT,
structures) with P3's first parts, pulled at `96421976` and again at
`8a91f40a`, with the hooks this side asked for: STATIC images in the
target's byte order and codes, packed and BIT constants apart from
text.  All 37 programs in `tests/` -- pli's P1, P2 and P3, whole, and
this side's own -- run on MVS to their oracle's answer
(`tests/run370.sh`): 6 byte for byte PL/I (F)'s, 3 MVS's own
where UNSPEC shows a word big-endian or FLOAT is hexadecimal and
chopped (`tests/EXP370-NOTES`), the rest G's where PL/I (F) parts from
G or cannot take the program --
decimal (its four operations in line), BIT strings, structures,
functions returning strings, up-level references, BASED and ALLOCATE,
DEFINED, ENTRY variables, non-local GO TO, and a program linked from
three separate compilations, AREA and OFFSET, FLOAT long and short,
and REFER among them.

    make                  # out/pli: PL/I in, IFOX00 assembler out
    make runtime          # out/rt/plirt.o, by cc370
    make test             # host checks
    tests/run370.sh [NAME ...]   # run on MVS (TK5 up), against the oracles
    python3 -I tools/run370.py prog.pli   # one program on MVS
    make mvs              # PLI370, the compiler as an MVS load module, and
                          # PLIRT, the run time as a library for IEWL
    CLG=1 tests/run370.sh # the same, all on MVS: jcl/PLICLG.jcl
    python3 -I tools/clg370.py prog.pli   # one program through PLICLG
    python3 -I tools/tape-test.py         # the package installed from its tape
    make zip              # ~/Downloads/pli370-mvs.zip: the MVS package,
                          # its install guide docs/INSTALL-MVS.txt, CHANGES.md

Built with cc370 at c562900 (1.6.4-dev), from
[brazilofmux/cc370](https://github.com/brazilofmux/cc370), a fork kept
even with [mvslovers/cc370](https://github.com/mvslovers/cc370), and
its libc370.  1.6.3's as370 keeps 131,072 statements of an assembly,
and the compiler's own is past that, which it cut short without a word
(cc370#955).  Earlier cc370 also names its page labels past MVS's 8
characters once a file passes 999 pages, which the compiler's single
source does (cc370#1012; c562900 is the fix, on the fork's branch
`fix/cc370-page-label-length` until mvslovers merges it).  The run time's library, PLIRT, carries a few of cc370's
own objects, which are stamped with the day cc370 was built, so its
SHA256 depends on that day; the rest of the package does not.

The MVS package -- the compiler and run time as XMITs and on an AWS
tape, PLICLG and PLICC -- and how to install it are in
`docs/INSTALL-MVS.txt`; its releases in `CHANGES.md`.
