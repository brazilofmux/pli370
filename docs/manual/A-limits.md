# Appendix A: Limits {-}

PLI370 compiles one external procedure at a time, with the internal
procedures inside it, and its tables hold one procedure.  On MVS they
are sized to fit the compiler's region, `REGION=8192K`; the host
compiler's are four times as large.  A procedure too large for a table
ends the compile with return code 12 and a message naming the table
(section 2.6).  The limits below are the MVS compiler's, with the
host's where they differ.

## The source {-}

| | |
|---|---|
| A name | any length, all of it significant |
| An external name | 8 characters as the linkage editor sees it; a longer one is shortened (section 2.2) |
| A string constant, or a string's length | 32767 characters |
| A picture | 128 characters, its repetition factors expanded |
| Procedures in one source | 1024 |
| String constants in one source | on MVS, a few thousand: the compiler's region held 3000 and not 6000 (an abend S80A, or return code 16); on a host, no limit |
| `%INCLUDE` | nested 16 deep |
| A preprocessor procedure's parameters | 64 |
| Preprocessor `%DO` groups | nested 64 deep |

## Declarations {-}

| | |
|---|---|
| Dimensions of an array | 15 |
| Levels of a structure | 64 |
| Members of a structure with REFER | 1023 |
| Names in one qualified reference, `A.B.C` | 16 |
| Ranges in one DEFAULT RANGE | 32 |
| Precision | FIXED BINARY 31, FIXED DECIMAL 15, FLOAT BINARY 53, FLOAT DECIMAL 16 |
| Scale factor | -128 to 127 |

## Statements {-}

| | |
|---|---|
| A procedure's parameters, or a call's arguments | 64 |
| Targets of one assignment, `A, B, C = 0` | 64 |
| DO groups and blocks | nested 256 deep |
| Specifications in one DO, `DO I = 1 TO 5, 7, 10 TO 20` | 64 |
| Items of one format list | about 250 |
| Elements in one GET DATA list | 512 |
| Events in one WAIT | 64 |

## A procedure's size {-}

What fills first in a large procedure is one of two things.  One is
the compiler's intermediate code: 8192 instructions and 1024 basic
blocks a procedure on MVS, 32768 and 4096 on a host.  The other is the
procedure's static area, its constants, temporaries and the argument
lists of the calls it makes, which four base registers reach: 16K,
on MVS and on a host alike.  Measured with procedures of one shape
each (`tools/limits.py`), the largest that compile are:

| A procedure of | MVS | Host |
|---|---:|---:|
| scalar assignments, a new variable each | 1638 | 6553 |
| array assignments, constant subscripts | 1110 | 4441 |
| labelled statements | 1023 | 4095 |
| `PUT SKIP LIST` statements | 744 | 671 |
| `IF` statements | 327 | 1310 |
| FIXED DECIMAL assignments, `P = Q * 1.5 + P` | 169 | 169 |

A call's argument list is a constant in the static area, as FORTRAN H
built one, for the first 1024 lists of a procedure on MVS and 4096 on
a host; the calls after them build theirs at run time, in one shared
list.  So the 16K is what fills in a procedure of many calls, and a
host's sooner than MVS's: the PUT statements are the one shape a host
compiles fewer of, and the decimal statements, each two calls of the
run time, the same number.  A procedure too large is best split into
internal or external procedures: each has its own tables and its own
static area.

```{=latex}
\needspace{13\baselineskip}
```

## A running program {-}

PLICLG's GO step runs in `REGION=8192K`, which is near the largest
TK5 grants.

| | |
|---|---|
| A RECURSIVE procedure's activations and variables whose size is known only at run time, together | 256K, the PL/I stack (section 5.2.1) |
| A PRINT file's line | LINESIZE, 120 by default |
| A record | the data set's LRECL (less 4 for V) |
| Storage: code, STATIC and other AUTOMATIC, BASED and CONTROLLED allocations | the region, less PLIRT's |
