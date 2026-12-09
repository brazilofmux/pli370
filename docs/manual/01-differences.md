# PLI370 and PL/I (F)

This chapter is for the programmer who has PL/I (F) programs and wants
to know what changes when PLI370 compiles them.  Most programs mean
the same under both.  The differences fall into five groups:

1. Where PL/I (F) departs from the standard, PLI370 follows the
   standard.  The most important case is the defaults a declaration
   gets (section 1.1).
2. A little of PL/I (F)'s language, its multitasking above all, is not
   in PLI370 (section 1.6).
3. PLI370 takes language that PL/I (F) does not have: Subset G's own
   additions from 1987, and much of the Optimizer's (section 1.7).
4. The run time reports conditions in its own words (section 1.5).
5. Structures are laid out differently (section 1.2).

## Declarations and their defaults

**This is the difference most likely to change a program's results.**
When a declaration does not give every attribute, the standard fills
in the rest by its own rule (G 4.5.5.3).  That rule is not PL/I (F)'s:

| Declared | PL/I (F) | PLI370 |
|---|---|---|
| `FIXED` | FIXED DECIMAL(5,0) | FIXED BINARY(15) |
| `BINARY` | FLOAT BINARY(21) | FIXED BINARY(15) |
| `DECIMAL` | FLOAT DECIMAL(6) | FIXED DECIMAL(5,0) |
| `DECIMAL(14)` | FLOAT DECIMAL(14) | FIXED DECIMAL(14,0) |
| `FLOAT` | FLOAT DECIMAL(6) | FLOAT BINARY(21) |
| `FIXED BINARY` | FIXED BINARY(15) | FIXED BINARY(15) |
| `FLOAT DECIMAL` | FLOAT DECIMAL(6) | FLOAT DECIMAL(6) |

The table is from the attribute tables (PARM ATR) of both compilers for
the same declarations.  When a declaration gives a base but no scale,
G makes the scale FIXED; when it gives a scale but no base, G makes
the base BINARY.  IBM's compilers fill in the other way round.  The
precisions, once base and scale are settled, are PL/I (F)'s: 15
binary digits, 5 decimal digits, 21 and 6 for FLOAT.

A program is safe under both compilers if every arithmetic declaration
gives both its base and its scale:

```{.pli .compile .run}
SAFE: PROCEDURE OPTIONS(MAIN);
   DECLARE COUNT  FIXED BINARY(15),
           AMOUNT FIXED DECIMAL(9,2),
           RATE   FLOAT DECIMAL(6);
   COUNT = 1;
   AMOUNT = 12.50;
   RATE = 0.05;
   PUT SKIP LIST(COUNT, AMOUNT, RATE);
END SAFE;
```

```{.output}
        1                      12.50             5.00000E-02
```

The maximum precisions are PL/I (F)'s: FIXED BINARY 31, FIXED DECIMAL
15, FLOAT BINARY 53, FLOAT DECIMAL 16.  A precision past them is
refused, not reduced:

```{.pli .stmts .refuse expect="FIXED DECIMAL(16) is outside 1 to 15"}
   DECLARE BIG FIXED DECIMAL(16);
```

### Names used and not declared

A name that is used but not declared is declared implicitly, as IBM's
compilers do it: by its first letter, I to N FIXED BINARY(15) and any
other letter FLOAT DECIMAL(6).  The standard requires every name to be
declared, so PLI370 accepts the program with a warning for each such
name.  The step's return code is then 4, not 0:

```{.pli .warn expect="I is not declared"}
IMPL: PROCEDURE OPTIONS(MAIN);
   DO I = 1 TO 3;
      PUT SKIP LIST(I);
   END;
END IMPL;
```

A name that is CALLed, or used with arguments, and not declared is an
EXTERNAL ENTRY, as in PL/I (F).  The name of a built-in function
written without its parentheses (`DATE`, `NULL`, `ONCODE`) is that
built-in, with a warning.  G wants `DATE()` or `DECLARE DATE BUILTIN`;
either form compiles without a message:

```{.pli .compile}
DAY: PROCEDURE OPTIONS(MAIN);
   DECLARE TIME BUILTIN;
   PUT SKIP LIST(DATE(), TIME);
END DAY;
```

## Structure layout

PLI370 lays out structures as PL/I (F) does, by IBM's
structure-mapping algorithm (GC28-8201, "Structure Mapping").  The
algorithm shifts the start of a structure within its doubleword so
that its members need as little padding as possible, and packs the
members of an UNALIGNED structure to the byte, and its bit strings to
the bit.  Measured with the same program under both compilers
(`tests/p10/structmap` and `bitpack` hold PLI370 to PL/I (F)'s run):

| Declared | Offsets under both |
|---|---|
| `1 S, 2 C CHAR(1), 2 W FIXED BIN(31), 2 H FIXED BIN(15)` | W 1, H 5 |
| `1 S UNALIGNED, 2 C CHAR(1), 2 W FIXED BIN(31), 2 B BIT(3)` | W 1, B 5 |
| `1 S, 2 W FIXED BIN(31), 2 C CHAR(1)` | C 4 |
| `1 S UNALIGNED, 2 B BIT(3), 2 B2 BIT(4), 2 C CHAR(1)` | B and B2 in byte 0, C 1 |

Where they still differ:

- A `CHARACTER(n) VARYING` member takes n+2 bytes, its current length
  in a halfword before the characters, as in the Optimizer.  PL/I (F)
  keeps the length outside the structure, so the member takes n
  bytes.
- An UNALIGNED bit string that is dimensioned, or whose length is
  known only at run time, or that is a member of a UNION or follows a
  REFER, starts on a byte.

Where a structure's storage is shared with something PLI370 did not
compile, such as a record written by a PL/I (F) program, avoid VARYING
members.  The same goes for a BASED structure laid over a system
control block or an assembler DSECT.

## Arithmetic

### Binary with decimal

When one operand is FIXED BINARY and the other is FIXED DECIMAL with a
fraction, PL/I (F) converts the decimal operand to binary.  The
standard computes in decimal instead (G 9.2.3.1).  With `I` FIXED
BINARY(15) holding 7, `I + 0.5` prints `7.50` under PL/I (F) and `7.5`
under PLI370.  Products of a decimal with a fraction and a binary
integer differ in the same way.

### Functions and their results

| Built-in | PL/I (F) | PLI370 (the standard) |
|---|---|---|
| `MOD(17, -5)` | 2 | -3: the result takes the divisor's sign (G 9.5.4.49) |
| `MOD(7.5, -2)` | 1.5 | -0.5 |
| `ROUND(12345.67, 1)` | keeps the argument's scale: 12345.70 | the scale is the second argument: 12345.7 (G 9.5.4.61) |
| `SUM` of a FIXED array | FLOAT | FIXED, at the greatest precision (G 9.5.4.72) |
| `FLOAT(5)` | FLOAT DECIMAL(6) | the converted precision of 5 (G 9.5.4.32) |
| `LENGTH`, `INDEX`, `LBOUND`, `HBOUND`, `DIM` | FIXED BINARY(15) | FIXED BINARY(31) |
| `ALLOCATION(x)` | BIT(1), whether there is a generation | FIXED BINARY(31), how many there are |

The standard leaves the precision of LENGTH, INDEX and the bound
built-ins to the implementation (G 1.5.2, item 19; 9.5.4.34), and the
only visible effect of PLI370's wider one is that
`PUT LIST(LENGTH(S))` or `PUT LIST(HBOUND(A, 1))` prints a wider
field.  ALLOCATION is IBM's, not the standard's; PLI370 counts the
generations, as PL/I for MVS & VM does.

### Floating point

FLOAT is S/370 hexadecimal floating point, short (4 bytes) for FLOAT
BINARY up to 21 and FLOAT DECIMAL up to 6, long (8 bytes) above that,
as in PL/I (F).  The machine chops its results, and PLI370 computes
with the same instructions, so the values are PL/I (F)'s.

Their decimal output is not.  PL/I (F) truncates a floating value when
it converts it to decimal digits.  PLI370 rounds, as the standard
requires (G 9.6.1.6).  A value that PL/I (F) prints as `2.4E-03` is
`2.5E-03` under PLI370.

### Overflow

FIXEDOVERFLOW is raised for a FIXED DECIMAL result that has more
digits than its precision allows (ONCODE 310).  A FIXED BINARY result
past 31 bits wraps around, as the machine's word does, and raises
nothing.  The standard makes the condition optional for that case.

### An array assigned a value that reads it

When an array is assigned an expression with no array in it, the
standard computes the value once and assigns it to every element
(G 7.6.3).  PL/I (F) computes it again for each element, so when the
expression reads the array, the later elements see the earlier ones'
new values:

```{.pli .stmts .compile .run}
   DECLARE D(3) FIXED BINARY(31) INITIAL(1, 2, 3);
   D = D(1) * 10 + 1;
   PUT SKIP LIST(D);
```

```{.output}
            11                      11                      11
```

PL/I (F) prints 11, 111 and 111: D(2) and D(3) read the new D(1).
An expression with an array in it, such as `D = D / D(1)`, is
computed element by element under both (section 4.6).

## Procedures and calls

PL/I (F) gives a function call the attributes the function's *name*
has by default, unless an ENTRY declaration with RETURNS is in scope.
A function named `ITEMS` that returns CHARACTER is called as if it
returned FIXED BINARY(15), by the letter I, and PL/I (F) prints
garbage (message IEM0567I).  PLI370 gives every call the
procedure's own RETURNS (G 2.4.13).

In the same way, PL/I (F) passes an argument to an internal procedure
with no ENTRY declaration as it is.  `CALL WORK(4)` passes a FIXED
DECIMAL(1) 4 to a parameter declared FIXED BINARY.  PLI370 converts
the argument to the parameter's attributes, through a dummy argument
(G 6.4.7.1.2):

```{.pli .compile .run}
CALLS: PROCEDURE OPTIONS(MAIN);
   PUT SKIP LIST(ITEMS(3));
ITEMS: PROCEDURE(N) RETURNS(CHARACTER(20) VARYING);
   DECLARE N FIXED BINARY(15);
   RETURN('ITEMS: ' || CHARACTER(N));
END ITEMS;
END CALLS;
```

```{.output}
ITEMS:         3
```

PL/I (F) gets both the call and its argument wrong in this program.
PLI370 converts 3 to FIXED BINARY(15) for N and prints the string
ITEMS returns.

For an external procedure, which is compiled separately, declare it
`ENTRY(...) RETURNS(...)` in the calling program, as PL/I (F) also
requires for correct results.

## Conditions

Conditions are raised where PL/I (F) raises them, with PL/I (F)'s
ONCODE values (GC28-8201, Section H).  The differences are in what is
printed and in a few of the actions:

- A condition with no ON-unit prints its comment on SYSTERM, not
  SYSPRINT, and in PLI370's own words:

  ```
  pli: ZERODIVIDE condition raised at line 25 (ONCODE 320)
  ```

  PL/I (F) prints an IHE message on SYSPRINT, with the offset from the
  entry point.  The line is the source line on PLI370's listing.

- After the comment comes ERROR, then FINISH, and the step ends with
  return code 1.  A program that ends normally, or by STOP, ends with
  0, or with the value it gave PLIRETC.

- An ON-unit for ERROR that returns normally is an error in the
  standard (G 6.5.3).  PL/I (F) ends the program without a word.
  PLI370 says so, then ends the same way.  The same applies to
  FIXEDOVERFLOW, OVERFLOW, SIZE and ZERODIVIDE.

- A normal return from a SUBSCRIPTRANGE ON-unit raises ERROR, as in
  PL/I for MVS & VM.  PL/I (F) continues with the out-of-range
  reference, whose result its manual leaves undefined.

- OVERFLOW and UNDERFLOW are raised at S/370's limits, about 7.2E+75
  and 5.4E-79, by the hardware, as in PL/I (F).

## What PL/I (F) has that PLI370 does not

These parts of PL/I (F) are refused.  A program that uses them needs
changes before PLI370 compiles it.

| PL/I (F) | In PLI370 |
|---|---|
| Multitasking: `CALL` with TASK, EVENT or PRIORITY; the TASK attribute; the PRIORITY built-in | refused by name, and not planned: one program in the CBT tape's 908 attaches a task (EVENT, WAIT and DELAY are taken) |
| The built-ins ONLOC, ONCOUNT and PRIORITY | refused by name: declare an ENTRY if the name is a procedure of yours |

For example:

```{.pli .stmts .refuse expect="ONLOC"}
   PUT SKIP LIST(ONLOC());
```

Some of PL/I (F)'s facilities are taken, but work differently, since
a PLI370 program is one task:

- DISPLAY (section 9.7) follows F's manual where F itself departs
  from it: a message is cut to 72 characters, and an empty one raises
  ERROR, ONCODE 1005.  PL/I (F) on MVS 3.8j showed a 76-character
  message whole, and passed over an empty one.
- A record statement's EVENT option does the input or output at once;
  the conditions it meets are raised at the WAIT, as F raises them
  (section 10.1).  A WAIT on an event that nothing will complete is
  ERROR, ONCODE 3900, under F; PLI370 waits for a POST, which an
  assembler routine or a system service may give (section 11.6).
- An EXCLUSIVE file's records are always granted to the one task, so
  NOLOCK and UNLOCK do nothing further (section 10.1).
- A dump (IHEDUMP, PLIDUMP) is what the run time knows, not storage;
  no checkpoint is taken, and IHEREST ends the program (section 8.7).

## What PLI370 takes that PL/I (F) does not

PL/I (F) predates both the standard and the Optimizer.  PLI370 takes:

- **Subset G's own language** (1987): SELECT, LEAVE, DO WHILE and
  UNTIL, DO LOOP, ENTRY variables, UNION, DEFINE, `RETURNS(CHARACTER(*))`,
  BASED variables with extents given by expressions, and the 1987
  built-ins: TRIM, SEARCH, VERIFY with a starting position, TALLY,
  ADD, SUBTRACT, MULTIPLY, and the others.
- **The Optimizer's language**, for programs written for it: the
  DEFAULT statement, the GENERIC attribute with WHEN, REPEAT in a DO,
  ITERATE, DO FOREVER, PUT and GET DATA, CONTROLLED storage, LIKE,
  assignment BY NAME, the ENTRY statement, the checkout conditions
  SUBSCRIPTRANGE, STRINGRANGE and STRINGSIZE, and the preprocessor's
  %DECLARE, %IF, %DO and %PROCEDURE.
- **IBM's facilities for MVS**: PLIRETC and PLIRETV for the step's
  return code, and `ENTRY OPTIONS(ASSEMBLER)` calls to assembler
  routines.

A program that uses these will not compile under PL/I (F).  Section
1.8 explains how to keep a program within the standard.

## Keeping a program to the standard

PARM `--strict` on the PLI step (`pli --strict` on a host) refuses all
of PLI370's language that is not Subset G, each refusal giving the
section of the standard that leaves it out.  With it, a program that
compiles is a Subset G program.  The default, without `--strict`,
accepts the program:

```{.pli .stmts .strict expect="DO FOREVER is not Subset G"}
   DO FOREVER;
      LEAVE;
   END;
```

```{.pli .stmts .strict expect="CONTROLLED is IBM's, not Subset G"}
   DECLARE STACK FIXED BINARY(31) CONTROLLED;
   ALLOCATE STACK;
   FREE STACK;
```

```{.pli .stmts .strict expect="PLIRETC is IBM's, not Subset G's"}
   CALL PLIRETC(4);
```
