# The preprocessor

The preprocessor runs before compilation and rewrites the program's
text.  Its statements begin with `%`.  It replaces names with text,
includes other members, and generates statements with compile-time
loops and procedures.  PLI370's preprocessor is PL/I (F)'s and the
Optimizer's (GC28-8201, chapter 16; GC33-0009, chapter 16), and was
checked against PL/I (F)'s own preprocessed output on TK5.  Of all
this, the standard has only %INCLUDE.  `--strict` refuses the rest.

`pli --pp source.pli out.txt` writes the preprocessed text, which is
the way to see what a program becomes.

## %INCLUDE

`%INCLUDE NAME;` inserts member NAME of the library at `//PLI.SYSLIB`
in place of the statement.  `%INCLUDE SYSLIB(NAME);` and a list,
`%INCLUDE A, B;`, are taken too, as is a string, `%INCLUDE
'TAIL.INC';`, which names member TAIL.  Included text may include
more, to 16 levels.  An error in included text is reported at the
%INCLUDE's line, with the member and the line within it.

```
//RUN      EXEC PLICLG,MEM=PAYROLL
//PLI.SYSLIB DD DSN=HERC01.PLI.COPYLIB,DISP=SHR
```

## %REPLACE

`%REPLACE name BY constant;` replaces every later appearance of the
name with the constant, a number or a string.  It is the usual way to
name a constant in a PL/I (F) program:

```{.pli .compile .run}
%REPLACE TABLE_SIZE BY 5;
%REPLACE TITLE BY 'TOTALS';
SIZES: PROCEDURE OPTIONS(MAIN);
   DECLARE T(TABLE_SIZE) FIXED BINARY(31), I FIXED BINARY(15);
   DO I = 1 TO TABLE_SIZE;
      T(I) = I * I;
   END;
   PUT SKIP LIST(TITLE, SUM(T));
END SIZES;
```

```{.output}
TOTALS                              55
```

## Preprocessor variables

`%DECLARE` declares a preprocessor variable, CHARACTER or FIXED, and
activates it: from then on, wherever the name appears in the
program's text, it is replaced by its value, and the replacement is
scanned again for more names.  A `%` assignment gives it a value:

```{.pli .compile .run}
%DECLARE (KIND, LEN) CHARACTER;
%KIND = 'CHARACTER';
%LEN = '(8)';
TYPES: PROCEDURE OPTIONS(MAIN);
   DECLARE NAME KIND LEN;
   NAME = 'ABCDEFGHIJ';
   PUT SKIP LIST(NAME, LENGTH(NAME));
END TYPES;
```

```{.output}
ABCDEFGH                             8
```

A FIXED variable is replaced by its value as eight characters,
right-aligned.  `%DEACTIVATE name;` stops the replacement, and
`%ACTIVATE name;` starts it again.  Strings and comments in the text
are not scanned.

## %IF and %DO

`%IF condition %THEN unit; %ELSE unit;` and `%DO; ... %END;` choose
and group text at compile time.  `%DO i = m TO n [BY k]; ... %END;`
repeats its text, with i's value replacing i in each copy:

```{.pli .compile .run}
%DECLARE (I, DEBUG) FIXED;
%DEBUG = 1;
GEN: PROCEDURE OPTIONS(MAIN);
   DECLARE T(3) FIXED BINARY(15);
   %DO I = 1 TO 3;
      T(I) = I * 10;
   %END;
   %IF DEBUG = 1 %THEN %DO;
      PUT SKIP LIST(T(1), T(2), T(3));
   %END;
END GEN;
```

```{.output}
       10                      20                      30
```

The %DO generates three assignments, each I replaced by its value as
eight characters, right-aligned, with a blank either side:

```
      T(        1 ) =         1  * 10;
```
  With DEBUG set to 0, the PUT would not be compiled at all.

## %PROCEDURE

A preprocessor procedure computes text.  Its statements have no `%`
before them, and RETURN gives the text that replaces the call.  An
active procedure's name in the program's text is called, with the
text of its arguments:

```{.pli .compile .run}
%SQUARE: PROCEDURE(X) RETURNS(CHARACTER);
   DECLARE X CHARACTER;
   RETURN('((' || X || ') * (' || X || '))');
%END SQUARE;
%ACTIVATE SQUARE;
CALC: PROCEDURE OPTIONS(MAIN);
   DECLARE N FIXED BINARY(31) INITIAL(7);
   PUT SKIP LIST(SQUARE(N + 1));
END CALC;
```

```{.output}
            64
```

The parentheses SQUARE puts around its argument keep `N + 1` together,
as in a C macro.  With the STATEMENT option, a procedure may also be
called by keyword, `GEN TYPE(X) NAME(Y);`.

The built-ins SUBSTR, INDEX and LENGTH work on preprocessor values;
COUNTER gives `'00001'`, `'00002'` and so on, one each call;
COMPILETIME gives the compile's date and time.

## Statements that do nothing

%PAGE, %SKIP, %PRINT, %NOPRINT, %CONTROL, %NOTE and %PROCESS are
accepted and have no effect: PLI370's listing is laid out as PL/I
(F)'s without them.
