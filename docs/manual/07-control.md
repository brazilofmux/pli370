# Control flow

This chapter covers the statements that choose what runs next: IF,
DO, SELECT, LEAVE, ITERATE, GO TO, CALL, RETURN and STOP.  PL/I (F)
has IF, DO with WHILE and TO and BY, GO TO, CALL, RETURN and STOP.
SELECT, LEAVE, ITERATE, UNTIL and REPEAT are the Optimizer's and the
standard's, and PL/I (F) does not take them.

## IF

```{.pli}
   IF expression THEN unit
   IF expression THEN unit ELSE unit
```

The expression is converted to a bit string, and the THEN unit runs if
any bit is `'1'B`.  A unit is a single statement, a DO group or a
BEGIN block.  An ELSE belongs to the nearest IF before it that has no
ELSE.  To give an outer IF the ELSE, give the inner one an empty
ELSE:

```{.pli .stmts .compile .run}
   DECLARE (A, B) FIXED BINARY(15);
   A = 1; B = 2;
   IF A = 1 THEN
      IF B = 1 THEN PUT SKIP LIST('BOTH');
      ELSE;
   ELSE PUT SKIP LIST('NOT A');
   IF A = 1 THEN DO;
      PUT SKIP LIST('A IS 1');
      B = 0;
   END;
```

```{.output}
A IS 1
```

## DO

A DO group runs its statements once, or repeatedly under a DO
specification:

| Form | Runs |
|---|---|
| `DO;` | once |
| `DO WHILE(e);` | while e is true, tested before each pass |
| `DO UNTIL(e);` | until e is true, tested after each pass |
| `DO LOOP;`, `DO FOREVER;` | until LEAVE, GO TO or RETURN takes control out |
| `DO v = a TO b BY c;` | for v from a, stepping by c, while v has not passed b |
| `DO v = a REPEAT e;` | v = a, then v = e after each pass, without end unless WHILE or UNTIL ends it |
| `DO v = a, b, c;` | once for each value |

WHILE and UNTIL may be added to the TO, BY and REPEAT forms, and
several specifications may be given, separated by commas.  `BY` may
be negative.  Without BY, the step is 1.  With BY and no TO, the
loop runs until WHILE, UNTIL or a statement ends it, and `DO v = a;`,
with no TO, BY or REPEAT, runs once.

The TO and BY expressions are evaluated once, when the
specification begins.  After the loop ends normally, the control
variable holds the first value that failed the test:

```{.pli .compile .run}
LOOPS: PROCEDURE OPTIONS(MAIN);
   DECLARE I FIXED BINARY(15);
   PUT SKIP;
   DO I = 10 TO 1 BY -3;
      PUT EDIT(I) (F(4));
   END;
   PUT SKIP LIST('AFTER:', I);
   PUT SKIP;
   DO I = 1 TO 3, 7;
      PUT EDIT(I) (F(4));
   END;
   PUT SKIP;
   DO I = 1 REPEAT I * 2 WHILE(I < 20);
      PUT EDIT(I) (F(4));
   END;
   I = 0;
   DO UNTIL(I >= 3);
      I = I + 1;
   END;
   PUT SKIP LIST('UNTIL:', I);
END LOOPS;
```

```{.output}
  10   7   4   1
AFTER:                         -2
   1   2   3   7
   1   2   4   8  16
UNTIL:                          3
```

The control variable of a REPEAT may be of any type, such as a
pointer walking a list (section 5.2.3 has an example).

## SELECT

SELECT chooses one of several units.  With an expression, each WHEN
lists values to compare it with; without one, each WHEN gives
conditions to test.  The first WHEN that matches runs, and no other:

```{.pli .compile .run}
GRADE: PROCEDURE OPTIONS(MAIN);
   DECLARE (SCORE, I) FIXED BINARY(15),
           SCORES(4) FIXED BINARY(15) INITIAL(95, 72, 85, 40);
   DO I = 1 TO 4;
      SCORE = SCORES(I);
      SELECT;
         WHEN(SCORE >= 90) PUT SKIP LIST(SCORE, 'A');
         WHEN(SCORE >= 80) PUT SKIP LIST(SCORE, 'B');
         WHEN(SCORE >= 70) PUT SKIP LIST(SCORE, 'C');
         OTHERWISE PUT SKIP LIST(SCORE, 'FAIL');
      END;
      SELECT(MOD(SCORE, 2));
         WHEN(0) ;
         WHEN(1) PUT LIST('ODD');
      END;
   END;
END GRADE;
```

```{.output}
       95               A                       ODD
       72               C
       85               B                       ODD
       40               FAIL
```

If no WHEN matches and there is no OTHERWISE, ERROR is raised (ONCODE
3).  Write `OTHERWISE;` when doing nothing is right.  IBM's
abbreviation `OTHER` is refused; write OTHERWISE.

## LEAVE and ITERATE

LEAVE ends a DO group: the innermost one, or the one whose label it
names.  ITERATE ends the current pass of an iterative DO group and
goes on to its next, IBM's statement:

```{.pli .compile .run}
SEARCH: PROCEDURE OPTIONS(MAIN);
   DECLARE (I, J) FIXED BINARY(15),
           GRID(3, 3) FIXED BINARY(15)
              INITIAL(1, 2, 3, 4, 5, 6, 7, 8, 9);
   ROWS: DO I = 1 TO 3;
      IF I = 2 THEN ITERATE ROWS;
      DO J = 1 TO 3;
         IF GRID(I, J) = 8 THEN LEAVE ROWS;
      END;
   END ROWS;
   PUT SKIP LIST('FOUND AT', I, J);
END SEARCH;
```

```{.output}
FOUND AT                        3                       2
```

## GO TO

GO TO passes control to a label: a label constant, or the value of a
LABEL variable (section 4.5).  It may leave a group, a BEGIN block,
or a procedure, ending the blocks it leaves, as when an ON-unit
escapes from a condition.  It may not go into an iterative DO group
or a block from outside.

```{.pli .compile .run}
ESCAPE: PROCEDURE OPTIONS(MAIN);
   CALL WORK;
   PUT SKIP LIST('NOT REACHED');
OUT:
   PUT SKIP LIST('BACK IN ESCAPE');
WORK: PROCEDURE;
   PUT SKIP LIST('IN WORK');
   GO TO OUT;
END WORK;
END ESCAPE;
```

```{.output}
IN WORK
BACK IN ESCAPE
```

## CALL, RETURN and STOP

CALL invokes a procedure or entry with its arguments (section 5.3).
A procedure called as a function returns a value with `RETURN(e)`;
one called by CALL returns with `RETURN;` or by reaching its END.

RETURN from the main procedure ends the program.  STOP ends it from
anywhere, after raising FINISH.  PL/I (F)'s EXIT is taken, and is
STOP.  The step's return code is the value
given to PLIRETC, or 0 (section 2.7).
