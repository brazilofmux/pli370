# Expressions and assignment

This chapter covers operators and their priority, the attributes of
an arithmetic result, conversion between types, and the assignment
statement.  The rules are the standard's (G chapter 9), which agree
with PL/I (F)'s except where section 1.3 says otherwise.

## Operators and priority

From highest priority to lowest:

| Priority | Operators | Order |
|---|---|---|
| 1 | `**`, prefix `+`, prefix `-`, `^` | right to left |
| 2 | `*`, `/` | left to right |
| 3 | infix `+`, `-` | left to right |
| 4 | `||` | left to right |
| 5 | `=`, `^=`, `<`, `<=`, `>`, `>=`, `^<`, `^>` | left to right |
| 6 | `&` | left to right |
| 7 | `|` | left to right |

Because the operators of priority 1 are taken right to left, `-2**2`
is `-(2**2)`, and `2**3**2` is `2**(3**2)`:

```{.pli .stmts .compile .run}
   PUT SKIP LIST(-2 ** 2, 2 ** 3 ** 2, FLOAT(2, 6) ** (3 ** 2));
   PUT SKIP LIST(2 + 3 * 4, (2 + 3) * 4);
```

```{.output}
    -4                   5E+02                   5.12000E+02
     14                      20
```

`2 ** 3 ** 2` is 512 printed as `5E+02`.  A FIXED value raised to a
power that is not a constant integer is FLOAT, with the precision of
the base, here the one digit of `2` (G 9.4.2.15).  Write `2 ** 9`,
or give the base the precision wanted, as the third item does.

A comparison gives a BIT(1) result, `'1'B` for true, which is what IF,
WHILE and UNTIL test.  `&` and `|` work bit by bit on bit strings,
the shorter padded on the right with zero bits.  The language does
not promise that the second operand of `&` or `|` is left unevaluated
when the first decides the result, so a test that guards another must
be written as two:

```{.pli}
   IF P ^= NULL() THEN IF P -> COUNT > 0 THEN ...
```

rather than joining the two tests with `&`.

## Arithmetic results

When both operands of an arithmetic operator are FIXED DECIMAL, the
result's precision follows from theirs.  With operands of precision
(p1,q1) and (p2,q2), and 15 the most digits FIXED DECIMAL has:

| Operation | Result precision |
|---|---|
| `x + y`, `x - y` | (1 + max(p1-q1, p2-q2) + max(q1,q2), max(q1,q2)), at most 15 digits |
| `x * y` | (p1 + p2 + 1, q1 + q2), at most 15 digits |
| `x / y` | (15, 15 - p1 + q1 - q2) |

A FIXED DECIMAL constant has the precision it is written with: `1.25`
is (3,2), and `3` is (1,0).

```{.pli .compile .run}
PREC: PROCEDURE OPTIONS(MAIN);
   DECLARE A FIXED DECIMAL(5,2) INITIAL(1.25),
           B FIXED DECIMAL(3,1) INITIAL(2.5);
   PUT SKIP LIST(A + B, A * B);
   PUT SKIP LIST(A / B);
END PREC;
```

```{.output}
     3.75                      3.125
     0.50000000000
```

Division gives as many fraction digits as 15 digits leave room for,
so a quotient added to an integer can overflow.  The classic case is
`25 + 1/3`.  `1/3` is (15,14), and the sum would need 16 digits.
PLI370 raises FIXEDOVERFLOW, as PL/I (F) does.  DIVIDE gives the
quotient the precision you choose:

```{.pli .compile .run}
THIRD: PROCEDURE OPTIONS(MAIN);
   DECLARE X FIXED DECIMAL(15,6);
   ON FIXEDOVERFLOW BEGIN;
      PUT SKIP LIST('FIXEDOVERFLOW');
      GO TO NEXT;
   END;
   X = 25 + 1/3;
NEXT:
   X = 25 + DIVIDE(1, 3, 15, 6);
   PUT SKIP LIST(X);
END THIRD;
```

```{.output}
FIXEDOVERFLOW
         25.333333
```

When the operands differ in base, the binary one is converted to
decimal if the decimal one has a fraction, and the decimal one to
binary otherwise (G 9.2.3.1).  When either is FLOAT, the result is
FLOAT.  When the bases differ, a FLOAT result is binary.

FIXED BINARY division of integers, `7/2`, is IBM's: the quotient has
a binary fraction, so `7/2` of two FIXED BINARY(15) values is 3.5.  To
get the integer quotient, use DIVIDE with a scale of 0, or TRUNC.

## Conversion

A value is converted when it is assigned to a variable of another
type, passed to a parameter of another type, or used where an operand
of another type is needed.

### Arithmetic to character

A FIXED value becomes a string long enough for its precision, its
digits right-aligned, with room for a sign and a point: an integer
FIXED DECIMAL(p) gives p+3 characters.  The string is then assigned like any other, cut on the right if the target
is shorter.  That is a trap with short targets:

```{.pli .stmts .compile .run}
   DECLARE SHORT CHARACTER(4), LONG CHARACTER(8);
   SHORT = 12;
   LONG = 12;
   PUT SKIP LIST('[' || SHORT || ']', '[' || LONG || ']');
```

```{.output}
[   1]                  [   12   ]
```

The constant 12 is FIXED DECIMAL(2), which becomes `'   12'`, five
characters; SHORT keeps the first four.  To place digits exactly,
assign to a PICTURE variable, or use PUT STRING EDIT.

### Arithmetic to bit

An arithmetic value is converted to a FIXED BINARY integer, and that
integer's bits, as many as its precision, form the string.  The
constant 5 is FIXED DECIMAL(1), which becomes FIXED BINARY(4), so
`'0101'B`, padded on the right to the target's length:

```{.pli .stmts .compile .run}
   DECLARE FLAGS BIT(8);
   FLAGS = 5;
   PUT SKIP LIST(FLAGS);
```

```{.output}
'01010000'B
```

### Strings

Two strings compared are first made the same length: a character
string padded on the right with blanks, a bit string with zero bits.
So `'AB' = 'AB  '` is true.  A string assigned to a shorter target is
cut on the right; to a longer one, padded.

Character and bit strings convert to each other: `'1'B` becomes the
character `'1'`, and the characters `'101'` become `'101'B`.  A
character that is not 0 or 1 raises CONVERSION.

### Implicit conversion between kinds

The standard does not convert between character, bit and arithmetic
values within an expression; the program must assign or call
CHARACTER, BIT, DECIMAL or BINARY.  IBM's compilers convert, and
PLI370 does too, as assignment would.  A character operand of `+`
becomes FIXED DECIMAL(15); an arithmetic operand of `||` becomes
characters:

```{.pli .stmts .compile .run}
   DECLARE N FIXED BINARY(15) INITIAL(7),
           DIGITS CHARACTER(3) INITIAL('12');
   PUT SKIP LIST(N || 'X', DIGITS + 1);
```

```{.output}
        7X                              13
```

`--strict` refuses these, as G does:

```{.pli .stmts .strict expect="needs an arithmetic operand, not CHARACTER(3)"}
   DECLARE C CHARACTER(3) INITIAL('12'), N FIXED BINARY(31);
   N = C + 1;
```

## Assignment

`target = expression;` evaluates the expression, converts it to the
target's attributes, and stores it.  FIXEDOVERFLOW or SIZE may be
raised by the conversion, as described in the chapter on conditions.

Several targets may be given, IBM's form.  The expression is
evaluated once, and each target receives its own conversion of it:

```{.pli .stmts .compile .run}
   DECLARE (TOTAL, COUNT) FIXED BINARY(31), AVERAGE FLOAT DECIMAL(6);
   TOTAL, COUNT, AVERAGE = 0;
   PUT SKIP LIST(TOTAL, COUNT, AVERAGE);
```

```{.output}
             0                       0           0.00000E+00
```

An array may be assigned a single value or an array of the same
shape, its elements converted (section 4.6), and a structure a
structure of the same structuring, or BY NAME (section 4.7).  A structure may also be assigned a single value,
which goes to each member, as in PL/I (F); `--strict` refuses it:

```{.pli .stmts .compile .run}
   DECLARE 1 TOTALS,
             2 COUNT FIXED BINARY(31),
             2 AMOUNT FIXED DECIMAL(7,2),
             2 LABEL CHARACTER(4);
   TOTALS = 0;
   PUT SKIP LIST(COUNT, AMOUNT, '[' || LABEL || ']');
```

```{.output}
             0                0.00              [   0]
```

Each member gets the value converted to its type.  The constant 0 is
FIXED DECIMAL(1), which converts to a character string of p+3
characters, `'   0'`, so that is LABEL's value.

  Pseudo-variables, such as SUBSTR, UNSPEC and STRING,
may be targets:

```{.pli .stmts .compile .run}
   DECLARE NAME CHARACTER(10) INITIAL('JOHN SMITH');
   SUBSTR(NAME, 1, 4) = 'JANE';
   PUT SKIP LIST(NAME);
```

```{.output}
JANE SMITH
```
