# PLI370 and PL/I (F)

This chapter is for the programmer who has PL/I (F) programs and wants
to know what changes when PLI370 compiles them.  Most programs mean
the same under both.  The differences fall into five groups:

1. Where PL/I (F) departs from the standard, PLI370 follows the
   standard.  The most important case is the defaults a declaration
   gets (section 1.1).
2. Some of PL/I (F)'s language is not in PLI370 yet (section 1.6).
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

**PLI370 does not yet lay out structures as PL/I (F) does.**  PL/I (F)
maps a structure by IBM's structure-mapping algorithm.  It moves the
start of the structure within its doubleword so that the members need
as little padding as possible, and it packs the members of an
UNALIGNED structure to the byte.  PLI370 places each member at its own
alignment from the structure's start, and aligns arithmetic members
even in an UNALIGNED structure.  Measured with the same program under
both compilers:

| Declared | Offsets under PL/I (F) | Under PLI370 |
|---|---|---|
| `1 S, 2 C CHAR(1), 2 W FIXED BIN(31), 2 H FIXED BIN(15)` | W 1, H 5 | W 4, H 8 |
| `1 S UNALIGNED, 2 C CHAR(1), 2 W FIXED BIN(31), 2 B BIT(3)` | W 1, B 5 | W 4, B 8 |
| `1 S, 2 W FIXED BIN(31), 2 C CHAR(1)` | C 4 | C 4 |

A structure whose members fall on their boundaries without padding,
as in the last row, is laid out the same by both.  Character-only
structures always are.  Until this is changed, take care where a
structure's storage is shared with something PLI370 did not compile:
a record written by a PL/I (F) program, a BASED structure laid over a
system control block or an assembler DSECT, or the UNSPEC of a
structure.  Declaring the padding as FILLER members, so that every
member starts on its own boundary, gives the same layout under both
compilers.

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
| `LENGTH`, `INDEX` | FIXED BINARY(15) | FIXED BINARY(31) |
| `ALLOCATION(x)` | BIT(1), whether there is a generation | FIXED BINARY(31), how many there are |

The standard leaves the precision of LENGTH and INDEX to the
implementation (G 1.5.2, item 19), and the only visible effect of
PLI370's wider one is that `PUT LIST(LENGTH(S))` prints a wider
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

These parts of PL/I (F) are refused, or are not yet built-in.  A
program that uses them needs changes before PLI370 compiles it.

| PL/I (F) | In PLI370 |
|---|---|
| COMPLEX data and its built-ins (REAL, IMAG, CONJG) | refused |
| Multitasking: `CALL ... TASK`, PRIORITY, DELAY | refused (EVENT and WAIT are taken) |
| Record I/O with EVENT; EXCLUSIVE files, UNLOCK, NOLOCK | refused |
| LOCATE and the IGNORE option | refused |
| DISPLAY, with or without REPLY | refused |
| The CHECK condition and prefix | refused |
| The C format item | refused |
| GENERIC in PL/I (F)'s form, `GENERIC(E1 ENTRY(...), ...)` | refused; the Optimizer's form, with WHEN, is taken |
| Array expressions (`A = B + 1`) and cross-sections (`A(*, 1)`) | refused: write the loop |
| A whole structure assigned a single value, `S = 0` | refused |
| Character pictures (`X`, `A`), floating-point pictures, `T`, `I`, `R`, `Y` | refused |
| A negative scale factor, `FIXED DECIMAL(7,-2)` | refused |
| Binary constants with a fraction or exponent, `1.1B` | refused |
| The EXIT statement | refused: STOP ends the program |
| MAX and MIN of more than two arguments | refused: nest them |
| The built-ins ONCHAR, ONLOC, ANY, ALL and PRECISION | not yet: the name becomes an undeclared EXTERNAL ENTRY, with a warning |
| PLIDUMP, PLICKPT, the PLISRT sort entries | not in PLIRT: the link step finds them unresolved |

For example:

```{.pli .stmts .refuse expect="COMPLEX"}
   DECLARE Z COMPLEX FLOAT DECIMAL(6);
```

```{.pli .stmts .refuse expect="DISPLAY"}
   DISPLAY('STARTING');
```

The usual replacement for DISPLAY is `PUT SKIP LIST` to SYSPRINT.  For
messages to the operator, call an assembler routine through `ENTRY
OPTIONS(ASSEMBLER)`.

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
