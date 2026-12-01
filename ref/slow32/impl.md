# What this implementation defines

X3.74-1987 (Subset G) section 1.5.2 lists 48 things the
implementation defines, and requires them documented.  This file is
that document, filled in as each is decided; an item not listed here
is not decided yet.  "S/370" is pli370's answer where it differs.

| G 1.5.2 | Item | SLOW-32 |
|---|---|---|
| 1 | Restrictions on the size of constructs | identifiers: no limit below 31; external names: 8 characters, the S/370 linkage editor's (checked on SLOW-32 too, so a program means the same on both); 15 dimensions |
| 2 | Case mapping of identifiers | identifiers are folded to upper case: `abc` and `ABC` are one name |
| 3 | External names from identifiers | an external procedure, an exported one of a package and an EXTERNAL variable link by their names (8 characters at most); an internal procedure as `HOST.NAME`, a package's unexported one as `PACKAGE.NAME`, both local to the object; an EXTERNAL variable no INITIAL defines is a common symbol, the linker making one of all |
| 10, 11 | UNSPEC | a variable's storage as it is in memory, from its first byte's high-order bit: on SLOW-32 a word's low-order byte first (little-endian); S/370's are big-endian |
| 12 | Length of TIME and DATETIME | TIME is hhmmssttt, 9 characters; DATETIME yyyymmddhhmmssttt, 17 |
| 13 | Extralingual characters | `$ @ #` are letters in identifiers (PL/I (F)'s); NOT is also `~` and `¬`, OR also `!` and `¦` |
| 14 | Collating sequence | the target's character codes: ASCII on SLOW-32, EBCDIC on S/370 |
| 17 | Default precisions | FIXED BINARY(15), FIXED DECIMAL(5,0), FLOAT BINARY(21), FLOAT DECIMAL(6) -- PL/I (F)'s |
| 18 | Maximum precisions | FIXED BINARY 31, FIXED DECIMAL 15, FLOAT BINARY 53, FLOAT DECIMAL 16 -- PL/I (F)'s, so a program within them means the same there |
| 19 | Precision of integer-type | FIXED BINARY(31): LENGTH, INDEX, SIGN and the like return it |
| 20 | Accuracy and range of FLOAT | the machine's: IEEE single for FLOAT BINARY(p <= 21) and FLOAT DECIMAL(p <= 6), IEEE double past them (S/370: short and long hexadecimal); arithmetic at the result's size, the mathematical built-ins in double |
| 23 | Digits in a float's exponent, edited | two, three when the exponent needs it (an IEEE double's reaches 308) |
| 26 | Default AREA size | 1000 bytes, PL/I (F)'s |
| 28 | Use of AREA size | an AREA(n) is a word of n, a word of bytes in use and n bytes; ALLOCATE IN takes word-aligned bytes in turn, FREE IN gives back only the last; AREA is raised when the bytes are gone |
| 33 | Standard system action for ERROR | a line on stderr (`pli: ERROR condition raised: ...`), FINISH, exit status 1 |
| 38 | Representation of a dataset | a stream file is text: a linemark is a newline, a pagemark a form feed, a carriage return (SKIP(0)) a carriage return |
| 44 | Default LINESIZE, STREAM OUTPUT | 120 |
| 45 | Default PAGESIZE, PRINT | 60 |
| 46 | Default tab positions, PRINT | 1, 25, 49, 73, 97, 121 -- PL/I (F)'s IHETAB, with 1 first, which G's PUT-LIST needs to begin a line's first item in column 1 |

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
