# Data

This chapter covers the kinds of data a PLI370 program has, their
attributes, and how they are held in storage on S/370.  How a
declaration is written, the storage classes, and INITIAL are in the
next chapter.

## Arithmetic data

An arithmetic value has a **base**, BINARY or DECIMAL, a **scale**,
FIXED or FLOAT, and a **precision**: the number of digits, and for
FIXED a scale factor, the number of those digits after the point.
`FIXED DECIMAL(7,2)` holds values such as 12345.67.

| Declared | Precision allowed | Storage on S/370 |
|---|---|---|
| `FIXED BINARY(p)` | 1 to 31 | a halfword for p up to 15, a fullword above |
| `FIXED BINARY(p,q)` | 0 <= q <= p | as FIXED BINARY(p), the value times 2**q |
| `FIXED DECIMAL(p,q)` | 1 to 15, 0 <= q <= p | packed decimal, p/2+1 bytes, the sign in the last half-byte |
| `FLOAT BINARY(p)` | 1 to 53 | short hexadecimal floating point (4 bytes) for p up to 21, long (8 bytes) above |
| `FLOAT DECIMAL(p)` | 1 to 16 | short for p up to 6, long above |

These are PL/I (F)'s precisions and PL/I (F)'s storage, so a FIXED
DECIMAL(7,2) field in a record means the same to both compilers.  A
FIXED DECIMAL of even precision has a spare digit in its first byte,
as on S/370 generally; PLI370 keeps it as PL/I (F) does.

When a declaration gives only some of base, scale and precision, the
rest are supplied by the standard's rules.  These differ from PL/I
(F)'s, and section 1.1 has the table.  Write all three:

```{.pli .compile .run}
ARITH: PROCEDURE OPTIONS(MAIN);
   DECLARE COUNT   FIXED BINARY(31),
           SMALL   FIXED BINARY(15),
           PRICE   FIXED DECIMAL(7,2),
           RATIO   FLOAT DECIMAL(6),
           PRECISE FLOAT DECIMAL(16);
   COUNT = 100000;
   SMALL = 7;
   PRICE = 12345.67;
   RATIO = 1.5E-3;
   PRECISE = 3.14159265358979;
   PUT SKIP LIST(COUNT, SMALL, PRICE);
   PUT SKIP LIST(RATIO, PRECISE);
END ARITH;
```

```{.output}
        100000                  7                 12345.67
 1.50000E-03             3.141592653589790E+00
```

FLOAT is S/370's hexadecimal floating point.  A short value carries
about 6 to 7 decimal digits, a long one about 15 to 16, and both range
from about 5.4E-79 to 7.2E+75.  Results are chopped, not rounded, as
the hardware does it.

`FIXED BINARY(p,q)` with a scale factor is IBM's; the standard has
FIXED BINARY only for integers.  So is a negative scale factor, as in
PL/I (F): `FIXED DECIMAL(5,-2)` holds a multiple of 100, five digits
of it, so up to 9999900, and converts to characters as its digits, F
and the scale factor.  An expression with it takes the scale its
operands give, so adding 1 gives a scale of 0.  `--strict` refuses
it.

```{.pli .stmts .compile .run}
   DECLARE HUNDREDS FIXED DECIMAL(5,-2);
   HUNDREDS = 1234567;
   PUT SKIP LIST(HUNDREDS, HUNDREDS + 1);
```

```{.output}
 12345F+2                   1234501
```

So is a scale factor larger than the precision: `FIXED DECIMAL(3,5)`
holds three digits after five places, at most 0.00999, and converts
to characters as its digits, F and the scale factor, `123F-5`.

A constant's digits give its base and precision: `12.50` is FIXED
DECIMAL(4,2), `1.5E-3` FLOAT DECIMAL(2).  A binary constant ends in
B, and may have a fraction or an exponent, as in PL/I (F): `101B` is
FIXED BINARY(3) and 5, `1.1B` is FIXED BINARY(2,1) and 1.5, and
`101E3B` is FLOAT BINARY(3) and 40.  The exponent of a binary constant
is a power of 2, so `101E3B` is 5 times 2**3:

```{.pli .stmts .compile .run}
   DECLARE (X, Y) FLOAT DECIMAL(6);
   X = 1.1B;
   Y = 101E3B;
   PUT SKIP LIST(101B, X, Y);
```

```{.output}
    5                    1.50000E+00             4.00000E+01
```

**COMPLEX** data, PL/I (F)'s, is a pair of values of one base, scale
and precision, the real part first in storage and the imaginary part
after it.  An imaginary constant is a real constant with `I` after it
(`2I`, `1.5E3I`, `101BI`); `1.5 + 2I` is a complex expression.  The
arithmetic operators, `=` and `^=` (not `<` or `>`), and the built-ins
REAL, IMAG, CONJG, COMPLEX and ABS take complex values, the first
four as pseudo-variables too; so do `**` and the mathematical
built-ins SQRT, EXP, LOG, SIN, COS, TAN, SINH, COSH, TANH, ATAN and
ATANH.  A real value assigned to a complex variable gets the
imaginary part 0; a complex value assigned to a real variable gives
its real part.  PUT LIST prints the two parts together:

```{.pli .compile .run}
CPLX: PROCEDURE OPTIONS(MAIN);
   DECLARE Z COMPLEX FLOAT DECIMAL(6),
           A COMPLEX FIXED DECIMAL(5,2);
   Z = 1.5 + 2I;
   A = 3.25 - 1.5I;
   PUT SKIP LIST(Z * A);
   PUT SKIP LIST(A, ABS(3 + 4I), CONJG(A));
END CPLX;
```

```{.output}
 7.87500E+00+4.25000E+00I
    3.25-1.50I               5                      3.25+1.50I
```

A numeric picture may be COMPLEX, `PICTURE 'S99V.9' COMPLEX`: each
part has the picture's characters, and the variable's characters are
the two images together, `+12.5-03.5` for 12.5-3.5I, as PL/I (F)
prints them.  REAL may also be written as an attribute, for a value
that is not COMPLEX.

## Pictures

A PICTURE describes a decimal value held as characters, as it is
printed or punched.  `PICTURE '999V99'` holds 123.45 as the five
characters `12345`, the V marking where the point is assumed.  It is
arithmetic: it can be added, compared and assigned like FIXED DECIMAL.
Assigning it to a CHARACTER variable gives its characters.

The picture characters taken are PL/I (F)'s numeric ones:

| Character | Meaning |
|---|---|
| `9` | a digit |
| `V` | the assumed decimal point, which takes no position |
| `Z` | a digit, blank if it is a leading zero |
| `*` | a digit, `*` if it is a leading zero |
| `S`, `+`, `-` | the sign, as a character, at either end; drifting when repeated |
| `$` | the currency symbol; drifting when repeated |
| `CR`, `DB` | at the right: `CR` or `DB` if the value is negative, blanks if not |
| `.`, `,`, `/`, `B` | inserted: a point, comma or slash, or a blank |
| `(n)` | a repetition factor: `(5)9` is `99999` |
| `F(n)` | at the end, a scaling factor: the value is the digits times 10 to the n |

A picture with a digit position for each digit of a value holds it
exactly:

```{.pli .compile .run}
PICS: PROCEDURE OPTIONS(MAIN);
   DECLARE AMOUNT PICTURE '$$$,$$9V.99',
           COUNT  PICTURE 'ZZZ9',
           DELTA  PICTURE 'S999',
           LINE   CHARACTER(11);
   AMOUNT = 1234.5;
   COUNT = 42;
   DELTA = -42;
   LINE = AMOUNT;
   PUT SKIP LIST(LINE, COUNT, DELTA);
END PICS;
```

```{.output}
 $1,234.50                42                    -042
```

A **scaling factor** `F(n)` ends a numeric picture: the value is what
its digits show times 10 to the power n, which may be negative.
`PICTURE 'ZZ9F(6)'` holds 45000000 as the three characters ` 45`; it
is FIXED DECIMAL(3,-6), a scale the picture's digits after V less n.

```{.pli .compile .run}
MILLION: PROCEDURE OPTIONS(MAIN);
   DECLARE POP PICTURE 'ZZ9F(6)', C CHARACTER(3);
   POP = 45000000;
   C = POP;
   PUT SKIP LIST(C, POP + 0);
END MILLION;
```

```{.output}
 45                          45000000
```

A **floating-point picture**, PL/I (F)'s, has a mantissa and an
exponent field, divided by `E` (which is printed) or `K` (which is
not); the exponent field is `S` or `+` or `-` and digits.  A
**character picture** has `X` (any character), `A` (a letter or a
blank) and `9` (a digit or a blank), and is a string, not a number:
assigning a value that does not fit the picture raises CONVERSION.

```{.pli .compile .run}
PICS2: PROCEDURE OPTIONS(MAIN);
   DECLARE F PICTURE 'S9V.999ES99',
           CODE PICTURE 'AAX99';
   F = 1234.5;
   CODE = 'AB-12';
   PUT SKIP LIST(F, CODE);
   ON CONVERSION BEGIN;
      PUT SKIP LIST('CONVERSION', ONCODE());
      GO TO DONE;
   END;
   CODE = '1B-12';
DONE:
END PICS2;
```

```{.output}
+1.234E+03              AB-12
CONVERSION                         618
```

The overpunched signs are PL/I (F)'s too: `T` is a digit with the
value's sign in its zone, as a zoned decimal field holds it (`L` for
3 when negative, `C` for 3 when positive); `I` puts the sign there
only when positive and `R` only when negative.  `Y` is a digit that
shows a zero as a blank, so CNT's last character below is one:

```{.pli .compile .run}
OVER: PROCEDURE OPTIONS(MAIN);
   DECLARE AMT PICTURE '99T', CNT PICTURE 'Y9Y',
           (A, C) CHARACTER(3);
   AMT = -123;
   CNT = 100;
   A = AMT;
   C = CNT;
   PUT SKIP LIST(A, AMT + 0);
   PUT SKIP LIST(C, CNT + 0);
END OVER;
```

```{.output}
12L                        -123
10                          100
```

## Strings

| Declared | Holds | Storage |
|---|---|---|
| `CHARACTER(n)` | exactly n characters | n bytes |
| `CHARACTER(n) VARYING` | 0 to n characters | a halfword with the current length, then n bytes |
| `BIT(n)` | exactly n bits | (n+7)/8 bytes, the first bit the high-order bit of the first byte |
| `BIT(n) VARYING` | 0 to n bits | a halfword with the current length, then the bits |

The length n is 1 to 32767.  A string assigned to a longer
fixed-length string is padded on the right, with blanks or zero bits;
to a shorter one it is cut on the right.  A VARYING string takes the
value's length, cut at n.

`CHARACTER(n) VARYING` is the usual type for text whose length
changes:

```{.pli .compile .run}
TEXT: PROCEDURE OPTIONS(MAIN);
   DECLARE NAME CHARACTER(20) VARYING,
           FLAGS BIT(8);
   NAME = 'PL/I';
   NAME = NAME || ' FOR MVS';
   FLAGS = '10100000'B;
   PUT SKIP LIST(LENGTH(NAME), NAME, FLAGS);
END TEXT;
```

```{.output}
            12          PL/I FOR MVS            '10100000'B
```

## Locators and areas

A POINTER is an address, a fullword, as on S/370.  The null pointer,
NULL(), is 0, as PL/I (F)'s is.  A pointer is set by ADDR, by
ALLOCATE, or by assigning another pointer.  PLI370 does no arithmetic
on pointers; neither does PL/I (F).

An AREA is a block of storage in which BASED variables are allocated
with `ALLOCATE ... IN(area)`.  An OFFSET is the position of an
allocation within its area, and stays right if the area is moved or
assigned.  `AREA` without a size is AREA(1000), PL/I (F)'s default.

```{.pli .compile .run}
LOCATE: PROCEDURE OPTIONS(MAIN);
   DECLARE POOL AREA(4000),
           O OFFSET(POOL),
           P POINTER,
           ITEM FIXED BINARY(31) BASED(P);
   ALLOCATE ITEM IN(POOL) SET(P);
   ITEM = 42;
   O = OFFSET(P, POOL);
   PUT SKIP LIST(POINTER(O, POOL) -> ITEM);
END LOCATE;
```

```{.output}
            42
```

## Program-control data

| Declared | Value |
|---|---|
| `LABEL` | a statement label together with the activation of its block |
| `ENTRY` with `VARIABLE` | a procedure or entry point, with the activation it belongs to |
| `FILE` with `VARIABLE` | a file |
| `EVENT` | an event: whether it is complete, and its status; an MVS event control block |

A LABEL variable can be assigned a label constant and used in GO TO.
An ENTRY variable can be assigned an entry and called through.  An
EVENT is a fullword ECB, completed by a record statement's or DISPLAY's
EVENT option, by the COMPLETION pseudo-variable, or by an assembler
routine or system service that posts it; WAIT waits for it (section
11.6).  Neither ENTRY variables nor
FILE variables are in PL/I (F); they are Subset G's.

```{.pli .compile .run}
CONTROL: PROCEDURE OPTIONS(MAIN);
   DECLARE NEXT LABEL,
           OP ENTRY(FLOAT DECIMAL(6)) RETURNS(FLOAT DECIMAL(6))
              VARIABLE;
   OP = HALF;
   PUT SKIP LIST(OP(5));
   NEXT = DONE;
   GO TO NEXT;
   PUT SKIP LIST('NOT REACHED');
DONE: ;
HALF: PROCEDURE(X) RETURNS(FLOAT DECIMAL(6));
   DECLARE X FLOAT DECIMAL(6);
   RETURN(X / 2);
END HALF;
END CONTROL;
```

```{.output}
 2.50000E+00
```

## Arrays

An array is declared with its bounds after its name, or with
DIMENSION.  Each bound is `lower:upper`, or `upper` alone with a lower
bound of 1.  An array has up to 15 dimensions, and its elements are
stored row by row, the last subscript varying fastest, as in PL/I (F).

```{.pli .stmts .compile}
   DECLARE TABLE(10) FIXED BINARY(31),
           GRID(0:3, -2:2) FLOAT DECIMAL(6),
           FLAGS DIMENSION(8) BIT(1);
   TABLE = 0;
   GRID(0, -2) = 1.5;
   FLAGS(8) = '1'B;
```

An AUTOMATIC array's bounds may be expressions, evaluated when its
block is entered.  A parameter's bounds may be `*`, taken from the
argument.

A whole array may be assigned a single value or another array of the
same shape, and may be written by PUT LIST and read by GET LIST.
So may an **array expression**, PL/I (F)'s: an expression with
arrays as operands is computed element by element, and a scalar
operand goes with every element.  A **cross-section** names a row or
column, a `*` standing for every subscript in that dimension.
`--strict` refuses both, since Subset G has neither:

```{.pli .compile .run}
ARREX: PROCEDURE OPTIONS(MAIN);
   DECLARE (A, B)(3) FIXED BINARY(31),
           M(2, 3) FIXED BINARY(31) INITIAL(1, 2, 3, 4, 5, 6);
   B = 10;
   A = B * 2 - 1;
   PUT SKIP LIST(A);
   A = A / A(1);
   PUT SKIP LIST(A);
   PUT SKIP LIST(M(2, *));
   PUT SKIP LIST(M(*, 3));
END ARREX;
```

```{.output}
            19                      19                      19
             1                      19                      19
             4                       5                       6
             3                       6
```

As in PL/I (F), the elements are computed in order, and `A(1)` in
`A = A / A(1)` is read afresh for each: after the first element it
is 1.  An expression with no array in it, such as `A = A(1) + 1`, is
not an array expression: it is computed once and assigned to every
element (G 7.6.3), where PL/I (F) computes it again for each
(section 1.3.5).

An array may also be assigned an array of other attributes, each
element converted, and a string, arithmetic or mathematical built-in
applied to an array is applied to each element, as in PL/I (F).
SUM, PROD, ANY, ALL and the array built-ins take the array whole;
SUM and PROD take an array expression too, `SUM(A * 2)`.
`--strict` refuses an array assigned an array of other attributes:

```{.pli .compile .run}
ARRCONV: PROCEDURE OPTIONS(MAIN);
   DECLARE A(3) FIXED BINARY(31) INITIAL(10, 20, 30),
           D(3) FIXED DECIMAL(5,1);
   D = A;
   PUT SKIP LIST(D);
   D = MOD(A, 7) + 0.5;
   PUT SKIP LIST(D);
END ARRCONV;
```

```{.output}
    10.0                    20.0                    30.0
     3.5                     6.5                     2.5
```

## Structures

A structure is a collection of members of different types, declared
with level numbers.  Level 1 is the structure; each member's level is
greater than its container's:

```{.pli .compile .run}
EMP: PROCEDURE OPTIONS(MAIN);
   DECLARE 1 EMPLOYEE,
             2 NAME,
               3 LAST  CHARACTER(20),
               3 FIRST CHARACTER(12),
             2 NUMBER  FIXED DECIMAL(7),
             2 RATE    FIXED DECIMAL(5,2),
             2 HOURS   FIXED BINARY(15);
   EMPLOYEE.NAME.LAST = 'SMITH';
   FIRST = 'JOHN';
   NUMBER = 1234567;
   RATE = 12.50;
   HOURS = 40;
   PUT SKIP LIST(LAST, RATE * HOURS);
END EMP;
```

```{.output}
SMITH                            500.00
```

A member may be named by itself if its name is unique, or qualified
by the names of the structures that contain it, from the outside in:
`EMPLOYEE.NAME.LAST`, `NAME.LAST` or `LAST`.  A name used by members
of two structures must be qualified enough to tell them apart.  A
complete qualification, from level 1 down, always names its member,
even where a partial one would be ambiguous, as in PL/I (F): in
`DECLARE 1 A, 2 C, 3 D ..., 2 D ...`, `A.D` is the level-2 D.

An array of structures has its bounds on the level 1 name; a member
of it is `S(2).A` or, as PL/I (F) writes it, `S.A(2)`.

A structure may be assigned another structure of the same structuring:
the same levels and the same dimensions, its members of any types that
convert.  Each member is assigned the one in the same place, as in
PL/I (F); `--strict` requires the members' types to match too:

```{.pli .stmts .compile .run}
   DECLARE 1 R, 2 K FIXED BINARY(31), 2 N CHARACTER(4);
   DECLARE 1 S, 2 K FIXED DECIMAL(5,2), 2 N CHARACTER(6);
   R.K = 42;
   R.N = 'ABCD';
   S = R;
   PUT SKIP LIST(S.K, '[' || S.N || ']');
```

```{.output}
   42.00                [ABCD  ]
```

`S = T, BY NAME` assigns the members with matching names.  A single
value, `S = 0`, is assigned to every member (section 6.4).

`LIKE` gives a structure the members of another, IBM's form:

```{.pli .stmts .compile}
   DECLARE 1 OLD, 2 KEY CHARACTER(8), 2 VALUE FIXED BINARY(31);
   DECLARE 1 NEW LIKE OLD;
   NEW = OLD;
```

As in PL/I (F), the level number may be left off: `DECLARE NEW LIKE
OLD`.

In an AUTOMATIC structure, a member's bounds and string lengths may be
expressions, evaluated in order when the block is entered, as an
AUTOMATIC array's are:

```{.pli .compile .run}
ADJ: PROCEDURE OPTIONS(MAIN);
   DECLARE N FIXED BINARY(31) INITIAL(3);
   CALL SHOW(N);
SHOW: PROCEDURE(K);
   DECLARE K FIXED BINARY(31);
   DECLARE 1 S,
             2 NAME CHARACTER(K + 1),
             2 V(K) FIXED BINARY(31);
   DECLARE I FIXED BINARY(31);
   DO I = 1 TO K; V(I) = I * I; END;
   NAME = 'ABCDEFG';
   PUT SKIP LIST(NAME, HBOUND(V, 1));
   PUT SKIP LIST(V);
END SHOW;
END ADJ;
```

```{.output}
ABCD                                 3
             1                       4                       9
```

Such a structure is laid out member after member, each on its own
boundary, rather than by IBM's structure-mapping algorithm: the
offsets can differ from PL/I (F)'s, which matters only for a record
shared with a program F compiled.  Its members may not have INITIAL,
and the structure may not be a UNION, DEFINED, or the argument of
STRING or UNSPEC.

### Unions

A UNION is a structure whose members all begin at the same place, so
the same storage can be seen as each of them.  It is Subset G's; PL/I
(F) has no UNION and uses DEFINED or BASED for the same purpose:

```{.pli .compile .run}
VIEWS: PROCEDURE OPTIONS(MAIN);
   DECLARE 1 U UNION,
             2 WORD FIXED BINARY(31),
             2 BITS BIT(32);
   WORD = 5;
   PUT SKIP LIST(BITS);
END VIEWS;
```

```{.output}
'00000000000000000000000000000101'B
```

On S/370, `BITS` shows the word big-endian:
`'00000000000000000000000000000101'B`.

### Alignment and layout

FIXED BINARY, FLOAT, POINTER, OFFSET and the other non-string types
are ALIGNED by default: each starts on its own boundary, a halfword,
word or doubleword.  CHARACTER, BIT and PICTURE are UNALIGNED by
default.  ALIGNED and UNALIGNED may be declared on a member or on a
structure, whose members inherit them.

PLI370 maps a structure as PL/I (F) does, by IBM's
structure-mapping algorithm: the members need the least padding, and
an UNALIGNED structure's members are packed to the byte, its bit
strings to the bit.  Section 1.2 gives examples and the few
differences.  Members of a UNION all start at the beginning.
