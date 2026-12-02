# What this implementation defines

X3.74-1987 (Subset G) section 1.5.2 lists 48 things the
implementation defines, and requires them documented.  This file is
that document, filled in as each is decided; an item not listed here
is not decided yet.  "S/370" is pli370's answer where it differs.

| G 1.5.2 | Item | SLOW-32 |
|---|---|---|
| 1 | Restrictions on the size of constructs | identifiers: no limit below 31; external names: no limit (pli370 maps one past 8 characters to `#` and seven base-36 digits of a hash of the name, the same in every compilation); 15 dimensions |
| 2 | Case mapping of identifiers | identifiers are folded to upper case: `abc` and `ABC` are one name |
| 3 | External names from identifiers | an external procedure, an exported one of a package and an EXTERNAL variable link by their names (on S/370, one past 8 characters by its hash); an internal procedure as `HOST.NAME`, a package's unexported one as `PACKAGE.NAME`, both local to the object; an EXTERNAL variable no INITIAL defines is a common symbol, the linker making one of all |
| 10, 11 | UNSPEC | a variable's storage as it is in memory, from its first byte's high-order bit: on SLOW-32 a word's low-order byte first (little-endian); S/370's are big-endian |
| 12 | Length of TIME and DATETIME | TIME is hhmmssttt, 9 characters; DATETIME yyyymmddhhmmssttt, 17 |
| 13 | Extralingual characters | `$ @ #` are letters in identifiers (PL/I (F)'s); NOT is also `~` and `¬`, OR also `!` and `¦` |
| 14 | Collating sequence | the target's character codes: ASCII on SLOW-32, EBCDIC on S/370 |
| 17 | Default precisions | FIXED BINARY(15), FIXED DECIMAL(5,0), FLOAT BINARY(21), FLOAT DECIMAL(6) -- PL/I (F)'s.  The base and scale are G's, not the implementation's: FIXED and BINARY where none of their kind is given (4.5.5.3 Step 2.1), so FIXED alone is FIXED BINARY(15) and DECIMAL(14) FIXED DECIMAL(14,0), where PL/I (F) and Iron Spring make FIXED alone FIXED DECIMAL(5,0) and DECIMAL(14) FLOAT |
| 18 | Maximum precisions | FIXED BINARY 31, FIXED DECIMAL 15, FLOAT BINARY 53, FLOAT DECIMAL 16 -- PL/I (F)'s, so a program within them means the same there |
| 19 | Precision of integer-type | FIXED BINARY(31): LENGTH, INDEX, SIGN and the like return it |
| 20 | Accuracy and range of FLOAT | the machine's: IEEE single for FLOAT BINARY(p <= 21) and FLOAT DECIMAL(p <= 6), IEEE double past them (S/370: short and long hexadecimal); arithmetic at the result's size, the mathematical built-ins in double |
| 23 | Digits in a float's exponent, edited | two, three when the exponent needs it (an IEEE double's reaches 308) |
| 26 | Default AREA size | 1000 bytes, PL/I (F)'s |
| 28 | Use of AREA size | an AREA(n) is a word of n, a word of bytes in use and n bytes; ALLOCATE IN takes word-aligned bytes in turn, FREE IN gives back only the last; AREA is raised when the bytes are gone |
| 29 | Information output with SNAP | a comment line before the ON-unit is entered: `pli: COND SNAP at line N (ONCODE c)` |
| 30 | Form of the system action's comment | a line on stderr, `pli: COND condition raised at line N (ONCODE c)[: detail]` (`CONDITION(NAME)` for a programmer-named one); SYSPRINT's own line is left as it is, the comment begun on a line of its own |
| 31 | ONCODE's values | PL/I (F)'s (its Language Reference, Section H): 300 OVERFLOW, 310 FIXEDOVERFLOW, 320 ZERODIVIDE, 330 UNDERFLOW, 340 SIZE, 360-362 AREA (allocation, assignment, signaled), 500 CONDITION, 600 CONVERSION signaled, 612 character to arithmetic, 615 character to bit, 4 FINISH, 9 ERROR signaled, 15xx math errors as (F)'s (1517 ASIN/ACOS, (F) having none), 3798/3799 ONSOURCE misused; 454 STORAGE, 3 the language's other errors (SELECT with no WHEN, a function's END reached) |
| 32 | Standard system action for STORAGE | as ERROR's |
| 33 | Standard system action for ERROR | the comment (none when ERROR came from another condition's system action, whose comment stands), FINISH, exit code 1 |
| 38 | Representation of a dataset | a stream file is text: a linemark is a newline, a pagemark a form feed, a carriage return (SKIP(0)) a carriage return |
| 41 | Stream dataset control items | a linemark is a newline (a carriage return before it is dropped on input), a pagemark a form feed, a carriage return a CR |
| 42 | Determination of a dataset on opening | the title -- TITLE's, else the file's name, trailing blanks off -- names a host file, or the environment's `DD_<title>` names it when set; SYSPRINT and SYSIN without a TITLE are standard output and input.  pli370 maps the title to a DD name |
| 43 | Length of a file title | 255 characters |
| 44 | Default LINESIZE, STREAM OUTPUT | 120 |
| 45 | Default PAGESIZE, PRINT | 60 |
| 46 | Default tab positions, PRINT | 1, 25, 49, 73, 97, 121 -- PL/I (F)'s IHETAB, with 1 first, which G's PUT-LIST needs to begin a line's first item in column 1 |
| 48 | Maximum digits in F editing | 15, FIXED DECIMAL's |

Storage (not in G's list, since G does not fix it, but it matters to
anyone who looks at memory): FIXED BINARY(p) is a halfword for p <= 15
and a word otherwise, as on S/370; FIXED DECIMAL(p,q) is packed
decimal, p/2+1 bytes with the sign (C or D) in the last half-byte, as
on S/370; FLOAT is 4 or 8 bytes by its size; CHARACTER(n) is n bytes; CHARACTER
VARYING a halfword length and then the characters; BIT(n) (n+7)/8 bytes, its first bit the
high-order bit of the first byte (BIT(1) is 0x80 or 0), arrays of BIT
elements a byte boundary each.  Arrays are row-major, the last subscript varying
fastest.  A structure's members are laid out in order, each on its own
boundary (a structure's is its widest member's), the size rounded up to
it so arrays of structures stay aligned; a UNION's members all begin at
its start.

A function returning FIXED DECIMAL is given the address of its
result as a hidden first argument; one returning FIXED BINARY returns
it in r1.

An internal procedure reaches its enclosing procedures' AUTOMATIC
variables and parameters through a static link: a hidden argument
after the result's address, the up-level area of the procedure it is
declared in -- a frame block holding that procedure's own link at 0,
then the variables its inner procedures use (a parameter by its
address).

An array parameter with asterisk bounds is given, after the array's
address, each dimension's lower bound and extent; a CHARACTER(*)
parameter, or element, its length after those.  An AUTOMATIC
variable's extents by expressions are evaluated as its block is
entered, in the order declared, and its storage is taken from the
stack then (an upper bound below the lower, or a negative length, is
no elements, or none).

POINTER is a word, an address; the null pointer is 0.  ALLOCATE takes
a BASED variable's storage from the C heap and FREE gives it back; no
storage raises STORAGE.

A GO TO out of a procedure, to a label of an enclosing one, and a GO
TO through a LABEL variable are a longjmp: a procedure whose labels are
so reached calls setjmp once it is entered (after INITIAL) and
dispatches a longjmp's number to the label; a LABEL value is that
activation's jmp_buf and the label's number, two words.  Such a
procedure keeps its variables in memory, as C does for a function
that calls setjmp.

An ENTRY value is two words, the code's address and a static link; a
call through one passes the link where a call to an internal procedure
does.  An external procedure, which takes no link, is reached through
a thunk the compilation taking its value adds (`pli.thunk.NAME`).

The program's source has no margins: a line is read whole.  PL/I (F)
reads columns 2-72; tools/plfrun shifts a source right one column for
it.

## Conditions: choices within G

- FIXEDOVERFLOW is optional in G (9.4.2 ARITHMETIC-RESULT Case 1.2,
  9.6.1.2 Case 4.2: "optionally").  A FIXED DECIMAL result past its
  precision raises it (ONCODE 310) -- the classic (X/2)*(X/2) of a
  FIXED DECIMAL(5), scale 20 in 15 digits -- as S/370's decimal
  instructions do; a FIXED BINARY one does not on SLOW-32, and wraps
  as the machine's word does.  pli370 raises both from S/370's
  fixed-point and decimal overflow interrupts.
- A CONVERSION ON-unit that returns normally with ONSOURCE as it was
  would, by G 9.6.1.7 Case 3.1.2, be entered again forever; pli raises
  ERROR, PL/I (F)'s ONCODE 3799, instead.
- An ON-unit for ERROR, FIXEDOVERFLOW, OVERFLOW, SIZE or ZERODIVIDE
  that returns normally breaks G 6.5.3 Step 4: pli says so, raises
  FINISH and ends with exit code 1.
- OVERFLOW is a float result past the largest finite value of its
  precision's IEEE format, UNDERFLOW one nonzero and below the
  smallest normal one (its value then 0); both tested after + - * /
  where enabled.

## EDIT and pictures: choices within G

- The currency symbol of a picture (G 9.6.2.2, Figure 26) is `$`.
- An E item's exponent field (G 8.8.2.5.3 Step 3.2.4, n) is two
  digits; an exponent that needs three takes one of the field's
  leading blanks when it has one (IEEE double reaches 10**308, S/370's
  floats 10**75), else SIZE as G has it.
- A data item an F or E item cannot hold (G's MUSTs on w and d) is
  written as w asterisks.
- A picture's precision is at most 15 digits (FIXED DECIMAL's).

## Record I/O and the preprocessor: choices within G

- A record dataset (G 1.5.2 items 38-40, 47) is, on the host, each
  record's length in four bytes (most significant first) and its bytes;
  a KEYED one has each record's key first, two bytes of length and the
  characters.  A record's "size" (8.7.5.11) is its variable's storage,
  but for a scalar CHARACTER VARYING, which is a record of its current
  characters, as in PL/I (F): READ INTO one sets its length to the
  record's, and RECORD (21) is raised only for a record longer than
  its maximum (in a structure or array, a VARYING string is its whole
  storage);
  READ INTO a variable of another size raises RECORD (ONCODE 21 when
  the variable is smaller than the record, 22 when larger, as PL/I (F)
  has them, measured on TK5 by pli370) and leaves the variable as it
  was.  Keys compare as characters, the shorter padded with blanks; a
  KEYED dataset is kept in key order, so KEYED SEQUENTIAL reads ascend.
  The dataset is held in memory while its file is open, read at OPEN
  and written back at CLOSE.  KEY: ONCODE 51 for a key not there, 52
  for one there already.
- %INCLUDE's text-name (G 1.5.1 item 9) is an identifier, looked for
  beside the including file as NAME, NAME.pli, name.pli, NAME.inc and
  name.inc, or a string, a path from there; nesting to sixteen deep.
  An error in included text is reported at the %INCLUDE's line.
- %REPLACE name BY constant; is not Subset G (G spells it DEFINE
  CONSTANT); it is taken as an extension, PL/I-80's and IBM's: every
  later token that is the name becomes the constant (a number, signed
  or not, or a string).


## Beyond G

pli takes some PL/I that is not Subset G (since P7, 2026-12-01).  The
rule that keeps it one language: **another spelling of what G already
has**, from full PL/I (X3.53-1976, G's parent) or IBM's compilers, and
**nothing that changes what a G program means**.  G's own rules stay
G's: a declaration's defaults are still 4.5.5.3's (FIXED BINARY, not
IBM's DECIMAL), / between FIXED BINARY values is still refused, and a
condition G does not have is not enabled by naming it.  `--strict`
(pli and compile.sh) refuses all of it, each with the reason G gives;
tests/refuse's `STRICT EXPECT:` tests hold both behaviours.

| Taken | G's spelling | Meaning |
|---|---|---|
| `*PROCESS ...;` in column 1, `%PROCESS ...;` | none (a compiler's options) | ignored, the line kept for its number |
| `DO FOREVER;` | `DO LOOP;` | the same |
| `PUT (list);`, `GET (list);` | `PUT LIST (list);` | LIST understood when a data list follows PUT or GET at once; `PUT SKIP (n)` is still SKIP(n) |
| `A, B, ... = e;` | one assignment each | full PL/I's: scalar targets' addresses, then e once, then each target its own conversion of it; an array or structure among them only with a constant e |
| `ITERATE [label];` | a GO TO to a label on the group's END | to the END of the named iterative DO group, or the innermost one: its UNTIL, then its step; ITERATE of a non-iterative DO is refused |

Not taken: what would be a feature rather than a spelling --
SUBSCRIPTRANGE and the other conditions G lacks, PUT/GET DATA, a DO
with several specifications, `+=` and its kin, built-ins G does not
have.  Each needs its own ruling.
