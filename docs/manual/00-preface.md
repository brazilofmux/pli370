# Preface {-}

PLI370 is a PL/I compiler for MVS 3.8j.  It runs on MVS itself, as the
load module PLI370 in the procedures PLICLG and PLICC, and on Linux,
macOS and Windows as `pli`, the host compiler.  Both produce
assembler for IFOX00, and the program is linked with PLIRT, PLI370's
run-time library, by the system's own linkage editor.

This manual describes the language PLI370 accepts and what its
programs do.  It is written for someone who already knows PL/I, most
likely IBM's PL/I (F), the compiler that came with OS/360 and that
TK4- and TK5 still carry.  It is not a tutorial.

**PLI370 is alpha.**  It takes nearly all of PL/I (F)'s language; what
it still lacks, multitasking above all, is listed in section 1.6.  But
it is young, and it is real programs, not its own tests, that will
find its bugs.  This manual grows with the compiler, and where the two
disagree, the compiler is the one to report.

## Three languages {-}

Three definitions of PL/I matter here, and this manual names them
throughout:

PL/I (F)
:   IBM's first PL/I compiler, for OS/360 (*IBM System/360 Operating
    System PL/I (F) Language Reference Manual*, GC28-8201).  It is the
    PL/I of most programs written for MVS 3.8j, and the one installed
    beside PLI370.  On a matter of output, PLI370 is held to what PL/I
    (F) prints for the same program on the same system.

Subset G
:   ANSI X3.74-1987, *PL/I General-Purpose Subset*: the standard.
    PLI370's front end began as a Subset G compiler, and on a matter of
    meaning G decides wherever it speaks, even where PL/I (F) does
    otherwise.  Chapter 1 lists those places.

The Optimizer
:   IBM's later *OS PL/I Optimizing Compiler* (GC33-0009) and *PL/I
    for MVS & VM* (SC26-3114).  Much of what PLI370 takes beyond Subset
    G comes from them: the DEFAULT statement, GENERIC, the checkout
    conditions, and other parts of the language that programs on the
    CBT tape use.

The rule that joins them is: **G where G speaks, then IBM.**  PLI370
takes IBM's language beyond G where a program written for IBM needs
it, but never in a way that changes what a Subset G program means.

## How this manual is checked {-}

Every example marked as a program in this manual is compiled by the
host compiler each time PLI370's tests run (`make test`, through
`tools/manual.py check`).  An example said to be refused is checked to
be refused, with the message quoted.  An example said to compile is
checked to compile without a message of any kind.  An example shown
with its output was run on MVS 3.8j, and its output is what SYSPRINT
held (`tools/manual.py run`).

## Citations {-}

The standard is cited as *G* and a section number, for example G
9.5.4.49 for MOD.  IBM's manuals are cited by order number.  Neither is
quoted here; read them for the full text.
