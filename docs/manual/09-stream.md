# Stream input and output

Stream I/O treats a file as a stream of characters, broken into lines:
GET reads values from it and PUT writes them.  Three forms say how
the values and characters correspond: LIST, EDIT and DATA.  This
chapter covers them, the PRINT file's layout, and opening files.
Record I/O, which moves whole records, is the next chapter.

## The standard files

Without a FILE option, PUT writes to SYSPRINT and GET reads SYSIN.
Neither needs to be declared or opened.

On MVS, SYSPRINT is a PRINT file: RECFM=VBA, LRECL=125, with ASA
control characters, as PL/I (F)'s is.  Its lines are 120 characters by
default and its pages 60 lines.  SYSIN is the GO step's
`//SYSIN DD`, 80-column cards in PLICLG; without one, the first GET
finds it at its end.

## PUT LIST and GET LIST

PUT LIST writes each value as it would look converted to a character
string, at the next **tab position**.  On a PRINT file the tab
positions are columns 1, 25, 49, 73 and 97, PL/I (F)'s.  A value too
long for what is left of the line starts a new line.  A character
string is written as it is on a PRINT file, and in quotes on any
other.  SKIP starts a new line first, `SKIP(n)` moves down n lines,
and PAGE starts a new page:

```{.pli .compile .run}
LISTS: PROCEDURE OPTIONS(MAIN);
   DECLARE N FIXED BINARY(31) INITIAL(42),
           X FLOAT DECIMAL(6) INITIAL(3.5),
           D FIXED DECIMAL(7,2) INITIAL(-12.5),
           B BIT(4) INITIAL('1010'B);
   PUT SKIP LIST('NAME', N, X);
   PUT SKIP LIST(D, B);
   PUT SKIP(2) LIST('AFTER A BLANK LINE');
END LISTS;
```

```{.output}
NAME                                42           3.50000E+00
    -12.50              '1010'B

AFTER A BLANK LINE
```

GET LIST reads values separated by blanks or commas, across as many
lines as it needs, and assigns each to the next target with the usual
conversion.  A character value may be written in quotes.  At the end
of the file, ENDFILE is raised; its ON-unit is the usual way to end a
reading loop:

```{.pli .compile .run}
TOTAL: PROCEDURE OPTIONS(MAIN);
   DECLARE (N, SUM) FIXED BINARY(31), MORE BIT(1);
   SUM = 0;
   MORE = '1'B;
   ON ENDFILE(SYSIN) MORE = '0'B;
   GET LIST(N);
   DO WHILE(MORE);
      SUM = SUM + N;
      GET LIST(N);
   END;
   PUT SKIP LIST('SUM IS', SUM);
END TOTAL;
```

```{.input}
10 20, 30
  40
```

```{.output}
SUM IS                             100
```

ENDFILE's normal return ends the GET, and the loop tests MORE before
using N.

`PUT (list)` and `GET (list)`, without the word LIST, are IBM's
abbreviations and are taken.

## PUT EDIT and GET EDIT

EDIT pairs each value with a **format item** that says exactly how
many characters it takes and how they look.  Control items move the
position without transmitting data:

| Item | Data item written or read as |
|---|---|
| `A(w)`, `A` | characters, w wide; `A` alone on output is the string's own length |
| `B(w)`, `B` | a bit string as 0s and 1s |
| `B1(w)` to `B4(w)` | a bit string in radix 2, 4, 8 or 16 |
| `F(w)`, `F(w,d)` | a fixed-point number, w wide, d digits after the point |
| `E(w,d)` | a floating-point number, d digits after the point |
| `P'picture'` | as the picture formats it |
| `C(r)`, `C(r1, r2)` | a COMPLEX value, its parts by the real items r1 and r2 (F, E or P) |
| `L` | (input) the rest of the line |
| `X(n)` | n blanks written, or n characters skipped |
| `COLUMN(n)` | to column n |
| `SKIP(n)`, `LINE(n)`, `PAGE` | as the options of the same names |
| `R(label)` | the items of the FORMAT statement at label |

An item may have an iteration factor, `3 F(5)`, and a group of items
may be repeated, `2 (F(5), X(2))`.  w and d may be expressions.  If the
data items outlast the format list, the list is used again from its
start.

```{.pli .compile .run}
REPORT: PROCEDURE OPTIONS(MAIN);
   DECLARE NAMES(3) CHARACTER(10)
              INITIAL('WIDGETS', 'GADGETS', 'SPROCKETS'),
           QTY(3) FIXED BINARY(31) INITIAL(12, 1500, 7),
           PRICE(3) FIXED DECIMAL(7,2) INITIAL(2.5, 0.75, 120),
           I FIXED BINARY(15);
   PUT SKIP EDIT('ITEM', 'QTY', 'PRICE', 'TOTAL')
                (A(10), X(2), A(6), X(2), A(8), X(2), A(10));
   DO I = 1 TO 3;
      PUT SKIP EDIT(NAMES(I), QTY(I), PRICE(I), QTY(I) * PRICE(I))
                   (A(10), X(2), F(6), X(2), F(8,2), X(2),
                    P'$$$,$$9V.99');
   END;
   PUT SKIP EDIT(1234.5678E0) (E(14,4));
END REPORT;
```

```{.output}
ITEM        QTY     PRICE     TOTAL
WIDGETS         12      2.50      $30.00
GADGETS       1500      0.75   $1,125.00
SPROCKETS        7    120.00     $840.00
    1.2346E+03
```

A number too large for its F or E field is written as w asterisks.

GET EDIT reads exactly the columns its items describe, and so suits
fixed-column cards:

```{.pli .compile .run}
CARDS: PROCEDURE OPTIONS(MAIN);
   DECLARE NAME CHARACTER(10), AMOUNT FIXED DECIMAL(7,2),
           MORE BIT(1) INITIAL('1'B);
   ON ENDFILE(SYSIN) MORE = '0'B;
   GET EDIT(NAME, AMOUNT) (COLUMN(1), A(10), F(8,2));
   DO WHILE(MORE);
      PUT SKIP EDIT(NAME, AMOUNT) (A, F(10,2));
      GET EDIT(NAME, AMOUNT) (COLUMN(1), A(10), F(8,2));
   END;
END CARDS;
```

```{.input}
SMITH       125.50
JONES        42
```

```{.output}
SMITH         125.50
JONES           0.42
```

COLUMN(1) moves to the start of the next card for each record.  In an
F item, a value written without a point takes d digits as its
fraction (G 8.8.1.5.3), so JONES's `42` in F(8,2) is 0.42.  Punch the
point.

A COMPLEX value is written and read by the **C format item**,
`C(r)` or `C(r1, r2)`, where each r is an F, E or P item: the real
part by the first, the imaginary part by the second (by the first
again if there is one only).  A real format item takes a complex
value's real part; C takes a real value with imaginary part 0.  A
field that is not a number raises CONVERSION once for the pair, and
ONSOURCE is both fields together.

## PUT DATA and GET DATA

PUT DATA writes each variable as `NAME=value`, PL/I (F)'s
data-directed output, with a semicolon after the last.  An array is
written element by element, a structure member by member:

```{.pli .compile .run}
DATA: PROCEDURE OPTIONS(MAIN);
   DECLARE COUNT FIXED BINARY(15) INITIAL(3),
           1 POINT,
             2 X FLOAT DECIMAL(6) INITIAL(1.5),
             2 Y FLOAT DECIMAL(6) INITIAL(-2),
           TAG CHARACTER(4) INITIAL('ABCD');
   PUT SKIP DATA(COUNT, TAG);
   PUT SKIP DATA(POINT);
END DATA;
```

```{.output}
COUNT=        3         TAG='ABCD';
POINT.X= 1.50000E+00    POINT.Y=-2.00000E+00;
```

GET DATA reads assignments of that form, in any order, up to a
semicolon, and assigns the variables named.  A name not in its data
list raises NAME.  PUT DATA and GET DATA without a data list are not
taken yet.

## PUT STRING and GET STRING

`PUT STRING(s)` writes into the character variable s instead of a
file, and `GET STRING(s)` reads from s.  Both take LIST and EDIT, and
are the way to convert between numbers and text with full control of
the layout:

```{.pli .compile .run}
STRS: PROCEDURE OPTIONS(MAIN);
   DECLARE LINE CHARACTER(20), (A, B) FIXED BINARY(31);
   PUT STRING(LINE) EDIT(7, '/', 12) (F(2), A, F(2));
   PUT SKIP LIST('[' || LINE || ']');
   GET STRING('  15  27') LIST(A, B);
   PUT SKIP LIST(A + B);
END STRS;
```

```{.output}
[ 7/12               ]
            42
```

`PUT STRING(SUBSTR(s, i, j))`, as PL/I (F) takes it, puts the
characters into part of s, as an assignment to SUBSTR would.

## Files, OPEN and CLOSE

A stream file other than SYSIN and SYSPRINT is declared FILE STREAM,
with INPUT or OUTPUT, and PRINT for a printer layout:

```{.pli .compile}
COPY: PROCEDURE OPTIONS(MAIN);
   DECLARE OUT FILE STREAM OUTPUT PRINT,
           LINE CHARACTER(80) VARYING;
   OPEN FILE(OUT) TITLE('REPORT') LINESIZE(132) PAGESIZE(55);
   ON ENDPAGE(OUT) BEGIN;
      PUT FILE(OUT) PAGE EDIT('PAGE', PAGENO(OUT)) (COLUMN(120),
                                                  A, F(4));
      PUT FILE(OUT) SKIP;
   END;
   LINE = 'FIRST LINE';
   PUT FILE(OUT) SKIP LIST(LINE);
   CLOSE FILE(OUT);
END COPY;
```

The file's TITLE, or its name when there is no TITLE, is the DD name
on MVS: its letters, digits and `@ # $`, in upper case, at most eight
of them.  This program writes `//GO.REPORT DD SYSOUT=A`, or a data
set.  A file is opened by its first GET or PUT if the program has not
opened it, and closed when the program ends.

OPEN's options:

| Option | Effect |
|---|---|
| `TITLE('name')` | the DD name |
| `LINESIZE(n)` | the line length of an output file (default 120) |
| `PAGESIZE(n)` | lines on a page of a PRINT file (default 60) |

ENDPAGE is raised when a PRINT file's page is full.  Without an
ON-unit, a new page is started.  LINENO(f) gives the current line on
the page and PAGENO(f) the page number; PAGENO is also a
pseudo-variable.  A stream file on MVS is a sequential data set: each
line a record.

## Messages to the operator: DISPLAY

DISPLAY writes a message to the operator's console, a WTO; with REPLY
it waits for the operator's answer, a WTOR:

```{.pli .compile}
OPER: PROCEDURE OPTIONS(MAIN);
   DECLARE ANSWER CHARACTER(8) VARYING;
   DISPLAY('OPER: STARTING');
   DISPLAY('OPER: CONTINUE? (YES OR NO)') REPLY(ANSWER);
   IF ANSWER = 'YES' THEN PUT SKIP LIST('CONTINUING');
END OPER;
```

The message is any expression, converted to a character string and
cut to 72 characters, PL/I (F)'s limit.  An empty message raises
ERROR, ONCODE 1005.  The reply is what the operator typed, up to 119
characters (MVS's limit for a WTOR; F's was 126), cut to fit the REPLY
variable: a CHARACTER variable is padded with blanks, and a VARYING
one gets the reply's length.  The operator answers with `R nn,text`
at the console.

`DISPLAY(m) REPLY(r) EVENT(e);` is taken.  PLIRT waits for the reply
at once and completes e; a WAIT for it then returns at once.
