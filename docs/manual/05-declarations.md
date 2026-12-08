# Declarations and storage

This chapter covers the DECLARE statement, the storage classes that
say when a variable's storage exists, INITIAL, and the statements
that supply attributes: DEFAULT, BUILTIN, CONDITION and DEFINE
CONSTANT.

## The DECLARE statement

`DECLARE` (or `DCL`) names one or more variables and gives their
attributes, in any order.  Attributes shared by several names may be
factored: written once after a parenthesized list.

```{.pli .stmts .compile}
   DECLARE COUNT FIXED BINARY(31) STATIC INITIAL(0);
   DECLARE (FIRST, LAST) CHARACTER(20) VARYING,
           (OLD, NEW)(10) FLOAT DECIMAL(6);
   DECLARE ((LOW, HIGH) FIXED BINARY(15), RATIO FLOAT) STATIC;
   COUNT = 1;
```

A declaration applies to the whole block it is in, wherever in the
block it is written (section 3.6.3).  Every parameter of a procedure
must be declared in it:

```{.pli .stmts .refuse expect="parameter X is not declared"}
Q: PROCEDURE(X);
END Q;
```

## Storage classes

A variable's storage class says when its storage is allocated and
freed.

| Class | Allocated | Freed |
|---|---|---|
| AUTOMATIC (the default) | each time its block is entered | when the block ends |
| STATIC | once, before the program runs | never |
| BASED | by ALLOCATE, or laid over other storage by a pointer | by FREE, if ALLOCATEd |
| CONTROLLED | by ALLOCATE, a new generation each time | by FREE, the latest generation |
| DEFINED | none of its own: it is another view of its base | |

A parameter has no storage class: it is the argument passed to it.

### AUTOMATIC

An AUTOMATIC variable has new storage each time its block is entered,
so each activation of a RECURSIVE procedure has its own.  Its bounds
and lengths may be expressions, evaluated as the block is entered, in
the order the variables are declared.  Its INITIAL values are assigned
at the same time, and may be expressions too.

On MVS, the AUTOMATIC storage of a procedure that is not RECURSIVE is
in the program's load module.  A RECURSIVE procedure's activations,
and variables whose size is known only at run time, are on a stack
that PLIRT obtains when the program starts.

### STATIC

A STATIC variable exists for the whole run and keeps its value between
calls.  Its INITIAL values are in the load module, set before the
program runs, so they are constants.

```{.pli .compile .run}
CALLS: PROCEDURE OPTIONS(MAIN);
   CALL TICK;
   CALL TICK;
TICK: PROCEDURE;
   DECLARE N FIXED BINARY(31) STATIC INITIAL(0);
   N = N + 1;
   PUT SKIP LIST('CALL NUMBER', N);
END TICK;
END CALLS;
```

```{.output}
CALL NUMBER                          1
CALL NUMBER                          2
```

A variable declared EXTERNAL is STATIC, and is the same variable in
every block and every compilation that declares it EXTERNAL.  An
EXTERNAL variable that no compilation gives an INITIAL is a common
section, which the linkage editor makes one of.

### BASED

A BASED variable is a description of storage, located by a pointer.
The pointer may be given in the declaration, `BASED(P)`, or with
each reference, `Q -> X`.  ALLOCATE obtains storage for it and sets
the pointer; FREE gives the storage back.

```{.pli .compile .run}
LIST: PROCEDURE OPTIONS(MAIN);
   DECLARE 1 NODE BASED(P),
             2 VALUE FIXED BINARY(31),
             2 NEXT POINTER;
   DECLARE (P, HEAD) POINTER, I FIXED BINARY(15);
   HEAD = NULL();
   DO I = 1 TO 3;
      ALLOCATE NODE;
      P -> VALUE = I * 10;
      P -> NEXT = HEAD;
      HEAD = P;
   END;
   DO P = HEAD REPEAT P -> NEXT WHILE(P ^= NULL());
      PUT SKIP LIST(P -> VALUE);
   END;
END LIST;
```

```{.output}
            30
            20
            10
```

ALLOCATE takes the storage from the C library's heap, which PLIRT
draws from the region.  When there is none left, STORAGE is raised.

A BASED variable is also the way to look at the same storage in two
ways, as COBOL's REDEFINES does.  Declare the second view BASED on the
address of the first:

```{.pli .compile .run}
VIEW: PROCEDURE OPTIONS(MAIN);
   DECLARE RECORD CHARACTER(80);
   DECLARE 1 HEADER BASED(ADDR(RECORD)),
             2 COUNT FIXED BINARY(31),
             2 TEXT  CHARACTER(76);
   RECORD = '';
   COUNT = 3;
   PUT SKIP LIST(COUNT, LENGTH(TEXT));
END VIEW;
```

```{.output}
             3                      76
```

Where the two views are shared with a program PLI370 did not compile,
mind the structure layout (section 1.2).

### CONTROLLED

A CONTROLLED variable is a stack of generations.  ALLOCATE pushes a
new one, FREE pops the latest, and a reference is to the latest.
ALLOCATION(X) gives how many there are.  Each generation keeps its own
bounds and lengths, which ALLOCATE may give:

```{.pli .compile .run}
STACK: PROCEDURE OPTIONS(MAIN);
   DECLARE V(N) FIXED BINARY(31) CONTROLLED,
           N FIXED BINARY(31);
   N = 3;
   ALLOCATE V;
   V = 1;
   ALLOCATE V(5);
   V = 2;
   PUT SKIP LIST(ALLOCATION(V), HBOUND(V, 1));
   FREE V;
   PUT SKIP LIST(ALLOCATION(V), HBOUND(V, 1));
   FREE V;
END STACK;
```

```{.output}
             2                       5
             1                       3
```

CONTROLLED is IBM's.  PL/I (F) has it, with ALLOCATION giving only
whether there is a generation (section 1.3.2).

### DEFINED

A DEFINED variable has no storage of its own: it is its base
variable's storage seen another way.  PLI370 takes two kinds, as the
standard and PL/I (F) do:

- a variable described like its base, an array or structure of the
  same shape, or part of one;
- a **string overlay**: a string, or an array or structure made
  entirely of CHARACTER (or entirely of BIT) data, laid over a base
  of the same kind, and no longer than it.

`POSITION(n)`, IBM's, starts a string overlay at the base's n-th
character:

```{.pli .stmts .compile .run}
   DECLARE DATE CHARACTER(8),
           YEAR  CHARACTER(4) DEFINED DATE,
           MONTH CHARACTER(2) DEFINED DATE POSITION(5);
   DATE = '20261206';
   PUT SKIP LIST(YEAR, MONTH);
```

```{.output}
2026                    12
```

PL/I (F) writes `DEFINED name`, without parentheses, and treats
`DEFINED(name)` as a syntax error; PLI370 takes both.

A DEFINED structure with members that are not strings cannot overlay
a character string.  PL/I (F) reports that as an error (IEM1108I,
return code 8) and compiles on; PLI370 refuses it, and says how to
write it instead:

```{.pli .stmts .refuse expect="declare SPLBLK BASED(ADDR(RECORD))"}
   DECLARE RECORD CHARACTER(80);
   DECLARE 1 SPLBLK DEFINED(RECORD),
             2 DIRRRN FIXED BINARY(31),
             2 REST   CHARACTER(76);
   DIRRRN = 1;
```

**iSUB defining**, PL/I (F)'s, maps an array onto elements of
another by subscripts: in the base's subscripts, `1SUB` stands for the
defined array's first subscript, `2SUB` for its second, and so on.
`DEFINED A(1SUB, 1SUB)` is A's diagonal:

```{.pli .compile .run}
DIAG: PROCEDURE OPTIONS(MAIN);
   DECLARE A(3, 3) FIXED BINARY(31),
           D(3) FIXED BINARY(31) DEFINED A(1SUB, 1SUB),
           (I, J) FIXED BINARY(31);
   DO I = 1 TO 3;
      DO J = 1 TO 3;
         A(I, J) = I * 10 + J;
      END;
   END;
   D(2) = 0;
   PUT SKIP LIST(D);
   PUT SKIP LIST(A(2, *));
END DIAG;
```

```{.output}
            11                       0                      33
            21                       0                      23
```

As in PL/I (F), an iSUB-defined array may not be an argument or a
record's variable.  A defined array without iSUB whose elements are
strings of another length than the base's is mapped element by
element too: `B(2:4) CHARACTER(2) DEFINED A(2:4) CHARACTER(6)` is the
first two characters of each element of A, as F has it.

## Parameters and arguments

A parameter is declared in its procedure like any variable, without a
storage class.  Its bounds and lengths may be `*`, taken from the
argument.  An argument that is a variable with the parameter's
attributes is passed by reference: the procedure works on the
caller's variable.  Any other argument, a constant, an expression or a
variable of other attributes, is first converted to a **dummy
argument** of the parameter's attributes, and the procedure works on
that.

```{.pli .compile .run}
ARGS: PROCEDURE OPTIONS(MAIN);
   DECLARE N FIXED BINARY(31), S CHARACTER(5);
   N = 1;
   CALL BUMP(N);
   CALL BUMP(N + 0);
   S = 'HELLO';
   CALL SHOW(S);
   PUT SKIP LIST(N);
BUMP: PROCEDURE(K);
   DECLARE K FIXED BINARY(31);
   K = K + 1;
END BUMP;
SHOW: PROCEDURE(T);
   DECLARE T CHARACTER(*);
   PUT SKIP LIST(T, LENGTH(T));
END SHOW;
END ARGS;
```

```{.output}
HELLO                                5
             2
```

The first call changes N; the second passes a dummy, so N is 2 at
the end.

## INITIAL

INITIAL gives a variable its first values, element by element for an
array, in the order the elements are stored.  An iteration factor in
parentheses repeats a value, and `(*)` repeats it for all the rest:

```{.pli .stmts .compile}
   DECLARE TABLE(10) FIXED BINARY(15) STATIC
                     INITIAL((5)0, (5)1),
           ONES(100) FIXED BINARY(15) INITIAL((*)1),
           TITLE CHARACTER(20) STATIC INITIAL('REPORT'),
           1 TOTALS,
             2 COUNT FIXED BINARY(31) INITIAL(0),
             2 SUM   FIXED DECIMAL(11,2) INITIAL(0);
   COUNT = 1;
```

Elements an INITIAL list does not reach have no initial value.  A
string's repetition factor is IBM's form, `(3)'AB'`; to repeat a
string as an iteration factor, write `(3)('AB')`.

## Supplying attributes

### DEFAULT

The DEFAULT statement, IBM's, supplies attributes that declarations
leave out, for the names it covers.  CBT tape programs often begin
with one:

```{.pli .compile .run}
DFT: PROCEDURE OPTIONS(MAIN);
   DEFAULT RANGE(*) FIXED BINARY VALUE(FIXED BINARY(31));
   DECLARE COUNT FIXED;
   COUNT = 100000;
   PUT SKIP LIST(COUNT);
END DFT;
```

```{.output}
        100000
```

Here COUNT is FIXED BINARY(31).  `RANGE(A:F)` covers names beginning
with A to F, and `RANGE(ABC)` names beginning ABC.  A rule only fills
in what a declaration leaves out, and what it still leaves out is
filled in by the standard's rules (section 1.1), not IBM's.

### BUILTIN

A built-in function's name may be declared BUILTIN, which makes it
the built-in in that block even if written without parentheses, and
even if an outer block uses the name for something else:

```{.pli .stmts .compile}
   DECLARE (DATE, TIME, NULL) BUILTIN;
   PUT SKIP LIST(DATE, TIME);
```

### CONDITION

A condition of the program's own is declared CONDITION, then raised
by SIGNAL and handled by ON:

```{.pli .stmts .compile}
   DECLARE BAD_INPUT CONDITION;
   ON CONDITION(BAD_INPUT) PUT SKIP LIST('BAD INPUT');
   SIGNAL CONDITION(BAD_INPUT);
```

PL/I (F) takes no CONDITION declaration; there, the name in ON is
enough.  PLI370 accepts that too, with a warning, as an implicit
declaration.

### Named constants

`DEFINE CONSTANT` is the standard's named constant:

```{.pli .stmts .compile}
   DEFINE CONSTANT SIZE FIXED BINARY VALUE(100);
   DECLARE TABLE(SIZE) FLOAT DECIMAL(6);
   TABLE = 0;
```

The preprocessor's `%REPLACE SIZE BY 100;` does the same for PL/I (F)
programs.
