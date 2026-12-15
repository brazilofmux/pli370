# Using PLI370

This chapter covers compiling, linking and running a program: on MVS
with the procedures PLICLG and PLICC, and on another machine with the
host compiler.  It also covers the PARM options, the listing and the
return codes.  How to install PLI370 on MVS is in `INSTALL-MVS.txt`,
which comes with the package.

## Compiling and running on MVS

PLICLG compiles, assembles, links and runs a program in one job.  With
the program in the job stream:

```
//HELLO    JOB (1),'PLI370',CLASS=A,MSGCLASS=X
//RUN      EXEC PLICLG
//PLI.SYSIN DD *
 HELLO: PROCEDURE OPTIONS(MAIN);
    PUT SKIP LIST('HELLO, WORLD');
 END HELLO;
/*
//GO.SYSIN DD *
...the program's input, if it reads any...
/*
```

With the program in a library, give the member's name.  SRCLIB names
the library; its default is the one set when PLICLG was installed:

```
//RUN      EXEC PLICLG,MEM=HELLO,SRCLIB='HERC01.PLI370.SRC'
```

The procedure has four steps:

| Step | Program | Does |
|---|---|---|
| PLI | PLI370 | compiles the program to assembler, on SYSPUNCH |
| ASM | IFOX00 | assembles it into an object deck |
| LKED | IEWL | links it, taking the run time from PLIRT by automatic call |
| GO | the program | runs it |

ASM runs only if PLI ended with return code 4 or less, and the later
steps only if everything before them did.  A program that fails to
compile stops only itself, so one job can run PLICLG once for each of
many programs.

GO deletes the load module when it ends.  To keep the program, give
`//LKED.SYSLMOD` a member of a library of your own, and override
`//GO.LOADLIB DD DUMMY` as well, or GO deletes that library too.

A clean compile always assembles cleanly.  If ASM ends with return
code 8 after PLI ended with 0 or 4, that is a compiler bug.  Add
`//ASM.SYSPRINT DD SYSOUT=*` to see IFOX00's messages, and report
them with the program.

## Procedures compiled separately

PLICC compiles and assembles a procedure into an object library, a
PDS of FB 80 records, without linking it:

```
//CC       EXEC PLICC,MEM=MATHPKG,OBJLIB='HERC01.PLI370.OBJ'
```

A program that declares the procedure `ENTRY ... EXTERNAL` is linked
with it through LKED's SYSIN, which PLICLG places after the program's
object deck:

```
//RUN      EXEC PLICLG,MEM=MAIN
//LKED.OBJ   DD DSN=HERC01.PLI370.OBJ,DISP=SHR
//LKED.SYSIN DD *
 INCLUDE OBJ(MATHPKG)
/*
```

The calling program declares the procedure with its parameters and
result, so that the arguments are converted and the result is typed
correctly:

```{.pli .compile}
MAIN: PROCEDURE OPTIONS(MAIN);
   DECLARE HYPOT ENTRY(FLOAT DECIMAL(6), FLOAT DECIMAL(6))
                 RETURNS(FLOAT DECIMAL(6)) EXTERNAL;
   PUT SKIP LIST(HYPOT(3, 4));
END MAIN;
```

An external name of eight characters or fewer is the name in upper
case, with `_` written as `@`.  A longer name becomes `#` and seven
characters of a hash of the whole name.  The hash is the same in every
compilation, so the caller and the procedure agree without either
spelling it.  An EXTERNAL variable is shared the same way.

A procedure compiled by PLI370 uses OS linkage: R1 points to a list of
addresses whose last has its high-order bit set, and R13 to a save
area.  PLI370's procedures call each other and assembler routines
(`ENTRY OPTIONS(ASSEMBLER)`).  Calling a PLI370 procedure from another
compiler's code is not supported.

## The source program

PLI370 on MVS reads columns 1 to 72 of each card, of the program and
of any text it includes.  Sequence numbers in columns 73 to 80 are
ignored.  A program written from column 1 and one written for PL/I
(F), from column 2, are read alike.  PARM `MARGINS(m,n)` reads columns
m to n instead.  `MARGINS(2,72)` is PL/I (F)'s, and passes over
column 1 as well:

```
//RUN      EXEC PLICLG,MEM=OLDDECK,PARM.PLI='MARGINS(2,72)'
```

A string or an identifier may continue from the last column of one
card to the first column of the next.

A `*PROCESS` card in column 1 is ignored, with the cards after it
when its options continue onto them up to the semicolon.  The options
of PL/I (F) belong in PARM.

`%INCLUDE NAME` reads member NAME of the partitioned data set at
`//PLI.SYSLIB`, which the job supplies when the program includes
text.  `%INCLUDE SYSLIB(NAME)` and `%INCLUDE A, B` are taken as well.
A string, `%INCLUDE 'TAIL.INC'`, names member TAIL.

## Compiler options

The PLI step takes its options from PARM, in any order, separated by
commas or blanks, in parentheses or not:

```
//RUN      EXEC PLICLG,MEM=OLDDECK,PARM.PLI=(NOSOURCE,FLAGE)
```

PL/I (F)'s options, with PL/I (F)'s names and defaults:

| Option | Default | Effect |
|---|---|---|
| `SOURCE`, `NOSOURCE` | SOURCE | the source in the listing, or only the messages |
| `LINECNT=n` | 50 | lines on a page of the listing |
| `FLAGW`, `FLAGE`, `FLAGS` | FLAGW | the messages the listing shows: all, errors and worse, or severe errors only |
| `SORMGIN=(m,n)` | | the same as MARGINS(m,n) |
| `ATR`, `NOATR` | NOATR | the attribute table and the aggregate-length table |
| `XREF`, `NOXREF` | NOXREF | the cross-reference table |
| `LIST`, `NOLIST` | NOLIST | the generated assembler, after the source |

PLI370's own options:

| Option | Effect |
|---|---|
| `MARGINS(m,n)` | read columns m to n of each card (default 1 to 72) |
| `PREFIX(c,...)` | enable the conditions named wherever no prefix in the program disables them |
| `--strict` | refuse everything that is not Subset G (section 1.8) |

`PREFIX` is IBM's PREFIX option.  It is most useful with the checkout
conditions.  This checks every subscript and every SUBSTR in the
program:

```
//RUN      EXEC PLICLG,MEM=OLDDECK,PARM.PLI='PREFIX(SUBRG,STRG)'
```

PL/I (F)'s other options, such as EBCDIC, CHAR60, MACRO, COMP, EXTREF,
LOAD, DECK, STMT, SIZE=, OPT= and NEST, are accepted, shown in the
listing, and have no effect.  An option PLI370 does not recognise
gives a warning, and the step ends with return code 4.

## The listing

The listing is PLI's SYSPRINT, RECFM=FBA with LRECL=133, laid out as
PL/I (F) lays out its own.  Without a SYSPRINT DD there is no listing,
and the messages still go to SYSTERM.  The listing contains:

1. The options given in PARM, then every option in effect.
2. The source, each line with two numbers: the number of the first
   statement that begins on it, counted as PL/I (F) counts
   statements, and the line's number in the input.  Each message is
   printed under its line, marked `*** W ***` for a warning or
   `*** E ***` for an error.
3. With ATR or XREF, the attribute and cross-reference table, in PL/I
   (F)'s layout and words.  With ATR, the aggregate-length table.
4. The statistics: source records and statements.
5. With LIST, the generated assembler, with
   `* STATEMENT NUMBER n (LINE n)` before each statement's code.
6. The diagnostics again, by severity, and the return code.

Part of a listing, with PARM `XREF` and a program with a warning and
two errors:

```
   STMT   LINE
      1      5        LST1: PROCEDURE OPTIONS(MAIN);
      2      6           DCL I FIXED BINARY(31);
      3      7           J = 1;
       *** W ***      J is not declared: FIXED BINARY(15), as IBM's
                      compilers declare it implicitly (G declares
                      every name, App. D.5.2)
      4      8           IF I = 1 THEN
      5      9              PUT SKIP LIST('ONE');
      6     10           ELSE
      6     11              PUT SKIP LIST('NOT');
      7     12           GO TO NOWHERE;
       *** E ***      NOWHERE is not declared (G App. D.5.2)
       *** E ***      GO TO names no label
      8     13        END LST1;
```

and its cross-reference table:

```
                         CROSS-REFERENCE TABLE
DCL NO.         IDENTIFIER                          REFERENCES
2               I                                   4
      ********* J                                   3
1               LST1
                NOWHERE                             7
                SYSPRINT                            5,6
```

A blank DCL NO. is a name no statement declares: one declared
implicitly, a standard file used without a declaration, or, as here,
a name in error.  `*********` flags a FIXED BINARY held in a halfword,
precision 15 or less, as PL/I (F) flags it (its message IEM0764I).  (These two excerpts are
narrowed to fit the page; the listing's lines are 132 columns wide.)

## Messages and return codes

PLI370's messages are its own words, not PL/I (F)'s IEM messages.
Each names the line it belongs to and, where it helps, the section of
the standard or the IBM manual involved.  They appear in the listing
under their lines and on PLI's SYSTERM.

The PLI step ends with IBM's return codes:

| Code | Meaning | PLICLG then |
|---|---|---|
| 0 | no messages | runs the program |
| 4 | warnings only | runs the program |
| 8 | errors: nothing to assemble | stops |
| 12 | a compiler limit reached (a procedure too large, for example) | stops |
| 16 | no compile at all (no storage, for example) | stops |

The most common warning is a name used without a declaration
(section 1.1).  A program can be kept to return code 0 by declaring
everything it uses.

## Running the program

The program's standard files on MVS:

| DD | Use |
|---|---|
| SYSPRINT | the PRINT file SYSPRINT: RECFM=VBA, LRECL=125, ASA control characters, LINESIZE 120 and PAGESIZE 60 by default, as PL/I (F)'s |
| SYSIN | the input of GET without a FILE option.  Without it, SYSIN is at its end at once |
| SYSTERM | the run time's comments: a condition's system action, SNAP's line, why ERROR was raised |
| PL1DUMP, PLIDUMP | the dumps of IHEDUMx and PLIDUMP, when the program takes them (section 8.7) |
| SORTIN, SORTOUT | the sort interface's data sets, when the program sorts (section 10.7) |

Any other file is the DD named by its TITLE option, or by the file's
name when there is no TITLE.  The DD name is the title's letters,
digits and `@ # $`, in upper case, at most eight of them:
`TITLE('RECS.SEQ')` is `//GO.RECSSEQ`.

The GO step's return code:

- 0 when the program ends normally, by its last END, a RETURN from the
  main procedure, or STOP;
- the value last given to `CALL PLIRETC(n)`, if the program set one;
- 1 when a condition's system action ended the program (the comment on
  SYSTERM says which condition, and where);
- 1 when IHEDUMP, IHEDUMT, PLIDUMP with S or E, or IHEREST ended it;
- an abend, when the program does something it cannot recover from,
  such as S0C4 through a bad pointer, or S322 when its time runs out.

A program that reports its own result to the job:

```{.pli .compile}
CHECK: PROCEDURE OPTIONS(MAIN);
   DECLARE (BAD, TOTAL) FIXED BINARY(31);
   DECLARE PLIRETC BUILTIN;
   BAD = 0;
   DO TOTAL = 1 TO 100;
      IF MOD(TOTAL, 37) = 0 THEN BAD = BAD + 1;
   END;
   IF BAD > 0 THEN CALL PLIRETC(4);
END CHECK;
```

Later steps of the job can then test the code with COND.

A main procedure may take one parameter, `CHARACTER(n) VARYING` or
`CHARACTER(*) VARYING`: the GO step's PARM, IBM's way to give a
program its arguments.  It is the PARM's words joined by single
blanks, as libc370 splits it, cut to n characters; with no PARM, the
null string:

```{.pli .compile}
GREET: PROCEDURE(PARM) OPTIONS(MAIN);
   DECLARE PARM CHARACTER(100) VARYING;
   IF PARM = '' THEN PUT SKIP LIST('NO PARM');
   ELSE PUT SKIP LIST('PARM: ' || PARM);
END GREET;
```

```
//RUN      EXEC PLICLG,MEM=GREET,PARM.GO='FIRST RUN'
```

PLI370 takes the parameter that way only: other parameter lists on a
main procedure, which MVS would pass in its own linkage (a TSO command
processor's, for one), are not taken.  They are not yet refused
either: such a procedure is given the PARM string alone, so write a
main procedure's parameter as above.

## The host compiler

On Linux, macOS and Windows, `pli` compiles a program to the same
assembler that PLI370 produces on MVS:

```
pli [--strict] [--margins=L,R] [--prefix=c,...] [--pp]
    [--parm=options] [--list=file] source.pli output.s
```

| Option | Effect |
|---|---|
| `--strict` | as PARM `--strict` |
| `--margins=L,R` | as PARM `MARGINS(L,R)`.  Without it, the host compiler reads each line whole |
| `--prefix=c,...` | as PARM `PREFIX(c,...)` |
| `--parm=options` | PL/I (F)'s options, as in PARM |
| `--list=file` | write the listing to the file |
| `--pp` | write the preprocessed source to the output file instead of assembler |

Messages go to standard error, each prefixed with the source file's
name and the line.  `pli` exits with 0 when it wrote the assembler,
warnings or not, and 1 when it did not.

The assembler is assembled by IFOX00 on MVS and linked with PLIRT
there, as in PLICLG's ASM, LKED and GO steps.  On MVS, PLI370 is this
same compiler, built for MVS by cc370.
