# pli370: the plan

## Where it starts, and why now

The SLOW-32 tree's pli is at its milestone P1 (the programs in
`tests/p1`) and goes on to P2, PL/I's data: FIXED DECIMAL with a scale,
FLOAT, BIT strings and the conversions.  Its plan (`docs/plans/pli.md`
there) had pli370 begin either after P7 or at P3 -- storage and
procedures -- and the decision is P3: begin now, so that the storage
model is designed with S/370 in view, and the run time does not
harden around one machine.  The two trees go back and forth:

- **Front-end changes are made in pli first**, gated there, and pulled
  here by hand (PROVENANCE.md), as pasc370 does with p7.  A front-end
  defect found here is reported to that side and fixed there; until
  the pull, `docs/FRONTEND-NOTES.md` here says what was found and
  what was done meanwhile.
- **What S/370 needs from the design comes back the other way**:
  decisions that both sides must make the same -- the storage model
  of P3, the conditions of P4, decimal in P2 -- are written down here
  first when this side meets them first.

## The machine and the bar

MVS 3.8j on TK5, with its own IFOX00 and IEWL, as fort370, cobc370 and
pasc370 have it; mvsops (`~/mvsops/bin`: tk5-up, tk5-run, tk5-down,
tk5-status, tk5-extract).  The bar is IBM PL/I (F) (IEMAA, SYS1.PL1LIB)
on the same system: `tools/plfrun prog.pli` compiles, links and runs
a program with it and prints its SYSPRINT.  Every program in `tests/p1`
already has PL/I (F)'s output beside it (`.plif`), and `ORACLE-NOTES`
says where G and PL/I (F) part (MOD's sign; function results typed by
the name's defaults in (F)).  Seven of the twelve that (F) can take
are byte-identical to pli's SLOW-32 output, so the first target is
plain: the same bytes on MVS.

## The parts

- **Front end:** `src/`, the copy.  `pli.c` is one translation unit
  that includes the HIR headers; here it includes fort370's S/370
  versions instead (fort370's `backend/`: `hir_burg_s370.h`,
  `hir_codegen_s370.h`, `hir_regalloc_s370.h`, `s370_hfp.h`,
  `s370_rtnames.h` and the shared `hir*.h`), copied with their commit
  recorded in PROVENANCE.md, with fort370's contract headers
  (`src/f77_shim.h`, `src/f77_contract.h` there) in place of SLOW-32's.
  How pli.c picks its back end is the first decision; fort370 marks
  its S/370 differences with `F77_TARGET_S370`.
- **Back end:** fort370's, which already allocates for four FPRs,
  addresses through base and displacement, emits BXLE, and calls C
  through cc370's convention.  Its `docs/BACKEND.md` is required
  reading -- above all its Storage section.
- **Run time:** `ref/slow32/libpli.c` is the SLOW-32 one (SYSPRINT by
  G's PRINT-file model, the conversion of fixed values to characters,
  the string operations).  On MVS it is built with cc370 for libc370,
  as fort370's `runtime/s370` is; fort370 generates its MVS run time
  from the SLOW-32 file by asserted textual replacements (`port.py`) so
  the copy stays a copy -- the same is right here.  cc370 mangles C
  names to eight characters: every run-time entry needs an asm label
  (fort370's `s370_rtnames.h` table).

## What PL/I adds to fort370's back end

**Storage is dynamic.**  fort370 gives each unit one static area
(save area, constants, scalars, temporaries, arrays) because Fortran 77
has no recursion.  PL/I has recursion and AUTOMATIC storage in every
block, so each procedure activation needs its own frame: R13 at a
frame carved from a stack, the save-area chain through it.  BACKEND.md
saw this coming: "A stack model (R13 -> a frame carved from a
GETMAINed stack, for languages with recursion) changes only the
prologue, the epilogue and where the far arrays go; the body code is
the same D(X,13) either way.  It is not built, but the emitter keeps
that door open by never assuming the area's address is a constant."
Building it is the first real work.  Things it must cover, each with
a test in `tests/p1` already:

- recursion (`fact.pli`);
- AUTOMATIC INITIAL evaluated on each entry (`init.pli`,
  `gotos.pli`'s BEGIN);
- STATIC as a static area or CSECT, INITIAL in the image (`init.pli`);
- the run-time-sized temporaries pli makes with the HIR's GETSP and
  SETSP (a CHARACTER(*) operand of `||`, `calls.pli`): on S/370 they
  move the stack top kept in the frame;
- the hidden length word pli passes after each CHARACTER(*) argument
  (`calls.pli`);
- the C stack pointer cc370 keeps in word 76 of the save area: the
  stack PL/I frames come from may be the same one.

**Up-level references** -- an internal procedure using its parent's
AUTOMATIC variables -- are P3 on both sides and refused by pli today.
The choice (a static link in the frame, or a display) is made once,
for both machines.  Made (2026-12-01, pli's P3a, agreed here): a
static link.  A procedure with internal procedures has one up-level
area in its storage: word 0 its own incoming link, then the AUTOMATIC
variables and the parameters' addresses (and CHARACTER(*) lengths)
that inner procedures use.  Every internal procedure takes its
parent's area as a hidden argument, after a function's result address
and before the parameters; a level further is one load of word 0.  On
S/370 the link is one more word of the OS parameter list, and the
area an ALLOCA like any other: in a RECURSIVE parent's frame its
address is stored at the call (S1).

**Names.**  pli links an internal procedure as `HOST.NAME`, which
IFOX00 does not take: internal procedures need local labels of eight
characters or fewer.  External names are already held to eight
characters by pli.

**Packed decimal (P2).**  FIXED DECIMAL in packed decimal, the
arithmetic in line: AP, SP, MP, DP, ZAP, CP, and ED/EDMK for the
conversion to characters, as cobc370 emits them.  The SLOW-32 side
does it in software through cobol/'s run time; the precision rules
(G 9.2.3, 9.4.2) are the front end's and the same on both.

**Conditions (P4).**  On SLOW-32 the compiler emits the tests; here
FIXEDOVERFLOW, ZERODIVIDE, OVERFLOW and UNDERFLOW come from program
interruptions through SPIE, as PL/I (F) takes them (fort370 has an
`f77spie` already).

**Characters and FLOAT are the machine's.**  EBCDIC collates digits
after letters; comparisons, COLLATE and TRANSLATE go through the
target's codes, never ASCII arithmetic.  FLOAT is hexadecimal; fort370's
`s370_hfp.h` converts text to HFP.

## Milestones

**S0 -- hello on MVS.**  The host build of the front end on fort370's
back end; `hello.pli` to IFOX00 assembler, assembled, linked with a
first run time (SYSPRINT through libc370 stdio), run on TK5, printing
`hello.plif`'s bytes.  A test runner in the shape of fort370's and
pasc370's (assemble, link, run on TK5, compare).

Done 2026-12-01.  The first decision, how pli.c picks its back end:
`-DPLI_TARGET_S370`, under which pli.c includes fort370's headers
from `backend/` and three of pli370's own around them (`s370/`): what
pli asks of the HIR that fort370's older copy lacks, the few symbols
of fort370's front end its code generator reads (empty), and the
emission.  Two changes to fort370's back end, marked `pli370:` --
the run time's names and `MAIN`, and `EXTRN` for external data
(PROVENANCE.md).  The program is linked on the host by cc370 and put
aboard through fort370's HEXIN, as pasc370 does (`tools/run370.py`),
with SYSPRINT going to the printer as PL/I (F)'s does, so what it
prints is compared with `.plif` byte for byte (`tests/run370.sh`).
Found for S1 besides the storage model: STATIC INITIAL images are in
the host's byte order (`docs/FRONTEND-NOTES.md`), and as370 encodes
`[` and `]` as CP037's X'BA' and X'BB', which TK5's printer prints as
other characters (`chars.pli`), while the brackets PL/I (F) read from
the card reader print as brackets: the system's own code page (which
codes Hercules' table gives them is still to be measured) is the
target's, so string constants should be written in it.  (Measured since: the card reader gives
X'AD' and X'BD', as pasc370 found; S1 writes those.)

**S1 -- the storage model.**  Frames on a stack, the save-area chain,
recursion, AUTOMATIC and STATIC, BEGIN blocks, the run-time-sized
temporaries.  Every program in `tests/p1` runs on MVS and prints what
it prints on SLOW-32 (`.expected`), and so what PL/I (F) prints where
they agree.

The storage model as built (2026-12-01):

- **The PL/I stack** grows down.  The C entry, `main`, carves it from
  the start of libc370's C stack (`S370_PLI_STACK`, 256K; the run time
  asks for a 512K C stack, `__stklen`), and C's own frames go on above
  it.  Every unit's header carries the stack's top and floor
  (`S370_HDR_DTOP`, `S370_HDR_DFLR`, words 176 and 180 after fort370's
  header), passed from caller to callee as cc370's stack pointer in
  word 76 is.
- **A RECURSIVE procedure's storage is a frame on it**, one an
  activation, taken below the caller's top and filled at entry from
  the unit's static area as a template (one MVCL of everything up to
  the far objects: save area, near objects, lists, pool, strings).  The
  body is fort370's, `D(X,13)`, unchanged.  What the template cannot
  hold for a frame is an address inside it: a parameter-list word for
  a frame slot is stored at the call, not assembled (`s370_arg_root`),
  and a far object is reached through an offset added to R13.  A frame
  below the floor ends the program with ABEND U4000.
- **Any other procedure keeps a static area**, as fort370's units do:
  G allows one activation at a time of a procedure without RECURSIVE
  (G 6.3.1), its AUTOMATIC storage is allocated and initialized at each
  entry by the front end's code all the same, and it costs no copy.  It
  passes the stack's top on unchanged.
- **HI_GETSP and HI_SETSP** (the run-time-sized temporaries) are a load
  and a store of the top in the current header, in a static unit as in
  a dynamic one: the temporaries are below the top, a callee's frame
  below them, and the space is given back by the SETSP the front end
  makes at the end of the statement or block.  Nothing checks a
  temporary against the floor yet.
- **BEGIN blocks** are the front end's, in their procedure's storage.

`tests/s370/recur.pli` holds the parts to G's answer (SLOW-32's, run
by its DBT): AUTOMATIC and INITIAL in each activation of a recursive
procedure, a far array in a recursive frame, CHARACTER(*) temporaries
passed down a recursion, a BEGIN block.  Of the 15 programs, 14 run
on MVS to their oracle's answer (`tests/run370.sh`); `init` waits on
the front end (`docs/FRONTEND-NOTES.md`): pli made STATIC images
big-endian under `PLI_TARGET_S370` in its P2b, after the copy, and
their characters are still the host's.  String constants are written
in the system's code page (X'AD', X'BD', X'5F', X'6A' for `[ ] ^ |`,
as pasc370 has them), so `chars` prints its brackets.

**The pull of P2** (2026-12-01; PROVENANCE.md, `8a91f40a`): pli's
data -- FIXED DECIMAL packed, FLOAT, BIT, structures -- and P3a-b.  On
MVS: all of `tests/p1`, `tests/s370` and `tests/p3` (functions
returning strings; up-level references by pli's static link, on S1's
frames with nothing added), and `tests/p2` but for long FLOAT, which
waits on pli's native form (FRONTEND-NOTES.md).  What it took here:
the run time's FIXED DECIMAL conversions keep their 64-bit arithmetic
(a 32-bit `fix_chars` had cut a DECIMAL(15)); `memmove`, which pli
calls for a structure's assignment, by C's convention; and internal
procedures named `#` and a hash of HOST.NAME, since eight characters
of HOST.NAME are not unique (and IFOX00 takes no dot).  Then FIXED
DECIMAL's four operations in line (`s370_dec_inline`): a `pli_dec`
call whose operation and descriptors are constants becomes ZAP, SRP
and AP, SP, MP or DP on a 16-byte work field in the header
(`S370_HDR_DWRK`), and ZAP to the result's precision, with the run
time's semantics: scales aligned, quotient truncated, a zero positive,
a result past its precision truncated (decimal overflow is masked on
the guest; checked against the run time and SLOW-32).  What the work
field cannot hold stays a call; `PLI_NO_DECIN=1` makes every one a
call.  Then the comparison and the conversions to and from FIXED
BINARY (`s370_dec_inline2`): CP on the operands aligned, its condition
code made -1, 0 or 1 by BALR 15,0 and shifts, without a branch; CVD
and SRP up; SRP down and CVB, for an integer part of nine digits at
most (past that the run time, which wraps where CVB would trap).
`tests/s370/decin.pli` holds them at their edges to G's answer.
And assignment (the run time's MOVE: to the target's precision and
scale), negation and ABS, each a ZAP, an SRP and a turned or cleared
sign.

**Against PL/I (F)** (`bench/bench.sh`, `bench/results-2026-12-01.txt`):
five programs of a checksum each, the GO step's CPU on TK5, (F) at its
default and at OPT=2.  Recursion is six times faster here (a frame on
the PL/I stack against (F)'s run-time DSA management), an integer sieve
level, decimal arithmetic 1.6 times slower (it was thirteen before the
assignments were in line), strings 1.6 times slower (seven before
`s370_str_inline`: a move, a VARYING move and a concatenation by MVCL,
a comparison by CLCL, each padding with blanks as the run time does,
and the call kept for the overlap MVCL refuses; `tests/s370/strin.pli`),
and FLOAT with SQRT twice as slow (six before SQRT was a direct call
of fort370's DSQRT in assembler, `runtime/plisqrt.asm`, in place of
the C run time's switch to its C core; `tests/s370/sqrtn.pli`).  FLOAT's conversions are
exact on HFP: out through fort370's `f77dtoa.c`, in through
`s370_hfp.h` (`runtime/port.py`); 204 values printed at six precisions
on the guest match their exact decimal expansions rounded half up, and
text converted there is the host compiler's conversion bit for bit.
FLOAT runs since pli's native form: `tests/p2/floats.pli` is G's
answer but where HFP's chopping shows (EXP370-NOTES).  The
mathematical built-ins are fort370's cores (`runtime/f77math.c`, within
0.7 of a unit): fourteen functions at sixteen digits on the guest are
each the true value rounded, where libc370's libm, used before, missed
the last digit in seven.  ATAND(1E0) stays a unit under 45 in long,
the run time's atan(x) * 180 / pi truncating in HFP's multiply and
divide.

**P3 on S/370** (2026-12-01, pli `e656fad5`): every program of
`tests/p3` runs on MVS to G's answer.  It took no new storage design:
pli's static link, BASED and ALLOCATE (`pli_alloc`), non-local GO TO
(libc370's `setjmp`, whose 64-byte `jmp_buf` fits pli's 84), ENTRY
variables and AREAs run on S1's frames as they are.  One bug of
fort370's back end showed: `s370_hoist_bases` took a rematerializable
value for loop-invariant wherever it stood, and put a base computed
from it in the preheader while the value itself was loaded inside the
loop -- pli makes a STATIC object's GADDR at each reference, fort370's
front end evidently outside the loop (`tests/p3/sinit.pli`'s STATIC
array of structures read garbage).  `s370_pre_operand` copies such a
value into the preheader, or declines to hoist.  fort370 has the same
code, latent.

**P4 on S/370** (2026-12-01, pli `5ee7e166`): conditions.  pli raises
them through its run time, which calls an ON-unit through one function,
`pli_call_unit`, made on S/370 an assembler shim (`runtime/plishim.asm`):
a PL/I unit's prologue reads the PL/I stack's top and floor from its
caller's save area, which a C caller's has not, so the shim walks the
save-area chain back to the latest PL/I one (each now begins with the
mark X'D7D3C9F3') and gives the unit a save area of its own with them.
ZERODIVIDE, OVERFLOW and UNDERFLOW are the hardware's
(`runtime/plispie.asm`): a SPIE exit for interrupts 9, 11, 12, 13 and
15 takes FORTLIB's fixup (fort370's code) and resumes the program at a
trampoline, which raises the condition from the program's own state,
so that an ON-unit may GO TO out of it; one that returns normally (an
UNDERFLOW's) comes back through a deliberate divide by zero, which the
exit knows, to the instruction after the interrupted one, every
register as it was.  The statement's line comes from a word in the
frame's header, which pli's HI_LINE (asked of it; in its P5) stores.
The math built-ins' results are tested for OVERFLOW and UNDERFLOW in
the run time, fort370's cores taking them to the largest number or to
zero without an interrupt.  A divide whose result is unused is no
longer deleted (it may be the ZERODIVIDE), and every string constant
has its NUL.  All of `tests/p4` but for the line numbers of two
hardware conditions, which pli's HI_LINE (its P5a) then gave.

**P5a on S/370** (pli `f066a8a5`): stream files.  pli's run time writes
every byte of a stream file through one function, `put_char`, reads
every line through `get_line`, and opens every data set in
`open_dataset`, as asked; `runtime/port.py` makes the first a record
layer per file (fields it adds at the struct's end): a PRINT file's
records with ASA control as SYSPRINT's were, another stream file's a
record a line.  A TITLE is a DD name (upper case, to its first
character a DD name cannot hold, eight at most).  An EXTERNAL variable
or file declared without INITIAL is a COM section in each compilation
that declares it, which ld370 merges with the CSECT of the one that
has the INITIAL, whichever comes first (tried: as370 takes COM after
all, and ld370 merges it as IEWL does).  The runner gives a test its
`NAME.in` as SYSIN and the DD names in `NAME.dd` scratch data sets, and
holds G's answer as MVS prints it (`tools/grender.py`: SLOW-32's stream
made records as `port.py` makes them, rendered as JES2 and the printer
file and plfrun render them, a page skip one line end however JES2
wrote it).

**S2 -- up-level references and non-local GO TO**, designed with pli's
P3.

**S3, begun 2026-12-01.**  PLI370 (`make mvs`): the same C built by
cc370 at -Os (at -O1 its assembler passes as370's 131,071 statements),
linked without fort370's millicode (its word order chosen by a macro
cc370 does not define, so its `@@NEGDI2` swapped halves on the guest;
libc370's own routines are right).  What it took of pli: the scanner's classes
through `PLI_LEX_KEY`, upper-casing by `toupper`, `%INCLUDE`'s files
through one function -- all three in pli at `0a4e2761`.  Of this side:
on MVS the source is SYSIN and the assembler SYSPUNCH (`select.py`),
the scanner's key a table from TK5's code page to ASCII (`pli_s370.h`),
an identifier's `%INCLUDE` a member of the PDS at DD SYSLIB, an internal
procedure's name hashed over its ASCII characters, and string constants
written in the host's form.  `tools/mvscc.py` compiles programs with
PLI370 on TK5 and holds what it writes to `out/pli-guest` (the host
compiler with the guest's table sizes): all 61 test sources give the
same assembler byte for byte, once pli made a decimal constant
converted to FLOAT its digits as text (`e77c9038`), where a double had
been folded in the host's arithmetic -- IEEE on the host, HFP on MVS.

The run time as a library and a CLG procedure, the same day: PLIRT
(`tools/mkrtlib.py`, fort370's method) is the seven run-time objects and
the 175 libc370 members they and compiled code call, as object decks
in a PDS for IEWL's automatic call; `plirt.o`, some 120 names, is
member PLISTART, which every main program calls first.  The compilation
with OPTIONS(MAIN) carries `PLI@GO`, which goes to `@@CRT0` and which
its END card names.  `jcl/PLICLG.jcl` compiles with PLI370, assembles
with IFOX00, links with IEWL and runs, and deletes the load module as
GO ends.  A string `%INCLUDE` name on MVS ('tail.inc') is a SYSLIB
member too, by its part before the point.  `CLG=1 tests/run370.sh`
runs the suite that way, a program's %INCLUDE texts a PDS at
//PLI.SYSLIB and its separately compiled procedures compiled and
assembled on MVS first (`tools/clg370.py`): 54 of 54 pass, no host in
the loop but to submit the job.  `tools/mvscc.py` gives %INCLUDE's texts the same
way, and all 62 test sources, `incl.pli` now among them, compile on MVS
to what the host writes.

**S3 -- the compiler on MVS.**  PLI370, a load module built by cc370
from the same C, compiles on MVS 3.8j and writes what the host writes
(fort370's `docs/FITTING.md` has what that took there: pli holds a
whole procedure's tree in memory, which is the thing to watch).

**Then** pli's own milestones as they land: decimal, conditions,
stream and record I/O, each held to PL/I (F) on the same machine, and
the timings of GO steps against it, as fort370 has them against
FORTRAN H.

**S4 -- MVS's own data sets** (begun 2026-12-02, after the first
package was built and held back): record files as MVS has them, so a
program reads and writes what other programs on the system do.  First
QSAM, the sequential files ((F)'s CONSECUTIVE); then ISAM and BDAM for
KEYED files, as (F) has INDEXED and REGIONAL; then VSAM, which (F)
never had (it came with OS/VS), as the other organizations' kin.  A
KEYED file on a sequential data set stays pli370's own byte stream.

*QSAM, the design.*  A RECORD file that is not KEYED is the DD's data
set through libc370's record mode (`fopen(..., "rb,record")`: one
`fread` or `fwrite` one record).  What libc370 does, measured on TK5
with a C probe:

- the DCB is the DD's, or the data set's label; a new data set whose
  DD gives none is RECFM=VB, LRECL=136, BLKSIZE=32760, libc370's
  default (where PL/I (F) raises UNDEFINEDFILE, ONCODE 83);
- F: a shorter write is padded, a longer one refused, nothing written;
  V: the caller gives the RDW, and a read returns it; U: a write is a
  block, an empty one refused;
- a missing DD is a NULL `fopen`, UNDEFINEDFILE;
- `"r+b,record"` is refused: no update in place this way.

And what PL/I (F) does with CONSECUTIVE files (a probe through plfrun
with DDs, FB 80 and VB 84): WRITE of the wrong length to F is written,
padded or cut, and raises RECORD -- **21 when the variable is smaller
than the record, 22 when larger**; WRITE past a V file's LRECL is cut,
RECORD 22; a shorter write to V is a shorter record.  READ INTO a
variable smaller than the record raises 21 (its first bytes assigned),
a larger one 22 on F, nothing on V.  REWRITE of a shorter record on V
keeps the record's length.

So:

- INPUT and OUTPUT are streamed, a record at a time (any size of data
  set): READ reads the next record, WRITE writes it at once.  UPDATE
  is held in storage, as now -- read at OPEN, written back whole at
  CLOSE -- so REWRITE, DELETE and WRITE keep G's meaning without
  update in place.
- A record is its data: an F record LRECL bytes, a V record without
  its RDW, a U record its block.  WRITE and REWRITE of a length the
  data set cannot hold write it padded with blanks (F) or cut, and
  raise RECORD as (F) does (G 1.5.2 item 37 leaves it to us).  READ
  is G's 8.7.1.2: any difference of size raises RECORD, a short V
  record into a longer variable too, where (F) is silent -- the
  variable's value is then undefined, and pli370 leaves it as it was.
- The ONCODEs are (F)'s as measured, READ's too since pli `6c282594`
  (it had them the other way round).
- A scalar CHARACTER VARYING is a record of its current characters, as
  in (F): pli's ruling at `6c282594`, which passes WRITE and REWRITE
  the characters and their length and READ INTO a new entry,
  `pli_read_into_var`; a record longer than the maximum raises RECORD
  21, a shorter one does not.

*ISAM, the design.*  A KEYED RECORD file whose DD's data set is
DSORG=IS -- the JFCB's DSORG (RDJFCB), else the label's (OBTAIN) --
is that data set through `runtime/plisam.asm`, ISAM's macros: the load
(QISAM PUT) for SEQUENTIAL OUTPUT; a scan (GET, SETL for READ KEY,
PUTX for REWRITE and DELETE) for SEQUENTIAL INPUT and UPDATE; BISAM
for DIRECT (READ K; READ KU and WRITE K for REWRITE and DELETE; WRITE
KN for WRITE).  A KEYED file on any other data set stays pli370's own
form.  The C side is in `runtime/port.py`; the record a READ gives is
copied into the file's records as their only one, so READ INTO, SET
and KEYTO are the SLOW-32 file's own.

What PL/I (F) does with INDEXED files (probes through plfrun, now
`tests/s370/isam.pli` and `isamb.pli`, unblocked and blocked):

- KEY **53** for a load out of order, **52** for a key there already
  (the load, and a DIRECT WRITE), **51** for a key no record has
  (READ, REWRITE, DELETE, DIRECT or SEQUENTIAL), a deleted record's
  too; **55** for a blocked record whose key (at RKP) is not KEYFROM's;
- a key shorter than KEYLEN is padded with blanks, a longer one cut;
- a SEQUENTIAL READ KEY of a missing key leaves the next READ at the
  first record;
- DELETE marks the record (OPTCD=L, X'FF' in its first byte) and a
  scan passes it by;
- unblocked records (RKP=0) hold their data alone, the key apart;
  blocked ones hold the key at RKP.

pli370 does the same; RECORD for a WRITE or REWRITE of the wrong
length as for QSAM.  Only F and FB; DELETE without OPTCD=L is ERROR,
and so is WRITE on SEQUENTIAL UPDATE (a WRITE adds through DIRECT).
What it took on MVS 3.8j is in `plisam.asm`'s comments: BISAM waited
for with WAIT (CHECK goes wrong in an ISAM DCB), WRITE KN's area 16
bytes before the record, the scan's SETL B at OPEN.

*BDAM, the design.*  A KEYED RECORD file whose DD's data set is
DSORG=DA is (F)'s REGIONAL(1), through `runtime/plibdam.asm`: RECFM=F,
a block a region, the regions numbered from 0, a key a region's
number.  SEQUENTIAL OUTPUT makes the data set with BSAM's load
(MACRF=WL); DIRECT OUTPUT makes it all dummies at OPEN; everything
else is BDAM, READ and WRITE DI by relative block.  libc370 has BDAM
calls too, but they neither wait for the request nor give its
exception, and BSAM's load ends the program (D37) at the space's end,
so the module counts the space's blocks itself (the DEB's tracks times
TRKCALC's blocks a track).

What PL/I (F) does with REGIONAL(1) (`tests/s370/regional.pli`):

- the load writes the regions skipped, and at CLOSE the rest of the
  space, as dummy records, X'FF' first (the rest of a dummy is
  whatever (F)'s buffer held; pli370's are blanks);
- KEY **53** for a load out of order, **54** for a key not a region's
  number (`'X'`, `'-1'`), **55** for a null one, **56** for a region
  past the space; ONKEY is eight characters, the key's first;
- a SEQUENTIAL READ gives every region, dummies too; KEYTO is the
  region's number, eight characters right-aligned;
- DIRECT: READ of a dummy gives it; WRITE writes the region whatever
  was there (no 52), REWRITE of a dummy too; DELETE makes it a dummy,
  of a dummy as well;
- no RECORD condition: a record is padded with blanks or cut;
- SEQUENTIAL UPDATE, and READ KEY on a SEQUENTIAL file, (F) refuses
  (IHE029I, an unsupported file operation); G has them, and pli370
  does them (`tests/s370/regionu.pli`, its answer MVS's, checked).

*VSAM, the design.*  A RECORD file, KEYED or not, whose DD is a VSAM
cluster is that cluster, through `runtime/plivsam.asm`: an ACB and an
RPL copied from models into the file's control block, OPEN, and one
entry for GET, PUT, ERASE and POINT, the RPL's OPTCD changed by MODCB
only when a request needs another.  No exit list: VSAM returns R15
and the RPL's feedback code to the request, which are tested there
(cobc370's finding, which held).  PL/I (F) had no VSAM, so there is
no oracle for VSAM's own access; the meanings follow the organizations
(F) has, and where the later compilers' manuals settle a point
(ONCODEs, ENVIRONMENT options) they may move.  The one oracle is an
INDEXED file on a KSDS through the ISAM Interface Program, below.

What MVS 3.8j does, measured on TK5 with an assembler probe:

- a cluster's DD has the JFCB's DSORG X'0008' (AM), so PLIISORG, the
  test ISAM and BDAM use, tells VSAM too, and nothing else is tried
  (an ACB opened on a sequential data set fails, X'94', with an
  IEC161I on the console; on SYSOUT or `DD *` JES opens it);
- OPEN takes MACRF=KEY for an ESDS; TESTCB says which kind it is, and
  plivsam opens an ESDS again with ADR;
- a GET of an RRDS, sequential too, leaves the record's number in
  ARG; POINT, then GET, reads on from a key; RST empties a REUSE
  cluster at OPEN for OUTPUT.

So:

- a KSDS is as an INDEXED data set: SEQUENTIAL OUTPUT the load (KEY
  53 out of order), WRITE elsewhere an insertion (52 a key there
  already), 51 no record has the key; the key the KEYLEN bytes at
  RKP, KEYFROM padded with blanks or cut to KEYLEN and the record's
  own (55 when not); a SEQUENTIAL READ KEY that finds nothing leaves
  the next READ at the first record, as ISAM's; DELETE is ERASE;
- an RRDS is as REGIONAL(1), its key a record's number, but from 1,
  as VSAM numbers them (54 a key not a number or 0, 55 a null one);
  a slot without a record is not found (51), and WRITE to a slot
  with one is 52, where REGIONAL(1) has dummy records; a record is
  LRECL bytes, RECORD as for an F data set;
- an ESDS is a sequential file, not KEYED (a KEYED one, by RBA, is
  UNDEFINEDFILE): OUTPUT, INPUT, UPDATE streamed, REWRITE keeping a
  record's length (RECORD 21 or 22 when the variable's differs),
  WRITE in UPDATE appending, DELETE ERROR;
- a record of a KSDS or ESDS is its own length up to LRECL, a longer
  one cut with RECORD 22; OUTPUT resets the cluster, which must then
  be REUSE or empty.

`tests/s370/vsamk.pli`, `vsamr.pli` and `vsame.pli` hold these, their
answers MVS's (`.exp370`), checked by reading; their clusters are
`tests/s370/vsamdef.jcl`'s, in a user catalog of their own.

*INDEXED on a KSDS.*  MVS's ISAM Interface Program takes ISAM's macros
on a VSAM KSDS: OPEN of an ISAM DCB on a cluster's DD gives it.  So a
PL/I (F) program's INDEXED file runs on a KSDS by its DD alone, and
that is an oracle (a suggestion on the H390-MVS list, measured
2026-12-03): `isam.pli` and `isamb.pli` under PL/I (F), on
fresh KSDSs, print what they print on ISAM, byte for byte.  The DD
gives the record format, `AMP=('RECFM=F','OPTCD=L')` or `FB`, the
interface taking KEYLEN, RKP and LRECL from the cluster; unblocked
(RKP 0, the key apart), the cluster's record is the key and then the
data (KEYS(4 0) RECORDSIZE(16 16) for a 12-byte record).  Without
RECFM in the AMP, the interface makes the DCB RECFM=V, LRECL and RKP
four more than the cluster's.

pli370 does the same: a KEYED file whose DD is a KSDS is opened with
VSAM first (its kind; OUTPUT's reset), closed, and opened again
through `plisam`, which then is the interface's; when that OPEN gives
a RECFM other than F or FB (no AMP RECFM), the file is VSAM's
directly, as above.  Two things the interface does that ISAM does not,
both measured: BISAM READ K sets DECBEXC1 X'02', an overflow record,
which is not an error (plisam had taken it for one); and the load
reports a duplicate key as out of sequence (DCBEXCD1 X'80', not
X'40'), which the run time tells apart by the last key put, as PL/I
(F)'s answer (KEY 52) shows it does.  `tests/s370/vsamisu.pli` and
`vsamisb.pli` hold these, their answers PL/I (F)'s on the KSDS
(`.plif`, the same as `isam.plif` and `isamb.plif`), made on fresh
clusters; pli370's OUTPUT resets them (REUSE) for each run.  What
PL/I (F)'s load does on a cluster that is not empty is not measured.

*Margins.*  A card's columns 73-80 are sequence numbers on MVS, and
PL/I (F) reads 2-72 (its MARGINS(2,72)).  PLI370 on MVS reads columns
1 to 72 of each card unless PARM MARGINS(m,n) says otherwise, of the
program and of its %INCLUDE members alike: a deck written from column
1, as pli370's, and one written for (F), column 1 blank, are read the
same, and MARGINS(2,72) is (F)'s exactly, a *PROCESS line keeping its
column 1.  Since pli's P9a (2026-12-02) the reading is pli's own
(`--margins=L,R`, `src/pli_pp.h`): the records run on as IBM's do, a
string or a name that reaches column R going on in the next card's
column L, and a line map keeps the error lines the cards'.
`s370/select.py` makes PARM MARGINS(m,n) that option, 1,72 when
there is none.  The host compiler reads its files' lines whole unless
`--margins` is given; a test of card images says so on its first line
(`/* MARGINS: 2,72 */`, `tests/p9/cards.pli`), and the runners and
`tools/check-asm.py` pass it on, as PARM.PLI='MARGINS(2,72)' on MVS.  `tools/mvscc.py --seq` and
`--f` prove it: the decks with sequence numbers, and shifted a column
with X in column 1 under MARGINS(2,72), compile on MVS to what the
host writes from the clean source.

**S5 -- speed** (begun 2026-12-02): decimal, string and FLOAT, where
`bench/` had pli370 1.6 to 2 times slower than PL/I (F).  Under
Hercules a decimal instruction costs some ten simple ones whatever
its length, so the measure is how many run, not how long the fields.
`bench/results-2026-12-01.txt` has the figures; at the end, against
(F) at its default: decimal 1.2 times slower (0.18 to 0.15 seconds,
from 0.24), strings 1.3 times faster (from 1.6 slower), FLOAT with
SQRT 1.5 times slower (from 2), the sieve faster (1.13 to 1.27).

- *Decimal* (`s370_dec_inline`).  A result whose field is known apart
  from its operands -- frame variables (`s370_cl_roots`' roots),
  different ones or ranges that do not meet, or a constant -- is made
  in its own field: ZAP and AP for an addition at one scale, and
  overflow tested there; an assignment at one scale with room is one
  ZAP, to a smaller scale ZAP and SRP (which leaves a zero positive,
  checked).  A frame variable the data bases reach is named in the
  instruction (`T00008(8)`), not loaded by LA.  And X = X + Y (Y + X,
  X - Y), which pli makes a sum in a temporary and a move, is one AP
  into X where the temporary is nothing else's (`s370_dec_acc`): X is
  copied first, and on overflow, or where an even precision's spare
  half-byte took a digit, put back for the two calls, so the result
  is the two steps' bit for bit (checked at each edge, against
  `PLI_NO_DECACC=1`).
- *Strings*.  INDEX is `runtime/plistr.asm`'s PLIINDEX: TRT finds the
  next place t's first byte is, 256 bytes at a time, and CLC compares
  there; `runtime/port.py` drops the C, so the run time's own calls
  take it too.  bench/strs spent 0.16 of its 0.22 seconds in the C.
- *SQRT* (`runtime/plisqrt.asm`).  Still correctly rounded: two
  Newton steps and the last, where it took three, since three from
  within 0.9% leave 10^-18; one square for both of the whole-number
  tests, (2R - 1)^2 - 4N being (2R + 1)^2 - 4N - 8R; and the frame
  on the C stack only for a negative argument's call.  3,000 roots
  match an exact computation, and do with the Newton root pushed three
  units either way first.
- *Statement numbers*.  A LINE stores the statement's number in the
  header for a condition to report; it is read only by a call and by
  the interrupts plispie takes (divides, floating point).  A statement
  with neither before the next LINE stores nothing
  (`s370_line_scan`): most of an integer loop's.
- *From pli*: a DO with a BY of unknown sign tested its end as a
  value, thirteen instructions a time round; pli branches on the sign
  since `55371a5b` (FRONTEND-NOTES.md), pulled here: the sieve 0.70
  seconds, (F) 1.27.

The compiler's own assembler outgrew as370 1.6.3's 131,072 statements
here (it was at 130,442), which that as370 cut short without a word;
pli370 is built with cc370 at e11b81c (1.6.4-dev), whose as370 takes a
million (cc370#955).

**S6 -- MVS's linkage** (2026-12-03): ENTRY OPTIONS(ASSEMBLER, INTER,
RETCODE), the Optimizer's way to call assembler routines and system
services, which the CBT tape's programs use (61 members declare one,
ISPLINK the commonest); the user ruled it pli370's, not SLOW-32's.
The front end has hooks for it (`913839c5`), the rest is here
(`s370/pli_s370_main.h`):

- *The declaration* (`pli_s370_options`): ASM or ASSEMBLER, INTER,
  RETCODE, and NOMAP, NOMAPIN, NOMAPOUT, which change nothing (an
  aggregate is mapped as an assembler routine reads it already);
  anything else, or no ASSEMBLER, is refused when the entry is
  called; `--strict` refuses all of it.
- *The call* (`pli_s370_call`): OS linkage, which PL/I calls are here
  already, R1 on a list of words, the last X'80'; but each word an
  argument's address alone -- no hidden CHARACTER(*) length, no link,
  no result word.  With descriptors an argument is by reference when
  a variable of the descriptor's type (any string of the kind for a
  (*) one), else a dummy converted to it; with none, a variable's own
  storage, else a dummy of the expression's type.  A VARYING string's
  address is its length's, as the Optimizer passes it.  An ASSEMBLER
  entry is called by CALL only.
- *RETCODE*: the routine's R15 is kept as the PL/I return code
  (`pli_retc`, pli's PLIRETC); the back end takes an external's
  result from R15, not R0, when the name is a RETCODE entry's
  (`s370_r15_result`).  At the program's end the return code is R15
  at the C main's return, the step's completion code.  INTER means
  nothing here: the run time's SPIE takes a program interrupt in the
  routine as in PL/I.
- *Tests*: `tests/s370/asmcall` and `asmrc` call
  `tests/s370/lib/asmsub.asm` (its routines count their arguments by
  the last word's bit, read a VARYING length, write a string); a
  `.asm` named on a test's `/* WITH: */` line is assembled -- as370
  on the host, IFOX00 in the CLG job -- and linked with it.
- *A real routine*: Jay Moseley's VSAMIO, the assembler routine that
  gave MVT COBOL programs VSAM (cobc370's reference for its own VSAM).
  `tests/vsamio.sh` calls it from PL/I translations of his KSDS tests
  (KSDSLOAD, KSDSREAD, KSDSRAND, in `tests/vsamio`), and they print
  what his COBOL ones print, byte for byte but for blank lines.  His
  package is not redistributed: the routine, the data and the cards
  come from a copy of it (`$VSAMIO_DIR`), the answers are held as
  SHA-256s, and without the package the tests are skipped.  One
  difference from COBOL: VSAMIO builds its ACB at offset 36 of the
  caller's block, and COBOL puts an 01 on a doubleword, where PL/I
  maps a structure by its members; the PL/I block declares that work
  area as fullwords, so offset 36 is one.

## Rules from the SLOW-32 side

- Subset G (X3.74-1987) is the authority; PL/I (F) and Iron Spring are
  oracles, and a difference from them is a question, not a verdict.
  The standard is held in `~/refs/pli/std` under a single-user
  license: it is never copied into this repository, and it is cited
  by section ("G 9.4.2.5"), not quoted.
- No PC-isms and no MVS-isms in the language: the language is ported,
  and ENVIRONMENT options are per target and documented
  (`ref/slow32/impl.md` is G 1.5.2's list as SLOW-32 answers it; this
  side adds its own answers where they differ).
- PL/I (F) reads columns 2-72 and wants upper case outside strings;
  `tools/plfrun` shifts each line one column right and refuses lines
  past 71.  The card reader turns `|` into 0x6A, not PL/I's OR; plfrun
  sends Latin-1 0xD7, which arrives as 0x4F (`tools/README.md`).
