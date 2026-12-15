# Front-end notes

What this side has found in the front end (src/, a copy of pli), for
the SLOW-32 side to fix there, and what was done here meanwhile.  An
entry goes when the fix has been pulled (PROVENANCE.md).

## The back-end selection in pli.c (2026-12-01, S0)

`src/pli.c` here differs from pli's by its back-end selection only, as
the plan allows, which `s370/select.py` applies to pli's file at each
pull: with `-DPLI_TARGET_S370` it includes `pli_s370.h`,
`pli_s370_hir.h` and `pli_s370_main.h` (pli370's `s370/`) around
fort370's S/370 headers instead of SLOW-32's, skips `hir_alias.h`
(fort370's copy of the HIR predates it), and writes the assembler
through `pli_s370_emit` (fort370's emitter writes a `FILE *`,
SLOW-32's a descriptor).  Without the define it compiles to the same
SLOW-32 assembler as pli's own, every program in `tests/p1` and
`tests/p2` and `tests/p3` byte for byte (checked at the pull of
`e77c9038`).  Taking
the `#ifdef`s into pli would make `src/pli.c` a copy again.

## pli is written to SLOW-32's later contract (2026-12-01, S0)

fort370's back end and its `f77_contract.h` were copied from SLOW-32 at
`2245be78` (2026-10-12).  pli uses what came after: growable tables
(`hir_carg_room`, `hl_param_room`, `f77_alloca_add`), `ps_galign` and
`ps_gconst`, and the kinds `HI_GETSP`/`HI_SETSP`.  Nothing to fix in
pli; `s370/pli_s370_hir.h` supplies the first ones against fort370's
fixed tables, and `backend/hir.h` has the two kinds (74 and 75 here,
since fort370 gave 73 to `HI_FABS`).

## DO ... TO ... BY with a step of unknown sign (2026-12-02, S5)

`do_test_to` (`pli_stmt.h`) tests a BY whose sign is not a constant
as one value, `(up & cv > TO) | (~up & cv < TO)`: both comparisons
made 0 or 1 and combined, every iteration.  On S/370 that is thirteen
instructions a time round (`bench/sieve.pli`'s `DO K = I + PRIME TO
8190 BY PRIME`, where they are most of the inner loop).  Branching on
`up` first, which LICM already holds outside the loop, to a block that
tests `cv > TO` and one that tests `cv < TO`, each a BRC to the exit
or the body, would be about four.  Asked of pli: the same semantics
(G 6.4.4.3), the shape a branch rather than a value.  Done in pli at
`55371a5b` (2026-12-02, its test `p7/dobysign`), pulled.

## The output depends on C's order of argument evaluation (2026-12-02)

C leaves open the order a call's arguments are evaluated in, and the
lowering has calls whose arguments each emit HIR or intern a constant,
so the assembler depends on the host's C compiler.  clang (on every
target), gcc on aarch64 and cc370 (PLI370 on MVS) take them left to
right and agree byte for byte; gcc on x86_64 (Linux, and MinGW on
Windows) does not, and six of the 71 test programs compile to other
assembler, as valid but not the same (pli370's CI, `make check-asm`,
found it).  Known so far:

- `pli_lower.h:1748`, `pli_stmt.h:349` and `pli_stmt.h:1379`:
  `call4("pli_dec_cmp", dec_addr(&x), ddesc(x.t), dec_addr(&y), ...)`,
  where each `dec_addr` of a constant interns it; the two constants'
  labels swap (`tests/p1/bifs.pli`, `p2/decbifs.pli`, `p2/decimal.pli`);
- in `tests/p3/retstr.pli`, `p4/conds.pli` and `p7/beyond.pli` the
  instructions and registers differ, from a call not yet found (it may
  be in the back end, which is this side's to fix).

The fix is to take each such argument into a local first, in order.
To find the rest: build with gcc on x86_64 and with clang, and compare
the assembler of every test program.  Meanwhile pli370's CI and
release builds use clang everywhere.

## The preprocessor and margins on MVS (2026-12-02, pli's P9a)

Three things found at the pull of P9a (pli's `src/pli_pp.h`), all
fixed in pli first:

- `--margins` joined a card that ended early with a name to the next
  card's name in column L (`IF X = 1 THEN` / `PUT ...` became
  `THENPUT`): the card's trailing blanks were gone before the run-on
  test.  On MVS every source is read with margins (1,72 by default),
  so every program was at risk.  Fixed in pli at `2b6d8568`, with
  `tests/p9/cards2`.
- The preprocessor's scanner compared the source's bytes with C's
  character constants.  On MVS the source is EBCDIC in TK5's code
  page (the bar X'6A' or X'4F', the NOT sign X'5F') and cc370's
  constants are its own ('|' X'4F', '^' X'B0'), so `||` and `^=`
  were not taken.  pli's lexer already reads each byte through
  `PLI_LEX_KEY` (pli370's table in `s370/pli_s370.h`); the
  preprocessor now classifies through it too (`d8e5158c`), comparing
  the keys with ASCII codes, not C's constants, which on MVS are
  EBCDIC (`ad6c8f39`: `d8e5158c` alone broke every % statement there,
  which only the compiler on MVS shows; pli's `run-tests.sh` now
  refuses a keyed value compared with a character constant).
- Margins counted a UTF-8 sequence as one column (the NOT sign).  In
  EBCDIC every capital and digit looks like a lead byte and every
  small letter like a continuation, so `DCBs` was one column, and a
  card with sequence numbers had its column 73 read
  (`tests/s370/qsam.pli` under `tools/mvscc.py --seq`).  pli counts
  UTF-8 only where 'A' is 0x41 (`415b9617`).

The last two were seen only on MVS: a host build, its constants
ASCII, cannot show them.  After a pull that touches the
reading of the source, the checks are `CLG=1 tests/run370.sh` and
`tools/mvscc.py --seq` and `--seq --f`, twenty programs a job (a job's
255 steps); all three pass here at `415b9617`, every program.

## ISOCHAR's character, a target hook (2026-12-03, pli's `c47b9018`)

ISOCHAR(c, r) (G 9.5.4.38) made the byte c*16+r, ISO 8859-1's control
character -- the wrong code on S/370, where line feed is X'25'.
`image_char` would not do: it maps printable ASCII alone, and is the
identity when the compiler runs on MVS.  Asked of pli, which now has
`iso_char` in `pli_lower.h`, under `PLI_TARGET_S370`
`pli_s370_isochar`, defined here (`s370/pli_s370_main.h`) by the
mapping of ISO 8859-1 to code page 1047.  EXPONENT, whose model base
is the machine's, needed nothing of the front end: it is the run
time's `pli_math` (`runtime/port.py`, base 16).

## Hooks for MVS's linkage, and PLIRETC (2026-12-03, pli's `913839c5`, `37c68781`)

ENTRY OPTIONS(ASSEMBLER, INTER, RETCODE) is pli370's (the user's
ruling), but its parse and its calls are the front end's business, so
pli has hooks under `PLI_TARGET_S370`: `p_attrs` hands OPTIONS to
`pli_s370_options`, which sets `Attr.s370opts`; `entry_decl` copies
that to the entry's `Sym`; `call_proc` hands a call to such an entry to
`pli_s370_call`.  Both are defined here (`s370/pli_s370_main.h`, docs/
PLAN.md S6) with the front end's own helpers.  PLIRETC and PLIRETV
are pli's on both targets; the main stub now returns `pli_retv()`,
which on MVS needed the back end to put the C main's result in R15.

## SYSIN declared RECORD was still a stream (2026-12-04, fixed at pli's `5b145386`)

`DECLARE SYSIN FILE RECORD INPUT;` and a READ: PL/I (F) reads the card
(measured on TK5); pli370 raised UNDEFINEDFILE(SYSIN) at the implicit
OPEN, or with an explicit `OPEN FILE(SYSIN);` ERROR 1009, "a record
statement on a file not open for RECORD".  `file_const` (`pli_stmt.h`)
makes an EXTERNAL SYSIN or SYSPRINT the run time's own `pli_sysin` or
`pli_sysprint`, and their declared file attributes go nowhere, where
another file constant's go to `pli_file_ref`.  A declared SYSIN is a
file constant like any other, so the declaration's attributes should
reach the OPEN, as PL/I (F)'s answer shows.  Reported to pli, which
fixed it at `5b145386`: `file_const` now passes the declaration's
attributes to a new run-time entry, `pli_file_std` (here `PLIFSTD`,
`backend/s370_rtnames.h`), and SYSIN as a RECORD file on standard
input is read a card a line, blanks to 80 (`card_load`).  On MVS an
untitled SYSIN is standard input too, so that path is this side's as
well (`runtime/port.py` keeps it, after QSAM, ISAM, BDAM and VSAM).
`tests/p6/sysinrec` holds it; `tests/vsamio/vsiorand.pli` reads its
cards from SYSIN again.

## A picture converted to CHARACTER by its number (2026-12-04, fixed at pli's `9d9839b7`)

`DECLARE K PICTURE '9999'; K = 2; C = K;` gave C `'      2 '`, the
FIXED DECIMAL(4) value's conversion; PL/I (F) gives `'0002    '`
(measured on TK5), and `'ZZZ9V.99'` holding 3.5 gives `'   3.50'`,
length 7.  X3.74 agrees: 9.6.1.5, Case 4 (a source with
`<pictured-numeric>` and a character-string value returns it), and 9.6.2
(a pictured-numeric holds its value as a character string).  Found here
by KEYFROM(K): every key came out blank, so the second record of a KSDS
load raised KEY 53 (VSAM) or 52 (INDEXED), where PL/I (F) loaded 612.
Reported to pli, which fixed it at `9d9839b7` (a new run-time entry,
`pli_eout_pic`, for A and L format of a picture) with
`tests/p6/picchar`; taken here with it (`PLIEOPIC`).  pli still
refuses `K || J`: Subset G's string operators take character strings,
and a picture is arithmetic there (G App. D.7.2), where PL/I (F)
accepts it and prints `0002   3.50`.  Following PL/I (F) there would be
a dialect choice on this side; not made.

## PREFIX on MVS: PARM PREFIX(c,...) (2026-12-05, pli's `99d6a8b4`)

pli's `--prefix=c,...` (IBM's PREFIX option, which enables the
checkout conditions where no prefix of the program disables them) is
read from the command line.  PARM's `MARGINS(m,n)` on MVS is this
side's, `s370/select.py`'s `pl_parm_margins`, not pli's; first asked
of pli by mistake, PREFIX(c,...) is done the same way here:
`pl_parm_prefix` hands the list to pli's own `set_prefix`.  Nothing
asked of pli.

## PL/I (F)'s that pli lacks, found writing the manual (2026-12-06)

Probed with small programs for `docs/manual/01-differences.md`; for
pli to weigh, nothing asked yet:

- ONCHAR, ANY and ALL, PL/I (F)'s built-ins (GC28-8201-4 Section G),
  are not built-ins in pli.  Used with arguments, each becomes an
  implicitly declared EXTERNAL ENTRY RETURNS(FLOAT DECIMAL(6)), with
  the implicit-declaration warning, and the link step then finds it
  unresolved.  ONCHAR is the pair of ONSOURCE in a CONVERSION ON-unit
  (and a pseudo-variable); ANY and ALL take a bit-string array.
- PL/I (F)'s own GENERIC form, `GENERIC(E1 ENTRY(FIXED), E2
  ENTRY(FLOAT))`, is refused ("a GENERIC member is name
  WHEN(descriptors)"); only the Optimizer's WHEN form is taken.
- impl.md, G 1.5.2's Conditions list, says "pli370 raises both"
  (decimal and binary FIXEDOVERFLOW) "from S/370's fixed-point and
  decimal overflow interrupts".  pli370 masks both
  (`runtime/plispie.asm`): decimal overflow is found by the ZAP's
  condition code, and a FIXED BINARY result past 31 bits wraps, as
  INSTALL-MVS.txt section 6 says.  The sentence is pli's to correct.

## Structure layout is not IBM's (2026-12-06, measured on TK5)

struct_layout (pli_walk.h) lays members out in order, each padded to
its own alignment from offset 0, and ty_align ignores UNALIGNED.
PL/I (F) maps a structure by IBM's structure-mapping algorithm
(GC28-8201-4, "Structure Mapping"; the Optimizer and PL/I for MVS & VM
use the same), which moves the structure's start within its doubleword
so that members need no padding where that is possible, and packs
UNALIGNED arithmetic members to the byte.  Offsets from the
structure's start, by ADDR differences in the same program under both
compilers:

| Structure | Member | PL/I (F) | pli370 |
|---|---|---|---|
| `1 S1, 2 C CHAR(1), 2 W FIXED BIN(31), 2 H FIXED BIN(15), 2 D FLOAT DEC(16), 2 P FIXED DEC(5)` | W, H, D, P | 1, 5, 9, 17 | 4, 8, 12, 20 |
| `1 S2, 2 A CHAR(3), 2 T, 3 H FIXED BIN(15), 3 C CHAR(1), 2 F FLOAT DEC(6)` | T, T.C, F | 3, 5, 7 | 4, 6, 8 |
| `1 S3(2), 2 W FIXED BIN(31), 2 C CHAR(1)` | C, S3(2) | 4, 8 | 4, 8 |
| `1 S4 UNALIGNED, 2 C CHAR(1), 2 W FIXED BIN(31), 2 B BIT(3), ...` | W, B | 1, 5 | 4, 8 |
| `1 S5, 2 B BIT(3), 2 B2 BIT(6), 2 V CHAR(5) VAR, 2 H FIXED BIN(15)` | V, H | 2, 7 | 2, 10 |

It matters wherever storage is shared with something else: a record
written by a PL/I (F) program and read INTO a pli370 structure, a
BASED structure laid over a system control block or an assembler
DSECT (the CBT tape's programs do this constantly, most with
UNALIGNED), and the STRING or UNSPEC of a structure.  For pli to
weigh: IBM's mapping on S/370 at least (the comment says the layout
is "not G's to fix"), and UNALIGNED honoured for arithmetic members.
Not asked yet.

## Constants and statements of PL/I (F)'s not taken (2026-12-06)

Binary constants with a fraction or exponent (`1.1B`, `1.1E2B`) and
EXIT are refused; F has them (GC28-8201-4).  Hexadecimal strings
(`'C1'X`) are the Optimizer's.  F's multiple closure (one labelled END
closing several groups) is refused, which G requires.

## More of PL/I (F)'s data that pli refuses (2026-12-06, for chapter 4)

Array expressions (`A = B + 1`, `A = A * B`; G App. D.7.2 item 11) and
cross-sections (`A(*,1)`) are refused; PL/I (F)'s programs use both.
So are a structure assigned a scalar (`S = 0`, item 12), PL/I (F)'s
character pictures (`X`, `A`), floating-point pictures (`9V99ES99`),
the overpunch characters `T`, `I`, `R` and `Y`, and a negative scale
factor (`FIXED DECIMAL(7,-2)`, App. D.5.1).  For pli to weigh against
the CBT tape's use; nothing asked yet.

## DEFINED: iSUB, and a refusal only on use (2026-12-06, for chapter 5)

PL/I (F)'s iSUB defining (`D(3) DEFINED A(1SUB,1SUB)`) is refused
("expected )").  And a DEFINED that is neither alike nor a string
overlay -- Bob's SPLBLK case, tests/refuse/defredef -- is refused only
when the variable is referenced: declared and never used, it compiles
without a word.  Harmless, but the message says it comes "at the
DECLARE".

## ONLOC (2026-12-06, for chapter 8)

PL/I (F)'s ONLOC, the name of the entry in which the condition was
raised, is not a built-in in pli: like ONCHAR, it becomes an
implicitly declared EXTERNAL ENTRY with a warning.

## Built-ins of PL/I (F)'s not taken (2026-12-06, for chapter 12)

MAX and MIN take two arguments ("MAX takes 2 arguments"); PL/I (F)'s
take any number.  PRECISION, and the tasking built-ins COMPLETION,
STATUS, PRIORITY and ONCOUNT, become implicit EXTERNAL ENTRYs, as
ONCHAR, ONLOC, ANY and ALL do.

## Taken up by pli, 2026-12-06

Of the gaps above, pli took at `91573ae7`, `58e13487`, `2118a421`,
`09a3d425`, `5d7c4a5c` and `00697289`: IBM's structure mapping
with UNALIGNED honoured and bit strings packed; ONCHAR, ANY, ALL,
PRECISION and MAX and MIN of any number of arguments, with F's other
built-ins refused by name; a structure assigned a scalar; binary
constants with a fraction or exponent; EXIT; F's GENERIC form; array
expressions and cross-sections; an unused bad DEFINED refused.  Still
open: F's pictures, negative scale factors, iSUB.

Asked for since: a seam to place a major structure at a doubleword
boundary plus its dwoff/8, as F does.  Without it a member that the
mapping puts on its boundary relative to the doubleword is off it in
storage: an EVENT after a halfword sits at 2 mod 4 in AUTOMATIC,
STATIC and ALLOCATEd storage alike (measured on MVS), and POST's CS
on it would take a specification exception.  Allocation is the front
end's (frame_alloc, the up-level frame, ALLOCATE's size).
Taken up at `9f14efc4`, unconditionally, since F places structures
so (`tests/p10/strpad`).

## 2026-12-07

At `810b8d68` pli applies the string, arithmetic and mathematical
built-ins to each element of an array argument, and assigns
structures of the same structuring and arrays of other attributes,
as F does.  SUM and PROD still refuse an array expression
(`SUM(MOD(A, 7))`, `SUM(A * 2)`: "SUM and PROD take an arithmetic
array"); PL/I (F) on TK5 takes both, printing `1.1E+01` and
`1.200000000E+02`.  Asked for; taken up at `6d89a1db` (`tests/p10/sumax`),
the result FIXED as G has it.

## 2026-12-08

Six of a reporter's sample programs stopped on an AUTOMATIC
structure member with a bound that is not a constant (`5 XYZ(Y)`, no
REFER): "bounds not constants are taken for AUTOMATIC arrays and
parameters".  F takes it (GC28-8201-4, storage class attributes: only
STATIC excludes adjustable extents, and a member takes its class from
the major structure).  Asked for; taken up at `356cbbe3`, with LIKE
without a level number, LBOUND/HBOUND/DIM of a member of an array of
structures and PUT DATA of a member array.  Such a structure is laid
out member after member at each one's alignment, not by IBM's
structure mapping: its offsets can differ from F's, which matters for
a record shared with F.  Still refused on such a member: INITIAL,
AREA, a UNION, DEFINED, and STRING or UNSPEC of the whole.

Asked for at the same time and taken up at `43eb8b71` and `da70967d`:
DISPLAY and REPLY, through two seams, `pli_display(s, n, line)` and
`pli_display_reply(s, n, reply, rmax, line)`, its value the reply's
length; PLIRT's are WTO and WTOR.  PL/I (F) on TK5 departs from its
manual here: it showed a 76-character message whole and passed over an
empty one; pli and PLIRT follow the manual (72, ERROR 1005).  LOCATE
and READ IGNORE, through `pli_locate` and `pli_read_ignore`; PLIRT
builds the LOCATEd record in storage of its own and writes it through
the same path as WRITE, and IGNORE is PLIRT's own sequential READ
repeated, so a QSAM, ISAM, BDAM or VSAM data set is passed over as
READ passes it.  Still asked for, after the current list: PLISRTA to
PLISRTD (the Optimizer's, BUILTIN as PLIRETC is; F's IHESRTA to
IHESRTD), which need entry arguments lowered for the E15 and E35 exits.

`43eb8b71`'s prologue asked calloc for nd * nd bytes, 0 for a block
without variables; libc370 answers a request for 0 bytes with NULL
(as C allows), and PLI370 on MVS stopped with "out of memory" on 62
of the test programs, hello among them, where the host's calloc
returns a pointer.  Fixed at `d4e21677`.  A request for 0 bytes is
worth a look in any front-end change: only MVS shows it.

Taken up at `571b2ca5`, `ad1cf250` and `49b3d073`: `*PROCESS`
continued, iSUB defining (and correspondence defining of strings of
another length, element by element, as F has it), and F's character
and floating-point pictures.  The pictures' run time converts a
decimal to FLOAT through strtod (`dec_to_dbl`), which PLIRT replaces
with its exact conversion, as for the other decimals; `pli_pic.h`'s
`pic_fdigits` formats with `sprintf("%.14e")`, which PLIRT uses as
libc370 has it: `picflt` and `picchr` give F's answers on MVS.  The
overpunched T, I, R and Y stay refused.

`c9e4e9cf`'s negative scale factors made the decimal descriptor's
scale a signed byte.  The S/370 back end read it as unsigned in its
packed-decimal code (an SRP of -190 for a scale of -2, which the
assembler refused); it decodes it signed now (S370_DQ), and its
integer conversions shift for a negative scale.  `negscale` then
prints what F prints on MVS.

The sort interface came at `ade0ff9f`, with libpli's own sorter.
PLIRT keeps it, rather than linking OS/360 Sort/Merge through exit
shims: SORTIN and SORTOUT are read and written as MVS records (an RDW
for V, F padded to LRECL), where libpli frames each with a 4-byte
length.  sortabc and sortd give F's answers on MVS (F's through the
real Sort/Merge); sortplis, pli's alone, differs only in EBCDIC's
bits for A, B and F.

Taken up after the list, at `293b16f0` to `79990d2f`: UNSPEC of
CHARACTER(*) and BIT(*) parameters (and UNSPEC's undefined bits gone),
a scale factor past the precision, and the T, I, R and Y picture
characters.  The overpunch characters are written as the literals
"{ABCDEFGHI" and "}JKLMNOPQR", which on EBCDIC are X'C0'-X'C9' and
X'D0'-X'D9', the zoned bytes themselves: picover gives F's answer on
MVS with no table.  unspstar's answer on MVS is EBCDIC's and
big-endian (unspstar.exp370).

At `6187dc42`, `b733409f` and `1cfcd8d5`: the picture scaling factor
F(n), and F's dump and checkpoint calls.  As first pulled, `pli_dump`
was passed the dump's kind as a character constant of the front end's,
`iconst('T')`, the host's ASCII code, which PLIRT (built by cc370)
compared with EBCDIC letters: on MVS IHEDUMT went on and PLIDUMP took
the PL1DUMP data set.  And libpli kept a dump's FILE open to the end,
where MVS writes a block only when it is full or at CLOSE, so a
program reading its dump back found nothing (nor would an ABEND leave
it).  pli fixed both at `1cfcd8d5`: the kind is a number, and each
dump opens its data set ("w" the first time, "a" after) and closes
it.  `dumps` gives on MVS what it gives here.  The checkpoint stays as
libpli has it, F's code with no checkpoint DD, rather than MVS's
CHKPT: with a SYSCHK DD, TK5 stops for the operator (IEC254D,
IEC255D).

CHECK came at `20e6b37d`.  Each checked name's condition is the
address of a string interned once ("\001CHECK n"), so ON, SIGNAL and
REVERT CHECK use pli_on and pli_revert as they are, and the back end
needs nothing new; PLIRT's six new entries are only names
(PLICHECK, PLICHKNO, PLICHKTK, PLICHKNM, PLICHKDA, PLICHKDE).  check1
and check2 give F's answers on MVS, compiled here and by CLG.

At `e03a9092` to `3661fd26`: EVENT on record I/O and DISPLAY,
EXCLUSIVE files, COMPLEX, and DELAY.  The event word suits MVS as it
is: completion is EV_DONE, X'40000000', the POST bit, and pli_wait_io
completes the input/output events before PLIWAIT's MVS WAIT, which
then finds them posted.  A WAIT on an event nothing completes is
ERROR 3900 on SLOW-32 (one task, as F diagnoses it), but on MVS it is
MVS's WAIT, which an assembler routine or a system service may end
by its POST: the program waits.  So evwait (split from evio at `82646b53`) is not run on MVS;
evkey's DISPLAY ... REPLY ... EVENT is a WTOR (evkey.no370).

COMPLEX needed two things here.  libc370 has no hypot: PLIRT has its
own, scaled (max * sqrt(1 + (min/max)**2)).  And a whole-array GET
into COMPLEX FIXED DECIMAL (cplxio's `GET EDIT(ZA) (C(F(3)))`) stopped
the back end, "not a static address": the labeller took `REG:
ADDI(FADDR)` because the ADDI's operand, an ALLOCA-plus-index ADD, is
a static address, while the ADDI's LA is emitted from its own chain,
which bg_addr_parse cuts at that ADD, computed in another block and
so in a register.  The rule now asks bg_faddr_ok of the ADDI itself
(backend/hir_burg_s370.h, `pli370:`); no other program's assembler
changed.  fort370's copy has the same code.

DELAY sleeps through libc370's usleep (an STIMER WAIT) a second at a
time, where libpli has nanosleep; libc370 has no struct timespec.

TIME's thousandths were 000 on MVS (port.py made TIME from time(),
libc370 having no gettimeofday), so delay's check that 300 ms passed
held only when the delay crossed a second: it failed once in the CLG
run.  PLIRT now reads the TOD clock once (__getclk), takes the seconds
from it as time() does (__todsec), and the thousandths from the
microseconds past them, in a double; delay measures 318 and 320 ms.

`8424f8f1` (2026-12-09): IBM's tasks will not be built, the user's
ruling; `CALL ... TASK` (or EVENT, PRIORITY) and the TASK attribute
are refused by name.  Only the parser changed: every test program's
assembler is as it was, so nothing was run on MVS for it.

`14158562` (2026-12-09), with `dac3924d`, `16be8ba6` and `a86dbd07`:
- CHAR(1) moved and compared in place (a byte's IC and STC, CLI or
  CLC, not a call): 18 test programs' assembler shorter, every one
  checked on MVS.  The compare is unsigned, as linecr shows with
  X'FE' > 'A'.
- A and L format items a run at a time.  libpli's out_run writes the
  run with fwrite; in PLIRT every stream symbol goes to the record
  being made (port.py's pli_rec_put), so the run does too.
- The line read: libpli's get_line is getline() now; libc370 has no
  getline and no ssize_t, so PLIRT keeps the getc loop with the new
  rule (a CR is the line end's only before the newline) and ends the
  line with a null, which the L format reads in place.
- linecr has an .exp370: SYSIN is cards, padded to 80 and split at a
  CR by the host's deck maker, so the CR-as-data half cannot be shown
  on MVS; the rest is G's answer.
- ENVIRONMENT(TYPE(U)): an S/370 build refuses FILEREAD and FILEWRITE
  by name, and tests/refuse.sh knows refuse/fileread as refused
  outright here (S370REFUSED), not only under --strict.  The run
  time's pli_fileread and pli_filewrite are ported (PLIFREAD,
  PLIFWRIT) and never called.  pli's P11 tests are not copied: TYPE(U)
  and a 16 MB heap are the workstation's (bigheap allocates a
  megabyte at a time until STORAGE, past an 8192K region).

`c7f66a11` (2026-12-14), with `325cb6fa`, `d9756126` and `4b5fc782`:
- `%INCLUDE SYSLIB(NAME)` lost the member's name (pt_take had moved
  pt_s on to the ")"): every such include failed with "%INCLUDE : no
  such text", here as on SLOW-32.  Reported by pli's side; incdd
  holds it, on MVS too.
- The frame realigned for a doubleword member sets fn->bit_width,
  which fort370's Node did not have: backend/f77_shim.h has it now,
  unread on S/370, whose frames are doubleword-aligned already (a
  probe of five RECURSIVE activations on MVS: FLOAT DEC(16) member
  and variable at 0 mod 8 in each).  No program's assembler changed.
- A main procedure's parameter is the PARM: the C entry (pli_stmt.h's
  lower_main_stub, on both targets) passes pli_main_parm(argc, argv),
  and libc370 makes argv of the GO step's PARM, split at blanks, so
  the parameter is the PARM's words joined by single blanks.
  run370.py and clg370.py give the GO step NAME.args as its PARM;
  mparmstr's .exp370 is the empty argument a PARM cannot hold.
- pli.c refuses a main procedure's other parameter lists only
  `#ifndef PLI_TARGET_S370`, on the view that MVS's linkage takes
  them here.  It does not: libc370's start-up has R1 before PL/I's
  main is called, and the C entry passes the PARM alone whatever the
  procedure declares, so PROC(A, B) or a CHARACTER(9) parameter
  compiles to code that reads the wrong storage.  Asked of pli, and
  done at 062be216: the check holds on S/370 too, and refuse/mparm2
  and mparmch refuse here.

`458d0136` (2026-12-14), with `498cea40` and `062be216`:
- A block's names are hashed once it has more than 32 (498cea40): no
  program's assembler changed.
- pli's f77_contract.h string table grows (458d0136); pli370's copy,
  backend/f77_contract.h, had the same 8192 unchecked, and on S/370
  the 8193rd constant onward lost its text with no message.  It grows
  here too, with the S/370 code generator's tables beside it.
  p10/strtab, 9000 statements in one procedure, is past PLI370's
  instruction limit before the table matters: its .no370 says so, and
  s370/strtab30 spreads the 9000 constants over 30 procedures.
- s370/strtab30 found a back-end bug of ours, older than the pull:
  pli_vmove's length clamp (MIN of the length and the maximum)
  branched, and past 4K of code that branch is far, through R15,
  which held the length.  Branchless now (hir_codegen_s370.h).  The
  test is host-compiled only (STRTAB30.noclg): PLI370 on MVS holds
  3000 constants in its region and not 6000, the front end keeping every
  procedure's tree to the end (about 300 bytes a statement).
- Still quadratic, as pli's side says: a long straight run of run-time
  calls in the HIR register allocator's call splitting.  PLI370's own
  per-procedure limits (Appendix A) keep that run short here.
