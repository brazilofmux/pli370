# Built-in functions

This chapter lists the built-in functions and pseudo-variables, by
group.  The standard defines most of them (G 9.5.4, each under its
own name); the others are IBM's.  A built-in's name may be declared
BUILTIN, and must be when the program uses the name for something else
in an outer block.  Without arguments, write the parentheses, `DATE()`,
or declare it BUILTIN (section 5.5.2).

A string, arithmetic or mathematical built-in given an array applies
to each element and gives an array, as in PL/I (F): `B = MOD(A, 7)`
(section 4.6).  The array built-ins, SUM and PROD among them, take
the array whole, and SUM and PROD take an array expression too.

## A demonstration

```{.pli .compile .run}
BIF: PROCEDURE OPTIONS(MAIN);
   DECLARE S CHARACTER(12) VARYING INITIAL('  HELLO  '),
           P PICTURE '999' INITIAL(123),
           A(-1:3) FIXED BINARY(31) INITIAL(1, 2, 3, 4, 5),
           C(0:2) FLOAT DECIMAL(6) INITIAL(1, 2, 3);
   PUT SKIP LIST(REPEAT('AB', 2), COPY('AB', 2), REVERSE('ABC'));
   PUT SKIP LIST('[' || TRIM(S) || ']', LENGTH(S), MAXLENGTH(S));
   PUT SKIP LIST(INDEX('BANANA', 'AN'), SEARCH('BANANA', 'NX'),
                 VERIFY('BANANA', 'AB'));
   PUT SKIP LIST(TALLY('BANANA', 'A'), TRANSLATE('ABCABC', 'XY', 'AB'),
                 SUBSTR('ABCDEF', 2, 3));
   PUT SKIP LIST(CEIL(-2.5), FLOOR(-2.5), TRUNC(-2.5));
   PUT SKIP LIST(ROUND(2.567, 2), SIGN(-7), MOD(-7, 3));
   PUT SKIP LIST(MAX(3, 9), DIVIDE(7, 2, 5, 2),
                 BOOL('1100'B, '1010'B, '0110'B));
   PUT SKIP LIST(LBOUND(A, 1), HBOUND(A, 1), DIM(A, 1));
   PUT SKIP LIST(SUM(A), POLY(C, 2E0), SQRT(2E0));
   PUT SKIP LIST(EDIT(1234.5, '$$,$$9V.99'), VALID(P), UNSPEC('A'));
   PUT SKIP LIST(LENGTH(COLLATE()), LENGTH(DATE()), LENGTH(TIME()));
END BIF;
```

```{.output}
ABABAB                  ABAB                    CBA
[HELLO]                              9                      12
             2                       3                       3
             3          XYCXYC                  BCD
   -2                      -3                      -2
   2.57                             -1             2
   9                        3.50                '0110'B
            -1                       3                       5
            15           1.70000E+01             1E+00
$1,234.50               '1'B                    '11000001'B
           256                       6                       9
```

Two of these deserve a note.  REPEAT(s, n) is IBM's, and gives n+1
copies of s; COPY(s, n), the standard's, gives n.  And `SQRT(2E0)` is
`1E+00`: the constant `2E0` is FLOAT DECIMAL(1), and a mathematical
built-in's result has its argument's precision, here one digit.
Declare a variable of the precision wanted, or write `2.00000E0`.

## Arithmetic

| Built-in | Gives |
|---|---|
| ABS(x) | the absolute value |
| CEIL(x), FLOOR(x) | the smallest integer not below x, the largest not above |
| TRUNC(x) | x with its fraction dropped, toward zero |
| ROUND(x, n) | x rounded to n digits after the point (to n bits for binary); the scale is n |
| SIGN(x) | -1, 0 or 1 |
| MAX(x, y, ...), MIN(x, y, ...) | the greatest, the least |
| MOD(x, y) | x - y*FLOOR(x/y): the sign of y (section 1.3.2) |
| ADD(x, y, p, q), SUBTRACT, MULTIPLY, DIVIDE | the operation, with the result's precision (p,q) given |
| BINARY(x, p, q), DECIMAL(x, p, q) | x converted to the base, the precision optional |
| FIXED(x, p, q), FLOAT(x, p) | x converted to the scale, the precision optional |
| PLIRETV() | the program's return code (section 11.5) |
| PRECISION(x, p, q) | x converted to precision (p,q), its base and scale kept; q is required for a FIXED x, as in PL/I (F) |

## Mathematical

The argument is converted to FLOAT, and the result has its precision.

| Built-in | Gives |
|---|---|
| SQRT(x), EXP(x) | the square root, e to the x |
| LOG(x), LOG2(x), LOG10(x) | logarithms, base e, 2 and 10 |
| SIN, COS, TAN (x) | trigonometric functions, x in radians |
| SIND, COSD, TAND (x) | the same, x in degrees |
| ASIN, ACOS (x) | inverse functions, in radians |
| ATAN(x), ATAN(y, x) | the arctangent, in radians; with two arguments, of y/x in the right quadrant |
| ATAND(x), ATAND(y, x) | the same, in degrees |
| SINH, COSH, TANH, ATANH (x) | hyperbolic functions |
| ERF(x), ERFC(x) | the error function and its complement, PL/I (F)'s |
| POLY(a, x) | a(m) + a(m+1)*x + ... + a(n)*x**(n-m), for an array a(m:n), PL/I (F)'s |

An argument outside a function's domain, such as SQRT of a negative
number, raises ERROR with PL/I (F)'s 15xx ONCODE.

SQRT, EXP, LOG, SIN, COS, TAN, SINH, COSH, TANH, ATAN (one argument)
and ATANH take a COMPLEX argument too, and give a COMPLEX result: the
principal value, as PL/I (F) gives it.

## Complex

| Built-in | Gives |
|---|---|
| REAL(z), IMAG(z) | the real and the imaginary part. Also pseudo-variables |
| CONJG(z) | the conjugate. Also a pseudo-variable |
| COMPLEX(a, b) | the complex value a+bI. As a pseudo-variable, `COMPLEX(A, B) = Z;` assigns both parts |
| ABS(z) | the modulus, the square root of the sum of the parts' squares |

ADD, SUBTRACT, MULTIPLY, DIVIDE, BINARY, DECIMAL, FIXED, FLOAT,
PRECISION and ROUND take a COMPLEX argument and work on each part, and
POLY a COMPLEX array or x.  CEIL, FLOOR, TRUNC, SIGN, MOD, MAX, MIN,
LOG2, LOG10, ASIN, ACOS, the degree functions, ATAN's two-argument
form, ERF and ERFC take real values only.

## Strings

| Built-in | Gives |
|---|---|
| SUBSTR(s, i, j) | j characters (or bits) of s from the i-th; without j, the rest. Also a pseudo-variable |
| LENGTH(s) | the current length |
| MAXLENGTH(s) | the declared length of a VARYING string |
| INDEX(s, t) | where t first occurs in s, or 0 |
| SEARCH(s, t), VERIFY(s, t) | the first character of s that is, or is not, among t's, or 0 |
| TALLY(s, t) | how many times t occurs in s |
| TRANSLATE(s, t, f) | s with each character found in f replaced by the one in the same place in t |
| TRIM(s), TRIM(s, a, b) | s without leading and trailing blanks, or without the characters of a before and b after |
| REVERSE(s) | s backwards |
| COPY(s, n) | n copies of s |
| REPEAT(s, n) | n+1 copies of s, IBM's |
| HIGH(n), LOW(n) | n of the highest and lowest characters, X'FF' and X'00' |
| COLLATE() | the 256 characters in collating order |
| CHARACTER(x, n), BIT(x, n) | x converted, the length n optional |
| BOOL(x, y, z) | x and y combined bit by bit, by the truth table z (4 bits: 00, 01, 10, 11) |
| STRING(x) | an array's or structure's elements joined into one string. Also a pseudo-variable |
| UNSPEC(x) | x's storage as a bit string: a bit string's own bits, a VARYING string's length and current characters. Also a pseudo-variable |
| EDIT(x, p) | x formatted by the picture p |
| VALID(x) | whether a PICTURE variable's characters fit its picture |
| ISOCHAR(c, r) | the character at column c, row r of ISO 8859-1, in the system's code |

## Arrays

| Built-in | Gives |
|---|---|
| DIMENSION(a, n), DIM | the number of elements in dimension n |
| LBOUND(a, n), HBOUND(a, n) | the bounds of dimension n |
| SUM(a), PROD(a) | the sum and product of the elements |
| SOME(b), EVERY(b) | whether some, or every, bit of the bit string b is `'1'B` |
| ANY(a), ALL(a) | for an array a of bit strings, the OR and the AND of its elements, PL/I (F)'s |

## Storage and locators

| Built-in | Gives |
|---|---|
| ADDR(x) | a pointer to x |
| NULL() | the null pointer |
| POINTER(o, a), PTR | the pointer an offset o into area a designates |
| OFFSET(p, a) | the offset into area a that pointer p designates |
| NULLO() | the null offset, PL/I (F)'s |
| EMPTY() | an empty area, for assigning to an AREA |
| ALLOCATION(x), ALLOCN | the number of generations of a CONTROLLED variable |
| CURRENTSIZE(x) | the bytes x occupies |

## Conditions

ONCODE, ONSOURCE, ONFILE, ONKEY and DATAFIELD, for ON-units, are in
section 8.5.

## Input and output

| Built-in | Gives |
|---|---|
| LINENO(f) | the current line on the page of PRINT file f |
| PAGENO(f) | the page number of f. Also a pseudo-variable |
| COUNT(f) | how many data items the last GET or PUT on f transmitted, PL/I (F)'s |
| FILEOPEN(f) | whether f is open |

## Events

| Built-in | Gives |
|---|---|
| COMPLETION(e) | `'1'B` if the event e is complete. Also a pseudo-variable |
| STATUS(e) | e's status, FIXED BINARY(15). Also a pseudo-variable |

See section 11.6.

## Date and time

| Built-in | Gives |
|---|---|
| DATE() | yymmdd, 6 characters |
| TIME() | hhmmssttt, 9 characters: hours, minutes, seconds and thousandths |
| DATETIME() | yyyymmddhhmmssttt, 17 characters |

## Not taken

PL/I (F)'s ONLOC and ONCOUNT, and its tasking built-in PRIORITY, are
not taken.  PLI370 refuses each by name.  If the name is a
procedure of the program's own, declare it ENTRY.
