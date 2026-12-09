# Assembler routines and system services

A PLI370 program can call routines written in assembler, and system
services that use the standard OS linkage, by declaring them `ENTRY
OPTIONS(ASSEMBLER)`.  This is the Optimizer's form, and the CBT tape's
programs use it for everything from SVCs wrapped in a few lines of
assembler to ISPF's ISPLINK.  It is PLI370's alone among the targets
of its front end, and `--strict` refuses it.

## Declaring and calling

```{.pli .compile}
CALLER: PROCEDURE OPTIONS(MAIN);
   DECLARE ASMADD ENTRY(FIXED BINARY(31), FIXED BINARY(31),
                        FIXED BINARY(31)) OPTIONS(ASSEMBLER);
   DECLARE ASMCNT ENTRY OPTIONS(ASM, RETCODE);
   DECLARE (I, J, K) FIXED BINARY(31);
   DECLARE PLIRETV BUILTIN;
   I = 2; J = 40;
   CALL ASMADD(I, J, K);
   PUT SKIP LIST(K);
   CALL ASMCNT(I, J, K, 'A CONSTANT');
   PUT SKIP LIST('ASMCNT RETURNED', PLIRETV());
END CALLER;
```

The options, inside `OPTIONS(...)`, separated by commas or blanks:

| Option | Meaning |
|---|---|
| `ASSEMBLER`, `ASM` | the routine uses OS linkage (required) |
| `RETCODE` | the routine's R15 on return becomes the PL/I return code, which PLIRETV() gives |
| `INTER`, `NOMAP`, `NOMAPIN`, `NOMAPOUT` | accepted for IBM's programs; no effect |

The entry is EXTERNAL, and its name is the routine's: up to eight
characters, as the linkage editor sees it (section 2.2).

## The linkage

On entry to the routine:

- R1 points to a list of the arguments' addresses, one word each, the
  last with its high-order bit on.  There is nothing else in the
  list: no lengths, no descriptors.
- R13 points to a save area of 72 bytes or more, whose first 72 bytes
  are the standard save area.
- R14 is the return address and R15 the routine's entry point.

The routine saves the caller's registers in the save area, as any OS
routine does, and restores R14 and R0 to R12 before returning by
`BR 14`.  A routine that calls others gets a save area of its own and
chains it, as usual.  It must not change the caller's save area beyond
its first 72 bytes: PLI370 keeps its own pointers further on.

With RETCODE, R15 at return is kept as the return code.  Without it,
R15 is ignored.

## What is passed

An argument that is a variable of the type the descriptor says, or
any variable when the ENTRY has no descriptors, is passed as its own
storage: the routine can change it.  A constant, an expression, or a
variable of another type is converted to a dummy of the descriptor's
type, and the dummy's address is passed.

| Argument | The address passed is |
|---|---|
| FIXED BINARY(31) | the fullword |
| FIXED BINARY(15) | the halfword |
| FIXED DECIMAL(p,q) | the packed field, p/2+1 bytes |
| FLOAT | the short or long floating-point number |
| CHARACTER(n) | the first character; the routine must know n |
| CHARACTER(n) VARYING | the halfword length, followed by the characters |
| BIT(n) | the first byte |
| POINTER | the fullword holding the address |
| an array | its first element; the elements follow, row by row |
| a structure | its first byte, laid out as section 4.7 describes |

Since no lengths are passed, a routine that takes a character string
of varying length should be given a VARYING string, or a length as a
separate argument.

## An assembler routine

A routine that adds its first two arguments into its third, all FIXED
BINARY(31), and one that counts its arguments by the end-of-list bit
and returns the count in R15, for RETCODE:

```
ASMADD   CSECT
         STM   14,12,12(13)       save the caller's registers
         LM    2,4,0(1)           the three arguments' addresses
         L     5,0(,2)
         A     5,0(,3)
         ST    5,0(,4)            the sum into the third
         LM    14,12,12(13)
         SR    15,15
         BR    14
*
ASMCNT   CSECT
         USING ASMCNT,15
         STM   14,12,12(13)
         SR    2,2
CNTLOOP  LA    2,1(,2)            one more argument
         TM    0(1),X'80'         the last?
         BO    CNTDONE
         LA    1,4(,1)
         B     CNTLOOP
CNTDONE  LR    15,2               the count, for RETCODE
         L     14,12(,13)
         LM    0,12,20(13)
         BR    14
         END
```

Assemble the routines with IFOX00 into an object library, and link
them with the program through PLICLG's LKED step, as for a PL/I
procedure compiled separately (section 2.2):

```
//RUN      EXEC PLICLG,MEM=CALLER
//LKED.OBJ   DD DSN=HERC01.ASM.OBJ,DISP=SHR
//LKED.SYSIN DD *
 INCLUDE OBJ(ASMSUBS)
/*
```

A routine kept in a library of its own can instead be found by the
linkage editor's automatic call: override `//LKED.SYSLIB` with PLIRT
followed by that library.

## The return code

`CALL PLIRETC(n)` sets the program's return code, and PLIRETV()
returns it, 0 until something sets it.  A RETCODE entry sets it from
R15 at each call.  When the program ends normally, by its END, RETURN
or STOP, the return code is the GO step's completion code, which
later steps of the job can test with COND (section 2.7).

## Events

An EVENT variable is a fullword, an MVS event control block, 0 when
its storage is allocated: incomplete, status 0.  A record statement's
EVENT option (section 10.1) or DISPLAY's (section 9.7) completes it,
and so can an assembler routine or system service that posts it:

```{.pli .compile}
TIMER: PROCEDURE OPTIONS(MAIN);
   DECLARE DONE EVENT;
   DECLARE STARTIT ENTRY(EVENT) OPTIONS(ASSEMBLER);
   CALL STARTIT(DONE);
   WAIT(DONE);
   PUT SKIP LIST('POSTED');
END TIMER;
```

`WAIT(e1, e2, ...) (n)` waits until n of the events are complete, or
all of them without n.  It issues MVS's WAIT on the ECBs.  The
built-ins COMPLETION(e) (`'1'B` when complete) and STATUS(e) (a FIXED
BINARY(15) value) read an event, and as pseudo-variables set it:
`COMPLETION(E) = '1'B;` posts it.  An event can be assigned another
event, both values; neither is allowed while it is active, waiting on
a statement's EVENT option (ERROR, ONCODE 3904 and 3906).  An event
completed by MVS's POST has the status the post code gives, its low
16 bits.

MVS's POST needs an ECB on a fullword boundary.  An EVENT is always
on one, in a structure too: PLI370 places a structure in storage as
PL/I (F) does, so that each member is on its own boundary.
`DELAY(n);` suspends the program for n milliseconds (none when n is 0
or less), by MVS's STIMER, whose unit is 26 microseconds.

PL/I (F)'s tasking (`CALL ... TASK`, PRIORITY) is not taken (section
1.6).

## Calling PL/I from assembler

A PLI370 procedure expects R13 on a save area of PLI370's form and its
run time initialized by the main procedure's startup.  Calling one
from another compiler's code, or from an assembler program that is
not itself called from PL/I, is not supported.
