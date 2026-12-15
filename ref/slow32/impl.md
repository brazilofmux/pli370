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
| 10, 11 | UNSPEC | a variable's storage as it is in memory, from its first byte's high-order bit: on SLOW-32 a word's low-order byte first (little-endian); S/370's are big-endian.  A bit string's n bits, not its bytes' (PL/I (F)'s rule); a VARYING character string's two bytes of length and its current characters, not the bytes past them (IBM's later compilers'), so that no bit returned is undefined |
| 12 | Length of TIME and DATETIME | TIME is hhmmssttt, 9 characters; DATETIME yyyymmddhhmmssttt, 17 |
| 13 | Extralingual characters | `$ @ #` are letters in identifiers (PL/I (F)'s); NOT is also `~` and `¬`, OR also `!` and `¦` |
| 14 | Collating sequence | the target's character codes: ASCII on SLOW-32, EBCDIC on S/370.  ISOCHAR(c, r) is the byte c*16+r, ISO 8859-1's control character at that place (ISOCHAR(0, 10) line feed) |
| 17 | Default precisions | FIXED BINARY(15), FIXED DECIMAL(5,0), FLOAT BINARY(21), FLOAT DECIMAL(6) -- PL/I (F)'s.  The base and scale are G's, not the implementation's: FIXED and BINARY where none of their kind is given (4.5.5.3 Step 2.1), so FIXED alone is FIXED BINARY(15) and DECIMAL(14) FIXED DECIMAL(14,0), where PL/I (F) and Iron Spring make FIXED alone FIXED DECIMAL(5,0) and DECIMAL(14) FLOAT |
| 18 | Maximum precisions | FIXED BINARY 31, FIXED DECIMAL 15, FLOAT BINARY 53, FLOAT DECIMAL 16 -- PL/I (F)'s, so a program within them means the same there |
| 19 | Precision of integer-type | FIXED BINARY(31): LENGTH, INDEX, SIGN and the like return it |
| 20 | Accuracy and range of FLOAT | the machine's: IEEE single for FLOAT BINARY(p <= 21) and FLOAT DECIMAL(p <= 6), IEEE double past them (S/370: short and long hexadecimal); arithmetic at the result's size, the mathematical built-ins in double |
| 23 | Digits in a float's exponent, edited | two, three when the exponent needs it (an IEEE double's reaches 308) |
| 25 | EXPONENT | the model's base is 2 (IEEE binary): EXPONENT(x) is e with 2**(e-1) <= ABS(x) < 2**e, 0 for 0; as a pseudo-variable it keeps x's fraction and sets that exponent, OVERFLOW or UNDERFLOW past what x's precision holds.  S/370's base is 16 |
| 26 | Default AREA size | 1000 bytes, PL/I (F)'s |
| 28 | Use of AREA size | an AREA(n) is a word of n, a word of bytes in use and n bytes; ALLOCATE IN takes word-aligned bytes in turn, FREE IN gives back only the last; AREA is raised when the bytes are gone |
| 29 | Information output with SNAP | a comment line before the ON-unit is entered: `pli: COND SNAP at line N (ONCODE c)` |
| 30 | Form of the system action's comment | a line on stderr, `pli: COND condition raised at line N (ONCODE c)[: detail]` (`CONDITION(NAME)` for a programmer-named one); SYSPRINT's own line is left as it is, the comment begun on a line of its own |
| 31 | ONCODE's values | PL/I (F)'s (its Language Reference, Section H): 300 OVERFLOW, 310 FIXEDOVERFLOW, 320 ZERODIVIDE, 330 UNDERFLOW, 340 SIZE, 360-362 AREA (allocation, assignment, signaled), 500 CONDITION, 600 CONVERSION signaled, 612 character to arithmetic, 615 character to bit, 4 FINISH, 9 ERROR signaled, 15xx math errors as (F)'s (1517 ASIN/ACOS, (F) having none), 3798/3799 ONSOURCE misused; 454 STORAGE, 3 the language's other errors (SELECT with no WHEN, a function's END reached) |
| 32 | Standard system action for STORAGE | as ERROR's |
| 33 | Standard system action for ERROR | the comment (none when ERROR came from another condition's system action, whose comment stands), FINISH, exit code 1 |
| 38 | Representation of a dataset | a stream file is text: a linemark is a newline, a pagemark a form feed, a carriage return (SKIP(0)) a carriage return |
| 41 | Stream dataset control items | a linemark is a newline (a carriage return before it is dropped on input), a pagemark a form feed, a carriage return a CR |
| 42 | Determination of a dataset on opening | the title -- TITLE's, else the file's name, trailing blanks off -- names a host file, or the environment's `DD_<title>` names it when set; SYSPRINT and SYSIN without a TITLE are standard output and input; SYSIN opened RECORD reads standard input as cards, one to a line, 80 columns with blanks after a short line's characters (a longer line a longer record; a CR before the newline dropped) -- an exception to IBM's PL/I for Windows, which reads stdin with RECORD only at a record length of 1: the mainframe's card programs would not run, and the mainframe's own SYSIN is 80-column cards.  pli370 maps the title to a DD name |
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
entered, and its storage is taken from the stack then (an upper bound
below the lower, or a negative length, is no elements, or none).  The
block's prologue takes its variables in the order they depend on each
other, as PL/I (F)'s does (GC28-8201-4, "Prologues and Epilogues"): a
variable whose bounds, length or INITIAL name another that has
INITIAL, or storage known only then, comes after it -- `DCL A(N), N
INIT(3);` gives A three elements, and a POINTER INIT(ADDR(KEY)) waits
for KEY's structure; variables that depend on each other (invalid, F's
manual says) go in the order declared.  INITIAL of an array whose
bounds are known only then gives each item to its element if there is
one, `(*)` to every element left; every element of a VARYING array
without INITIAL is '' and of an EVENT or AREA array incomplete or
empty, the bounds constants or not (tests/p10/initdyn, varyarr).

POINTER is a word, an address; the null pointer is 0.  ALLOCATE takes
a BASED variable's storage from the C heap and FREE gives it back; no
storage raises STORAGE.  The heap is 16 MB (compile.sh and s32pli;
`--heap-size 64M` for more), the stack 16 MB: an AUTOMATIC array is on
the stack, a record file's dataset, while it is open, on the heap.

A GO TO out of a procedure, to a label of an enclosing one, and a GO
TO through a LABEL variable are a longjmp: a procedure whose labels are
so reached calls setjmp once it is entered (after INITIAL) and
dispatches a longjmp's number to the label; a LABEL value is that
activation's jmp_buf and the label's number, two words.  Such a
procedure keeps its variables in memory, as C does for a function
that calls setjmp.

The main procedure's parameter (G CH49 leaves OPTIONS to the
implementation): IBM's PARM, one CHARACTER(n) VARYING or CHARACTER(*)
VARYING string, which on SLOW-32 holds the program's arguments joined
by single blanks (argv[0], the program's name, not among them), cut to
n; a (*) one has their length as its maximum (pli_main_parm).  Any other
parameter list on a main procedure -- TSO's CPPL pointer, an assembler
caller's several -- is refused, on both targets: until 2026-12-14 it
was given whatever address lay in r1.  On MVS libc370 makes the step's
PARM argv, and the main stub passes the one string there too, so pli370
gave any other list the wrong storage until it was refused there as
well (tests/p10/mainparm, mparmstr, mparmnon; refuse/mparm2, mparmch).

An ENTRY value is two words, the code's address and a static link; a
call through one passes the link where a call to an internal procedure
does.  An external procedure, which takes no link, is reached through
a thunk the compilation taking its value adds (`pli.thunk.NAME`).

The program's source has no margins by default: a line is read whole.
PL/I (F) reads columns 2-72; tools/plfrun shifts a source right one
column for it.  `--margins=L,R` (pli and compile.sh) reads card images
as IBM does: columns L-R of each record are the text, and the records
run on without a break -- a string or an identifier may go on from
column 72 into column 2 of the next card, and a string's blanks to
column 72 are its own.  `--margins=2,72` for F-format sources,
`--margins=10,100` for V-format (eight-digit numbers in columns 1-8).
Included text is read the same way; `*PROCESS` is then looked for in
the column before L too.  A column is a character (the not sign in
UTF-8 is one).  Errors name the record a line began in.

## Storage: choices within G

G does not fix how a structure's members lie in storage.  pli maps a
structure as IBM's compilers do (GC28-8201-4 Section K, "Structure
Mapping"; the Optimizer and PL/I for MVS & VM the same), so that a
record or control block shared with PL/I (F) programs has the same
offsets (tests/p10/structmap, held to PL/I (F) on TK5):

- minor structures first; then each structure's members are paired,
  the next member at the first position its alignment allows after
  the unit so far, and the unit shifted toward it as far as its own
  alignment allows -- the least padding, the structure's start at an
  offset from a doubleword boundary (C CHAR(1) then W FIXED BIN(31)
  puts W at offset 1, not 4);
- alignments as IBM's Figures K-1 and K-2: FIXED BINARY(15) halfword,
  FIXED BINARY(31), POINTER and short floats fullword, long floats
  doubleword, decimal, strings and pictures byte; UNALIGNED -- the
  member's own, else its nearest structure's, else the default
  (UNALIGNED for strings and pictures, ALIGNED for the rest) -- takes
  arithmetic data and VARYING strings to the byte;
- a structure's length is its members' and the padding between them;
  dimensioned, each element is padded to the alignment;
- an UNALIGNED bit string -- the default for bit strings in a
  structure -- is packed to the bit: BIT(3) then BIT(4) share a byte,
  eight BIT(1) flags make one (tests/p10/bitpack, bitpack2).  Its
  value moves through pli_bitsub and pli_bitput; passed where it would
  go by reference, it goes as a copy put back after the call (F passes
  its bit offset; pli's arguments are addresses), which differs only if
  the procedure reads it through another name meanwhile.
- a major structure, or an array of them, is allocated where IBM's
  mapping puts it: its first byte past a boundary of its alignment by
  the mapping's offset, so each member is on its own boundary in
  storage -- an EVENT on a fullword, as MVS's CS needs.  AUTOMATIC,
  STATIC, up-level, BASED by ALLOCATE and CONTROLLED alike; the pad
  bytes come first and are not the structure's (tests/p10/strpad,
  held to PL/I (F)).  In an AREA the generation's place is a fullword
  (pli_area_alloc), not a doubleword.

Where pli differs from PL/I (F): a VARYING string keeps its two-byte
current length in its storage, as the Optimizer's does (F keeps it in
a descriptor, so F's VARYING CHAR(5) takes 5 bytes, pli's 7); a
dimensioned bit string, a bit string of a length known only at run
time, and one in a union take whole bytes for each element (F packs a
bit array too); an array of structures begins each element at a byte;
a structure is allocated at its alignment, not at its
doubleword offset (its members may then lie off their boundaries,
which neither machine requires); and a structure holding REFER is
laid out in order, each member at its alignment, since its offsets
are found at run time.

## Built-ins: choices within G

CURRENTSIZE (9.5.4.19), whose units G leaves to the implementation,
counts bytes: what ALLOCATE took for the generation, a VARYING
string's two-byte length included.

## Conditions: choices within G

- FIXEDOVERFLOW is optional in G (9.4.2 ARITHMETIC-RESULT Case 1.2,
  9.6.1.2 Case 4.2: "optionally").  A FIXED DECIMAL result past its
  precision raises it (ONCODE 310) -- the classic (X/2)*(X/2) of a
  FIXED DECIMAL(5), scale 20 in 15 digits -- as S/370's decimal
  instructions do; a FIXED BINARY one does not on SLOW-32, and wraps
  as the machine's word does.  pli370 does the same: it masks
  S/370's fixed-point and decimal overflow interrupts, finds a
  decimal result's overflow by the condition code of the ZAP that
  stores it, and lets FIXED BINARY wrap.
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
- A V with zero suppression on ends it (G Case 4.6 performs Step
  4.1.1): `ZZZV.99` holding 0 is `   .00`, as F prints it; a picture
  with no 9 holding 0 is all blanks (Step 2).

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


## The preprocessor (P9a): beyond G

The user's ruling of 2026-12-02, for the CBT tape's programs
(docs/plans/pli.md, P9): IBM's compile-time facilities, which G leaves
out but for %INCLUDE.  Not a spelling of something G has -- a feature,
taken because a G program, having no % statements but %INCLUDE, means
what it meant.  `--strict` refuses every % statement but %INCLUDE.  The
texts: PL/I (F)'s (GC28-8201-4 ch. 16), the Optimizer's (GC33-0009
ch. 16), and the STATEMENT option and keyword arguments (SC26-3114
ch. 18).  The oracle: PL/I (F)'s MACDCK deck on TK5, the preprocessed
text itself (`pli --pp` writes ours); tests/p9 holds pli370's probes.

- It works on characters, as IBM's does.  A replaced name comes out
  with a blank before and after; a FIXED value as eight characters,
  right-aligned (FIXED DECIMAL(5,0) to CHARACTER); an argument written
  in text is that text, its own replacements made -- TWICE(D), D being
  'Q', passes ' Q ', whose LENGTH is 3.  Strings and comments are not
  scanned.
- %DECLARE (CHARACTER, FIXED, ENTRY, BUILTIN; factored lists) activates
  a name with RESCAN; %ACTIVATE name [RESCAN|NORESCAN] and %DEACTIVATE.
  % assignment, %IF/%THEN/%ELSE (each unit a % statement or a %DO
  group), %DO; and %DO i = m1 [TO m2] [BY m3];, %END, %GO TO and %
  labels, %null.  A %PROCEDURE's statements have no %: DECLARE,
  assignment, IF, DO, GO TO (to a label in the procedure), RETURN(e).
- A procedure is invoked in text only when its name is active; with
  STATEMENT, by keyword too -- GEN TYPE(X) NAME(Y); -- the reference
  ending at a ; that is not kept.  More arguments than parameters are
  ignored; fewer leave the rest null or 0.  From a % statement, a
  variable passed alone, its type the parameter's, is passed itself: an
  assignment to the parameter assigns the caller's variable (the CBT
  tape's command parsers move their cursors so; PL/I (F) does the same,
  tests/p9/ppref.plif).  tests/p9/ppf is the preprocessor F has, its
  deck the same as `pli --pp`'s character for character.
- Built-ins SUBSTR, INDEX, LENGTH, COUNTER ('00001' and on),
  COMPILETIME (DD MMM YY HH.MM.SS, the compile's), PARMSET ('0'B:
  there is no compile-time PARM).  FIXED arithmetic is in a C long, not
  held to five digits.
- %INCLUDE takes IBM's list of names and ddname(member), the member
  the name looked for; %PAGE, %SKIP, %PRINT, %NOPRINT, %CONTROL, %NOTE
  and %PROCESS do nothing.  %REPLACE is a name always replaced, without
  rescanning, by its constant.
- An error in included text names the %INCLUDE's line and, after it,
  the member and its own line.

## DEFAULT (P9b): beyond G

Full PL/I's DEFAULT statement, which G leaves out (App. D), as the
Optimizer and PL/I for MVS & VM have it (GC33-0009-3, 81-83; SC26-3114,
151-156): taken for the CBT tape, where 259 programs begin with
`DFT RANGE(*) FIXED BIN VALUE(FIXED BIN(31,0));` or the like.
`--strict` refuses it, and SYSTEM.

- `DEFAULT spec, ...;` -- a spec `RANGE(*)`, `RANGE(A:J)`, `RANGE(ABC)`
  (names that begin so), several in one RANGE, or `DESCRIPTORS`; or
  `(spec, ...) attributes`, those factored onto each.  The attributes,
  and `VALUE(FIXED BIN(31), CHAR(10), AREA(2000), ...)`.
- A rule only completes: what a declaration gives is never changed, and
  SYSTEM in a declaration takes no rule at all.  The data type of a
  variable, a parameter, a member or a parameter descriptor with at
  least one attribute (DESCRIPTORS); the storage class (AUTOMATIC,
  STATIC, BASED(p)), scope and alignment of a level-1 variable that is
  no parameter; then VALUE's precision, string length or area size for
  a type that has none.  A rule with BUILTIN makes a name declared
  without attributes a built-in.
- A block's rules hold for it and the blocks within, wherever in it
  they stand; a block with a rule that takes a name holds that name
  alone -- its container's rules are not added (SC26-3114's "the range
  ... is reduced").  Within one block every rule that takes a name
  applies; where two give one attribute differently the first listed
  wins (neither manual says).
- What a declaration still lacks after the rules is completed as
  without DEFAULT: G's base BINARY (4.5.5.3 Step 2.1), not IBM's
  DECIMAL, so `DFT RANGE(*) VALUE(FIXED BIN(31))` makes `DCL I FIXED;`
  FIXED BINARY(31) here and FIXED DECIMAL(5) under IBM's compilers.
- Not taken: INITIAL in a rule, RETURNS by DEFAULT, names declared by
  no DECLARE (G declares every name).  A label on DEFAULT is a null
  statement's.

## Beyond G

pli takes some PL/I that is not Subset G (since P7, 2026-12-01).  The
rule that keeps it one language: **another spelling of what G already
has**, from full PL/I (X3.53-1976, G's parent) or IBM's compilers, and
**nothing that changes what a G program means**.  G's own rules stay
G's: a declaration's defaults are still 4.5.5.3's (FIXED BINARY, not
IBM's DECIMAL), and a binary value with a decimal one that has a
fraction is still computed in decimal (9.2.3.1), where IBM converts
the decimal to binary.
Since P10 (docs/plans/pli.md, 2026-12-04) features are taken too, in
the order of authority there: G where G speaks, then IBM, an
exception for SLOW-32 written down with its reason.  `--strict`
(pli and compile.sh) refuses all of it, each with the reason G gives;
tests/refuse's `STRICT EXPECT:` tests hold both behaviours.

| Taken | G's spelling | Meaning |
|---|---|---|
| `*PROCESS ...;` in column 1, `%PROCESS ...;` (blanks after the `*` or `%` allowed) | none (a compiler's options) | ignored, the line kept for its number.  One without its `;` is continued onto the lines after it through the `;` (IBM's: "you can continue the %PROCESS statement onto the next line"), if those lines hold options only -- names, numbers, parentheses, commas, quoted strings -- and nothing after the `;`; otherwise it is the one line, so a `*PROCESS` whose `;` was left off does not take the procedure after it (tests/p10/proccont, procnosc) |
| `REORDER`, `ORDER` after a PROCEDURE's parameters | none (the Optimizer's hints) | ignored |
| `HALT;` (the Checkout compiler's) | `;` | a null statement, as in batch and under the Optimizer (GC33-0009-3, 446) |
| `%INCLUDE A, B;`, `%INCLUDE SYSLIB(A);` | `%INCLUDE A; %INCLUDE B;` | the same; the member is the name |
| `DO FOREVER;` | `DO LOOP;` | the same |
| `(n)'AB'`, `(n)'01'B`, n an integer constant (IBM's string repetition factor) | `'ABAB...'` written out | the string n times, as one constant; only the factor next to the string, so in `INIT((18)(1)' ')` the 18 is an iteration factor (G CH52 refuses `(n)'...'`, wanting `(n)('...')`) |
| `101B` (IBM's binary constant) | `5` | FIXED BINARY, a bit of precision to a digit |
| `1.1B`, `101E3B` (PL/I (F)'s binary constants) | `1.5`, `40E0` | FIXED BINARY(p,q), p the digits and q those after the point; FLOAT BINARY(p), the exponent a power of two.  PL/I (F) agrees (tests/p10/bincon) |
| `EXIT;` (PL/I (F)'s) | `STOP;` | the task's end and its attached tasks'; pli has the major task alone, where F's EXIT is STOP (GC28-8201-4) |
| `ENTRY(PTR, , FIXED BIN(31))`, a null descriptor (full PL/I's) | a descriptor written | the argument as it is: a variable by reference, whatever its type, a whole array or structure by its address, an expression as a dummy of its own type; DEFAULT gives it nothing |
| REFER on more than one member, or not the last (IBM's) | one REFER, the structure's last (G 4.7.3 Step 2) | a member after a REFER member is where its generation's REFER values put it, laid out at run time as struct_layout lays it out; ALLOCATE sets every REFER member; a whole structure with REFER is not assigned, PUT or GET (by its members); READ INTO and WRITE FROM move the generation's bytes |
| REFER's member qualified, `REFER(HY.LONG)` (IBM's) | its name alone | the last name an earlier member's, the names before it its structures', outermost first, some left out, as a qualified reference has them; more than one member so named is refused (qualify it).  tests/p10/referq; PL/I (F) has no REFER |
| a complete qualification, `CONTROL.IN` beside `CONTROL.FOOT.IN` | -- | names its item whatever else it qualifies partially, as GC28-8201-4 Chapter 7 has it (A.D is the second D of `1 A, 2 C, 3 D, 2 D`); a partial qualification of two is refused.  tests/p10/fullq.  A partial qualification names the one item whose containing structures have its names in order: `HEAD.SKBF` where two structures have a member HEAD and only one of those a SKBF (tests/p10/qualpath; refuse/qualamb) |
| FILE implied, `DCL OUT STREAM OUTPUT PRINT` (IBM's) | FILE written | a declaration with a file description attribute (STREAM, RECORD, INPUT, OUTPUT, UPDATE, PRINT, SEQUENTIAL, DIRECT, KEYED, NONPRINT, ENVIRONMENT) and no data type is a file, as GC28-8201-4 Section I has it.  `--strict` refuses it (no data type).  tests/p10/fileimp |
| `GENERIC(E1 WHEN(FIXED), E2 WHEN(*, CHAR))` (the Optimizer's form), or `GENERIC(E1 ENTRY(FIXED), ...)` (PL/I (F)'s, tests/p10/genf) | a call to the entry wanted | the first entry whose WHEN descriptors match the arguments: every attribute written the argument's, a precision or length written equal, dimensions alike, `*` any; an argument is a variable, member, element or constant (its type known before it is evaluated) |
| `L(3): stmt`, a subscripted label prefix (IBM's) | `L(3) = X; ... X: stmt` | sets element 3 of the block's AUTOMATIC LABEL array L as the block is entered: the prefixes are L's INITIAL, `*` where none is |
| `%N = 2;` with no `%DECLARE N` (an error in IBM's compilers, which recover) | `%DECLARE N CHARACTER;` | a warning; N is CHARACTER and not activated, so it is not replaced in the text until an `%ACTIVATE` names it (GC33-0009-3 p. 232) |
| `DEF L POS(n)`, IBM's POSITION | `DEF L` on a SUBSTR-sized base | string overlay from the n-th character (or bit, a constant at a byte's first bit), n evaluated at each reference; outside the base: refused if constant, ERROR (ONCODE 3) at run time; a structure of character strings may overlay a string |
| `DCL D(3) DEF M(1SUB,1SUB);`, iSUB defining, and `DCL B(2:4) CHAR(2) DEF A;` with A of the same dimensions -- correspondence defining (IBM's, GC28-8201-4 Section I; G App. D leaves it out) | an array assigned from the base's elements, and back | D(I) is the base's element its subscripts give with iSUB the I-th subscript of D's -- evaluated at each reference; with no subscript list (A and B of as many dimensions, no POSITION) the element of the same subscripts, B(I) the first characters of A(I).  Elements of the same attributes, a nonvarying string's length no longer than the base's.  Where the two lie on the same storage -- the same attributes and bounds -- it is simple defining, as before; B CHAR(2) DEF A(3) CHAR(6) was an overlay of A's first bytes until now, PL/I (F)'s answer for it is this one.  Whole-array uses go element by element (assignment, array expressions, GET, PUT, STRING); bounds are D's own; such an array is no argument and no record's variable, as F has it; LBOUND, HBOUND, DIM, SUM and PROD take it, which F refuses (IEM0798I).  `--strict` refuses iSUB (tests/p10/isub, which F prints the same; isubbif) |
| `PUT (list);`, `GET (list);` | `PUT LIST (list);` | LIST understood when a data list follows PUT or GET at once; `PUT SKIP (n)` is still SKIP(n) |
| `A, B, ... = e;` | one assignment each | full PL/I's: scalar targets' addresses, then e once, then each target its own conversion of it; an array or structure among them only with a constant e |
| `ITERATE [label];` | a GO TO to a label on the group's END | to the END of the named iterative DO group, or the innermost one: its UNTIL, then its step; ITERATE of a non-iterative DO is refused |
| `CALL PLIRETC(n);`, `PLIRETV()` (IBM's return code; the user's ruling, 2026-12-03: both targets) | none: G has no return code | not a spelling but a feature, taken by ruling: PLIRETC sets the return code (n converted to FIXED BINARY(31)), PLIRETV returns it, 0 until set; the program's END, RETURN or STOP makes it the exit status (SLOW-32's exit status keeps what the host keeps, commonly the low eight bits); an end by a condition has its own.  pli370's RETCODE entries set it from R15 |
| a name used and not declared (IBM's and full PL/I's implicit declaration; the user's ruling, 2026-12-03) | `DECLARE` it | a warning; declared in the external procedure, AUTOMATIC, with what the DEFAULT statements in force there give it, then by its first letter: I to N FIXED BINARY(15), any other FLOAT DECIMAL(6) -- IBM's rule, since G gives a name declared without a type none (it refuses `DCL X;`).  In FILE(...) or an I/O condition it is FILE EXTERNAL; in ON, SIGNAL or REVERT CONDITION(...) CONDITION EXTERNAL, the same condition in every compilation (tests/p10/ctxcond); as a locator (`P -> X`, BASED(P), SET(P)) POINTER -- wherever in the procedure that context stands, before or after the name's other uses (`P = ADDR(X)` before `BASED(P)`: a POINTER).  A name with an argument list is a built-in if there is one (G 4.5.4); else, and a name CALLed, it is EXTERNAL ENTRY with no descriptor list (IBM's contextual declaration, P10), a function's RETURNS by its first letter as above; the arguments go as to any bare ENTRY.  A built-in written alone (`NULL`, `DATE`) is the built-in, with a warning.  SYSIN and SYSPRINT are G's own.  PL/I (F) on TK5 agrees (tests/p10/ctxent, lev1) |
| a level 1 with no members, `DCL 1 TAB(4) BIT(8)` (IBM's, P10; in G a level number begins a structure, G 4.3.3) | the declaration without the 1 | the name alone, as if the 1 were not there.  PL/I (F) agrees (tests/p10/lev1) |
| `EVENT`, `WAIT(e, ...) [(n)]`, `COMPLETION(e)`, `STATUS(e)` and their pseudo-variables, event assignment (IBM's, P10; G App. D.5.3 leaves them out; the user's rulings, 2026-12-05 and the plan's item 6) | none | EVENT is declared on both targets: one word, an MVS ECB -- EV_DONE (0x40000000) its completion value, the low 16 bits its status, 0x20000000 the run time's mark of an event an input/output statement made active -- 0 (incomplete, normal) when its storage is allocated: AUTOMATIC, STATIC, BASED, CONTROLLED, in structures and arrays; no INITIAL; passed by reference (an ENTRY(EVENT) descriptor), its address taken.  COMPLETION gives BIT(1), STATUS FIXED BINARY(15); as pseudo-variables they set one value each, COMPLETION not of an active event (ERROR, ONCODE 3904); `E = F` assigns both (3906 if E is active), and an event is assigned nothing else.  WAIT first completes the input/output events it names, raising what their statements raised in the order the statements ran (below); then on MVS it is a WAIT on the ECBs (pli370: pli_s370_wait, their addresses and n or -1), and on SLOW-32, which runs one task, fewer complete than it needs is ERROR, ONCODE 3900, F's attempt to wait on an inactive and incomplete event.  PL/I (F) on TK5 agrees (tests/p10/event, evio) |
| `ENVIRONMENT(TYPE(U))`, `FILEREAD(f, p, n)`, `FILEWRITE(f, p, n)` (P11; IBM's PL/I for Windows, SC18-9977 Chapter 12, and SC27-1460 Chapter 19) | none: a stream file is lines, a record file records | the file is bytes and has no records.  OPEN and CLOSE are its only statements; FILEREAD reads up to n bytes from where the file stands into the storage at p, FILEWRITE writes n, and each returns the number moved, FIXED BINARY(31).  Fewer than n is the file's end, and 0 past it; ENDFILE is not raised.  p is a POINTER, or an OFFSET declared with its area.  The option is taken on DECLARE or OPEN, for INPUT (the default), OUTPUT or UPDATE; STREAM or RECORD beside it says nothing more, and PRINT, KEYED or DIRECT raises UNDEFINEDFILE at OPEN.  What the books leave open is ERROR here, ONCODE 3: a file not open (there is no implicit opening), not TYPE(U), open the other way, or n negative.  Any other TYPE is ignored with a warning, as no record type is taken yet; the mainframe's options are ignored in silence.  SLOW-32's alone: an S/370 has datasets, and pli370 no TYPE.  `--strict` refuses the built-ins |
| `DELAY(n);` (IBM's, GC28-8201-4 Section J) | pli_delay | n converted to an integer; the program suspended n milliseconds, none for n <= 0 -- on SLOW-32 the C library's nanosleep, the emulator's sleep service (MMIO), on MVS pli370's.  One task, so nothing else runs meanwhile.  PL/I (F) on TK5 takes it in a program without tasks, as here.  `--strict` refuses it (tests/p10/delay) |
| `CALL p TASK [(t)] EVENT(e) PRIORITY(n)`, the `TASK` attribute, `PRIORITY` (IBM's multitasking, GC28-8201-4 Chapter 15) | -- | Not supported, by the user's ruling (2026-12-09): one program of the CBT tape's 908 attaches a task, none of Rosetta's 508.  A CALL with TASK, EVENT or PRIORITY is refused by name, and so is the TASK attribute (tests/refuse/calltask, dcltask); `OPTIONS(TASK)` on a procedure is warned of and ignored, as any option not known.  EVENT on I/O, WAIT, COMPLETION, STATUS and DELAY are in |
| several labels on one statement, `T(0): T(1): stmt` (IBM's, P10; G App. D.1.1 has one) | one label, a GO TO to it | each label names the statement, for GO TO, LEAVE, ITERATE and END; elements of a label array among them.  Not on a PROCEDURE, ENTRY or PACKAGE (several names of one entry: not yet taken).  PL/I (F) agrees (tests/p10/mlabel) |
| `A = B, BY NAME` (IBM's, P10; G App. D.3.3 leaves it out) | the member assignments written out | IBM's expansion: for each member of the target in order, an assignment of the members of that name where every structure operand on the right has one, itself BY NAME where it assigns a structure from structures; names any structure lacks are left alone.  The right side may be an expression of structures; either side an element of an array of structures.  BY NAME of a whole array of structures, or with several targets, not yet taken.  PL/I (F) agrees (tests/p10/bynmasg) |
| `S = x`, a structure assigned a scalar (IBM's; G App. D.7.2 item 12 leaves it out) | each member assigned | x evaluated once, as for an array assigned a scalar (IBM evaluates it for each element: it differs only where x reads the target), and converted to every element of every member, minor structures and dimensioned members included; S may be an array of structures, or one element of one (`R(2) = 5`).  `--strict` refuses it.  PL/I (F) agrees (tests/p10/structsc) |
| array expressions and cross-sections, `A = B * 2 - 1`, `M(I,*) = V`, `S.X = M(*,2)`, `A(*) = 0` (IBM's; G App. D.7.2 item 11 leaves them out) | element by element | the assignment once for each element of the target, row-major, each array of the expression given the loop's subscripts: an element assigned before it is read is read new, as IBM's do (`A = A/A(1)` divides A(1) first).  A reference whose subscripts are all asterisks is the whole array.  Every array of the expression has the target's number of free dimensions, and its bounds where both are known when compiling.  A computational built-in -- string, arithmetic or mathematical -- given an array is applied to each element (`B = MOD(A * 13, 97)`, `L = LENGTH(V)`; GC28-8201-4: "an argument of an arithmetic built-in function may be an element or array expression"); the arguments of anything else are not looked into (`F(A)` passes A); SUM and PROD of an array expression accumulate its elements (`SUM(MOD(A, 7))`; PL/I (F) takes it, its result FLOAT as for an array, tests/p10/sumax).  An array assigned an array of other attributes is one of these, each element converted (`--strict`: described alike).  An array or cross-section assigned an expression with no array in it gets its value once (G 7.6.3: the value is computed, then promoted to each element); PL/I (F) evaluates it again for each element, so `D = MOD(D(1) * 527 + 63.6, 9973)` gives D(2) from the new D(1) there and from the old one here (pfuzz plf found it: five programs in 300).  PUT and GET take such items element by element, STRING a cross-section's elements concatenated (connected or not: the F manual's STRING; F itself reads S.X's bytes as if connected).  `--strict` refuses them.  PL/I (F) agrees (tests/p10/arrexpr, strxsec) |
| `S = T`, structures of the same structuring, their members' attributes aside (IBM's; G App. D.7.2 item 12 asks them described alike) | each member assigned | each member of S, in order, assigned T's member in the same place, converted: the two have the same minor structures, as many members in each, and arrays where the other has arrays of the same bounds; names need not agree (GC28-8201-4, "Structure Expressions").  Described alike, the bytes are copied.  `--strict` refuses all but that (tests/p10/strpos) |
| ENTRY members of structures, called through (IBM's; G has ENTRY variables, not as members, App. D) | ENTRY variables | a member ENTRY is a variable with its descriptors; `S.F(X)`, `F(X)` named alone, `T(2).F(X)` in an element of an array of structures, `P -> F` in a BASED one; `CALL S.G` likewise.  An array of ENTRY members called through: not yet taken (tests/p10/entmemb; PL/I (F) has no ENTRY variables) |
| `LIKE s`, a structure with another's members (IBM's, P10; G App. D.5.3 leaves it out) | the members written out | IBM's rules: s a major or a minor structure (qualified, A.B), known in the declaring block, declared before or after; its members' names and attributes copied under the LIKE item, levels shifted; s's own dimensions and storage class are not.  Expanded before DEFAULT applies.  Neither s nor anything in its major structure may have LIKE, written or made (no chains); s has no REFER; the LIKE item no members of its own.  Written with no level number, `DCL A LIKE B;`, the item is a major structure (GC28-8201-4's own example, INITIAL rule 15).  PL/I (F) agrees (tests/p10/like) |
| `DISPLAY(e) [REPLY(c)];` (PL/I (F)'s, GC28-8201-4 Section J; G has no operator) | PUT to a file of one's own, GET from one | e converted to characters, the first 72 shown to the operator -- on SLOW-32 a line on stderr, on S/370 a WTO; an empty message is ERROR, ONCODE 1005 (the manual's rules; F on TK5 shows a longer message whole and passes over an empty one).  With REPLY, the operator's answer -- on SLOW-32 stdin's next line, the line SYSIN would read next; on S/370 a WTOR -- at most 126 characters, into c, a CHARACTER element: blank-padded, or a VARYING one's length what was typed, cut to its maximum.  An ON-unit may be a DISPLAY.  `EVENT` (IBM's multitasking) is refused; `--strict` refuses DISPLAY (tests/p10/display, dispreply) |
| `READ ... EVENT(e);`, `WRITE`, `REWRITE`, `DELETE` likewise; `DISPLAY(m) REPLY(c) EVENT(e);`; the `BUFFERED` and `UNBUFFERED` file attributes (IBM's, GC28-8201-4 Chapter 10 and Section J) | none | SLOW-32 does the statement at once.  With EVENT -- on an UNBUFFERED or DIRECT file, else ERROR, ONCODE 1009, as F has it; e not already active, else ERROR, 1015 -- the event is incomplete and active, and the ENDFILE, KEY, RECORD and TRANSMIT the statement raises are kept: the WAIT for it raises them, the event complete with status 0 while their ON-units run and 1 after, as F does.  UNDEFINEDFILE is raised at once.  CLOSE completes an active event of its file.  DISPLAY's EVENT goes with REPLY; the reply is read at once, so the event is complete when the statement ends.  BUFFERED and UNBUFFERED imply RECORD and SEQUENTIAL; a SEQUENTIAL file is BUFFERED unless it says otherwise; with DIRECT, or both together, the opening fails.  An event the EVENT option names is declared; F's contextual declaration is not taken.  `--strict` refuses them (tests/p10/evio, evbuf, evuse, which F prints the same, and evkey) |
| `DCL F FILE RECORD EXCLUSIVE;`, `READ ... NOLOCK;`, `UNLOCK FILE(f) KEY(k);` (IBM's, GC28-8201-4 Chapter 15) | none | EXCLUSIVE implies RECORD, KEYED, DIRECT and UPDATE; UNLOCK's implicit opening gives it.  SLOW-32 runs one task, so a record a READ locks is its own and nothing waits for one; NOLOCK and UNLOCK change nothing, and UNLOCK of a record not locked does nothing, as F's table has it.  NOLOCK or UNLOCK on a file not EXCLUSIVE is ERROR, ONCODE 1009, as F has it.  UNLOCK's key is evaluated.  `--strict` refuses them (tests/p10/excl, which F prints the same) |
| `DCL Z COMPLEX FLOAT DECIMAL(6);`, `27I`, `REAL(z)`, `IMAG(z)`, `CONJG(z)`, `COMPLEX(a, b)`, `ABS(z)`, `REAL(z) = v`, `IMAG(z) = v`, `COMPLEX(a, b) = z` (IBM's, GC28-8201-4 Chapter 3, Sections F and G; G App. D.5.3 leaves COMPLEX out) | a pair of real variables | COMPLEX (CPLX) and REAL are the mode attributes, a precision after either; COMPLEX with any of FIXED, FLOAT, BINARY or DECIMAL completes as a real declaration would, and alone is IBM's FLOAT DECIMAL(6).  A complex variable is two parts of one real type, real then imaginary.  An imaginary constant is any real constant and I (27I, 3.968E10I, 11011.01BI).  + - * / and prefix - act on the parts; ** is fixed by repeated multiplication for a fixed base and a positive integer constant (precision ((p+1)*n-1, q*n), as for a real base), float by repeated multiplication for any other integer exponent, else EXP(y*LOG(x)) (0 ** y ERROR, ONCODE 1555 or 1557, unless y is positive and real) (a product's and a fixed quotient's parts fitted to the type the real operator gives; a fixed quotient computed in floating point); = and ^= compare both parts, and no other comparison is taken.  A real value converted to COMPLEX has imaginary part 0; a complex value converted to a real one, or used where one is wanted (a subscript, a count), is its real part.  To characters (assignment, PUT LIST and PUT DATA, unquoted, ||): the real part's string as a real value's, the imaginary part's without its blanks, signed, and I, then those blanks -- the two parts' lengths and one, 1.50000E+00+2.00000E+00I, as F writes it.  SQRT, EXP, LOG, SIN, COS, TAN, SINH, COSH, TANH, ATAN (one argument) and ATANH of a complex value as Figure G-1 defines them, principal values, float of its base and precision; LOG of 0 is ERROR 1505 (F's own gives 1511), ATANH of 1 or -1 and ATAN of 1I or -1I 1559.  CEIL, FLOOR, TRUNC, SIGN, MOD, MAX, MIN, LOG2, LOG10, ERF, ERFC and the degree functions refuse one: the argument must be real.  ABS of a fixed value is a digit longer and rounded to its scale, as F has it.  Arrays, structures, INITIAL, parameters, RETURNS (through the hidden result), SUM and PROD.  From characters (assignment, GET LIST, GET DATA): a real constant, an imaginary one, or the two joined by a sign, blanks around -- 1.5, 2I, -1.5E+2-2.0I; each part converted as a real string is, a missing one 0; a complex constant's string to a real target is its real part, as F has it.  The C format item, C(r[, r]), r F, E or P, the second the first when omitted: on output the real part by the first, the imaginary by the second, signed, no I; on input two adjacent fields, an I in either CONVERSION -- once, ONSOURCE the two fields, the replacement taken as a complex constant.  A complex value by a real format item is its real part; a real value by C has imaginary part 0, on input the second field read past.  `--strict` refuses C.  FLOAT, FIXED, BINARY, DECIMAL, PRECISION and ROUND of a complex value act on each part, their other arguments the same; ADD, SUBTRACT, MULTIPLY and DIVIDE give the complex operation fitted to the type the real built-in gives; CHAR is the value's string, BIT its real part's; POLY's sum is complex when its array or x is.  STATIC INITIAL takes a complex constant (1, 2.5I, -1.5-2.5I), each part written as a real variable's.  A COMPLEX picture is two pictured fields; its characters are both images, +12.5-03.5, in PUT LIST, A, PUT DATA and assignment, as F has them.  Any other built-in of a complex value (UNSPEC, say) is refused by name.  `--strict` refuses COMPLEX (tests/p10/cplx1, cplx2, cplx3, cplxabs, cplxmath, cplxchar, cplxerr, cplxio, cplxget, cplxcnv, cplxbif, cplxini, cplxpoly, cplxpic, which F prints the same, and cplxret) |
| `LOCATE v FILE(f) [SET(p)] [KEYFROM(e)];` (PL/I (F)'s, GC28-8201-4 Section J; G App. D leaves it out) | ALLOCATE, then WRITE FROM | v, a level-1 BASED variable, allocated as ALLOCATE allocates it -- its REFER members set, its INITIAL given -- in the file's next record, zeroed, and its pointer set (SET's, or v's own BASED one); the record, as long as that generation, is written before the file's next LOCATE or WRITE, or at its CLOSE.  A SEQUENTIAL OUTPUT file only (ERROR, ONCODE 1009, otherwise); KEYFROM's key is a KEYED file's, and a key there already is KEY (52) when the record is written.  `--strict` refuses it (tests/p10/locate, which PL/I (F) on TK5 prints the same) |
| `READ FILE(f) IGNORE(n);`, and `READ FILE(f);` (PL/I (F)'s; G App. D leaves them out) | READ INTO a variable not used | n records passed over, none if n < 1; ENDFILE at the dataset's end, as a READ raises it; a SEQUENTIAL file, no KEY, KEYTO or SIZETO.  A READ with none of INTO, SET and IGNORE is IGNORE(1), as F has it.  `--strict` refuses both (tests/p10/locate) |
| `DCL C PIC 'AA9X';`, a character-string picture (PL/I (F)'s, GC28-8201-4 Section D; G 4.6.6.1 has numeric pictures only) | CHARACTER(n), its characters checked with VERIFY | X, A and 9 alone, an A or X among them: CHARACTER(n), n the picture's characters, its value assigned as a CHARACTER(n)'s -- left-adjusted, padded, cut -- and then checked: X any character, A a letter A to Z or a blank (a lowercase letter is not one, as on F), 9 a digit or a blank.  One that does not fit raises CONVERSION, ONCODE 618 (625 for P-format input), ONSOURCE the string, tried again with the ON-unit's ONSOURCE on a normal return, as for a numeric picture.  A P format item of one writes and reads the characters; VALID checks them; a STATIC INITIAL that does not fit is refused.  `--strict` refuses it (tests/p10/picchr, which F prints the same) |
| `DCL F PIC '-9V.99ES99';`, a floating-point picture (PL/I (F)'s, GC28-8201-4 Section D) | FLOAT DECIMAL(p), written with an E format item | a mantissa field and an exponent field, numeric pictures of G's characters, E (an E in the characters) or K (none) between; the mantissa has no CR, DB, parentheses or `>`, the exponent no V and at most three digits.  The value is FLOAT DECIMAL(p), p the mantissa's digits; assigned, its first significant digit is put in the mantissa's first digit position and the digits after the last truncated, as F has it (0.99999 is ` 9.99E-01`), the exponent that of the point at the V, or after the last digit without one.  A sign the field cannot show, or an exponent too long for its field, is SIZE where enabled.  P format items, VALID, STATIC INITIAL and A of a pictured value (its characters) take it; P-format input raises CONVERSION 622.  `--strict` refuses it (tests/p10/picflt; F's short hexadecimal float truncates a little lower, ORACLE-NOTES) |
| `DCL A PIC '99T9', B PIC 'YY9';`, the overpunched-sign picture characters T, I and R and the zero-blanking Y (PL/I (F)'s, GC28-8201-4 Section D) | a sign character (S, CR) beside the digits | T, I and R are digit positions whose character carries the sign: T always, I when the value is >= 0, R when it is < 0, as the card code's 12- and 11-zone digits -- { and A-I for +0 to +9, } and J-R for -0 to -9, EBCDIC's characters C0-C9 and D0-D9, whose graphics ASCII has too; elsewhere the plain digit.  One to a field, none with another sign character.  Y is a digit position whose 0 is a blank.  Edited and validated as G's 9 is, then the character changed, so input takes what output gives: a 0 in a Y position does not validate, as on F.  `--strict` refuses them (tests/p10/picover, which F prints the same) |
| `DCL A PIC '99F(2)';`, the scaling factor F(n) at a numeric picture's end (PL/I (F)'s, GC28-8201-4 Section D) | a V, and a FIXED DECIMAL variable for the scale | the value is the character string times 10**n: the picture's scale is its digits after V less n, so 99F(2) is FIXED DECIMAL(2,-2) and 99F(-5) is (2,5), the scales of the negative-scale and scale-past-precision rows.  n is signed, at most three digits, and the scale it makes is held to -128..127 (F's System/360 limit of 15 digits in all is not kept, as the negative scales do not keep it); not in a floating-point picture.  `--strict` refuses it (tests/p10/picscale, which F prints the same) |
| `DCL A FIXED DEC(5,-2);`, a negative scale factor, -128 to -1 (IBM's, GC28-8201-4 Section F; G App. D.5.1 leaves it out), FIXED BINARY's too | FIXED DECIMAL(7) and the value kept a multiple of 100 | the value a multiple of 10**-q (2**-q), p digits of it held: FIXED DECIMAL(5,-2) holds 1234567 as 1234500.  Arithmetic, conversion and the built-ins follow G's precision rules with q as it is, so a / whose scale comes out negative is taken (decimal and binary), as IBM's compilers take it.  Its characters are the digits held, F and the scale factor, in p + 3 + its digits, right-adjusted: `-12345F+2`, as PUT LIST, PUT DATA and conversion to CHARACTER write it.  To binary the scale is ceil(q * 3.32) by its magnitude, -7 for -2, and a decimal operand of binary arithmetic is converted to that first: A + D, D FIXED BINARY, is 1234432 + D for A's 1234500, as F gives it.  ROUND keeps G's result scale, n (F's manual keeps x's).  `--strict` refuses it (tests/p10/negscale, which F prints the same).  A scale past the precision, to 127 (31 for FIXED BINARY, its word's), the same way: FIXED DECIMAL(3,5) holds 0.00123, written "123F-5"; a / may give one, A / 3 FIXED DECIMAL(15,17), and a binary's converted decimal scale is no longer cut to its precision (tests/p10/scalebig, which F prints the same) |
| `CALL IHESRTA(sort, record, storage, rc [, prefix]);`, IHESRTB-D with E15 and E35 exits after rc, and `CALL IHESARC(n);` (PL/I (F)'s sort interface, GC28-6594 Chapter 14); `CALL PLISRTA(...)` to PLISRTD, with a prefix, a message level and a technique after the exits, and PLIRETC (IBM's later names) | a sort written in PL/I | taken where the name is undeclared, BUILTIN, or an ENTRY compiled elsewhere.  The SORT statement's FIELDS=(b,l,f,s,...) or FIELDS=COPY, FORMAT, SIZE and FILSZ (exact: another number of records fails the sort; E estimates), SKIPREC, and CKPT and EQUALS (no use here); types CH (the machine's character codes: ASCII here, EBCDIC on S/370), BI (from a bit, b.x and l.y), FI and FL (the machine's integers and floats), PD, ZD.  The RECORD statement's TYPE=F (each record padded or cut to LENGTH's first) or V (at most that, its positions counting the four bytes of length).  SORTIN and SORTOUT -- the prefix's 1 to 4 characters in place of their first -- are data sets as a RECORD file's, by DD_ in the environment as any title is; A and C read SORTIN, A and B write SORTOUT.  E15, a function, gives a record a call, its return code 12; any other ends the input.  E35, passed each sorted record as its argument, stops them with 8.  An exit's return code is 0 as it is called (F's), and the program's own (PLIRETC, IHESARC): the step's return code is the last one set, as on F.  Records with equal keys keep the order they came in.  rc is 0, or 16 when the sort fails: a statement it cannot read, a data set it cannot open, or 16 from an exit (IBM's later rule; F's Sort/Merge passes over an exit's 16 and abends on a bad statement), with a message on stderr, Sort/Merge's SYSOUT.  An E15 that has set its code to end may reach its END, as F's own example does.  `--strict` refuses them (tests/p10/sortd and sortabc, which F prints the same; sortplis) |
| `CALL IHEDUMC(n);` (and IHEDUMJ, IHEDUMP, IHEDUMT), `CALL PLIDUMP(options, title);`, `CALL IHECKPS(ddname, checkid, org, code);` (PLICKPT), `CALL IHECKPT;`, `CALL IHEREST;` (PLIREST), `CALL IHERESN;` (PLICANC) -- PL/I (F)'s dump and checkpoint/restart calls, GC28-6594 Chapter 14, and IBM's later names | PUT and the program's own messages | SLOW-32 has no storage dump that means anything and no checkpoint or restart.  A dump is what the run time knows -- its number or PLIDUMP's title, the line it was taken at, the ON-units established (the latest first, SNAP and SYSTEM marked) and the files open, their attributes, position and title -- written to the PL1DUMP data set (PLIDUMP's to PLIDUMP), a blank line after each; no calling trace is kept.  IHEDUMC and IHEDUMJ go on, IHEDUMP and IHEDUMT end the program as an ABEND does (no FINISH, exit status 1); PLIDUMP's options are read left to right, the rightmost of a contradiction taken: T, F (NT, NF) choose the parts, S or E ends, C goes on.  A dump that cannot be written ends the program, as F's U3000 does.  No checkpoint is taken: IHECKPS's code is what F gives with no checkpoint DD, 12 when the ddname is the default SYSCHK (null or omitted), 8 when one is named; IHECKPT, IHERESN and PLICANC do nothing; IHEREST ends the program as F's does when no restart can be made (U4092).  `--strict` refuses them (tests/p10/ckptf, which F prints the same; tests/p10/dumps, restart) |
| `(CHECK(A, S, L, P)): X: PROC ...;`, `ON CHECK(A) ...;`, `SIGNAL CHECK(A);`, `REVERT CHECK(A);` -- the CHECK condition (PL/I (F)'s, GC28-8201-4 Section H; G App. D.2.3 leaves it out) | PUT DATA where the program wants to see a value | A CHECK or NOCHECK prefix, on a PROCEDURE or BEGIN statement, names variables (not parameters, DEFINED or BASED ones), labels and entries known there; NOCHECK takes a list (F refuses one without, IEM0244I).  In its scope -- the block and those it contains, NOCHECK(name) aside -- CHECK is raised for a variable after each statement that changes it (assignment, a pseudo-variable's, GET LIST and EDIT, PUT STRING, REPLY, READ INTO and KEYTO, a SET, an argument passed by reference), in the order the names appear; for a DO group's control variable at each value it takes, for a data list's repetitive specification's once after the statement; for GET DATA in the order the names are read, and for a name a CHECK prefix anywhere names unless a NOCHECK here says otherwise (F's Programmer's Guide); for a label before its statement (not a DECLARE's or a FORMAT's); for an entry before each call by its name.  A structure is checked member by member; an array whole, when an element changes.  The standard action prints on SYSPRINT -- its current line ended, a blank line, then a variable's name and value data-directed or a label's or entry's name, on a line of its own -- ONCODE 511 for a variable, 510 for a label or entry.  `--strict` refuses it.  A member of an array of structures is not yet taken (tests/p10/check1, check2, which F prints the same) |
| `PUT STRING(SUBSTR(c, i [, j])) ...` (PL/I (F) takes it; GC28-8201-4 writes STRING(character-string-name)) | PUT STRING into a variable, then assigned to SUBSTR | the characters put, at most c's maximum length, assigned to the pseudo-variable as `SUBSTR(c, i, j) = ...` assigns them -- i and j evaluated then; c a CHARACTER variable or element of a constant length (tests/p10/pstrsub, which F prints the same) |
| `DCL 1 Q, 2 B(N) FIXED BIN(31), 2 C CHAR(K), 2 T(2), 3 V(K) CHAR(1);` -- members of an AUTOMATIC structure with bounds and lengths by expressions (IBM's: GC28-8201-4 keeps only STATIC from adjustable extents; G 4.x takes them for AUTOMATIC arrays alone) | an AUTOMATIC array, or BASED storage of one's own | as the block is entered, every extent of the structure and its members is evaluated in order, then the structure is laid out: each member at its alignment, in order, as one with REFER is (IBM's mapping pairs them; a record of it shared with PL/I (F) needs the same members' order and alignment), its storage taken from the stack and zeroed, so a VARYING member is '' and an EVENT incomplete.  The extents keep their values for the block's life (the expressions' variables may change).  A member's references, cross-sections across arrays of structures, `R = Q` member by member (R LIKE Q), a scalar to the structure, PUT and GET LIST, PUT DATA, LBOUND, HBOUND and DIM of a member in an array of structures (by its structures' dimensions first), record I/O by its bytes, and up-level use by inner procedures and ON-units (their area holds its address and extents; the layout is found again there).  INITIAL on a member as on an array (above).  Not yet: INITIAL on a member in an array of structures, AREA members, unions, DEFINED on it, STRING and UNSPEC of it whole.  `--strict` refuses it.  PL/I (F) on TK5 agrees, SUM aside (tests/p10/adjstr, adjup, adjio) |

| `SUBSCRIPTRANGE` (`SUBRG`), `STRINGRANGE` (`STRG`), `STRINGSIZE` (`STRZ`): IBM's checkout conditions (P10) | none (G App. D.2.3 leaves them out) | disabled unless a prefix or `--prefix` enables them; checked where enabled, as SIZE is (SLOW-32 traps nothing); SIGNAL of one disabled is a null statement, as G 6.5.1.3 has it for its own and PL/I (F) does.  ONCODEs 520, 350, 150 (IBM's).  SUBSCRIPTRANGE: each subscript of an element reference against its dimension's bounds; the standard action a comment and ERROR, and a normal return from its ON-unit ERROR too (PL/I for MVS & VM, Enterprise; PL/I (F) leaves the reference undefined).  STRINGRANGE: SUBSTR, as a function and as a target, outside its string; a comment and on; on a normal return the arguments are forced within the string (m = MAX(i,1), n = MAX(0, MIN(j+MIN(i,1)-1, k-m+1)), k-m+1 without j), k the length before the ON-unit -- an ON-unit that changes a VARYING string's length is not seen.  Where STRINGRANGE is disabled, SUBSTR as a target outside its string is still G's ERROR (ONCODE 3).  STRINGSIZE: a character or bit string assigned to a shorter target (a SUBSTR target's length included); a comment, then the string cut.  Not yet raised for an EDIT A(w) or B(w) field too narrow (IBM raises it there) |
| `(c): stmt`, a condition prefix on any statement (IBM's) | a BEGIN block around it | the prefix holds for that statement alone: an IF's test, not its THEN or ELSE units, a DO's specification, not its group.  Not on DECLARE, DEFAULT, ENTRY, FORMAT or END (refused).  Prefix and label in either order, as G's grammar has them for a PROCEDURE or BEGIN (CH2, CH3, CH16: the permutation operator); PL/I (F) wants the prefix first and ignores one after a label (IEM0116I), so p10's tests put it first |
| `DO I = 1 TO 5, 7, 10 TO 20 BY 2 WHILE(...) ...;`, several specifications (full PL/I's, P10), in a DO group and in a repetitive data item | one DO group each, the body written again | each specification in turn, as G runs one (6.4.4): its start, TO and BY evaluated when it begins (so a TO naming a variable the body changes sees the change at the next specification, not in its own), its WHILE before each pass and UNTIL after it; when one ends -- its test fails, UNTIL holds, or a single value has had its pass -- the next begins.  LEAVE leaves them all, ITERATE goes to the step of the one running |
| `PUT DATA(list)` (IBM's data-directed output, P10) | `PUT LIST('A=', A)` written out | each scalar the list names as `NAME= value`: the name qualified in full, the subscripts of every level after it (`Y.Q(1,-3)`), an array element by element in row-major order -- a member array named whole too, `PUT DATA(Q.B)` (tests/p10/pdmemb) -- a structure member by member; the value as PUT LIST writes it, but a string quoted on a PRINT file too, and a PICTURE value as its characters; items placed as PUT LIST places them; a semicolon after the last, no blank before it (GC28-8201-4 Figure 9-2; PL/I (F) on TK5 writes every line and column as pli does).  A subscript in the list is evaluated once.  Not yet: `PUT DATA;` with no list (every variable the block knows) |
| `GET DATA(list)` (IBM's data-directed input, P10) | `GET LIST` of each target in a known order | the stream is `name = constant` assignments in any order, separated by blanks or commas, a semicolon after the last; each name fully qualified, subscripts integer constants; the list names whole variables, arrays and structures (not elements, not BASED ones), and the stream may set any element of them, a constant read as GET LIST reads one.  A name not in the list, not fully qualified, or with subscripts of the wrong number or outside the bounds raises NAME(file) (ONCODE 10): its field is skipped, the standard action a comment, and the GET goes on; DATAFIELD gives the field as it was read, through the delimiter that ended it (`Z= 'ABC',`), as PL/I (F) gives it.  Bad subscripts on a known array's name are NAME's as PL/I for MVS & VM has it; PL/I (F) raises ERROR there (IHE026I), its book speaking only of names without a counterpart.  On a GET STRING, ERROR (ONCODE 1018) instead.  Not yet: `GET DATA;` with no list |
| `CONTROLLED` (IBM's storage class, P10; SC26-3114-01 ch. 8) | BASED and a pointer of one's own, or an AUTOMATIC in a BEGIN block | ALLOCATE pushes a generation and FREE pops one (with none, no action); ALLOCATION(x) is how many, FIXED BINARY(31) as PL/I for MVS & VM has it (PL/I (F)'s is BIT(1), whether there is one).  Each generation keeps its own bounds and length: an array's bounds and a string's length by an expression are evaluated at ALLOCATE where the variable is declared, an asterisk takes the current generation's (none: ERROR), and ALLOCATE may give its own, `ALLOCATE A(0:N)`, `ALLOCATE S CHAR(N)`, `ALLOCATE A(*)`; INITIAL the ALLOCATE's, else the declaration's.  A string declared with a constant length keeps it (another in ALLOCATE is not yet taken).  The storage is the run time's heap (pli_ctl_alloc: a header of the generation below, the bounds and the length, then the data), the variable's anchor a STATIC word, one for every compilation if EXTERNAL.  A CONTROLLED parameter's argument is a CONTROLLED variable described alike, asterisks matching anything, passed as its anchor's address, so that ALLOCATE and FREE of the parameter are of the argument's generations.  A reference with none allocated is undefined, as IBM's.  Not yet: ALLOCATE of a structure described by level numbers, bounds by expressions within a CONTROLLED structure, AREA or GRAPHIC in ALLOCATE |
| `/` between FIXED BINARY values, or one and an integral FIXED DECIMAL (IBM's, P10; SC26-3114-01 Table 15) | `DIVIDE(x, y, p)`, or `MOD` | the quotient FIXED BINARY(31, 31-p+q-s) (p, q the dividend's precision and scale, s the divisor's): x's word shifted left 31-p places, which it holds, and divided, truncated toward zero -- 7/2 of FIXED BINARY(15) values is 3.5 (3.50000 printed), of FIXED BINARY(31) values 3.  A negative scale (a divisor with more fraction than the dividend leaves room for) is taken, as below: FIXED BINARY(31) 2300 / FIXED BINARY(15,5) 1.5 is FIXED BINARY(31,-5), 1504 (15F+2 printed), as F has it.  PL/I (F) on TK5 agrees in every digit (tests/p10/bindiv) |
| `FIXED BINARY(p,q)`, a binary scale factor (IBM's; G App. D.5.1 keeps it for FIXED DECIMAL) | FIXED DECIMAL(p,q) | the word holds the value times 2**q, 0 <= q <= p (others not yet taken).  Sums align the scales, products add them, comparisons are at the greater; converted to decimal at IBM's precision, ceil(p/3.32)+1 digits and ceil(q/3.32) places (3.5 in FIXED BINARY(31,16) prints 3.50000), exactly and then truncated; to binary integer, FLOAT, BIT (the integer part, p-q bits) and characters likewise.  FLOOR, CEIL, TRUNC, ABS, SIGN, MAX, MIN, MOD, DIVIDE, ADD, MULTIPLY, SUBTRACT, BINARY, FIXED and RETURNS take it; ROUND of binary is refused as G refuses it.  A result needing a binary scale past 31 -- `(A/2)*(A/2)` of FIXED BINARY(15) values -- is not yet taken (PL/I (F) compiles it and raises FIXEDOVERFLOW) |
| several external procedures in one source (IBM's, P10; G 2.4.1's unit is one procedure) | one source each, on compile.sh's command line | Enterprise PL/I's reading: a package with EXPORTS(*) and no declarations of its own.  Each procedure is linked by its own name, as if compiled alone, and knows the others as entries; a name it uses undeclared is declared in it (implicit declaration, as alone).  `*PROCESS` cards between them -- PL/I (F)'s batch of compilations -- are passed over.  Anything but a procedure after an END is refused.  PL/I (F) on TK5 agrees (tests/p10/multproc) |
| an `ENTRY` with no descriptor list called with arguments (IBM's; G 4.6.5.9 Case 2.2 gives it none) | `ENTRY(descriptors)` | a procedure of that name in the same source is the one called, its parameters converting the arguments as declared; else each argument goes as to a null descriptor, as it is -- a variable's own storage, an expression's dummy of its own type -- as IBM's compilers pass to an entry they know nothing of |
| `NAME: ENTRY(params) RETURNS(...);`, a secondary entry point (IBM's, P10; G App. D leaves it out) | a procedure each, the shared code a procedure they call | each ENTRY of an external procedure links by its name, as the procedure does -- s32-ld resolves it like any; the procedure's body is compiled once, as NAME.body (local), and the procedure's name and each entry's are stubs: each takes its own parameters and RETURNS, and calls the body with the entry's number, its arguments in the body's places and 0 for the parameters it lacks.  The body goes on at the ENTRY statement of the entry called; reached in turn, an ENTRY statement is passed through.  RETURN(x) converts x to the RETURNS of the entry called (IBM's rule).  A parameter the entry called lacks is not to be used (IBM's, undefined).  ENTRY statements stand in the procedure's own block.  An internal procedure's entries are called with the static link the procedure is, which the stub passes on; RETURNS(*) as a procedure has it, the stub passing the caller's pair.  PL/I (F) on TK5 agrees (tests/p10/secentry, intentry) |
| `DO P = HEAD REPEAT P->NXT WHILE(P ^= NULL);`, a control variable not arithmetic (IBM's, the Optimizer's and later, SC26-3114; G 6.4.4 has it arithmetic) | `P = HEAD; DO WHILE(P ^= NULL); ... P = P->NXT; END;` | with REPEAT or with no TO, BY or REPEAT, the control variable is any scalar -- POINTER, CHARACTER, BIT, ...: assigned, tested by WHILE, the body, UNTIL, then assigned the REPEAT value, as G's REPEAT does with a number.  With TO or BY it is arithmetic still.  PL/I (F) has no REPEAT (IEM0182I on TK5) |
| implicit conversion among computational types (IBM's, P10; G App. D.7.2 forbids it) | an explicit conversion: assign to a variable of the type wanted, or `CHARACTER`, `BIT`, `DECIMAL`, `BINARY` | an operand of the wrong kind is converted as assignment would convert it.  `+ - * / **` and prefix `+ -`: characters to FIXED DECIMAL(15,0) (G 9.2.3.2's converted precision; beside a float, straight to a float of its base), bits to FIXED BINARY(31).  `\|\|`: unless both are bits, both to characters (`N \|\| 'X'` of a FIXED BINARY(15) 7 is `"        7X"`).  Comparisons: arithmetic with a string arithmetically, bits with characters as characters.  `& \| ^ &: \|:` and IF/WHILE/UNTIL tests: arithmetic (its integer part) and characters (their 0s and 1s) to bits; a test of a BIT(n) is true if any bit is 1.  String built-ins: LENGTH, SUBSTR, INDEX and REPEAT take a binary number as its bits (LENGTH of FIXED BINARY(15) is 15) and a decimal one as its characters; TRIM, TRANSLATE, VERIFY, SEARCH, TALLY, REVERSE and COPY take characters.  Arithmetic built-ins convert string arguments.  Also PL/I (F)'s REPEAT(s, n), s and n copies more.  PL/I (F) on TK5 agrees in every value (tests/p10/implconv) but two: a blank string is 0 by G (9.6.1.8 Case 2.1) where F raises CONVERSION, and characters to `**` are FLOAT by G's rule where F has `C ** 2` FIXED and faults on `C ** 3` (tests/p10/convspec).  Its string constants F converts at compile time, at their own precision |
| `POLY`, `ERF`, `ERFC`, `COUNT`, `NULLO` (PL/I (F)'s built-ins G lacks, P10; GC28-8201-4 Section G) | a loop; none | POLY(a, x): a(m) + a(m+1)*x + ... + a(n)*x**(n-m), a one-dimensional array and x an element (an array x is not yet taken), float of their common type.  ERF and ERFC as the other mathematical built-ins, by the C library's erf and erfc.  COUNT(file): the data items the last GET or PUT on the file transmitted, FIXED BINARY(15) (a PUT DATA item, name and value, one).  NULLO: the null offset, -1, which no offset into an area is; POINTER of it is NULL and OFFSET of NULL is it.  CONJG is COMPLEX's (above); PRIORITY (tasking) stays out with what it belongs to.  PL/I (F) on TK5 agrees (tests/p10/fbif) but for its truncating float conversion |
| `--prefix=c,...` (pli and compile.sh), IBM's PREFIX compiler option | prefixes on the external procedure | the conditions named enabled wherever no prefix disables them: `--prefix=SUBRG,STRG` checks every subscript and SUBSTR of a program |

Not taken yet: PUT/GET DATA with no data list, `+=` and its kin, the Optimizer's and later built-ins -- P10-P12 of
docs/plans/pli.md.
