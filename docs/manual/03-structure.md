# Program structure

This chapter covers how a program is written: its characters, names,
constants and comments, its statements, and the blocks that hold
them.  The rules are Subset G's (G chapters 2 and 3), with IBM's
additions where PL/I (F) programs need them.

## Characters

A program is written in the system's character set, EBCDIC on MVS.
Lower-case letters are taken as their upper-case equivalents outside
strings, so `total`, `Total` and `TOTAL` are one name.

The letters are A to Z and the three extralingual characters `$`, `#`
and `@`, as in PL/I (F).  The digits are 0 to 9, and the break
character `_` may appear in a name after its first character.

The operators, with the alternative spellings PLI370 accepts:

---------------------------------------------------------------
Operator                    Meaning               Also written
--------------------------- --------------------- -------------
`+ - * /`                   arithmetic

`**`                        exponentiation

`||`                        concatenation         `!!`

`^`                         not                   `¬`, `~`

`&`                         and

`|`                         or                    `!`, `¦`

`= ^= < <= > >= ^< ^>`      comparison            `¬` or `~`
                                                  for `^`

`->`                        locator qualification
---------------------------------------------------------------

NOT is X'5F' in EBCDIC.  On a 3270 with code page 037 it shows as
`¬`, and with code page 1047 as `^`.  OR is X'4F' or X'6A', which show
as `|` or `¦`.  Both are accepted wherever they come from.

PL/I (F)'s 48-character set, which spells the operators as words (`GT`,
`CAT`, `NOT`), is not read.  Its CHAR48 option is accepted and has no
effect.

## Names

A name (an identifier) begins with a letter and continues with
letters, digits and `_`.  Names of 31 characters or more are accepted
and every character counts.  A name used outside the compilation, an
external name, is shortened for the linkage editor as section 2.2
describes.

PL/I's keywords are not reserved.  A program may name a variable `IF`
or `END` if it wishes, and PLI370 tells the keyword from the name by
where it stands:

```{.pli .compile .run}
KEYS: PROCEDURE OPTIONS(MAIN);
   DECLARE (IF, THEN) FIXED BINARY(15);
   IF = 1;
   THEN = 1;
   IF IF = THEN THEN THEN = 2;
   PUT SKIP LIST(IF, THEN);
END KEYS;
```

```{.output}
        1                       2
```

Doing so is legal, not wise.

Many keywords have abbreviations, all PL/I (F)'s:

| Keyword | Abbreviation | Keyword | Abbreviation |
|---|---|---|---|
| ALLOCATE | ALLOC | EXTERNAL | EXT |
| AUTOMATIC | AUTO | INITIAL | INIT |
| BINARY | BIN | INTERNAL | INT |
| BUFFERED | BUF | NONVARYING | NONVAR |
| CHARACTER | CHAR | PARAMETER | PARM |
| COMPLEX | CPLX | PICTURE | PIC |
| DECIMAL | DEC | POINTER | PTR |
| DECLARE | DCL | POSITION | POS |
| DEFAULT | DFT | PRECISION | PREC |
| DEFINED | DEF | PROCEDURE | PROC |
| DESCRIPTORS | DESC | SEQUENTIAL | SEQL |
| DIMENSION | DIM | UNALIGNED | UNAL |
| ENVIRONMENT | ENV | UNBUFFERED | UNBUF |
| EXCLUSIVE | EXCL | VARYING | VAR |

Condition names have theirs too, listed in the chapter on conditions.

## Constants

| Kind | Examples | Its type |
|---|---|---|
| decimal fixed-point | `12`, `3.14159`, `.5` | FIXED DECIMAL, of the digits written |
| decimal floating-point | `1E0`, `6.02E+23`, `1.5E-3` | FLOAT DECIMAL, of the digits of the mantissa |
| binary fixed-point | `101B` | FIXED BINARY, of the digits written |
| imaginary | `2I`, `1.5E3I`, `101BI` | COMPLEX, its real part 0, the rest as without the I |
| character string | `'ABC'`, `'IT''S'`, `''` | CHARACTER, of the length written |
| bit string | `'1010'B`, `''B` | BIT, of the length written |

A quote in a character string is written twice.  Only the single
quote encloses a string; the double quote is not a PL/I character.

A string may have a repetition factor, IBM's form: `(3)'AB'` is
`'ABABAB'` and `(8)'0'B` is eight zero bits.  The factor is an integer
constant directly before the string.

PL/I (F)'s binary constants with a fraction or an exponent, `1.1B` and
`1.1E2B`, are taken too (section 4.1).  The hexadecimal strings of
IBM's later compilers, `'C1'X`, and their bit strings in other
radixes, `'F'B4`, are not: each is refused by name.

## Comments

A comment begins with `/*` and ends with the next `*/`.  It can stand
wherever a blank can, and can span lines.  Comments do not nest:

```{.pli .compile}
NOTES: PROCEDURE OPTIONS(MAIN);
   /* A comment, which may run on
      over several lines. */
   DECLARE N FIXED BINARY(15);   /* or end a line */
   N = 1;
END NOTES;
```

## Statements

A statement ends with a semicolon.  It may have labels before it, and
a condition prefix, each followed by a colon:

```{.pli .fragment}
   (SIZE): TOTAL = TOTAL + AMOUNT;
   AGAIN: GET LIST(N);
```

A statement may have several labels, and an element of a LABEL array
can be a label, IBM's forms:

```{.pli .compile .run}
LABELS: PROCEDURE OPTIONS(MAIN);
   DECLARE STEP(2) LABEL, K FIXED BINARY(15);
   K = 2;
   GO TO STEP(K);
STEP(1): PUT SKIP LIST('ONE');
   GO TO DONE;
STEP(2): TWO: PUT SKIP LIST('TWO');
DONE: ;
END LABELS;
```

```{.output}
TWO
```

A semicolon alone is a null statement.

A condition prefix holds for its statement alone, or for the whole
block on a PROCEDURE or BEGIN statement.  It may not be on a DECLARE,
DEFAULT, ENTRY, FORMAT or END statement:

```{.pli .stmts .refuse expect="a condition prefix is not on a DECLARE"}
   (NOZERODIVIDE): DECLARE X FIXED BINARY(15);
```

PL/I (F) wants the prefix before the labels, and ignores one written
after them.  PLI370 takes either order.

## Groups and blocks

A **group** is a DO statement, the statements after it, and the END
that closes it.  A **block** is a PROCEDURE or a BEGIN statement, the
statements after it, and its END.  A block has its own declarations;
a group does not.

Each END closes exactly one group or block.  An END with a label
names the group or block it closes, and PLI370 refuses it if the
label names another.  PL/I (F) let one labelled END close several
groups at once (multiple closure).  PLI370 does not:

```{.pli .stmts .refuse expect="does not close the group or block"}
   DECLARE (I, J) FIXED BINARY(15);
   DO I = 1 TO 2;
      DO J = 1 TO 2;
END EX;
```

### Procedures

A program is one or more external procedures.  The one that runs
first has `OPTIONS(MAIN)`.  A procedure written inside another is an
internal procedure, known only within the procedure that holds it.
An internal procedure may be written anywhere among its container's
statements: control passes around it, not into it.

A procedure that is called while it is already active must be
declared RECURSIVE, as in PL/I (F):

```{.pli .compile .run}
FACT: PROCEDURE OPTIONS(MAIN);
   PUT SKIP LIST(F(10));
F: PROCEDURE(N) RETURNS(FIXED BINARY(31)) RECURSIVE;
   DECLARE N FIXED BINARY(31);
   IF N <= 1 THEN RETURN(1);
   RETURN(N * F(N - 1));
END F;
END FACT;
```

```{.output}
       3628800
```

Without RECURSIVE, PLI370 refuses the call when it can see it, as
here, citing G 6.3.1.  The Optimizer's REORDER and ORDER options may
follow a procedure's parameters, and are passed over.

Several external procedures may be written in one source, one after
another.  Each is compiled as if it were alone, and each knows the
others as entries.  This is how PL/I (F) compiled a batch of
procedures, and `*PROCESS` cards between them are passed over:

```{.pli .compile .run}
FIRST: PROCEDURE OPTIONS(MAIN);
   CALL SECOND;
END FIRST;
SECOND: PROCEDURE;
   PUT SKIP LIST('IN SECOND');
END SECOND;
```

```{.output}
IN SECOND
```

### BEGIN blocks

A BEGIN block is a block that is entered when control reaches it, not
called.  It is the way to give a few statements their own
declarations, or a condition prefix, in the middle of a procedure:

```{.pli .stmts .compile}
   DECLARE N FIXED BINARY(15);
   N = 10;
   BEGIN;
      DECLARE TABLE(N) FLOAT DECIMAL(6);
      TABLE = 0;
   END;
```

Here TABLE's bounds are evaluated when the BEGIN block is entered.

### Scope

A name declared in a block is known throughout that block, including
the statements before its DECLARE, and in every block within it that
does not declare the name again.  Declaring a name twice in one block
is refused:

```{.pli .stmts .refuse expect="is already declared in this block"}
   DECLARE A FIXED BINARY(15);
   DECLARE A CHARACTER(1);
```

A name declared EXTERNAL is the same variable or entry in every block
and every compilation that declares it EXTERNAL.

### Ending a program

A program ends when its main procedure reaches its END or executes a
RETURN, or when any procedure executes STOP.  It also ends after the
system action for a condition, which raises ERROR and then FINISH.
The return code these give is described in section 2.7.

PL/I (F)'s EXIT statement, which ends a task, ends the program as
STOP does, since the program is the one task (section 7.6).  The
Checkout compiler's `HALT;` is a null statement, as it is in batch
under IBM's other compilers.
