# pli -- PL/I for SLOW-32

Subset G first (ANSI X3.74-1987); the plan, the milestones and the
Subset G checklist are in `docs/plans/pli.md`, what this
implementation defines (G 1.5.2) in `docs/impl.md`.

    ./build.sh                         # out/pli (host) and runtime/libpli.s32o
    ./compile.sh prog.pli -o prog.s32x
    ../tools/dbt/slow32-dbt prog.s32x
    tests/run-tests.sh                 # the programs, the oracles, the refusals

How it is built: a Ragel scanner (`src/pli_lexer.rl`), a recursive
descent parser that makes a tree of the whole procedure
(`src/pli_parse.h`), and one attribute walk over the tree --
environments inherited, types and HIR values synthesized, the HIR
emitted as each node is visited (`src/pli_walk.h`, `pli_lower.h`,
`pli_stmt.h`).  The optimizer and the SLOW-32 back end are fortran/'s
(`fortran/src`, by include path: one copy of the HIR, not another).
The run time is C (`runtime/libpli.c`).

What a program may use is what `tests/p1` uses (P1: FIXED BINARY,
CHARACTER and VARYING, BIT(1), arrays, STATIC and AUTOMATIC with
INITIAL, internal procedures and functions, DO in all its forms,
IF, SELECT, LEAVE, GO TO, BEGIN, PUT LIST); anything else is refused
by name -- as not yet taken, with the milestone that takes it, or as
not Subset G, with the section that says so.

`tools/` runs the three oracles (IBM PL/I (F) on TK5, Iron Spring,
DR PL/I-80); its README says what each needs.
